#pragma once

#include "config.h"

#include <windows.h>
#include <shellapi.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace audacity {

struct PortSpec {
    std::wstring id;            // "audacity6", "larpcity", "larp-amd", "vodka", "cnf", "revictory", "foxhound", "darner", "custom"
    std::wstring name;          // Display title
    std::wstring tag;           // Short badge / GPU hint
    std::wstring description;   // One-line summary
    std::wstring repo_url;      // Upstream repository URL (empty for custom)
    bool built_in = false;      // True for Audacity6
    bool is_custom = false;     // True for Custom Port
};

struct PortStatus {
    PortSpec spec;
    std::wstring configured_path;   // Saved user override path (folder or exe/bat/cmd)
    std::wstring detected_dir;      // Resolved working directory
    std::wstring launch_target;     // Resolved .cmd / .bat / .exe to execute
    std::wstring process_name;      // Executable filename for process tracking
    bool installed = false;
    bool using_script = false;
};

inline const std::vector<PortSpec>& builtin_port_catalog() {
    static const std::vector<PortSpec> kCatalog = {
        {
            L"audacity6",
            L"Audacity6",
            L"Built-in + MP",
            L"Native Audacity6 runtime with Multiplayer, ScriptHookVI, FSR 3, and Telemetry.",
            L"",
            true,
            false
        },
        {
            L"larpcity",
            L"LarpCity",
            L"AMD / NVIDIA",
            L"Community LarpCity compatibility host (series-s.cmd / series-x.cmd / bin\\larp.exe).",
            L"https://github.com/larpcity/larp",
            false,
            false
        },
        {
            L"larp-amd",
            L"Larp-AMD",
            L"AMD Tuned",
            L"AMD-focused Larp fork with RDNA shader and barrier tuning.",
            L"https://github.com/iceboerg00/larp-amd",
            false,
            false
        },
        {
            L"vodka",
            L"VODKA",
            L"NVIDIA / RDNA",
            L"VODKA compatibility layer with custom D3D12 runtime support.",
            L"https://github.com/skuza-oss/vodka",
            false,
            false
        },
        {
            L"cnf",
            L"CNF (Original)",
            L"Larp Base",
            L"Original CNF-Larp compatibility layer.",
            L"https://git.gtahub.st/recklessfish/CNF-Larp",
            false,
            false
        },
        {
            L"revictory",
            L"ReVIctory",
            L"VIctory Fork",
            L"ReVIctory compatibility runner (victory.exe / revictory.exe).",
            L"https://github.com/ReTerryDavis/ReVIctory",
            false,
            false
        },
        {
            L"foxhound",
            L"FoxHound",
            L"Standalone",
            L"FoxHound standalone runner with its own settings window (Foxhound.exe).",
            L"https://git.gtahub.st/github/readmet3xt-lab--foxhound",
            false,
            false
        },
        {
            L"darner",
            L"Darner",
            L"NVIDIA Legacy",
            L"Darner (Nvidia-VIctory) runner with in-game F1 settings menu (darner.exe).",
            L"https://git.gtahub.st/TrustNo1/Darner",
            false,
            false
        },
        {
            L"custom",
            L"Custom Port",
            L"Any .exe / .cmd",
            L"Pick any custom port folder, executable (.exe), or launch script (.cmd / .bat).",
            L"",
            false,
            true
        }
    };
    return kCatalog;
}

inline std::wstring get_configured_port_path(const LauncherConfig& cfg, const std::wstring& port_id) {
    if (port_id == L"larpcity")  return cfg.port_path_larpcity;
    if (port_id == L"larp-amd")  return cfg.port_path_larp_amd;
    if (port_id == L"vodka")     return cfg.port_path_vodka;
    if (port_id == L"cnf")       return cfg.port_path_cnf;
    if (port_id == L"revictory") return cfg.port_path_revictory;
    if (port_id == L"foxhound")  return cfg.port_path_foxhound;
    if (port_id == L"darner")    return cfg.port_path_darner;
    if (port_id == L"custom")    return cfg.port_path_custom;
    return L"";
}

inline void set_configured_port_path(LauncherConfig& cfg, const std::wstring& port_id, const std::wstring& path) {
    if (port_id == L"larpcity")       cfg.port_path_larpcity  = path;
    else if (port_id == L"larp-amd")  cfg.port_path_larp_amd  = path;
    else if (port_id == L"vodka")     cfg.port_path_vodka     = path;
    else if (port_id == L"cnf")       cfg.port_path_cnf       = path;
    else if (port_id == L"revictory") cfg.port_path_revictory = path;
    else if (port_id == L"foxhound")  cfg.port_path_foxhound  = path;
    else if (port_id == L"darner")    cfg.port_path_darner    = path;
    else if (port_id == L"custom")    cfg.port_path_custom    = path;
}

inline bool is_launchable_file_ext(const fs::path& p) {
    std::wstring ext = p.extension().wstring();
    for (auto& ch : ext) ch = (wchar_t)towlower(ch);
    return ext == L".exe" || ext == L".bat" || ext == L".cmd";
}

inline bool is_script_ext(const fs::path& p) {
    std::wstring ext = p.extension().wstring();
    for (auto& ch : ext) ch = (wchar_t)towlower(ch);
    return ext == L".bat" || ext == L".cmd";
}

inline fs::path find_game_target_binary(const fs::path& game_dir) {
    if (game_dir.empty()) return {};
    std::error_code ec;
    if (!fs::exists(game_dir, ec)) return {};
    for (const auto& ent : fs::directory_iterator(game_dir, ec)) {
        if (!ent.is_regular_file(ec)) continue;
        std::wstring fn = ent.path().filename().wstring();
        if (fn.size() > 4 && _wcsicmp(fn.c_str() + fn.size() - 4, L".exe") == 0 &&
            _wcsicmp(fn.c_str(), L"audacity6.exe") != 0 &&
            _wcsicmp(fn.c_str(), L"AudacityLauncher.exe") != 0 &&
            ent.file_size(ec) > 50ULL * 1024ULL * 1024ULL) {
            return ent.path();
        }
    }
    return {};
}

inline bool probe_port_in_dir(
    const fs::path& dir,
    const std::wstring& port_id,
    const std::wstring& console_target,
    fs::path& out_target,
    std::wstring& out_proc,
    bool& out_is_script
) {
    std::error_code ec;
    if (dir.empty() || !fs::exists(dir, ec)) return false;

    // If the user pointed directly to a .exe / .bat / .cmd file, accept it immediately.
    if (fs::is_regular_file(dir, ec) && is_launchable_file_ext(dir)) {
        out_target = dir;
        out_is_script = is_script_ext(dir);
        out_proc = out_is_script ? L"" : dir.filename().wstring();
        return true;
    }

    if (!fs::is_directory(dir, ec)) return false;

    const wchar_t* preferred_cmd = (console_target == L"series-x") ? L"series-x.cmd" : L"series-s.cmd";
    const wchar_t* fallback_cmd  = (console_target == L"series-x") ? L"series-s.cmd" : L"series-x.cmd";

    auto try_rel = [&](const wchar_t* rel, const wchar_t* proc_hint) -> bool {
        fs::path p = dir / rel;
        if (fs::exists(p, ec) && fs::is_regular_file(p, ec)) {
            out_target = p;
            out_is_script = is_script_ext(p);
            out_proc = (proc_hint && proc_hint[0]) ? std::wstring(proc_hint) : p.filename().wstring();
            return true;
        }
        return false;
    };

    if (port_id == L"larpcity" || port_id == L"larp-amd") {
        if (try_rel(preferred_cmd, L"larp.exe")) return true;
        if (try_rel(fallback_cmd, L"larp.exe")) return true;
        if (try_rel(L"bin\\larp.exe", L"larp.exe")) return true;
        if (try_rel(L"target\\release\\larp.exe", L"larp.exe")) return true;
        if (try_rel(L"larp.exe", L"larp.exe")) return true;
        return false;
    }
    if (port_id == L"vodka") {
        if (try_rel(preferred_cmd, L"vodka.exe")) return true;
        if (try_rel(fallback_cmd, L"vodka.exe")) return true;
        if (try_rel(L"bin\\vodka.exe", L"vodka.exe")) return true;
        if (try_rel(L"vodka.exe", L"vodka.exe")) return true;
        if (try_rel(L"bin\\larp.exe", L"larp.exe")) return true;
        return false;
    }
    if (port_id == L"cnf") {
        if (try_rel(preferred_cmd, L"cnf.exe")) return true;
        if (try_rel(fallback_cmd, L"cnf.exe")) return true;
        if (try_rel(L"bin\\cnf.exe", L"cnf.exe")) return true;
        if (try_rel(L"bin\\larp.exe", L"larp.exe")) return true;
        if (try_rel(L"cnf.exe", L"cnf.exe")) return true;
        if (try_rel(L"larp.exe", L"larp.exe")) return true;
        return false;
    }
    if (port_id == L"revictory") {
        if (try_rel(L"target\\release\\victory.exe", L"victory.exe")) return true;
        if (try_rel(L"revictory.exe", L"revictory.exe")) return true;
        if (try_rel(L"victory.exe", L"victory.exe")) return true;
        if (try_rel(L"victory_new.exe", L"victory_new.exe")) return true;
        return false;
    }
    if (port_id == L"foxhound") {
        if (try_rel(L"Foxhound.exe", L"Foxhound.exe")) return true;
        if (try_rel(L"foxhound.exe", L"foxhound.exe")) return true;
        return false;
    }
    if (port_id == L"darner") {
        if (try_rel(L"darner.exe", L"darner.exe")) return true;
        if (try_rel(L"Darner.exe", L"Darner.exe")) return true;
        return false;
    }
    if (port_id == L"custom") {
        if (try_rel(preferred_cmd, L"")) return true;
        if (try_rel(fallback_cmd, L"")) return true;
        if (try_rel(L"launch.bat", L"")) return true;
        if (try_rel(L"launch.cmd", L"")) return true;
        if (try_rel(L"bin\\larp.exe", L"larp.exe")) return true;
        if (try_rel(L"target\\release\\victory.exe", L"victory.exe")) return true;
        for (const auto& ent : fs::directory_iterator(dir, ec)) {
            if (!ent.is_regular_file(ec)) continue;
            if (is_launchable_file_ext(ent.path())) {
                out_target = ent.path();
                out_is_script = is_script_ext(ent.path());
                out_proc = out_is_script ? L"" : ent.path().filename().wstring();
                return true;
            }
        }
    }
    return false;
}

inline std::vector<fs::path> candidate_port_dirs(const fs::path& game_dir, const std::wstring& port_id) {
    std::vector<fs::path> bases;
    if (!game_dir.empty()) {
        bases.push_back(game_dir);
        if (game_dir.has_parent_path()) bases.push_back(game_dir.parent_path());
    }
    fs::path ed = exe_directory();
    if (!ed.empty() && ed != game_dir) bases.push_back(ed);

    std::vector<const wchar_t*> names;
    if (port_id == L"larpcity")      names = { L"Larp", L"larp", L"LarpCity", L"larpcity", L"Larp-City" };
    else if (port_id == L"larp-amd") names = { L"larp_amd", L"larp-amd", L"Larp-AMD", L"LarpAMD" };
    else if (port_id == L"vodka")    names = { L"vodka", L"Vodka", L"VODKA" };
    else if (port_id == L"cnf")      names = { L"cnf", L"CNF", L"CNF-Larp", L"cnf-larp" };
    else if (port_id == L"revictory")names = { L"ReVIctory", L"revictory", L"VIctory", L"victory" };
    else if (port_id == L"foxhound") names = { L"FoxHound", L"foxhound", L"Foxhound" };
    else if (port_id == L"darner")   names = { L"Darner", L"darner" };

    std::vector<fs::path> out;
    for (const auto& b : bases) {
        for (const wchar_t* n : names) {
            out.push_back(b / n);
        }
    }
    // ReVIctory / VIctory binaries sometimes sit directly inside game_dir
    if (port_id == L"revictory" && !game_dir.empty()) {
        out.push_back(game_dir);
    }
    return out;
}

inline std::vector<PortStatus> scan_available_ports(const LauncherConfig& cfg, const VerifyResult& audacity_verify) {
    std::vector<PortStatus> out;
    fs::path gdir = cfg.game_dir;

    for (const auto& spec : builtin_port_catalog()) {
        PortStatus st;
        st.spec = spec;
        st.configured_path = get_configured_port_path(cfg, spec.id);

        if (spec.built_in) {
            st.detected_dir = cfg.game_dir;
            std::error_code ec;
            fs::path bat = gdir / L"console_audacity6.bat";
            fs::path exe = gdir / L"audacity6.exe";
            if (!gdir.empty() && fs::exists(bat, ec)) {
                st.launch_target = bat.wstring();
                st.using_script = true;
            } else if (!gdir.empty() && fs::exists(exe, ec)) {
                st.launch_target = exe.wstring();
                st.using_script = false;
            }
            st.process_name = L"audacity6.exe";
            st.installed = audacity_verify.ready_to_play;
            out.push_back(std::move(st));
            continue;
        }

        fs::path target;
        std::wstring proc;
        bool is_scr = false;

        // 1) Try explicit user-configured path first
        if (!st.configured_path.empty()) {
            fs::path cp(st.configured_path);
            if (probe_port_in_dir(cp, spec.id, cfg.console_target, target, proc, is_scr)) {
                st.installed = true;
                st.launch_target = target.wstring();
                st.detected_dir = fs::is_regular_file(cp) ? cp.parent_path().wstring() : cp.wstring();
                st.process_name = proc;
                st.using_script = is_scr;
            }
        }

        // 2) Auto-detect in game_dir / sibling folders if not explicitly configured
        if (!st.installed && !spec.is_custom) {
            for (const auto& cand : candidate_port_dirs(gdir, spec.id)) {
                if (probe_port_in_dir(cand, spec.id, cfg.console_target, target, proc, is_scr)) {
                    st.installed = true;
                    st.launch_target = target.wstring();
                    st.detected_dir = cand.wstring();
                    st.process_name = proc;
                    st.using_script = is_scr;
                    break;
                }
            }
        }

        out.push_back(std::move(st));
    }
    return out;
}

inline const PortStatus* find_port_status(const std::vector<PortStatus>& ports, const std::wstring& id) {
    for (const auto& p : ports) {
        if (p.spec.id == id) return &p;
    }
    return ports.empty() ? nullptr : &ports[0];
}

// Launches any non-Audacity6 port cleanly with working directory and optional game-dir.txt bootstrap.
inline bool launch_external_port(const PortStatus& port, const LauncherConfig& cfg, std::wstring& msg) {
    if (!port.installed || port.launch_target.empty()) {
        msg = port.spec.name + L" is not installed or path is not set. Open the Ports tab to configure it.";
        return false;
    }

    fs::path target(port.launch_target);
    fs::path cwd = port.detected_dir.empty() ? target.parent_path() : fs::path(port.detected_dir);
    std::error_code ec;

    // For Larp-family runners, create game-dir.txt if absent so series-s.cmd / series-x.cmd finds the game immediately.
    if ((port.spec.id == L"larpcity" || port.spec.id == L"larp-amd" ||
         port.spec.id == L"vodka" || port.spec.id == L"cnf") && !cfg.game_dir.empty()) {
        fs::path gd_txt = cwd / L"game-dir.txt";
        if (!fs::exists(gd_txt, ec)) {
            std::ofstream out(gd_txt, std::ios::binary | std::ios::trunc);
            if (out) out << wide_to_utf8(cfg.game_dir) << "\n";
        }
    }

    std::wstring args;
    if (!port.using_script && port.spec.id != L"foxhound" && port.spec.id != L"custom") {
        fs::path game_bin = find_game_target_binary(cfg.game_dir);
        if (!game_bin.empty()) {
            args = L"\"" + game_bin.wstring() + L"\"";
        }
    }

    HINSTANCE r = ShellExecuteW(
        nullptr,
        L"open",
        target.c_str(),
        args.empty() ? nullptr : args.c_str(),
        cwd.c_str(),
        SW_SHOWNORMAL
    );
    if ((INT_PTR)r > 32) {
        msg = L"Launched " + port.spec.name + L" (" + target.filename().wstring() + L")!";
        return true;
    }
    msg = L"Failed to launch " + port.spec.name + L" at " + port.launch_target;
    return false;
}

} // namespace audacity
