#pragma once

#include "config.h"

#include <windows.h>
#include <winhttp.h>
#include <shellapi.h>

#include <atomic>
#include <functional>
#include <fstream>
#include <mutex>
#include <string>
#include <vector>

namespace audacity {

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
    bool has_mp_asi   = has(L"mods\\multiplayer.asi");
    bool has_mp_cfg   = has(L"mods\\multiplayer.toml");
    bool has_server   = has(L"Audacity6\\target\\debug\\audacity6-server.exe")
                     || has(L"Audacity6\\target\\release\\audacity6-server.exe")
                     || has(L"Start_MultiplayerServer.bat");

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

    bool start_server(const fs::path& game_dir, std::wstring& msg) {
        if (is_server_running()) {
            msg = L"Multiplayer server is already running.";
            return true;
        }
        fs::path direct_rel = game_dir / L"Audacity6\\target\\release\\audacity6-server.exe";
        fs::path direct_dbg = game_dir / L"Audacity6\\target\\debug\\audacity6-server.exe";
        fs::path bat = game_dir / L"Start_MultiplayerServer.bat";

        std::wstring cmd;
        fs::path cwd = game_dir;
        if (fs::exists(direct_rel)) {
            cmd = L"\"" + direct_rel.wstring() + L"\"";
            cwd = game_dir / L"Audacity6";
        } else if (fs::exists(direct_dbg)) {
            cmd = L"\"" + direct_dbg.wstring() + L"\"";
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
        msg = L"Dedicated Server started on UDP :30120!";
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
    for (const wchar_t* sub : { L"cache", L"shader_cache", L"victory_cache", L"data" }) {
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

} // namespace audacity
