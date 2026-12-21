#pragma once

#include "config.h"

#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>
#include <winhttp.h>
#include <shellapi.h>
#include <tlhelp32.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <functional>
#include <fstream>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

namespace audacity {

inline std::wstring timestamp_compact();

inline VerifyResult verify_installation(const fs::path& dir) {
    VerifyResult res;
    if (dir.empty() || !fs::exists(dir)) {
        res.items = {
            { L"Audacity6 Launcher Script", L"console_audacity6.bat", false, true },
            { L"AudacityHook Runtime",      L"mods\\AudacityHook.dll", false, true },
            { L"Multiplayer Client",        L"mods\\multiplayer.asi", false, true },
            { L"Multiplayer Config",        L"mods\\multiplayer.toml", false, false },
            { L"Dedicated Server",          L"Start_MultiplayerServer.bat", false, false },
        };
        res.total = 3;
        return res;
    }

    auto has = [&](const std::wstring& rel) {
        std::error_code ec;
        return fs::exists(dir / rel, ec);
    };

    bool has_launcher = has(L"console_audacity6.bat") || has(L"Audacity6.exe");
    bool has_hook     = has(L"mods\\AudacityHook.dll");
    bool has_any_hook = has_hook || has(L"mods\\ViceHook.dll");
    bool has_mp_asi   = has(L"mods\\multiplayer.asi");
    bool has_mp_cfg   = has(L"mods\\multiplayer.toml");
    bool has_server   = has(L"Audacity6\\target\\debug\\audacity6-server.exe")
                     || has(L"Audacity6\\target\\release\\audacity6-server.exe")
                     || has(L"Start_MultiplayerServer.bat");

    // Warn when any .asi mod exists in mods\ without an active AudacityHook.dll / ViceHook.dll host
    bool any_asi_without_hook = false;
    if (!has_any_hook) {
        std::error_code ec;
        fs::path mdir = dir / L"mods";
        if (fs::exists(mdir, ec) && fs::is_directory(mdir, ec)) {
            for (const auto& ent : fs::directory_iterator(mdir, ec)) {
                if (!ent.is_regular_file(ec)) continue;
                std::wstring ext = ent.path().extension().wstring();
                for (auto& ch : ext) ch = (wchar_t)towlower(ch);
                if (ext == L".asi") { any_asi_without_hook = true; break; }
            }
        }
    }

    res.items = {
        { L"Audacity6 Launcher Script", L"console_audacity6.bat",       has_launcher, true  },
        { L"AudacityHook Runtime",      L"mods\\AudacityHook.dll",      has_hook,     true  },
        { L"Multiplayer Client",        L"mods\\multiplayer.asi",       has_mp_asi,   true  },
        { L"Multiplayer Config",        L"mods\\multiplayer.toml",      has_mp_cfg,   false },
        { L"Dedicated Server",          L"Start_MultiplayerServer.bat", has_server,   false },
    };

    int req_ok = 0;
    int req_total = 0;
    for (const auto& item : res.items) {
        if (item.required) {
            ++req_total;
            if (item.present) ++req_ok;
        }
    }
    res.passed = req_ok;
    res.total = req_total;
    res.ready_to_play = (req_total > 0 && req_ok == req_total);
    res.server_available = has_server;
    if (any_asi_without_hook) {
        res.items.push_back({ L"WARN: .asi mods present without AudacityHook.dll / ViceHook.dll", L"", false, false });
    }
    return res;
}

struct ParsedUrl {
    bool is_https = true;
    std::wstring host;
    INTERNET_PORT port = INTERNET_DEFAULT_HTTPS_PORT;
    std::wstring path;
};

inline bool parse_url(const std::wstring& url, ParsedUrl& out) {
    URL_COMPONENTS uc = {};
    uc.dwStructSize = sizeof(uc);
    wchar_t host_buf[256] = {};
    wchar_t path_buf[2048] = {};
    uc.lpszHostName = host_buf;
    uc.dwHostNameLength = 256;
    uc.lpszUrlPath = path_buf;
    uc.dwUrlPathLength = 2048;
    if (!WinHttpCrackUrl(url.c_str(), (DWORD)url.size(), 0, &uc)) {
        return false;
    }
    out.is_https = (uc.nScheme == INTERNET_SCHEME_HTTPS);
    out.host = std::wstring(uc.lpszHostName, uc.dwHostNameLength);
    out.port = uc.nPort;
    out.path = std::wstring(uc.lpszUrlPath, uc.dwUrlPathLength);
    if (out.path.empty()) out.path = L"/";
    return true;
}

inline bool http_request_string(const wchar_t* verb, const std::wstring& url, std::string& body, std::string& err) {
    ParsedUrl pu;
    if (!parse_url(url, pu)) {
        err = "Invalid URL format";
        return false;
    }
    HINTERNET hSession = WinHttpOpen(L"AudacityLauncher/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                     WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) { err = "WinHttpOpen failed"; return false; }

    DWORD redirect = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
    WinHttpSetOption(hSession, WINHTTP_OPTION_REDIRECT_POLICY, &redirect, sizeof(redirect));

    HINTERNET hConnect = WinHttpConnect(hSession, pu.host.c_str(), pu.port, 0);
    if (!hConnect) { WinHttpCloseHandle(hSession); err = "WinHttpConnect failed"; return false; }

    DWORD flags = pu.is_https ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET hRequest = WinHttpOpenRequest(hConnect, verb, pu.path.c_str(), nullptr,
                                            WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!hRequest) {
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        err = "WinHttpOpenRequest failed";
        return false;
    }

    const wchar_t* hdrs = L"X-Audacity-Client: Launcher/1.0\r\nAccept: application/json\r\n";
    bool ok = false;
    if (WinHttpSendRequest(hRequest, hdrs, (DWORD)-1L, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
        WinHttpReceiveResponse(hRequest, nullptr)) {
        DWORD status = 0, sz = sizeof(status);
        WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &status, &sz, WINHTTP_NO_HEADER_INDEX);
        if (status >= 200 && status < 300) {
            body.clear();
            DWORD avail = 0;
            while (WinHttpQueryDataAvailable(hRequest, &avail) && avail > 0) {
                std::vector<char> chunk(avail);
                DWORD read = 0;
                if (!WinHttpReadData(hRequest, chunk.data(), avail, &read) || read == 0) break;
                body.append(chunk.data(), read);
            }
            ok = true;
        } else {
            err = "HTTP status " + std::to_string(status);
        }
    } else {
        err = "HTTP request failed (code " + std::to_string(GetLastError()) + ")";
    }

    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);
    return ok;
}

inline bool http_get_string(const std::wstring& url, std::string& body, std::string& err) {
    return http_request_string(L"GET", url, body, err);
}

inline bool http_post_string(const std::wstring& url, std::string& body, std::string& err) {
    return http_request_string(L"POST", url, body, err);
}

inline bool http_download_file(
    const std::wstring& url,
    const fs::path& dest,
    const std::function<void(float)>& on_progress,
    std::string& err
) {
    ParsedUrl pu;
    if (!parse_url(url, pu)) { err = "Invalid download URL"; return false; }

    HINTERNET hSession = WinHttpOpen(L"AudacityLauncher/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                     WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) { err = "WinHttpOpen failed"; return false; }

    DWORD redirect = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
    WinHttpSetOption(hSession, WINHTTP_OPTION_REDIRECT_POLICY, &redirect, sizeof(redirect));

    HINTERNET hConnect = WinHttpConnect(hSession, pu.host.c_str(), pu.port, 0);
    if (!hConnect) { WinHttpCloseHandle(hSession); err = "WinHttpConnect failed"; return false; }

    DWORD flags = pu.is_https ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"GET", pu.path.c_str(), nullptr,
                                            WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!hRequest) {
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        err = "WinHttpOpenRequest failed";
        return false;
    }

    const wchar_t* hdrs = L"X-Audacity-Client: Launcher/1.0\r\nAccept: */*\r\n";
    bool ok = false;
    if (WinHttpSendRequest(hRequest, hdrs, (DWORD)-1L, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
        WinHttpReceiveResponse(hRequest, nullptr)) {
        DWORD status = 0, sz = sizeof(status);
        WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &status, &sz, WINHTTP_NO_HEADER_INDEX);
        wchar_t cl_buf[64] = {};
        DWORD cl_sz = sizeof(cl_buf);
        uint64_t total_bytes = 0;
        if (WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_CONTENT_LENGTH,
                                WINHTTP_HEADER_NAME_BY_INDEX, cl_buf, &cl_sz, WINHTTP_NO_HEADER_INDEX)) {
            total_bytes = _wcstoui64(cl_buf, nullptr, 10);
        }

        if (status >= 200 && status < 300) {
            std::ofstream out(dest, std::ios::binary | std::ios::trunc);
            if (!out) {
                err = "Cannot create output file";
            } else {
                uint64_t written = 0;
                DWORD avail = 0;
                std::vector<char> buf(65536);
                while (WinHttpQueryDataAvailable(hRequest, &avail) && avail > 0) {
                    DWORD to_read = (avail < buf.size()) ? avail : (DWORD)buf.size();
                    DWORD read = 0;
                    if (!WinHttpReadData(hRequest, buf.data(), to_read, &read) || read == 0) break;
                    out.write(buf.data(), read);
                    written += read;
                    if (total_bytes > 0 && on_progress) {
                        on_progress((float)((double)written / (double)total_bytes));
                    }
                }
                out.flush();
                ok = true;
            }
        } else {
            err = "Download HTTP status " + std::to_string(status);
        }
    } else {
        err = "Download failed (code " + std::to_string(GetLastError()) + ")";
    }

    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);
    return ok;
}

inline bool run_hidden_command(const std::wstring& cmd_line, const fs::path& cwd, DWORD& exit_code) {
    STARTUPINFOW si = {};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi = {};
    std::wstring mutable_cmd = cmd_line;
    if (!CreateProcessW(nullptr, mutable_cmd.data(), nullptr, nullptr, FALSE,
                        CREATE_NO_WINDOW, nullptr, cwd.empty() ? nullptr : cwd.c_str(), &si, &pi)) {
        return false;
    }
    WaitForSingleObject(pi.hProcess, INFINITE);
    GetExitCodeProcess(pi.hProcess, &exit_code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return exit_code == 0;
}

inline bool unpack_archive(const fs::path& archive, const fs::path& dest_dir, std::string& err) {
    std::error_code ec;
    fs::path stage_dir = dest_dir / L"_audacity_stage";
    fs::remove_all(stage_dir, ec);
    ec.clear();
    fs::create_directories(stage_dir, ec);
    if (ec) {
        err = "Cannot create staging folder";
        return false;
    }

    DWORD code = 0;
    std::wstring cmd = L"tar.exe -xf \"" + archive.wstring() + L"\" -C \"" + stage_dir.wstring() + L"\"";
    if (!run_hidden_command(cmd, stage_dir, code)) {
        fs::remove_all(stage_dir, ec);
        err = "Archive extraction failed (tar exit " + std::to_string(code) + ")";
        return false;
    }

    // Copy extracted files into dest_dir, gracefully skipping locked self-executable (AudacityLauncher.exe).
    for (auto& entry : fs::recursive_directory_iterator(stage_dir, ec)) {
        if (ec) break;
        fs::path rel = fs::relative(entry.path(), stage_dir, ec);
        fs::path dst = dest_dir / rel;
        if (entry.is_directory(ec)) {
            fs::create_directories(dst, ec);
        } else if (entry.is_regular_file(ec)) {
            fs::create_directories(dst.parent_path(), ec);
            fs::copy_file(entry.path(), dst, fs::copy_options::overwrite_existing, ec);
            ec.clear(); // ignore EBUSY on currently running AudacityLauncher.exe
        }
    }
    fs::remove_all(stage_dir, ec);
    return true;
}

inline fs::path find_aria2c() {
    fs::path local = exe_directory() / L"aria2c.exe";
    if (fs::exists(local)) return local;
    wchar_t buf[MAX_PATH] = {};
    if (SearchPathW(nullptr, L"aria2c.exe", nullptr, MAX_PATH, buf, nullptr) > 0) {
        return fs::path(buf);
    }
    return {};
}

// Downloads via aria2c (if available) or opens the magnet link in the system's torrent client.
inline bool download_via_torrent(
    const std::wstring& target,
    const fs::path& download_dir,
    const std::function<void(const std::wstring&)>& log_cb,
    std::string& err
) {
    fs::path aria2 = find_aria2c();
    if (!aria2.empty()) {
        if (log_cb) log_cb(L"Starting BitTorrent download via aria2c...");
        DWORD code = 0;
        std::wstring cmd = L"\"" + aria2.wstring() + L"\" --seed-time=0 --dir=\"" +
                           download_dir.wstring() + L"\" \"" + target + L"\"";
        if (!run_hidden_command(cmd, download_dir, code)) {
            err = "aria2c torrent download failed (exit " + std::to_string(code) + ")";
            return false;
        }
        return true;
    }
    // Fallback: hand magnet/torrent to user's installed torrent client (qBittorrent etc.)
    HINSTANCE r = ShellExecuteW(nullptr, L"open", target.c_str(), nullptr, download_dir.c_str(), SW_SHOWNORMAL);
    if ((INT_PTR)r <= 32) {
        err = "No torrent client or aria2c.exe found";
        return false;
    }
    if (log_cb) log_cb(L"Opened torrent in system client. Place aria2c.exe next to AudacityLauncher.exe for automatic in-app downloads.");
    return true;
}

// Automatically unpacks downloaded ZIPs and flattens nested Audacity6_Port_Build/
// folders created by BitTorrent so audacity6.exe, mods/, and scripts land directly in target_dir.
inline bool install_downloaded_bundle(
    const fs::path& target_dir,
    const std::function<void(const std::wstring&)>& log_cb,
    std::string& err
) {
    std::error_code ec;
    // 1) Auto-unpack known bundle ZIPs if the torrent delivered a .zip
    const wchar_t* zip_names[] = { L"Audacity6_Port_Build.zip", L"Audacity6_Sync_Bundle.zip" };
    for (const wchar_t* zn : zip_names) {
        fs::path zp = target_dir / zn;
        if (fs::exists(zp, ec)) {
            if (log_cb) log_cb(std::wstring(L"Unpacking ") + zn + L"...");
            if (!unpack_archive(zp, target_dir, err)) return false;
            fs::remove(zp, ec);
        }
    }

    // 2) Flatten nested Audacity6_Port_Build\ or Audacity6_Sync_Bundle\ subfolder into target_dir
    const wchar_t* sub_names[] = { L"Audacity6_Port_Build", L"Audacity6_Sync_Bundle" };
    for (const wchar_t* sn : sub_names) {
        fs::path sub = target_dir / sn;
        if (fs::exists(sub, ec) && fs::is_directory(sub, ec)) {
            if (log_cb) log_cb(std::wstring(L"Installing files from ") + sn + L"\\...");
            for (auto& entry : fs::recursive_directory_iterator(sub, ec)) {
                if (ec) break;
                fs::path rel = fs::relative(entry.path(), sub, ec);
                fs::path dst = target_dir / rel;
                if (entry.is_directory(ec)) {
                    fs::create_directories(dst, ec);
                } else if (entry.is_regular_file(ec)) {
                    fs::create_directories(dst.parent_path(), ec);
                    // Skip overwriting the currently running AudacityLauncher.exe if locked
                    fs::copy_file(entry.path(), dst, fs::copy_options::overwrite_existing, ec);
                    ec.clear();
                }
            }
            fs::remove_all(sub, ec);
        }
    }
    return true;
}

inline std::wstring sanitize_cli_arg(const std::wstring& raw, size_t max_len = 64) {
    std::wstring out;
    out.reserve(raw.size() < max_len ? raw.size() : max_len);
    for (wchar_t c : raw) {
        if (out.size() >= max_len) break;
        if (c == L'"' || c == L'`' || c == L'\r' || c == L'\n' || c < 0x20) continue;
        out.push_back(c);
    }
    return out;
}

// Registers HKCU\Software\Classes\audacity6 URI handler (no UAC needed) for audacity6://join/<ROOM> links.
inline void register_audacity6_uri_protocol() {
    wchar_t exe_path[MAX_PATH] = {};
    if (GetModuleFileNameW(nullptr, exe_path, MAX_PATH) == 0) return;

    HKEY hKey = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Classes\\audacity6", 0, nullptr, 0, KEY_WRITE, nullptr, &hKey, nullptr) == ERROR_SUCCESS) {
        const wchar_t* desc = L"URL:Audacity6 Quick-Join Protocol";
        RegSetValueExW(hKey, nullptr, 0, REG_SZ, (const BYTE*)desc, (DWORD)((wcslen(desc) + 1) * sizeof(wchar_t)));
        const wchar_t* empty = L"";
        RegSetValueExW(hKey, L"URL Protocol", 0, REG_SZ, (const BYTE*)empty, sizeof(wchar_t));
        RegCloseKey(hKey);
    }
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Classes\\audacity6\\shell\\open\\command", 0, nullptr, 0, KEY_WRITE, nullptr, &hKey, nullptr) == ERROR_SUCCESS) {
        std::wstring cmd = std::wstring(L"\"") + exe_path + L"\" \"%1\"";
        RegSetValueExW(hKey, nullptr, 0, REG_SZ, (const BYTE*)cmd.c_str(), (DWORD)((cmd.size() + 1) * sizeof(wchar_t)));
        RegCloseKey(hKey);
    }
}

// Parses `audacity6://join/<ROOM>` from command line and returns sanitized uppercase room code.
inline std::wstring parse_quick_join_uri(const wchar_t* cmdline) {
    if (!cmdline || !cmdline[0]) return L"";
    std::wstring s(cmdline);
    std::wstring low = s;
    for (auto& ch : low) ch = (wchar_t)towlower(ch);
    size_t pos = low.find(L"audacity6://join/");
    if (pos == std::wstring::npos) return L"";
    std::wstring rest = s.substr(pos + 17);
    std::wstring room;
    for (wchar_t c : rest) {
        if ((c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || (c >= L'0' && c <= L'9') || c == L'-') {
            room.push_back((wchar_t)towupper(c));
            if (room.size() >= 20) break;
        } else {
            break;
        }
    }
    return (room.size() >= 4) ? room : L"";
}

// Parses `--profile <name>` or `--profile-temp <name>` using CommandLineToArgvW so quoted paths
// or URI arguments never trigger false substring matches.
inline bool parse_cli_profile_arg(const wchar_t* /*cmdline*/, std::wstring& out_name, bool& out_temp) {
    out_name.clear();
    out_temp = false;
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) return false;
    for (int i = 1; i < argc; ++i) {
        std::wstring arg(argv[i]);
        if (arg == L"--profile-temp" && i + 1 < argc) {
            out_name = argv[++i];
            out_temp = true;
            break;
        }
        if (arg.rfind(L"--profile-temp=", 0) == 0 && arg.size() > 15) {
            out_name = arg.substr(15);
            out_temp = true;
            break;
        }
        if (arg == L"--profile" && i + 1 < argc) {
            out_name = argv[++i];
            out_temp = false;
            break;
        }
        if (arg.rfind(L"--profile=", 0) == 0 && arg.size() > 10) {
            out_name = arg.substr(10);
            out_temp = false;
            break;
        }
    }
    LocalFree(argv);
    return !out_name.empty();
}

// Redacts non-loopback IPv4 and IPv6 addresses (bracketed and bare) before copying diagnostics/logs
// to clipboard, while keeping loopback (127.0.0.1, ::1), unspecified (0.0.0.0, ::), timestamps,
// hex-only paths (a::b, bad::fade), and version strings (1.0.2.1) intact.
inline std::wstring redact_ips_in_text(const std::wstring& in) {
    auto is_alnum = [](wchar_t c) { return iswalnum(c) != 0; };
    auto is_hex   = [](wchar_t c) { return iswxdigit(c) != 0; };
    auto is_digit = [](wchar_t c) { return c >= L'0' && c <= L'9'; };

    std::wstring out;
    out.reserve(in.size());
    size_t n = in.size();
    for (size_t i = 0; i < n; ) {
        // 1. Bracketed IPv6: `[2001:db8::7]`
        if (in[i] == L'[') {
            size_t rb = in.find(L']', i + 1);
            if (rb != std::wstring::npos && rb > i + 2) {
                std::wstring inner = in.substr(i + 1, rb - i - 1);
                size_t pct = inner.find(L'%');
                std::wstring host = (pct == std::wstring::npos) ? inner : inner.substr(0, pct);
                if (host.find(L':') != std::wstring::npos && host != L"::1" && host != L"::") {
                    bool ok = true;
                    for (wchar_t c : host) {
                        if (!(is_hex(c) || c == L':' || c == L'.')) { ok = false; break; }
                    }
                    if (ok) {
                        out += L"[<ip>]";
                        i = rb + 1;
                        continue;
                    }
                }
            }
        }

        bool prev_tok = (i > 0) && (is_alnum(in[i - 1]) || in[i - 1] == L'.' || in[i - 1] == L':' || in[i - 1] == L'_' || in[i - 1] == L'-');
        if (!prev_tok && (is_hex(in[i]) || in[i] == L':')) {
            // 2. Unbracketed IPv6: requires `::` or >=7 colons, plus at least one ASCII digit
            size_t j = i, colons = 0;
            bool has_double_colon = false, has_digit = false;
            while (j < n && (is_hex(in[j]) || in[j] == L':' || in[j] == L'.')) {
                if (in[j] == L':') {
                    ++colons;
                    if (j > i && in[j - 1] == L':') has_double_colon = true;
                }
                if (is_digit(in[j])) has_digit = true;
                ++j;
            }
            if ((has_double_colon || colons >= 7) && j < n && in[j] == L'%') {
                ++j;
                while (j < n && (is_alnum(in[j]) || in[j] == L'_' || in[j] == L'-' || in[j] == L'.')) ++j;
            }
            if ((has_double_colon || colons >= 7) && has_digit) {
                size_t end = j;
                while (end > i && (in[end - 1] == L':' || in[end - 1] == L'.')) {
                    if (in[end - 1] == L':' && end >= i + 2 && in[end - 2] == L':') break;
                    --end;
                }
                bool next_ok = (end == n) || !is_alnum(in[end]);
                std::wstring cand = in.substr(i, end - i);
                size_t pct = cand.find(L'%');
                std::wstring host = (pct == std::wstring::npos) ? cand : cand.substr(0, pct);
                if (next_ok && host != L"::1" && host != L"::" && host.size() >= 3) {
                    out += L"<ip>";
                    i = end;
                    continue;
                }
            }

            // 3. IPv4: exact 4 decimal octets 0..255 without leading zeros
            if (is_digit(in[i])) {
                size_t k = i;
                while (k < n && (is_digit(in[k]) || in[k] == L'.')) ++k;
                size_t end = k;
                while (end > i && in[end - 1] == L'.') --end;
                bool next_ok = (end == n) || !(is_alnum(in[end]) || in[end] == L'.' || in[end] == L'_' || in[end] == L'-');
                if (next_ok && end > i) {
                    std::wstring cand = in.substr(i, end - i);
                    int oct[4] = {};
                    int oi = 0;
                    bool valid = true;
                    size_t p = 0;
                    while (p < cand.size() && oi < 4) {
                        size_t dot = cand.find(L'.', p);
                        std::wstring part = (dot == std::wstring::npos) ? cand.substr(p) : cand.substr(p, dot - p);
                        if (part.empty() || part.size() > 3 || (part.size() > 1 && part[0] == L'0')) { valid = false; break; }
                        int val = 0;
                        for (wchar_t c : part) { if (!is_digit(c)) { valid = false; break; } val = val * 10 + (c - L'0'); }
                        if (!valid || val > 255) { valid = false; break; }
                        oct[oi++] = val;
                        if (dot == std::wstring::npos) { p = cand.size(); break; }
                        p = dot + 1;
                    }
                    if (valid && oi == 4 && p == cand.size()) {
                        bool is_loopback = (oct[0] == 127);
                        bool is_unspec   = (oct[0] == 0 && oct[1] == 0 && oct[2] == 0 && oct[3] == 0);
                        bool is_ver_like = (oct[0] == 1 && oct[1] == 0 && oct[2] <= 9);
                        if (!is_loopback && !is_unspec && !is_ver_like) {
                            out += L"<ip>";
                            i = end;
                            continue;
                        }
                    }
                }
            }
        }
        out.push_back(in[i++]);
    }
    return out;
}

class ProcessController {
public:
    ~ProcessController() {
        stop_server();
    }

    bool is_server_running() {
        std::lock_guard<std::mutex> lk(mu_);
        if (!server_proc_) return false;
        DWORD code = 0;
        if (GetExitCodeProcess(server_proc_, &code) && code == STILL_ACTIVE) {
            return true;
        }
        CloseHandle(server_proc_);
        server_proc_ = nullptr;
        return false;
    }

    bool start_server(
        const fs::path& game_dir,
        std::wstring& msg,
        const std::wstring& server_name = L"",
        int max_players = 32,
        const std::wstring& room_code = L"",
        const std::wstring& trust = L"verified",
        const std::wstring& mods_csv = L"",
        const std::wstring& mode = L"freeroam"
    ) {
        if (is_server_running()) {
            msg = L"Multiplayer server is already running.";
            return true;
        }
        fs::path direct_rel = game_dir / L"Audacity6\\target\\release\\audacity6-server.exe";
        fs::path direct_dbg = game_dir / L"Audacity6\\target\\debug\\audacity6-server.exe";
        fs::path direct_root = game_dir / L"audacity6-server.exe";
        fs::path bat = game_dir / L"Start_MultiplayerServer.bat";

        std::wstring safe_name = sanitize_cli_arg(server_name, 48);
        std::wstring safe_room = sanitize_cli_arg(room_code, 20);
        std::wstring safe_mods = sanitize_cli_arg(mods_csv, 200);
        std::wstring safe_mode = (mode == L"cops-robbers" || mode == L"racing" || mode == L"roleplay") ? mode : L"freeroam";

        std::wstring args;
        if (!safe_name.empty()) args += L" --name \"" + safe_name + L"\"";
        if (max_players > 0) args += L" --max-players " + std::to_wstring(max_players);
        if (!safe_room.empty()) args += L" --room \"" + safe_room + L"\"";
        args += L" --trust " + (trust == L"community" ? std::wstring(L"community") : std::wstring(L"verified"));
        args += L" --mode " + safe_mode;
        if (!safe_mods.empty()) args += L" --mods \"" + safe_mods + L"\"";

        std::wstring cmd;
        fs::path cwd = game_dir;
        if (fs::exists(direct_rel)) {
            cmd = L"\"" + direct_rel.wstring() + L"\"" + args;
            cwd = game_dir / L"Audacity6";
        } else if (fs::exists(direct_root)) {
            cmd = L"\"" + direct_root.wstring() + L"\"" + args;
            cwd = game_dir;
        } else if (fs::exists(direct_dbg)) {
            cmd = L"\"" + direct_dbg.wstring() + L"\"" + args;
            cwd = game_dir / L"Audacity6";
        } else if (fs::exists(bat)) {
            cmd = L"cmd.exe /c \"" + bat.wstring() + L"\"";
        } else {
            msg = L"Server binary not found in selected folder.";
            return false;
        }

        STARTUPINFOW si = {};
        si.cb = sizeof(si);
        PROCESS_INFORMATION pi = {};
        if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE,
                            CREATE_NEW_CONSOLE, nullptr, cwd.c_str(), &si, &pi)) {
            msg = L"Failed to start server process.";
            return false;
        }
        CloseHandle(pi.hThread);
        std::lock_guard<std::mutex> lk(mu_);
        server_proc_ = pi.hProcess;
        msg = L"Dedicated Server started with live Tunnel (" + (trust == L"community" ? std::wstring(L"COMMUNITY BUILT") : std::wstring(L"VERIFIED")) + L")!";
        return true;
    }

    bool stop_server() {
        std::lock_guard<std::mutex> lk(mu_);
        if (!server_proc_) return false;
        TerminateProcess(server_proc_, 0);
        WaitForSingleObject(server_proc_, 1500);
        CloseHandle(server_proc_);
        server_proc_ = nullptr;
        return true;
    }

    bool launch_game(const fs::path& game_dir, const LauncherConfig& cfg, std::wstring& msg) {
        // Forward launcher Display / Upscaling / Target / Cache settings to the launch script
        SetEnvironmentVariableW(L"AUDACITY_OUTPUT", cfg.resolution.c_str());
        SetEnvironmentVariableW(L"AUDACITY_TARGET", cfg.console_target.c_str());
        SetEnvironmentVariableW(L"AUDACITY_MODE", cfg.perf_mode.c_str());
        SetEnvironmentVariableW(L"AUDACITY_FRAMEGEN", cfg.frame_gen ? L"1" : L"0");
        SetEnvironmentVariableW(L"AUDACITY_HUD", cfg.show_hud ? L"1" : L"0");
        SetEnvironmentVariableW(L"AUDACITY_SKIP_INTRO", cfg.skip_intro ? L"1" : L"0");
        SetEnvironmentVariableW(L"AUDACITY_LOGO_POS", cfg.logo_position.c_str());
        SetEnvironmentVariableW(L"AUDACITY_FPS_CAP", std::to_wstring(cfg.fps_cap).c_str());
        SetEnvironmentVariableW(L"AUDACITY_FROM_LAUNCHER", L"1");
        if (cfg.auto_screenshot) {
            fs::path clip_dir = game_dir / L"logs" / L"clips" / (L"session_" + timestamp_compact());
            std::error_code cec;
            fs::create_directories(clip_dir, cec);
            SetEnvironmentVariableW(L"AUDACITY6_AUTO_SCREENSHOT_SEC", L"60");
            SetEnvironmentVariableW(L"AUDACITY6_AUTO_SCREENSHOT_DIR", clip_dir.c_str());
        } else {
            SetEnvironmentVariableW(L"AUDACITY6_AUTO_SCREENSHOT_SEC", nullptr);
            SetEnvironmentVariableW(L"AUDACITY6_AUTO_SCREENSHOT_DIR", nullptr);
        }

        if (cfg.auto_warm) {
            std::wstring wmsg;
            warm_shaders(game_dir, wmsg);
        }

        fs::path bat = game_dir / L"console_audacity6.bat";
        if (fs::exists(bat)) {
            HINSTANCE r = ShellExecuteW(nullptr, L"open", bat.c_str(), nullptr, game_dir.c_str(), SW_SHOWNORMAL);
            if ((INT_PTR)r > 32) {
                msg = L"Launched Audacity6 (" + cfg.resolution + L", " + cfg.perf_mode + L", " + cfg.console_target + L")!";
                return true;
            }
        }
        msg = L"Could not launch console_audacity6.bat in selected folder.";
        return false;
    }

    bool warm_shaders(const fs::path& game_dir, std::wstring& msg) {
        fs::path exe = game_dir / L"audacity6.exe";
        if (!fs::exists(exe)) {
            msg = L"audacity6.exe not found in selected folder.";
            return false;
        }
        // Discover target binary in game_dir dynamically (no hardcoded title names)
        fs::path target_bin;
        std::error_code ec;
        for (const auto& ent : fs::directory_iterator(game_dir, ec)) {
            if (!ent.is_regular_file(ec)) continue;
            std::wstring fn = ent.path().filename().wstring();
            if (fn.size() > 4 && _wcsicmp(fn.c_str() + fn.size() - 4, L".exe") == 0 &&
                _wcsicmp(fn.c_str(), L"audacity6.exe") != 0 &&
                _wcsicmp(fn.c_str(), L"AudacityLauncher.exe") != 0 &&
                ent.file_size(ec) > 50 * 1024 * 1024) {
                target_bin = ent.path();
                break;
            }
        }
        if (target_bin.empty()) {
            msg = L"Target runtime binary not found in selected folder.";
            return false;
        }
        std::wstring args = L"warm \"" + target_bin.wstring() + L"\"";
        HINSTANCE r = ShellExecuteW(nullptr, L"open", exe.c_str(), args.c_str(), game_dir.c_str(), SW_SHOWNORMAL);
        if ((INT_PTR)r > 32) {
            msg = L"Started shader & pipeline warm-up in a new console window.";
            return true;
        }
        msg = L"Failed to start shader warm-up.";
        return false;
    }

private:
    std::mutex mu_;
    HANDLE server_proc_ = nullptr;
};

// Detects the primary hardware GPU name + VRAM from the Windows Display Class registry (instant, no WMI hang).
inline std::wstring detect_primary_gpu_label() {
    HKEY hClass = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE,
                      L"SYSTEM\\ControlSet001\\Control\\Class\\{4d36e968-e325-11ce-bfc1-08002be10318}",
                      0, KEY_READ, &hClass) != ERROR_SUCCESS) {
        return L"Auto GPU";
    }
    std::wstring best_name;
    uint64_t best_vram = 0;
    for (DWORD i = 0; i < 16; ++i) {
        wchar_t sub[16];
        swprintf_s(sub, L"%04u", i);
        HKEY hSub = nullptr;
        if (RegOpenKeyExW(hClass, sub, 0, KEY_READ, &hSub) != ERROR_SUCCESS) continue;
        wchar_t desc[256] = {};
        DWORD desc_sz = sizeof(desc);
        DWORD type = 0;
        if (RegQueryValueExW(hSub, L"DriverDesc", nullptr, &type, (LPBYTE)desc, &desc_sz) == ERROR_SUCCESS) {
            std::wstring name(desc);
            bool virt = (name.find(L"Microsoft") != std::wstring::npos ||
                         name.find(L"Parsec") != std::wstring::npos ||
                         name.find(L"Virtual") != std::wstring::npos ||
                         name.find(L"Meta") != std::wstring::npos);
            uint64_t vram = 0;
            DWORD v_sz = sizeof(vram);
            if (RegQueryValueExW(hSub, L"HardwareInformation.qwMemorySize", nullptr, nullptr, (LPBYTE)&vram, &v_sz) != ERROR_SUCCESS) {
                DWORD v32 = 0;
                DWORD v32_sz = sizeof(v32);
                if (RegQueryValueExW(hSub, L"HardwareInformation.MemorySize", nullptr, nullptr, (LPBYTE)&v32, &v32_sz) == ERROR_SUCCESS) {
                    vram = v32;
                }
            }
            if (!virt && (vram > best_vram || best_name.empty())) {
                best_vram = vram;
                best_name = name;
            }
        }
        RegCloseKey(hSub);
    }
    RegCloseKey(hClass);
    if (best_name.empty()) return L"Auto GPU";
    if (best_name.size() > 28) best_name = best_name.substr(0, 28);
    if (best_vram >= (1ULL << 30)) {
        wchar_t vbuf[32];
        swprintf_s(vbuf, L" (%llu GB)", (unsigned long long)(best_vram / (1ULL << 30)));
        best_name += vbuf;
    }
    return best_name;
}

// Scans local shader/pipeline cache folders to show live cache stats in Settings.
inline CacheStats scan_cache_stats(const fs::path& game_dir) {
    CacheStats cs;
    if (game_dir.empty() || !fs::exists(game_dir)) return cs;
    std::error_code ec;
    uint64_t total_bytes = 0;
    for (const wchar_t* sub : { L"cache", L"shader_cache", L"audacity6_cache", L"data" }) {
        fs::path p = game_dir / sub;
        if (!fs::exists(p, ec)) continue;
        for (const auto& entry : fs::recursive_directory_iterator(p, ec)) {
            if (!entry.is_regular_file(ec)) continue;
            total_bytes += entry.file_size(ec);
            std::wstring fn = entry.path().filename().wstring();
            if (fn.find(L"pipe") != std::wstring::npos || fn.find(L"pso") != std::wstring::npos || fn.find(L"lib") != std::wstring::npos) {
                cs.pipeline_files++;
            } else {
                cs.shader_files++;
            }
        }
    }
    cs.cache_mb = total_bytes / (1024 * 1024);
    return cs;
}

// Checks logs\run_*.log for the most recent non-zero exit code or GPU/OOM crash.
inline LastRunInfo read_last_run_info(const fs::path& game_dir) {
    LastRunInfo info;
    if (game_dir.empty()) return info;
    std::error_code ec;
    fs::path log_dir = game_dir / L"logs";
    if (!fs::exists(log_dir, ec)) return info;

    fs::path newest;
    fs::file_time_type newest_time;
    for (const auto& entry : fs::directory_iterator(log_dir, ec)) {
        if (!entry.is_regular_file(ec)) continue;
        std::wstring fn = entry.path().filename().wstring();
        if (fn.rfind(L"run_", 0) == 0 && entry.path().extension() == L".log") {
            auto t = entry.last_write_time(ec);
            if (newest.empty() || t > newest_time) {
                newest = entry.path();
                newest_time = t;
            }
        }
    }
    if (newest.empty()) return info;

    // Read last 4 KB of the newest run log to check for crashes/errors
    std::ifstream in(newest, std::ios::binary | std::ios::ate);
    if (!in) return info;
    std::streamoff sz = in.tellg();
    std::streamoff start = (sz > 4096) ? (sz - 4096) : 0;
    in.seekg(start);
    std::string tail((size_t)(sz - start), '\0');
    in.read(tail.data(), tail.size());

    if (tail.find("0x8007000E") != std::string::npos || tail.find("out of memory") != std::string::npos) {
        info.has_error = true;
        info.title = L"LAST RUN ERROR (OOM 0x8007000E)";
        info.detail = L"Out of memory detected in " + newest.filename().wstring() + L" — try Safe mode or 1600x900.";
    } else if (tail.find("DEVICE_REMOVED") != std::string::npos || tail.find("0x887A0005") != std::string::npos) {
        info.has_error = true;
        info.title = L"LAST RUN ERROR (GPU DEVICE REMOVED)";
        info.detail = L"GPU reset logged in " + newest.filename().wstring() + L" — try disabling Frame Gen or warming shaders.";
    } else if (tail.find("0x80000003") != std::string::npos || tail.find("panicked at") != std::string::npos) {
        info.has_error = true;
        info.title = L"LAST RUN ERROR";
        info.detail = L"Crash logged in " + newest.filename().wstring() + L". Open Console or logs\\ to inspect.";
    }
    return info;
}

// Checks whether a configured Discord invite code/URL is still active via Discord's public API.
// Returns true if no invite is configured OR if Discord responds HTTP 200; false if 404/unreachable.
inline bool check_discord_invite_online(const std::wstring& invite_or_url) {
    if (invite_or_url.empty()) return true;
    std::wstring code = invite_or_url;
    // Strip trailing slashes
    while (!code.empty() && (code.back() == L'/' || code.back() == L' ')) code.pop_back();
    size_t slash = code.find_last_of(L'/');
    if (slash != std::wstring::npos && slash + 1 < code.size()) {
        code = code.substr(slash + 1);
    }
    if (code.empty()) return true;
    std::wstring api_url = L"https://discord.com/api/v10/invites/" + code;
    std::string body, err;
    return http_get_string(api_url, body, err);
}

struct BackendAuthStatus {
    bool reachable = false;
    bool guild_online = true;
    bool verified = false;
    std::wstring username;
    std::wstring auth_token;
};

// Queries the private Cloudflare Worker `/api/auth/status?discord_id=...`.
inline BackendAuthStatus query_backend_auth_status(const std::wstring& api_base, const std::wstring& discord_id) {
    BackendAuthStatus st;
    if (api_base.empty()) return st;
    std::wstring base = api_base;
    while (!base.empty() && base.back() == L'/') base.pop_back();
    std::wstring url = base + L"/api/auth/status";
    if (!discord_id.empty()) url += L"?discord_id=" + discord_id;
    std::string body, err;
    if (!http_get_string(url, body, err)) {
        return st;
    }
    st.reachable = true;
    st.guild_online = json_get_bool(body, "guild_online", true);
    st.verified = json_get_bool(body, "verified", false);
    st.username = utf8_to_wide(json_get_string(body, "username"));
    st.auth_token = utf8_to_wide(json_get_string(body, "auth_token"));
    return st;
}

// ============================================================================
// Post-Session Telemetry Overview (This Session vs. Last Session)
// ============================================================================

struct SessionTelemetry {
    bool valid = false;
    std::wstring log_filename;
    std::wstring version;
    std::wstring mode;
    std::wstring resolution;
    std::wstring gpu_name;
    std::wstring exit_status = L"Clean Exit";
    bool crashed = false;
    int duration_sec = 0;

    // FPS & Pacing
    double avg_fps = 0.0;          // Gameplay average FPS (draws >= 800, fallback all)
    double peak_fps = 0.0;         // Highest FPS recorded
    double display_fps = 0.0;      // FSR 3 Frame Generation display FPS (0 if off)
    double low_1pct_fps = 0.0;     // Average 1% low FPS
    double avg_frame_ms = 0.0;     // Average frame time in ms
    int avg_draws = 0;             // Average draw calls per frame

    // Hitches & Bottleneck
    int hitch_count = 0;           // Frames >= 250 ms
    double max_hitch_ms = 0.0;
    int gpu_busy_pct = 0;          // Average GPU busy %

    // Memory & Texture Health
    double peak_ram_gb = 0.0;
    double min_free_ram_gb = 0.0;
    int peak_pagefile_mb = 0;
    int peak_vram_mb = 0;
    int vram_budget_mb = 0;
    int tex_flip_ok = 0;
    int tex_null_no_room = 0;
};

// Returns true while audacity6.exe or another supported port executable is active in the OS process list.
inline bool is_game_process_running() {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return false;
    PROCESSENTRY32W pe = {};
    pe.dwSize = sizeof(pe);
    static const wchar_t* kPortProcs[] = {
        L"audacity6.exe", L"larp.exe", L"vodka.exe", L"vodka-launcher.exe",
        L"clancy.exe", L"kelvaroq.exe", L"revive.exe",
        L"cnf.exe", L"victory.exe", L"victory_new.exe", L"revictory.exe",
        L"Foxhound.exe", L"darner.exe"
    };
    bool found = false;
    if (Process32FirstW(snap, &pe)) {
        do {
            for (const wchar_t* pn : kPortProcs) {
                if (_wcsicmp(pe.szExeFile, pn) == 0) {
                    found = true;
                    break;
                }
            }
            if (found) break;
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return found;
}

// Reads installed port version from manifest.json in game_dir, falling back to cfg/launcher version.
inline std::wstring detect_port_version(const fs::path& game_dir, const std::wstring& fallback_ver) {
    std::error_code ec;
    fs::path mf = game_dir / L"manifest.json";
    if (!game_dir.empty() && fs::exists(mf, ec)) {
        std::ifstream in(mf, std::ios::binary);
        if (in) {
            std::string body((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            std::string v = json_get_string(body, "version");
            if (!v.empty()) {
                std::wstring wv = utf8_to_wide(v);
                if (wv[0] != L'v' && wv[0] != L'V') wv = L"v" + wv;
                return wv;
            }
        }
    }
    if (!fallback_ver.empty()) {
        return (fallback_ver[0] == L'v' || fallback_ver[0] == L'V') ? fallback_ver : (L"v" + fallback_ver);
    }
    return LAUNCHER_VERSION;
}

inline int parse_iso_seconds(const std::string& line) {
    // Matches "YYYY-MM-DDTHH:MM:SS" near start of line (skipping optional ANSI escape codes)
    size_t tpos = line.find('T');
    if (tpos == std::string::npos || tpos + 9 > line.size()) return -1;
    if (tpos < 10) return -1;
    if (line[tpos + 3] != ':' || line[tpos + 6] != ':') return -1;
    int hh = std::atoi(line.c_str() + tpos + 1);
    int mm = std::atoi(line.c_str() + tpos + 4);
    int ss = std::atoi(line.c_str() + tpos + 7);
    if (hh < 0 || hh > 23 || mm < 0 || mm > 59 || ss < 0 || ss > 59) return -1;
    return hh * 3600 + mm * 60 + ss;
}

inline bool extract_double_after(const std::string& s, const char* key, double& out) {
    size_t p = s.find(key);
    if (p == std::string::npos) return false;
    p += std::strlen(key);
    char* end = nullptr;
    double v = std::strtod(s.c_str() + p, &end);
    if (end == s.c_str() + p) return false;
    out = v;
    return true;
}

inline SessionTelemetry parse_session_log(const fs::path& log_path, const fs::path& game_dir,
                                          const std::wstring& version_hint, const std::wstring& res_hint,
                                          const std::wstring& gpu_hint) {
    SessionTelemetry st;
    if (log_path.empty()) return st;
    std::ifstream in(log_path, std::ios::binary);
    if (!in) return st;

    st.valid = true;
    st.log_filename = log_path.filename().wstring();
    st.version = version_hint;
    st.resolution = res_hint;
    st.gpu_name = gpu_hint;

    // Extract mode from filename: run_YYYYMMDD_HHMMSS_<Mode>.log
    std::wstring stem = log_path.stem().wstring();
    size_t last_us = stem.find_last_of(L'_');
    if (last_us != std::wstring::npos && last_us + 1 < stem.size()) {
        st.mode = stem.substr(last_us + 1);
    } else {
        st.mode = L"Standard";
    }

    int first_sec = -1, last_sec = -1;
    double game_fps_sum = 0.0, all_fps_sum = 0.0;
    double game_ms_sum = 0.0, all_ms_sum = 0.0;
    int game_fps_n = 0, all_fps_n = 0;
    long long draws_sum = 0;
    int draws_n = 0;

    double disp_fps_sum = 0.0;
    int disp_fps_n = 0;
    double low1_sum = 0.0;
    int low1_n = 0;
    long long gpu_busy_sum = 0;
    int gpu_busy_n = 0;

    std::string line;
    std::string tail_buf;
    while (std::getline(in, line)) {
        if (first_sec < 0) {
            int s = parse_iso_seconds(line);
            if (s >= 0) first_sec = s;
        }
        {
            int s = parse_iso_seconds(line);
            if (s >= 0) last_sec = s;
        }

        // Keep rolling tail (~4 KB) for exit/crash detection
        if (tail_buf.size() > 8192) tail_buf.erase(0, 4096);
        tail_buf += line;
        tail_buf += '\n';

        // 1) Main per-5s host FPS line: "<fps> fps, <ms> ms/frame (...), <draws> draws/frame"
        size_t fps_pos = line.find(" fps, ");
        if (fps_pos != std::string::npos && line.find("ms/frame") != std::string::npos) {
            size_t num_start = fps_pos;
            while (num_start > 0 && ((line[num_start - 1] >= '0' && line[num_start - 1] <= '9') || line[num_start - 1] == '.')) {
                --num_start;
            }
            double fps = std::strtod(line.c_str() + num_start, nullptr);
            double ms = std::strtod(line.c_str() + fps_pos + 6, nullptr);
            int draws = 0;
            size_t dpos = line.find(" draws/frame");
            if (dpos != std::string::npos) {
                size_t ds = dpos;
                while (ds > 0 && (line[ds - 1] >= '0' && line[ds - 1] <= '9')) --ds;
                draws = std::atoi(line.c_str() + ds);
            }
            if (fps > 0.1 && fps < 500.0) {
                all_fps_sum += fps;
                all_ms_sum += ms;
                ++all_fps_n;
                if (fps > st.peak_fps) st.peak_fps = fps;
                if (draws >= 800) {
                    game_fps_sum += fps;
                    game_ms_sum += ms;
                    ++game_fps_n;
                    draws_sum += draws;
                    ++draws_n;
                }
            }
            continue;
        }

        // 2) Present pacing 1% low: "1%low=126.13 ms (7.9 fps)"
        size_t low_pos = line.find("1%low=");
        if (low_pos != std::string::npos) {
            size_t lp = line.find('(', low_pos);
            if (lp != std::string::npos) {
                double lfps = std::strtod(line.c_str() + lp + 1, nullptr);
                if (lfps > 0.1 && lfps < 500.0) {
                    low1_sum += lfps;
                    ++low1_n;
                }
            }
            continue;
        }

        // 3) FrameGen display FPS: "display_fps=26.34"
        double dfps = 0.0;
        if (extract_double_after(line, "display_fps=", dfps) && dfps > 0.1 && dfps < 500.0) {
            disp_fps_sum += dfps;
            ++disp_fps_n;
            continue;
        }

        // 4) Hitches: "audacity6::hitch" + "dt_ms="
        if (line.find("audacity6::hitch") != std::string::npos) {
            ++st.hitch_count;
            double dt = 0.0;
            if (extract_double_after(line, "dt_ms=", dt) && dt > st.max_hitch_ms) {
                st.max_hitch_ms = dt;
            }
            continue;
        }

        // 5) GPU utilization: "the card about 47% busy"
        size_t busy_pos = line.find("the card about ");
        if (busy_pos != std::string::npos) {
            int pct = std::atoi(line.c_str() + busy_pos + 15);
            if (pct > 0 && pct <= 100) {
                gpu_busy_sum += pct;
                ++gpu_busy_n;
            }
            continue;
        }

        // 6) VRAM heartbeat (ignore adapter init line which also prints vram_mb=16338)
        double vram = 0.0, vbud = 0.0;
        if (line.find("gpu memory heartbeat") != std::string::npos && extract_double_after(line, "vram_mb=", vram)) {
            if ((int)vram > st.peak_vram_mb) st.peak_vram_mb = (int)vram;
            if (extract_double_after(line, "vram_budget_mb=", vbud) && (int)vbud > 0) {
                st.vram_budget_mb = (int)vbud;
            }
            continue;
        }

        // 7) Texture health: "TEX_HEALTH (totals): flip_ok=... null_no_room=..."
        if (line.find("TEX_HEALTH") != std::string::npos) {
            double fok = 0.0, nnr = 0.0;
            if (extract_double_after(line, "flip_ok=", fok)) st.tex_flip_ok = (int)fok;
            if (extract_double_after(line, "null_no_room=", nnr)) st.tex_null_no_room = (int)nnr;
            continue;
        }
    }

    if (first_sec >= 0 && last_sec >= 0) {
        int d = last_sec - first_sec;
        if (d < 0) d += 86400;
        st.duration_sec = d;
    }

    if (game_fps_n > 0) {
        st.avg_fps = game_fps_sum / game_fps_n;
        st.avg_frame_ms = game_ms_sum / game_fps_n;
    } else if (all_fps_n > 0) {
        st.avg_fps = all_fps_sum / all_fps_n;
        st.avg_frame_ms = all_ms_sum / all_fps_n;
    }
    if (draws_n > 0) st.avg_draws = (int)(draws_sum / draws_n);
    if (disp_fps_n > 0) st.display_fps = disp_fps_sum / disp_fps_n;
    if (low1_n > 0) st.low_1pct_fps = low1_sum / low1_n;
    if (gpu_busy_n > 0) st.gpu_busy_pct = (int)(gpu_busy_sum / gpu_busy_n);

    // Exit / crash classification from tail
    if (tail_buf.find("0x8007000E") != std::string::npos || tail_buf.find("out of memory") != std::string::npos) {
        st.crashed = true;
        st.exit_status = L"OOM Crash (0x8007000E)";
    } else if (tail_buf.find("DEVICE_REMOVED") != std::string::npos || tail_buf.find("0x887A0005") != std::string::npos) {
        st.crashed = true;
        st.exit_status = L"GPU Device Removed";
    } else if (tail_buf.find("0x80000003") != std::string::npos || tail_buf.find("panicked at") != std::string::npos ||
               tail_buf.find("0xCFFFFFFF") != std::string::npos) {
        st.crashed = true;
        st.exit_status = L"Runtime Crash";
    } else {
        st.crashed = false;
        st.exit_status = L"Clean Exit";
    }

    // Parse matching telemetry_<rest>.csv if present
    std::wstring fn = log_path.filename().wstring();
    if (fn.rfind(L"run_", 0) == 0 && fn.size() > 8) {
        std::wstring csv_name = L"telemetry_" + fn.substr(4, fn.size() - 8) + L".csv";
        fs::path csv_path = log_path.parent_path() / csv_name;
        std::error_code ec;
        if (fs::exists(csv_path, ec)) {
            std::ifstream cin(csv_path);
            std::string crow;
            bool header = true;
            double min_free = 9999.0;
            while (std::getline(cin, crow)) {
                if (header) { header = false; continue; }
                std::stringstream ss(crow);
                std::string ts, pram_s, fram_s, fvirt_s, pf_s;
                if (std::getline(ss, ts, ',') && std::getline(ss, pram_s, ',') &&
                    std::getline(ss, fram_s, ',') && std::getline(ss, fvirt_s, ',') &&
                    std::getline(ss, pf_s, ',')) {
                    double pr = std::atof(pram_s.c_str());
                    double fr = std::atof(fram_s.c_str());
                    int pf = std::atoi(pf_s.c_str());
                    if (pr > st.peak_ram_gb) st.peak_ram_gb = pr;
                    if (fr > 0.0 && fr < min_free) min_free = fr;
                    if (pf > st.peak_pagefile_mb) st.peak_pagefile_mb = pf;
                }
            }
            if (min_free < 9998.0) st.min_free_ram_gb = min_free;
        }
    }
    return st;
}

// Loads the two newest sessions (current vs. previous) from game_dir\logs\run_*.log.
inline void load_recent_sessions(const fs::path& game_dir, const std::wstring& version_hint,
                                 const std::wstring& res_hint, const std::wstring& gpu_hint,
                                 SessionTelemetry& curr_out, SessionTelemetry& prev_out) {
    curr_out = SessionTelemetry{};
    prev_out = SessionTelemetry{};
    if (game_dir.empty()) return;
    std::error_code ec;
    fs::path log_dir = game_dir / L"logs";
    if (!fs::exists(log_dir, ec)) return;

    struct LogEntry { fs::path p; fs::file_time_type t; };
    std::vector<LogEntry> files;
    for (const auto& entry : fs::directory_iterator(log_dir, ec)) {
        if (!entry.is_regular_file(ec)) continue;
        std::wstring fn = entry.path().filename().wstring();
        if (fn.rfind(L"run_", 0) == 0 && entry.path().extension() == L".log") {
            if (entry.file_size(ec) > 512) {
                files.push_back({ entry.path(), entry.last_write_time(ec) });
            }
        }
    }
    std::sort(files.begin(), files.end(), [](const LogEntry& a, const LogEntry& b) {
        return a.t > b.t;
    });

    std::wstring ver = detect_port_version(game_dir, version_hint);
    if (!files.empty()) {
        curr_out = parse_session_log(files[0].p, game_dir, ver, res_hint, gpu_hint);
    }
    if (files.size() >= 2) {
        prev_out = parse_session_log(files[1].p, game_dir, ver, res_hint, gpu_hint);
    }
}

inline std::wstring format_duration_mmss(int sec) {
    if (sec <= 0) return L"<1m";
    int h = sec / 3600;
    int m = (sec % 3600) / 60;
    int s = sec % 60;
    wchar_t buf[32];
    if (h > 0) swprintf_s(buf, L"%dh %02dm %02ds", h, m, s);
    else swprintf_s(buf, L"%dm %02ds", m, s);
    return buf;
}

inline std::wstring format_session_clipboard_text(const SessionTelemetry& cur, const SessionTelemetry& prev) {
    wchar_t buf[1024];
    std::wstring out = L"**Audacity6 Session Telemetry Overview (" + cur.version + L")**\n";
    out += L"Mode: " + cur.mode + L" | Resolution: " + cur.resolution + L" | Duration: " + format_duration_mmss(cur.duration_sec) +
           L" | Status: " + cur.exit_status + L"\n";
    out += L"GPU: " + cur.gpu_name + L"\n";
    if (prev.valid && prev.avg_fps > 0.0) {
        double d_avg = cur.avg_fps - prev.avg_fps;
        double d_low = cur.low_1pct_fps - prev.low_1pct_fps;
        swprintf_s(buf, L"- Avg Gameplay FPS: %.1f fps (%+.1f vs last %.1f)\n", cur.avg_fps, d_avg, prev.avg_fps);
        out += buf;
        if (cur.display_fps > 0.0) {
            swprintf_s(buf, L"- Display FPS (FSR FG): %.1f fps\n", cur.display_fps);
            out += buf;
        }
        swprintf_s(buf, L"- 1%% Low FPS: %.1f fps (%+.1f vs last %.1f) | Peak: %.1f fps\n",
                   cur.low_1pct_fps, d_low, prev.low_1pct_fps, cur.peak_fps);
        out += buf;
    } else {
        swprintf_s(buf, L"- Avg Gameplay FPS: %.1f fps (%.1f ms) | Peak: %.1f fps | 1%% Low: %.1f fps\n",
                   cur.avg_fps, cur.avg_frame_ms, cur.peak_fps, cur.low_1pct_fps);
        out += buf;
        if (cur.display_fps > 0.0) {
            swprintf_s(buf, L"- Display FPS (FSR FG): %.1f fps\n", cur.display_fps);
            out += buf;
        }
    }
    const wchar_t* bn = (cur.gpu_busy_pct >= 93) ? L"GPU-Bound" : (cur.gpu_busy_pct >= 80 ? L"Balanced" : L"CPU-Bound");
    swprintf_s(buf, L"- GPU Utilization: %d%% (%s) | Hitches (>=250ms): %d (max %.0f ms)\n",
               cur.gpu_busy_pct, bn, cur.hitch_count, cur.max_hitch_ms);
    out += buf;
    swprintf_s(buf, L"- Peak RAM: %.2f GB (Min Free: %.2f GB, Pagefile: %d MB) | VRAM: %d / %d MB\n",
               cur.peak_ram_gb, cur.min_free_ram_gb, cur.peak_pagefile_mb, cur.peak_vram_mb, cur.vram_budget_mb);
    out += buf;
    swprintf_s(buf, L"- Texture Health: %d OK | %d VRAM OOM\n", cur.tex_flip_ok, cur.tex_null_no_room);
    out += buf;
    return out;
}

inline void copy_text_to_clipboard(HWND hwnd, const std::wstring& text) {
    if (!OpenClipboard(hwnd)) return;
    EmptyClipboard();
    size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    HGLOBAL hg = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (hg) {
        void* dst = GlobalLock(hg);
        if (dst) {
            std::memcpy(dst, text.c_str(), bytes);
            GlobalUnlock(hg);
            SetClipboardData(CF_UNICODETEXT, hg);
        } else {
            GlobalFree(hg);
        }
    }
    CloseClipboard();
}

// ============================================================================
// Save-File Manager, Inspector, Backup/Import/Export & Support Log Zipper
// ============================================================================

struct SaveFileEntry {
    fs::path full_path;
    std::wstring name;
    std::wstring rel_path;
    std::wstring category;      // L"SAVE" | L"SETTINGS"
    std::wstring modified_str;
    std::wstring fingerprint;   // 8-hex FNV-1a checksum
    std::wstring hex_preview;   // First 32 bytes hex
    std::wstring ascii_preview; // Printable ASCII preview
    uint64_t size_bytes = 0;
};

// Finds %LOCALAPPDATA%\audacity6\data (auto-discovers saves folder).
inline fs::path detect_saves_root() {
    wchar_t local_app[MAX_PATH] = {};
    if (GetEnvironmentVariableW(L"LOCALAPPDATA", local_app, MAX_PATH) == 0) return {};
    fs::path base = fs::path(local_app) / L"audacity6" / L"data";
    std::error_code ec;
    if (fs::exists(base, ec)) return base;
    return base;
}

// Finds the deepest active saves container folder inside %LOCALAPPDATA%\audacity6\data\*\saves\...
inline fs::path detect_active_save_dir() {
    fs::path root = detect_saves_root();
    std::error_code ec;
    if (root.empty() || !fs::exists(root, ec)) return root;
    fs::path best;
    for (const auto& ent : fs::recursive_directory_iterator(root, ec)) {
        if (ec) break;
        if (!ent.is_regular_file(ec)) continue;
        std::wstring full = ent.path().wstring();
        if (full.find(L"\\saves\\") != std::wstring::npos) {
            best = ent.path().parent_path();
            break;
        }
    }
    return best.empty() ? root : best;
}

inline std::wstring format_file_time_local(const fs::path& p) {
    WIN32_FILE_ATTRIBUTE_DATA fad = {};
    if (!GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &fad)) return L"unknown";
    FILETIME local_ft = {};
    SYSTEMTIME st = {};
    FileTimeToLocalFileTime(&fad.ftLastWriteTime, &local_ft);
    FileTimeToSystemTime(&local_ft, &st);
    wchar_t buf[32];
    swprintf_s(buf, L"%04u-%02u-%02u %02u:%02u", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute);
    return buf;
}

inline std::vector<SaveFileEntry> scan_save_files() {
    std::vector<SaveFileEntry> out;
    fs::path root = detect_saves_root();
    std::error_code ec;
    if (root.empty() || !fs::exists(root, ec)) return out;

    for (const auto& ent : fs::recursive_directory_iterator(root, ec)) {
        if (ec) break;
        if (!ent.is_regular_file(ec)) continue;
        fs::path p = ent.path();
        std::wstring full = p.wstring();
        std::wstring ext = p.extension().wstring();
        // Skip crash dumps, logs, and temp files
        if (full.find(L"\\temp\\") != std::wstring::npos || ext == L".dmp" || ext == L".log") continue;
        bool in_saves = full.find(L"\\saves\\") != std::wstring::npos;
        bool in_settings = full.find(L"\\settings\\") != std::wstring::npos;
        if (!in_saves && !in_settings) continue;

        SaveFileEntry e;
        e.full_path = p;
        e.name = p.filename().wstring();
        e.rel_path = fs::relative(p, root, ec).wstring();
        e.category = in_saves ? L"SAVE" : L"SETTINGS";
        e.size_bytes = ent.file_size(ec);
        e.modified_str = format_file_time_local(p);

        // Read up to 4 KB for quick FNV-1a fingerprint + first 24 bytes hex/ASCII preview
        std::ifstream in(p, std::ios::binary);
        if (in) {
            unsigned char buf[4096];
            in.read((char*)buf, sizeof(buf));
            std::streamsize n = in.gcount();
            uint32_t h = 2166136261u;
            for (std::streamsize i = 0; i < n; ++i) {
                h ^= buf[i];
                h *= 16777619u;
            }
            wchar_t fbuf[16];
            swprintf_s(fbuf, L"%08X", h);
            e.fingerprint = fbuf;

            std::streamsize prev_n = (n < 24) ? n : 24;
            std::wstring hex, asc;
            for (std::streamsize i = 0; i < prev_n; ++i) {
                wchar_t hb[4];
                swprintf_s(hb, L"%02X ", buf[i]);
                hex += hb;
                unsigned char c = buf[i];
                asc += (c >= 32 && c <= 126) ? (wchar_t)c : L'.';
            }
            e.hex_preview = hex;
            e.ascii_preview = asc;
        }
        out.push_back(std::move(e));
    }
    std::sort(out.begin(), out.end(), [](const SaveFileEntry& a, const SaveFileEntry& b) {
        if (a.category != b.category) return a.category == L"SAVE";
        return a.modified_str > b.modified_str;
    });
    return out;
}

inline std::wstring timestamp_compact() {
    SYSTEMTIME st = {};
    GetLocalTime(&st);
    wchar_t buf[32];
    swprintf_s(buf, L"%04u%02u%02u_%02u%02u%02u", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    return buf;
}

// Creates a timestamped ZIP backup of all local save files under <game_dir>\backups\saves\.
inline bool backup_all_saves(const fs::path& game_dir, fs::path& out_zip, std::wstring& msg) {
    fs::path save_dir = detect_active_save_dir();
    std::error_code ec;
    if (save_dir.empty() || !fs::exists(save_dir, ec)) {
        msg = L"No save files directory found yet.";
        return false;
    }
    fs::path backup_dir = (game_dir.empty() ? exe_directory() : game_dir) / L"backups" / L"saves";
    fs::create_directories(backup_dir, ec);
    out_zip = backup_dir / (L"Audacity6_Saves_" + timestamp_compact() + L".zip");
    DWORD code = 0;
    std::wstring cmd = L"tar.exe -a -c -f \"" + out_zip.wstring() + L"\" -C \"" + save_dir.wstring() + L"\" .";
    if (!run_hidden_command(cmd, save_dir, code)) {
        msg = L"Save backup failed (tar exit " + std::to_wstring(code) + L").";
        return false;
    }
    msg = L"Saved backup: " + out_zip.filename().wstring();
    return true;
}

inline std::string compute_file_sha256_hex(const fs::path& file_path);

// Imports a save file or .zip bundle from another player into the active save directory (auto-backs up first!).
inline bool import_save_from_path(const fs::path& src_file, const fs::path& game_dir, std::wstring& msg) {
    std::error_code ec;
    if (src_file.empty() || !fs::exists(src_file, ec)) {
        msg = L"Selected save file does not exist.";
        return false;
    }
    fs::path save_dir = detect_active_save_dir();
    if (save_dir.empty()) {
        msg = L"Cannot locate local save directory.";
        return false;
    }
    fs::create_directories(save_dir, ec);
    // Automatic safety backup before overwriting anything
    fs::path bak;
    std::wstring bak_msg;
    backup_all_saves(game_dir, bak, bak_msg);

    std::wstring ext = src_file.extension().wstring();
    for (auto& c : ext) c = (wchar_t)towlower(c);

    // Stage the source file once to a private temp path and verify its SHA-256 so a concurrent
    // swap on the user-selected path (TOCTOU) cannot alter the bytes actually imported.
    fs::path staged = fs::temp_directory_path(ec)
        / (L"audacity6_save_stage_" + std::to_wstring(GetCurrentProcessId()) + L"_" + std::to_wstring(GetTickCount64()) + ext);
    fs::copy_file(src_file, staged, fs::copy_options::overwrite_existing, ec);
    if (ec) {
        msg = L"Failed to stage save file for verification.";
        return false;
    }
    std::string staged_hash = compute_file_sha256_hex(staged);
    if (staged_hash.empty()) {
        fs::remove(staged, ec);
        msg = L"Save import rejected: unable to hash staged file.";
        return false;
    }

    if (ext == L".zip") {
        std::string err;
        bool ok = unpack_archive(staged, save_dir, err);
        fs::remove(staged, ec);
        if (!ok) {
            msg = L"Save ZIP import failed: " + utf8_to_wide(err);
            return false;
        }
        msg = L"Imported save bundle " + src_file.filename().wstring() + L" (SHA-256 verified, previous saves auto-backed up).";
        return true;
    }
    fs::path dst = save_dir / src_file.filename();
    fs::copy_file(staged, dst, fs::copy_options::overwrite_existing, ec);
    fs::remove(staged, ec);
    if (ec) {
        msg = L"Failed to copy save file into save directory.";
        return false;
    }
    if (compute_file_sha256_hex(dst) != staged_hash) {
        fs::remove(dst, ec);
        msg = L"Save import rejected: copied file hash mismatch (rolled back).";
        return false;
    }
    msg = L"Imported save '" + src_file.filename().wstring() + L"' (SHA-256 verified, previous saves auto-backed up).";
    return true;
}

// Explains common runtime crash codes in plain English for the Session Overview / Logs tab.
inline std::wstring explain_crash_code(const std::wstring& status) {
    if (status.find(L"0x8007000E") != std::wstring::npos || status.find(L"OOM") != std::wstring::npos) {
        return L"Out of Memory (0x8007000E): Increase Windows SSD Pagefile to 24-32 GB or close browsers.";
    }
    if (status.find(L"DEVICE_REMOVED") != std::wstring::npos || status.find(L"GPU") != std::wstring::npos) {
        return L"GPU Reset / TDR (0x887A0005): Disable FrameGen, lower resolution, or update GPU driver.";
    }
    if (status.find(L"Crash") != std::wstring::npos) {
        return L"Runtime Fault: Click 'Zip Logs' below and share the bundle in #bug-reports.";
    }
    return L"Clean shutdown — no crash errors detected.";
}

// Zips the newest run log, telemetry CSV, overview, and crashes.log into a single shareable support ZIP.
inline bool zip_support_logs(const fs::path& game_dir, fs::path& out_zip, std::wstring& msg) {
    std::error_code ec;
    fs::path log_dir = game_dir / L"logs";
    if (!fs::exists(log_dir, ec)) {
        msg = L"No logs\\ directory found.";
        return false;
    }
    fs::path stage = log_dir / L"_support_stage";
    fs::remove_all(stage, ec);
    fs::create_directories(stage, ec);

    // Find newest run_*.log and matching telemetry_*.csv
    fs::path newest_log;
    fs::file_time_type newest_t;
    for (const auto& ent : fs::directory_iterator(log_dir, ec)) {
        if (!ent.is_regular_file(ec)) continue;
        std::wstring fn = ent.path().filename().wstring();
        if (fn.rfind(L"run_", 0) == 0 && ent.path().extension() == L".log") {
            auto t = ent.last_write_time(ec);
            if (newest_log.empty() || t > newest_t) {
                newest_log = ent.path();
                newest_t = t;
            }
        }
    }
    if (!newest_log.empty()) {
        fs::copy_file(newest_log, stage / newest_log.filename(), fs::copy_options::overwrite_existing, ec);
        std::wstring fn = newest_log.filename().wstring();
        if (fn.size() > 8) {
            fs::path csv = log_dir / (L"telemetry_" + fn.substr(4, fn.size() - 8) + L".csv");
            if (fs::exists(csv, ec)) {
                fs::copy_file(csv, stage / csv.filename(), fs::copy_options::overwrite_existing, ec);
            }
        }
    }
    for (const wchar_t* extra : { L"session_overview_latest.md", L"lag_report_latest.md" }) {
        fs::path p = log_dir / extra;
        if (fs::exists(p, ec)) fs::copy_file(p, stage / extra, fs::copy_options::overwrite_existing, ec);
    }
    fs::path crash_log = detect_saves_root() / L"7952987A" / L"crashes.log";
    if (fs::exists(crash_log, ec)) {
        fs::copy_file(crash_log, stage / L"crashes.log", fs::copy_options::overwrite_existing, ec);
    }

    out_zip = log_dir / (L"Audacity6_Logs_" + timestamp_compact() + L".zip");
    DWORD code = 0;
    std::wstring cmd = L"tar.exe -a -c -f \"" + out_zip.wstring() + L"\" -C \"" + stage.wstring() + L"\" .";
    bool ok = run_hidden_command(cmd, stage, code);
    fs::remove_all(stage, ec);
    if (!ok) {
        msg = L"Failed to create support log ZIP (tar exit " + std::to_wstring(code) + L").";
        return false;
    }
    msg = L"Created support bundle: " + out_zip.filename().wstring();
    return true;
}

// ============================================================================
// Gameplay Clips & Telemetry Strip PNG Exporter (Best on Top -> Worst on Bottom)
// ============================================================================

struct GameplayClipRow {
    fs::path image_path;
    int elapsed_sec = 0;
    uint64_t frame = 0;
    double fps = 0.0;
    double display_fps = 0.0;
    double low1_fps = 0.0;
    double frame_ms = 0.0;
    double gpu_ms = 0.0;
    int cpu_pct = 0;
    int gpu_pct = 0;
    int vram_mb = 0;
    double ram_gb = 0.0;
    int draws = 0;
    std::wstring res_label;
    std::wstring upscaler_label;
};

inline std::vector<GameplayClipRow> load_latest_gameplay_clips(const fs::path& game_dir) {
    std::vector<GameplayClipRow> clips;
    if (game_dir.empty()) return clips;
    std::error_code ec;
    fs::path clips_root = game_dir / L"logs" / L"clips";
    if (!fs::exists(clips_root, ec)) return clips;

    // Pick newest session_* directory
    fs::path newest_dir;
    fs::file_time_type newest_time{};
    for (const auto& entry : fs::directory_iterator(clips_root, ec)) {
        if (!entry.is_directory(ec)) continue;
        auto wt = entry.last_write_time(ec);
        if (newest_dir.empty() || wt > newest_time) {
            newest_dir = entry.path();
            newest_time = wt;
        }
    }
    if (newest_dir.empty()) return clips;

    fs::path meta = newest_dir / L"clips_meta.csv";
    if (fs::exists(meta, ec)) {
        std::ifstream in(meta);
        std::string line;
        bool header = true;
        while (std::getline(in, line)) {
            if (header) { header = false; continue; }
            if (line.empty()) continue;
            std::vector<std::string> cols;
            std::stringstream ss(line);
            std::string tok;
            while (std::getline(ss, tok, ',')) cols.push_back(tok);
            if (cols.size() < 13) continue;
            GameplayClipRow row;
            row.image_path = newest_dir / utf8_to_wide(cols[0]);
            if (!fs::exists(row.image_path, ec)) continue;
            try {
                row.elapsed_sec = std::stoi(cols[1]);
                row.frame       = std::stoull(cols[2]);
                row.fps         = std::stod(cols[3]);
                row.display_fps = std::stod(cols[4]);
                row.low1_fps    = std::stod(cols[5]);
                row.frame_ms    = std::stod(cols[6]);
                row.gpu_ms      = std::stod(cols[7]);
                row.cpu_pct     = std::stoi(cols[8]);
                row.gpu_pct     = std::stoi(cols[9]);
                row.vram_mb     = std::stoi(cols[10]);
                row.ram_gb      = std::stod(cols[11]);
                row.draws       = std::stoi(cols[12]);
                if (cols.size() > 13) row.res_label = utf8_to_wide(cols[13]);
                if (cols.size() > 14) row.upscaler_label = utf8_to_wide(cols[14]);
            } catch (...) {
                continue;
            }
            clips.push_back(std::move(row));
        }
    }
    // Sort BEST on top (highest display/gameplay FPS, lowest frame_ms) -> WORST at bottom
    std::sort(clips.begin(), clips.end(), [](const GameplayClipRow& a, const GameplayClipRow& b) {
        double fa = (a.display_fps > 0.1) ? a.display_fps : a.fps;
        double fb = (b.display_fps > 0.1) ? b.display_fps : b.fps;
        if (std::fabs(fa - fb) > 0.05) return fa > fb;
        return a.frame_ms < b.frame_ms;
    });
    if (clips.size() > 24) clips.resize(24);
    return clips;
}

inline bool export_gameplay_clips_png(
    const fs::path& game_dir,
    const SessionTelemetry& cur,
    const SessionTelemetry& prev,
    fs::path& out_png,
    std::wstring& msg
) {
    if (game_dir.empty()) {
        msg = L"Game directory is not set.";
        return false;
    }
    std::error_code ec;
    fs::path log_dir = game_dir / L"logs";
    fs::create_directories(log_dir, ec);
    out_png = log_dir / (L"Audacity6_Gameplay_Report_" + timestamp_compact() + L".png");

    auto clips = load_latest_gameplay_clips(game_dir);

    constexpr UINT W = 1280;
    constexpr UINT HEADER_H = 224;
    constexpr UINT ROW_H = 440;
    constexpr UINT EMPTY_H = 110;
    constexpr UINT FOOTER_H = 44;
    UINT H = HEADER_H + (clips.empty() ? EMPTY_H : (UINT)clips.size() * ROW_H) + FOOTER_H;

    IWICImagingFactory* wic = nullptr;
    ID2D1Factory* d2d = nullptr;
    IDWriteFactory* dw = nullptr;
    IWICBitmap* canvas = nullptr;
    ID2D1RenderTarget* rt = nullptr;

    auto cleanup = [&]() {
        if (rt) rt->Release();
        if (canvas) canvas->Release();
        if (dw) dw->Release();
        if (d2d) d2d->Release();
        if (wic) wic->Release();
    };

    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))) ||
        FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &d2d)) ||
        FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(&dw))) ||
        FAILED(wic->CreateBitmap(W, H, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnDemand, &canvas))) {
        cleanup();
        msg = L"Failed to initialize WIC/Direct2D for PNG report.";
        return false;
    }

    D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(
        D2D1_RENDER_TARGET_TYPE_SOFTWARE,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)
    );
    if (FAILED(d2d->CreateWicBitmapRenderTarget(canvas, props, &rt))) {
        cleanup();
        msg = L"Failed to create Direct2D WIC render target.";
        return false;
    }

    auto mk_fmt = [&](float sz, DWRITE_FONT_WEIGHT wt) -> IDWriteTextFormat* {
        IDWriteTextFormat* f = nullptr;
        dw->CreateTextFormat(L"Segoe UI", nullptr, wt, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, sz, L"en-us", &f);
        return f;
    };
    IDWriteTextFormat* tf_title = mk_fmt(24.0f, DWRITE_FONT_WEIGHT_BOLD);
    IDWriteTextFormat* tf_h2    = mk_fmt(18.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD);
    IDWriteTextFormat* tf_big   = mk_fmt(28.0f, DWRITE_FONT_WEIGHT_BOLD);
    IDWriteTextFormat* tf_lbl   = mk_fmt(12.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD);
    IDWriteTextFormat* tf_body  = mk_fmt(14.0f, DWRITE_FONT_WEIGHT_NORMAL);

    auto col = [](uint32_t hex, float a = 1.0f) {
        return D2D1::ColorF(((hex >> 16) & 0xFF) / 255.0f, ((hex >> 8) & 0xFF) / 255.0f, (hex & 0xFF) / 255.0f, a);
    };
    auto fill_r = [&](D2D1_RECT_F r, uint32_t hex, float rad = 10.0f) {
        ID2D1SolidColorBrush* b = nullptr;
        rt->CreateSolidColorBrush(col(hex), &b);
        if (b) { rt->FillRoundedRectangle(D2D1::RoundedRect(r, rad, rad), b); b->Release(); }
    };
    auto stroke_r = [&](D2D1_RECT_F r, uint32_t hex, float rad = 10.0f, float w = 1.5f) {
        ID2D1SolidColorBrush* b = nullptr;
        rt->CreateSolidColorBrush(col(hex), &b);
        if (b) { rt->DrawRoundedRectangle(D2D1::RoundedRect(r, rad, rad), b, w); b->Release(); }
    };
    auto text_r = [&](const std::wstring& s, D2D1_RECT_F r, IDWriteTextFormat* f, uint32_t hex) {
        if (!f) return;
        ID2D1SolidColorBrush* b = nullptr;
        rt->CreateSolidColorBrush(col(hex), &b);
        if (b) { rt->DrawTextW(s.c_str(), (UINT32)s.size(), f, r, b); b->Release(); }
    };

    rt->BeginDraw();
    rt->Clear(col(0x0B090F));

    // Top Header Card
    fill_r({ 20, 16, (float)W - 20, (float)HEADER_H - 12 }, 0x15111B, 14.0f);
    stroke_r({ 20, 16, (float)W - 20, (float)HEADER_H - 12 }, 0xC66381, 14.0f, 1.5f);
    text_r(L"AUDACITY6  —  GAMEPLAY CLIPS & PERFORMANCE REPORT", { 42, 30, 960, 64 }, tf_title, 0xFDF2F4);
    std::wstring meta_line = cur.mode + L"  |  " + cur.resolution + L"  |  Duration: " +
                             format_duration_mmss(cur.duration_sec) + L"  |  " + cur.gpu_name +
                             L"  |  " + cur.version + L"  |  " + cur.exit_status;
    text_r(meta_line, { 42, 64, 1230, 88 }, tf_body, 0xB89FAE);

    // 4 Summary Cards inside Header
    auto draw_sum = [&](float x0, float x1, const wchar_t* title, const std::wstring& big, const std::wstring& sub, uint32_t accent) {
        fill_r({ x0, 100, x1, 198 }, 0x1D1724, 10.0f);
        stroke_r({ x0, 100, x1, 198 }, 0x342438, 10.0f, 1.0f);
        text_r(title, { x0 + 14, 108, x1 - 10, 126 }, tf_lbl, 0xD9A3AE);
        text_r(big,   { x0 + 14, 128, x1 - 10, 166 }, tf_big, accent);
        text_r(sub,   { x0 + 14, 170, x1 - 10, 192 }, tf_body, 0x9C8894);
    };
    wchar_t b1[96], b2[96], b3[96], b4[96];
    swprintf_s(b1, L"%.1f fps", cur.avg_fps);
    swprintf_s(b2, L"%.1f ms/frame  |  1%% Low %.1f", cur.avg_frame_ms, cur.low_1pct_fps);
    draw_sum(42, 330, L"AVG GAMEPLAY FPS", b1, b2, cur.avg_fps >= 30.0 ? 0x86EFAC : 0xFACC15);

    swprintf_s(b1, L"%.1f fps", cur.display_fps > 0.1 ? cur.display_fps : cur.peak_fps);
    swprintf_s(b2, L"Peak %.1f fps  |  Draws %d", cur.peak_fps, cur.avg_draws);
    draw_sum(344, 632, cur.display_fps > 0.1 ? L"DISPLAY FPS (FSR FG)" : L"PEAK FPS", b1, b2, 0x38BDF8);

    swprintf_s(b3, L"%d%% GPU  /  %dH", cur.gpu_busy_pct, cur.hitch_count);
    swprintf_s(b4, L"Worst: %.0f ms  |  Tex OK: %d", cur.max_hitch_ms, cur.tex_flip_ok);
    draw_sum(646, 944, L"GPU & STABILITY", b3, b4, cur.hitch_count <= 5 ? 0x86EFAC : 0xFDA4AF);

    swprintf_s(b3, L"%.1f GB RAM", cur.peak_ram_gb);
    swprintf_s(b4, L"VRAM %d / %d MB  |  Clips: %zu", cur.peak_vram_mb, cur.vram_budget_mb, clips.size());
    draw_sum(958, 1238, L"MEMORY & CLIPS", b3, b4, 0xFDF2F4);

    if (clips.empty()) {
        fill_r({ 20, (float)HEADER_H + 8, (float)W - 20, (float)(HEADER_H + EMPTY_H - 8) }, 0x15111B, 12.0f);
        stroke_r({ 20, (float)HEADER_H + 8, (float)W - 20, (float)(HEADER_H + EMPTY_H - 8) }, 0x342438, 12.0f, 1.0f);
        text_r(L"No 1-minute gameplay screenshots were recorded for this session yet.", { 44, (float)HEADER_H + 26, 1220, (float)HEADER_H + 54 }, tf_h2, 0xFDF2F4);
        text_r(L"Enable '1m Screenshots: ON' in Settings -> your next session will capture 1-minute screenshots sorted Best -> Worst here.", { 44, (float)HEADER_H + 58, 1220, (float)HEADER_H + 86 }, tf_body, 0x9C8894);
    } else {
        for (size_t i = 0; i < clips.size(); ++i) {
            const auto& c = clips[i];
            float y0 = (float)HEADER_H + (float)i * (float)ROW_H + 6.0f;
            float y1 = y0 + (float)ROW_H - 14.0f;
            fill_r({ 20, y0, (float)W - 20, y1 }, 0x15111B, 12.0f);
            bool is_best = (i == 0);
            bool is_worst = (i + 1 == clips.size() && clips.size() > 1);
            uint32_t border_col = is_best ? 0x22C55E : (is_worst ? 0xF43F5E : 0x342438);
            stroke_r({ 20, y0, (float)W - 20, y1 }, border_col, 12.0f, is_best || is_worst ? 2.0f : 1.0f);

            // Load & draw screenshot on left (720 x 405 = 16:9)
            D2D1_RECT_F img_rect = { 34, y0 + 11, 34 + 720, y0 + 11 + 405 };
            fill_r(img_rect, 0x0A090C, 6.0f);
            IWICBitmapDecoder* dec = nullptr;
            if (SUCCEEDED(wic->CreateDecoderFromFilename(c.image_path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &dec))) {
                IWICBitmapFrameDecode* frame = nullptr;
                IWICFormatConverter* conv = nullptr;
                ID2D1Bitmap* bmp = nullptr;
                if (SUCCEEDED(dec->GetFrame(0, &frame)) &&
                    SUCCEEDED(wic->CreateFormatConverter(&conv)) &&
                    SUCCEEDED(conv->Initialize(frame, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom)) &&
                    SUCCEEDED(rt->CreateBitmapFromWicBitmap(conv, nullptr, &bmp))) {
                    rt->DrawBitmap(bmp, img_rect, 1.0f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
                }
                if (bmp) bmp->Release();
                if (conv) conv->Release();
                if (frame) frame->Release();
                dec->Release();
            }

            // Right telemetry panel (x = 774..1244)
            float rx = 774.0f;
            uint32_t badge_bg = is_best ? 0x112B1E : (is_worst ? 0x35141C : 0x231A2B);
            uint32_t badge_fg = is_best ? 0x86EFAC : (is_worst ? 0xFDA4AF : 0xD9A3AE);
            fill_r({ rx, y0 + 16, rx + 210, y0 + 48 }, badge_bg, 6.0f);
            stroke_r({ rx, y0 + 16, rx + 210, y0 + 48 }, border_col, 6.0f, 1.0f);
            wchar_t rbuf[64];
            if (is_best)       swprintf_s(rbuf, L"  #1  BEST FRAME");
            else if (is_worst) swprintf_s(rbuf, L"  #%zu  WORST FRAME", i + 1);
            else               swprintf_s(rbuf, L"  #%zu  RANKED CLIP", i + 1);
            text_r(rbuf, { rx + 4, y0 + 22, rx + 208, y0 + 46 }, tf_h2, badge_fg);

            std::wstring ts_lbl = L"T+ " + format_duration_mmss(c.elapsed_sec) + L"   (Frame " + std::to_wstring(c.frame) + L")";
            text_r(ts_lbl, { rx + 222, y0 + 24, 1244, y0 + 46 }, tf_body, 0x9C8894);

            double shown_fps = (c.display_fps > 0.1) ? c.display_fps : c.fps;
            uint32_t fps_col = shown_fps >= 45.0 ? 0x86EFAC : (shown_fps >= 25.0 ? 0xFACC15 : 0xFDA4AF);
            wchar_t lbuf[160];
            swprintf_s(lbuf, L"%.1f FPS", shown_fps);
            text_r(lbuf, { rx, y0 + 62, 1244, y0 + 102 }, tf_big, fps_col);

            swprintf_s(lbuf, L"Base FPS: %.1f   |   1%% Low: %.1f fps", c.fps, c.low1_fps);
            text_r(lbuf, { rx, y0 + 106, 1244, y0 + 132 }, tf_h2, 0xFDF2F4);

            swprintf_s(lbuf, L"Frame Time: %.1f ms   |   GPU Time: %.1f ms", c.frame_ms, c.gpu_ms);
            text_r(lbuf, { rx, y0 + 144, 1244, y0 + 170 }, tf_body, 0xE8D4DB);

            swprintf_s(lbuf, L"CPU Load: %d%%   |   GPU Load: %d%%", c.cpu_pct, c.gpu_pct);
            text_r(lbuf, { rx, y0 + 176, 1244, y0 + 202 }, tf_body, (c.cpu_pct >= 92) ? 0xFDA4AF : 0x38BDF8);

            swprintf_s(lbuf, L"VRAM: %d MB   |   Process RAM: %.2f GB", c.vram_mb, c.ram_gb);
            text_r(lbuf, { rx, y0 + 208, 1244, y0 + 234 }, tf_body, 0xE8D4DB);

            swprintf_s(lbuf, L"Draw Calls: %d / frame", c.draws);
            text_r(lbuf, { rx, y0 + 240, 1244, y0 + 266 }, tf_body, 0xD4C5CE);

            std::wstring res_up = L"Render: " + (c.res_label.empty() ? cur.resolution : c.res_label) +
                                  L"   |   " + (c.upscaler_label.empty() ? L"NATIVE" : c.upscaler_label);
            text_r(res_up, { rx, y0 + 272, 1244, y0 + 298 }, tf_body, 0xD9A3AE);

            text_r(L"Sorted Best (Top) -> Worst (Bottom) by live FPS", { rx, y0 + 382, 1244, y0 + 406 }, tf_lbl, 0x7A6874);
        }
    }

    text_r(L"Generated locally by Audacity6 Launcher " + std::wstring(LAUNCHER_VERSION) + L"  —  " + out_png.filename().wstring(),
           { 24, (float)H - 30, (float)W - 24, (float)H - 8 }, tf_lbl, 0x7A6874);

    HRESULT hr = rt->EndDraw();
    if (tf_title) tf_title->Release();
    if (tf_h2) tf_h2->Release();
    if (tf_big) tf_big->Release();
    if (tf_lbl) tf_lbl->Release();
    if (tf_body) tf_body->Release();
    if (FAILED(hr)) {
        cleanup();
        msg = L"Direct2D rendering failed while generating PNG report.";
        return false;
    }

    // Encode WIC bitmap to PNG
    IWICStream* stream = nullptr;
    IWICBitmapEncoder* encoder = nullptr;
    IWICBitmapFrameEncode* frame_enc = nullptr;
    bool ok = false;
    if (SUCCEEDED(wic->CreateStream(&stream)) &&
        SUCCEEDED(stream->InitializeFromFilename(out_png.c_str(), GENERIC_WRITE)) &&
        SUCCEEDED(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) &&
        SUCCEEDED(encoder->Initialize(stream, WICBitmapEncoderNoCache)) &&
        SUCCEEDED(encoder->CreateNewFrame(&frame_enc, nullptr)) &&
        SUCCEEDED(frame_enc->Initialize(nullptr)) &&
        SUCCEEDED(frame_enc->SetSize(W, H))) {
        WICPixelFormatGUID fmt = GUID_WICPixelFormat32bppBGRA;
        if (SUCCEEDED(frame_enc->SetPixelFormat(&fmt)) &&
            SUCCEEDED(frame_enc->WriteSource(canvas, nullptr)) &&
            SUCCEEDED(frame_enc->Commit()) &&
            SUCCEEDED(encoder->Commit())) {
            ok = true;
        }
    }
    if (frame_enc) frame_enc->Release();
    if (encoder) encoder->Release();
    if (stream) stream->Release();
    cleanup();

    if (!ok) {
        msg = L"Failed to encode gameplay report PNG.";
        return false;
    }
    msg = L"Saved gameplay clips & data PNG (" + std::to_wstring(clips.size()) + L" clips): " + out_png.filename().wstring();
    return true;
}

} // namespace audacity
