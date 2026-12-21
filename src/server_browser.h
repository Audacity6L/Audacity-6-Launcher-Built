#pragma once

#include "backend.h"
#include "config.h"

#include <windows.h>
#include <bcrypt.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>
#include <vector>

namespace audacity {

struct LiveServerEntry {
    std::wstring room;
    std::wstring server_name;
    int players = 0;
    int max_players = 32;
    std::wstring trust = L"verified"; // "verified" | "community"
    std::wstring mods_summary;
    uint64_t uptime_ms = 0;
};

struct PortWatchMod {
    std::wstring id;
    std::wstring name;
    std::wstring repo;     // "owner/repo" on github.com
    std::wstring category;
};

struct ServerModEntry {
    std::wstring filename;
    std::wstring display_name;
    std::wstring repo;
    std::wstring sha256;
    bool verified = false; // true ONLY when installed from PortWatch AND live SHA-256 matches
};

// Computes lowercase hex SHA-256 of a local file using Windows BCrypt (zero external deps).
inline std::string compute_file_sha256_hex(const fs::path& file_path) {
    std::ifstream in(file_path, std::ios::binary);
    if (!in) return {};

    BCRYPT_ALG_HANDLE hAlg = nullptr;
    BCRYPT_HASH_HANDLE hHash = nullptr;
    if (BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0) return {};

    DWORD hash_len = 0, cb_data = 0;
    if (BCryptGetProperty(hAlg, BCRYPT_HASH_LENGTH, (PUCHAR)&hash_len, sizeof(hash_len), &cb_data, 0) != 0 || hash_len != 32) {
        BCryptCloseAlgorithmProvider(hAlg, 0);
        return {};
    }
    if (BCryptCreateHash(hAlg, &hHash, nullptr, 0, nullptr, 0, 0) != 0) {
        BCryptCloseAlgorithmProvider(hAlg, 0);
        return {};
    }

    std::vector<char> buf(65536);
    while (in.good()) {
        in.read(buf.data(), (std::streamsize)buf.size());
        std::streamsize got = in.gcount();
        if (got > 0) {
            BCryptHashData(hHash, (PUCHAR)buf.data(), (ULONG)got, 0);
        }
    }

    unsigned char digest[32] = {};
    bool ok = (BCryptFinishHash(hHash, digest, 32, 0) == 0);
    BCryptDestroyHash(hHash);
    BCryptCloseAlgorithmProvider(hAlg, 0);
    if (!ok) return {};

    static const char* kHex = "0123456789abcdef";
    std::string hex;
    hex.reserve(64);
    for (unsigned char b : digest) {
        hex.push_back(kHex[(b >> 4) & 0xF]);
        hex.push_back(kHex[b & 0xF]);
    }
    return hex;
}

inline bool is_safe_server_mod_ext(const fs::path& p) {
    std::wstring ext = p.extension().wstring();
    for (auto& ch : ext) ch = (wchar_t)towlower(ch);
    return ext == L".dll" || ext == L".asi";
}

inline bool is_valid_github_repo_slug(const std::string& repo) {
    size_t slash = repo.find('/');
    if (slash == std::string::npos || slash == 0 || slash + 1 >= repo.size()) return false;
    if (repo.find('/', slash + 1) != std::string::npos) return false;
    if (repo.find("..") != std::string::npos) return false;
    for (char c : repo) {
        bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                  (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '/';
        if (!ok) return false;
    }
    return true;
}

inline fs::path server_mods_dir(const fs::path& game_dir) {
    return game_dir / L"server_mods";
}

inline fs::path verified_manifest_path(const fs::path& game_dir) {
    return server_mods_dir(game_dir) / L"verified_manifest.txt";
}

struct VerifiedRecord {
    std::string filename;
    std::string display_name;
    std::string repo;
    std::string sha256;
};

inline std::vector<VerifiedRecord> load_verified_records(const fs::path& game_dir) {
    std::vector<VerifiedRecord> out;
    std::ifstream in(verified_manifest_path(game_dir), std::ios::binary);
    if (!in) return out;
    std::string line;
    while (std::getline(in, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        // Format: filename|display_name|repo|sha256
        size_t p1 = line.find('|');
        if (p1 == std::string::npos) continue;
        size_t p2 = line.find('|', p1 + 1);
        if (p2 == std::string::npos) continue;
        size_t p3 = line.find('|', p2 + 1);
        if (p3 == std::string::npos) continue;
        VerifiedRecord r;
        r.filename = line.substr(0, p1);
        r.display_name = line.substr(p1 + 1, p2 - p1 - 1);
        r.repo = line.substr(p2 + 1, p3 - p2 - 1);
        r.sha256 = line.substr(p3 + 1);
        if (!r.filename.empty() && r.sha256.size() == 64 && is_valid_github_repo_slug(r.repo)) {
            out.push_back(std::move(r));
        }
    }
    return out;
}

inline void save_verified_records(const fs::path& game_dir, const std::vector<VerifiedRecord>& recs) {
    std::error_code ec;
    fs::create_directories(server_mods_dir(game_dir), ec);
    std::ofstream out(verified_manifest_path(game_dir), std::ios::binary | std::ios::trunc);
    if (!out) return;
    out << "# Audacity6 PortWatch Verified Server Mods (SHA-256)\n";
    for (const auto& r : recs) {
        out << r.filename << "|" << r.display_name << "|" << r.repo << "|" << r.sha256 << "\n";
    }
}

// Scans server_mods/ and cryptographically verifies every .dll / .asi against verified_manifest.txt.
inline std::vector<ServerModEntry> scan_and_verify_server_mods(const fs::path& game_dir) {
    std::vector<ServerModEntry> out;
    if (game_dir.empty()) return out;
    fs::path dir = server_mods_dir(game_dir);
    std::error_code ec;
    if (!fs::exists(dir, ec) || !fs::is_directory(dir, ec)) return out;

    auto recs = load_verified_records(game_dir);
    for (const auto& ent : fs::directory_iterator(dir, ec)) {
        if (!ent.is_regular_file(ec)) continue;
        if (!is_safe_server_mod_ext(ent.path())) continue;

        ServerModEntry e;
        e.filename = ent.path().filename().wstring();
        e.display_name = ent.path().stem().wstring();
        std::string fn_u8 = wide_to_utf8(e.filename);
        std::string live_hash = compute_file_sha256_hex(ent.path());
        e.sha256 = utf8_to_wide(live_hash);

        for (const auto& r : recs) {
            if (_stricmp(r.filename.c_str(), fn_u8.c_str()) == 0 && !live_hash.empty() && r.sha256 == live_hash) {
                e.verified = true;
                e.display_name = utf8_to_wide(r.display_name);
                e.repo = utf8_to_wide(r.repo);
                break;
            }
        }
        out.push_back(std::move(e));
    }
    std::sort(out.begin(), out.end(), [](const ServerModEntry& a, const ServerModEntry& b) {
        return a.display_name < b.display_name;
    });
    return out;
}

inline bool is_server_mod_set_verified(const std::vector<ServerModEntry>& mods) {
    for (const auto& m : mods) {
        if (!m.verified) return false;
    }
    return true;
}

inline std::wstring join_server_mod_names(const std::vector<ServerModEntry>& mods) {
    std::wstring out;
    for (size_t i = 0; i < mods.size() && i < 12; ++i) {
        if (!out.empty()) out += L",";
        out += mods[i].display_name;
    }
    return out;
}

// Safely adds a local community .dll or .asi mod into server_mods/ (blocks executables/scripts).
inline bool install_local_server_mod(const fs::path& src, const fs::path& game_dir, std::wstring& msg) {
    if (!is_safe_server_mod_ext(src)) {
        msg = L"Rejected: only .dll and .asi mod files are allowed on servers.";
        return false;
    }
    std::error_code ec;
    fs::path dir = server_mods_dir(game_dir);
    fs::create_directories(dir, ec);
    fs::path dst = dir / src.filename();
    fs::copy_file(src, dst, fs::copy_options::overwrite_existing, ec);
    if (ec) {
        msg = L"Failed to copy mod into server_mods\\.";
        return false;
    }
    msg = L"Added community mod: " + src.filename().wstring() + L" (Server badge: COMMUNITY BUILT)";
    return true;
}

// Splits a JSON array of flat/nested objects into individual `{ ... }` object slices.
inline std::vector<std::string> split_json_objects(const std::string& arr_text) {
    std::vector<std::string> objs;
    int depth = 0;
    bool in_str = false;
    size_t start = std::string::npos;
    for (size_t i = 0; i < arr_text.size(); ++i) {
        char c = arr_text[i];
        if (in_str) {
            if (c == '\\' && i + 1 < arr_text.size()) { ++i; continue; }
            if (c == '"') in_str = false;
            continue;
        }
        if (c == '"') { in_str = true; continue; }
        if (c == '{') {
            if (depth == 0) start = i;
            ++depth;
        } else if (c == '}') {
            if (depth > 0) --depth;
            if (depth == 0 && start != std::string::npos) {
                objs.push_back(arr_text.substr(start, i - start + 1));
                start = std::string::npos;
            }
        }
    }
    return objs;
}

// Extracts the `"servers": [...]` array from GET /api/tunnel/list.
inline bool fetch_live_servers(const std::wstring& api_base, std::vector<LiveServerEntry>& out, std::wstring& err_out) {
    out.clear();
    std::wstring base = api_base.empty() ? L"https://audacity-bot.auda6.workers.dev" : api_base;
    while (!base.empty() && base.back() == L'/') base.pop_back();
    std::string body, err;
    if (!http_get_string(base + L"/api/tunnel/list", body, err)) {
        err_out = utf8_to_wide(err);
        return false;
    }
    size_t pos = body.find("\"servers\"");
    if (pos == std::string::npos) return true;
    size_t lb = body.find('[', pos);
    if (lb == std::string::npos) return true;
    // Find matching closing bracket
    int bdepth = 0;
    bool in_str = false;
    size_t rb = std::string::npos;
    for (size_t i = lb; i < body.size(); ++i) {
        char c = body[i];
        if (in_str) {
            if (c == '\\' && i + 1 < body.size()) { ++i; continue; }
            if (c == '"') in_str = false;
            continue;
        }
        if (c == '"') { in_str = true; continue; }
        if (c == '[') ++bdepth;
        else if (c == ']') {
            --bdepth;
            if (bdepth == 0) { rb = i; break; }
        }
    }
    if (rb == std::string::npos) return true;

    for (const auto& obj : split_json_objects(body.substr(lb, rb - lb + 1))) {
        LiveServerEntry s;
        s.room = utf8_to_wide(json_get_string(obj, "room"));
        s.server_name = utf8_to_wide(json_get_string(obj, "server_name"));
        s.players = json_get_int(obj, "players", 0);
        s.max_players = json_get_int(obj, "max_players", 32);
        std::string tr = json_get_string(obj, "trust");
        s.trust = (tr == "community") ? L"community" : L"verified";
        // Parse mods array strings if present
        size_t mp = obj.find("\"mods\"");
        if (mp != std::string::npos) {
            size_t mlb = obj.find('[', mp);
            size_t mrb = (mlb != std::string::npos) ? obj.find(']', mlb) : std::string::npos;
            if (mlb != std::string::npos && mrb != std::string::npos && mrb > mlb + 1) {
                std::string msub = obj.substr(mlb + 1, mrb - mlb - 1);
                std::wstring joined;
                size_t q = 0;
                while ((q = msub.find('"', q)) != std::string::npos) {
                    size_t q2 = msub.find('"', q + 1);
                    if (q2 == std::string::npos) break;
                    std::string item = msub.substr(q + 1, q2 - q - 1);
                    if (!item.empty()) {
                        if (!joined.empty()) joined += L", ";
                        joined += utf8_to_wide(item);
                    }
                    q = q2 + 1;
                }
                s.mods_summary = joined;
            }
        }
        if (!s.room.empty()) {
            if (s.server_name.empty()) s.server_name = L"Audacity6 Server";
            out.push_back(std::move(s));
        }
    }
    return true;
}

// Fetches the official PortWatch VI mod catalog (https://portwatch-vi.xyz/mods/).
inline bool fetch_portwatch_mods(std::vector<PortWatchMod>& out, std::wstring& err_out) {
    out.clear();
    std::string body, err;
    if (!http_get_string(L"https://raw.githubusercontent.com/4lwayz/portwatch-vi/main/data/mods.json", body, err)) {
        if (!http_get_string(L"https://portwatch-vi.xyz/data/mods.json", body, err)) {
            err_out = utf8_to_wide(err);
            return false;
        }
    }
    size_t pos = body.find("\"mods\"");
    if (pos == std::string::npos) pos = 0;
    size_t lb = body.find('[', pos);
    if (lb == std::string::npos) return true;
    int bdepth = 0;
    bool in_str = false;
    size_t rb = std::string::npos;
    for (size_t i = lb; i < body.size(); ++i) {
        char c = body[i];
        if (in_str) {
            if (c == '\\' && i + 1 < body.size()) { ++i; continue; }
            if (c == '"') in_str = false;
            continue;
        }
        if (c == '"') { in_str = true; continue; }
        if (c == '[') ++bdepth;
        else if (c == ']') {
            --bdepth;
            if (bdepth == 0) { rb = i; break; }
        }
    }
    if (rb == std::string::npos) return true;

    for (const auto& obj : split_json_objects(body.substr(lb, rb - lb + 1))) {
        std::string id = json_get_string(obj, "id");
        std::string name = json_get_string(obj, "name");
        std::string repo = json_get_string(obj, "repo");
        std::string cat = json_get_string(obj, "category");
        if (id.empty() || name.empty() || !is_valid_github_repo_slug(repo)) continue;
        if (cat == "launchers") continue; // Launchers are not server mods
        PortWatchMod m;
        m.id = utf8_to_wide(id);
        m.name = utf8_to_wide(name);
        m.repo = utf8_to_wide(repo);
        m.category = utf8_to_wide(cat.empty() ? "mod" : cat);
        out.push_back(std::move(m));
    }
    return true;
}

// Downloads a verified PortWatch mod from its official GitHub release, extracts ONLY .dll/.asi files,
// computes SHA-256 hashes, and records them in server_mods/verified_manifest.txt.
inline bool install_portwatch_server_mod(
    const PortWatchMod& mod,
    const fs::path& game_dir,
    const std::function<void(const std::wstring&)>& log_cb,
    std::wstring& msg
) {
    std::string repo_u8 = wide_to_utf8(mod.repo);
    if (!is_valid_github_repo_slug(repo_u8)) {
        msg = L"Invalid PortWatch repository slug.";
        return false;
    }

    if (log_cb) log_cb(L"Checking GitHub release for PortWatch mod " + mod.name + L" (" + mod.repo + L")...");
    std::string rel_body, err;
    std::wstring api_url = L"https://api.github.com/repos/" + mod.repo + L"/releases/latest";
    if (!http_get_string(api_url, rel_body, err)) {
        msg = L"Could not fetch latest GitHub release for " + mod.name + L" (" + utf8_to_wide(err) + L").";
        return false;
    }

    // Find first safe HTTPS asset URL ending in .dll, .asi, or .zip from github.com
    std::string best_url;
    size_t search = 0;
    while ((search = rel_body.find("\"browser_download_url\"", search)) != std::string::npos) {
        size_t q1 = rel_body.find('"', search + 22);
        if (q1 == std::string::npos) break;
        size_t q2 = rel_body.find('"', q1 + 1);
        if (q2 == std::string::npos) break;
        std::string u = rel_body.substr(q1 + 1, q2 - q1 - 1);
        search = q2 + 1;
        if (u.rfind("https://github.com/", 0) != 0) continue;
        std::string low = u;
        for (char& c : low) c = (char)tolower((unsigned char)c);
        if (low.ends_with(".dll") || low.ends_with(".asi")) {
            best_url = u;
            break;
        }
        if (low.ends_with(".zip") && best_url.empty()) {
            best_url = u;
        }
    }

    if (best_url.empty()) {
        msg = L"No safe .dll / .asi / .zip release asset found for " + mod.name + L".";
        return false;
    }

    std::error_code ec;
    fs::path dir = server_mods_dir(game_dir);
    fs::path stage = dir / L"_pw_stage";
    fs::remove_all(stage, ec);
    fs::create_directories(stage, ec);

    size_t sl = best_url.find_last_of('/');
    std::string raw_fname = (sl != std::string::npos) ? best_url.substr(sl + 1) : "mod_asset";
    size_t qmark = raw_fname.find('?');
    if (qmark != std::string::npos) raw_fname.resize(qmark);
    std::string clean_fname;
    for (char c : raw_fname) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-') {
            clean_fname.push_back(c);
        }
    }
    if (clean_fname.empty() || clean_fname.find("..") != std::string::npos) clean_fname = "mod_asset.zip";
    std::wstring fname = utf8_to_wide(clean_fname);
    fs::path dl_path = stage / fname;

    if (log_cb) log_cb(L"Downloading verified asset: " + fname + L"...");
    if (!http_download_file(utf8_to_wide(best_url), dl_path, nullptr, err)) {
        fs::remove_all(stage, ec);
        msg = L"Download failed: " + utf8_to_wide(err);
        return false;
    }

    std::vector<fs::path> installed_files;
    std::wstring ext = dl_path.extension().wstring();
    for (auto& ch : ext) ch = (wchar_t)towlower(ch);

    if (ext == L".zip") {
        fs::path ex_dir = stage / L"extracted";
        fs::create_directories(ex_dir, ec);
        DWORD code = 0;
        std::wstring cmd = L"tar.exe -xf \"" + dl_path.wstring() + L"\" -C \"" + ex_dir.wstring() + L"\"";
        if (!run_hidden_command(cmd, ex_dir, code)) {
            fs::remove_all(stage, ec);
            msg = L"Archive extraction failed.";
            return false;
        }
        // Strict security filter: ONLY copy .dll and .asi files (never .exe/.bat/.cmd/.ps1/.vbs!)
        for (const auto& ent : fs::recursive_directory_iterator(ex_dir, ec)) {
            if (!ent.is_regular_file(ec)) continue;
            if (!is_safe_server_mod_ext(ent.path())) continue;
            fs::path dst = dir / ent.path().filename();
            fs::copy_file(ent.path(), dst, fs::copy_options::overwrite_existing, ec);
            if (!ec) installed_files.push_back(dst);
            ec.clear();
        }
    } else if (is_safe_server_mod_ext(dl_path)) {
        fs::path dst = dir / dl_path.filename();
        fs::copy_file(dl_path, dst, fs::copy_options::overwrite_existing, ec);
        if (!ec) installed_files.push_back(dst);
    }

    fs::remove_all(stage, ec);

    if (installed_files.empty()) {
        msg = L"Release archive for " + mod.name + L" contained no .dll or .asi files.";
        return false;
    }

    auto recs = load_verified_records(game_dir);
    for (const auto& f : installed_files) {
        std::string fn = wide_to_utf8(f.filename().wstring());
        std::string hash = compute_file_sha256_hex(f);
        if (hash.size() != 64) continue;
        recs.erase(std::remove_if(recs.begin(), recs.end(), [&](const VerifiedRecord& r) {
            return _stricmp(r.filename.c_str(), fn.c_str()) == 0;
        }), recs.end());
        recs.push_back({ fn, wide_to_utf8(mod.name), repo_u8, hash });
    }
    save_verified_records(game_dir, recs);

    msg = L"Installed & SHA-256 verified PortWatch mod: " + mod.name + L" (" + std::to_wstring(installed_files.size()) + L" file(s)).";
    return true;
}

// Auto-downloads any missing SHA-256 verified PortWatch mods required by a VERIFIED server before joining.
inline int auto_sync_verified_server_mods(
    const LiveServerEntry& srv,
    const fs::path& game_dir,
    const std::function<void(const std::wstring&)>& log_cb
) {
    if (srv.trust != L"verified" || srv.mods_summary.empty() || game_dir.empty()) return 0;

    // Parse comma-separated required mod names from the server listing
    std::vector<std::wstring> needed;
    std::wstringstream ss(srv.mods_summary);
    std::wstring tok;
    while (std::getline(ss, tok, L',')) {
        size_t a = tok.find_first_not_of(L" \t");
        size_t b = tok.find_last_not_of(L" \t");
        if (a != std::wstring::npos && b != std::wstring::npos) {
            needed.push_back(tok.substr(a, b - a + 1));
        }
    }
    if (needed.empty()) return 0;

    auto local_mods = scan_and_verify_server_mods(game_dir);
    std::vector<std::wstring> missing;
    for (const auto& req : needed) {
        bool found = false;
        for (const auto& lm : local_mods) {
            if (lm.verified && _wcsicmp(lm.display_name.c_str(), req.c_str()) == 0) {
                found = true;
                break;
            }
        }
        if (!found) missing.push_back(req);
    }
    if (missing.empty()) return 0;

    if (log_cb) log_cb(L"Server requires " + std::to_wstring(missing.size()) + L" verified PortWatch mod(s); auto-syncing...");
    std::vector<PortWatchMod> catalog;
    std::wstring err;
    if (!fetch_portwatch_mods(catalog, err)) {
        if (log_cb) log_cb(L"PortWatch catalog fetch skipped: " + err);
        return 0;
    }

    int installed = 0;
    for (const auto& req : missing) {
        for (const auto& pm : catalog) {
            if (_wcsicmp(pm.name.c_str(), req.c_str()) == 0 || _wcsicmp(pm.id.c_str(), req.c_str()) == 0) {
                std::wstring imsg;
                if (install_portwatch_server_mod(pm, game_dir, log_cb, imsg)) {
                    ++installed;
                }
                if (log_cb && !imsg.empty()) log_cb(imsg);
                break;
            }
        }
    }
    return installed;
}

} // namespace audacity
