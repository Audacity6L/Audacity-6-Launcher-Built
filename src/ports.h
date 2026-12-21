#pragma once

#include "backend.h"
#include "config.h"

#include <windows.h>
#include <shellapi.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>
#include <vector>

namespace audacity {

enum class PortInstallKind {
    BuiltIn,
    GitHubReleaseZip,
    GitCargoBuild,
    ManualOnly,
};

struct PortSpec {
    std::wstring id;
    std::wstring name;
    std::wstring tag;
    std::wstring description;
    std::wstring repo_url;       // Web URL for Open Repo
    std::wstring github_slug;    // "owner/repo" for GitHub Releases API
    std::wstring git_clone_url;  // HTTPS git clone URL (GitHub or Radicle)
    std::wstring asset_prefer;   // Preferred substring in Windows release zip name
    PortInstallKind install_kind = PortInstallKind::ManualOnly;
    bool built_in = false;
    bool is_custom = false;
};

struct PortStatus {
    PortSpec spec;
    std::wstring configured_path;
    std::wstring detected_dir;
    std::wstring launch_target;
    std::wstring process_name;
    bool installed = false;
    bool using_script = false;
    bool mod_api_synced = false;
};

inline const std::vector<PortSpec>& builtin_port_catalog() {
    static const std::vector<PortSpec> kCatalog = {
        {
            L"audacity6",
            L"Audacity6",
            L"Built-in + MP",
            L"Native Audacity6 runtime with Multiplayer, ScriptHookVI, Mod API, FSR 3, and Telemetry.",
            L"", L"", L"", L"",
            PortInstallKind::BuiltIn, true, false
        },
        {
            L"vodka",
            L"VODKA",
            L"Auto-Install",
            L"High-performance Windows D3D12 Xbox Series compatibility layer by skuza (github.com/skuza-oss/vodka).",
            L"https://github.com/skuza-oss/vodka",
            L"skuza-oss/vodka",
            L"https://github.com/skuza-oss/vodka.git",
            L"vodka-win64.zip",
            PortInstallKind::GitHubReleaseZip, false, false
        },
        {
            L"vodka-rdna",
            L"VODKA RDNA",
            L"AMD Auto-Install",
            L"AMD Radeon-tuned VODKA fork (github.com/VGLALALA/vodka-rdna) with prebuilt win64 release.",
            L"https://github.com/VGLALALA/vodka-rdna",
            L"VGLALALA/vodka-rdna",
            L"https://github.com/VGLALALA/vodka-rdna.git",
            L"vodka-rdna-win64.zip",
            PortInstallKind::GitHubReleaseZip, false, false
        },
        {
            L"clancy-larp",
            L"Clancy Larp",
            L"Auto-Install",
            L"Clancy D3D12 Xbox Series compatibility layer (github.com/ka1qux/clancy-larp) with prebuilt ZIP.",
            L"https://github.com/ka1qux/clancy-larp",
            L"ka1qux/clancy-larp",
            L"https://github.com/ka1qux/clancy-larp.git",
            L".zip",
            PortInstallKind::GitHubReleaseZip, false, false
        },
        {
            L"kelvaroq",
            L"Kelvaroq",
            L"Auto-Install",
            L"Kelvaroq engine & launcher (github.com/fablinoo/kelvaroq) with prebuilt Windows x64 ZIP.",
            L"https://github.com/fablinoo/kelvaroq",
            L"fablinoo/kelvaroq",
            L"https://github.com/fablinoo/kelvaroq.git",
            L"windows-x64.zip",
            PortInstallKind::GitHubReleaseZip, false, false
        },
        {
            L"larpcity",
            L"LarpCity",
            L"AMD / NVIDIA",
            L"Community LarpCity compatibility host (github.com/larpcity/larp).",
            L"https://github.com/larpcity/larp",
            L"larpcity/larp",
            L"https://github.com/larpcity/larp.git",
            L".zip",
            PortInstallKind::GitHubReleaseZip, false, false
        },
        {
            L"victory-bogdy",
            L"VIctory Bogdy",
            L"Radicle Build",
            L"VIctory Bogdy Engine V2.7.0 hosted on Radicle (auto-clones & builds via git + cargo).",
            L"https://radicle.network/nodes/iris.radicle.network/rad%3AzAcnoYcDAjaT2pVwiEwrtdHZ2DRk",
            L"",
            L"https://iris.radicle.network/zAcnoYcDAjaT2pVwiEwrtdHZ2DRk.git",
            L"",
            PortInstallKind::GitCargoBuild, false, false
        },
        {
            L"revive",
            L"Revive",
            L"Source Build",
            L"Experimental native Xbox Series compatibility runtime (github.com/VictoryX-dev/Revive).",
            L"https://github.com/VictoryX-dev/Revive",
            L"VictoryX-dev/Revive",
            L"https://github.com/VictoryX-dev/Revive.git",
            L"",
            PortInstallKind::GitCargoBuild, false, false
        },
        {
            L"custom",
            L"Custom Port",
            L"Any .exe / .cmd",
            L"Pick any custom port folder, executable (.exe), or launch script (.cmd / .bat).",
            L"", L"", L"", L"",
            PortInstallKind::ManualOnly, false, true
        }
    };
    return kCatalog;
}

inline std::wstring get_configured_port_path(const LauncherConfig& cfg, const std::wstring& port_id) {
    if (port_id == L"vodka")         return cfg.port_path_vodka;
    if (port_id == L"vodka-rdna")    return cfg.port_path_vodka_rdna;
    if (port_id == L"clancy-larp")   return cfg.port_path_clancy_larp;
    if (port_id == L"kelvaroq")      return cfg.port_path_kelvaroq;
    if (port_id == L"larpcity")      return cfg.port_path_larpcity;
    if (port_id == L"victory-bogdy") return cfg.port_path_victory_bogdy;
    if (port_id == L"revive")        return cfg.port_path_revive;
    if (port_id == L"custom")        return cfg.port_path_custom;
    return L"";
}

inline void set_configured_port_path(LauncherConfig& cfg, const std::wstring& port_id, const std::wstring& path) {
    if (port_id == L"vodka")              cfg.port_path_vodka         = path;
    else if (port_id == L"vodka-rdna")    cfg.port_path_vodka_rdna    = path;
    else if (port_id == L"clancy-larp")   cfg.port_path_clancy_larp   = path;
    else if (port_id == L"kelvaroq")      cfg.port_path_kelvaroq      = path;
    else if (port_id == L"larpcity")      cfg.port_path_larpcity      = path;
    else if (port_id == L"victory-bogdy") cfg.port_path_victory_bogdy = path;
    else if (port_id == L"revive")        cfg.port_path_revive        = path;
    else if (port_id == L"custom")        cfg.port_path_custom        = path;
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

    if (fs::is_regular_file(dir, ec) && is_launchable_file_ext(dir)) {
        out_target = dir;
        out_is_script = is_script_ext(dir);
        out_proc = out_is_script ? L"" : dir.filename().wstring();
        return true;
    }
    if (!fs::is_directory(dir, ec)) return false;

    const wchar_t* preferred_cmd = (console_target == L"ps5-pro")
        ? L"ps5-pro.cmd"
        : ((console_target == L"series-x") ? L"series-x.cmd" : L"series-s.cmd");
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

    if (port_id == L"vodka" || port_id == L"vodka-rdna") {
        if (try_rel(preferred_cmd, L"vodka.exe")) return true;
        if (try_rel(fallback_cmd, L"vodka.exe")) return true;
        if (try_rel(L"bin\\vodka.exe", L"vodka.exe")) return true;
        if (try_rel(L"vodka.exe", L"vodka.exe")) return true;
        if (try_rel(L"vodka-launcher.exe", L"vodka-launcher.exe")) return true;
        if (try_rel(L"target\\release\\vodka.exe", L"vodka.exe")) return true;
    } else if (port_id == L"clancy-larp" || port_id == L"larpcity") {
        if (try_rel(preferred_cmd, L"larp.exe")) return true;
        if (try_rel(fallback_cmd, L"larp.exe")) return true;
        if (try_rel(L"bin\\clancy.exe", L"clancy.exe")) return true;
        if (try_rel(L"clancy.exe", L"clancy.exe")) return true;
        if (try_rel(L"bin\\larp.exe", L"larp.exe")) return true;
        if (try_rel(L"larp.exe", L"larp.exe")) return true;
        if (try_rel(L"target\\release\\larp.exe", L"larp.exe")) return true;
    } else if (port_id == L"kelvaroq") {
        if (try_rel(L"Kelvaroq.exe", L"Kelvaroq.exe")) return true;
        if (try_rel(L"kelvaroq.exe", L"kelvaroq.exe")) return true;
        if (try_rel(L"bin\\kelvaroq.exe", L"kelvaroq.exe")) return true;
        if (try_rel(preferred_cmd, L"kelvaroq.exe")) return true;
        if (try_rel(fallback_cmd, L"kelvaroq.exe")) return true;
    } else if (port_id == L"victory-bogdy" || port_id == L"revive") {
        if (try_rel(L"target\\release\\revive.exe", L"revive.exe")) return true;
        if (try_rel(L"target\\release\\victory.exe", L"victory.exe")) return true;
        if (try_rel(L"revive.exe", L"revive.exe")) return true;
        if (try_rel(L"victory.exe", L"victory.exe")) return true;
        if (try_rel(preferred_cmd, L"")) return true;
    }

    // Generic fallback for any installed port folder (finds .cmd/.bat/.exe in root, bin/, or target/release/)
    for (const wchar_t* sub : { L"", L"bin", L"target\\release" }) {
        fs::path sdir = sub[0] ? (dir / sub) : dir;
        if (!fs::exists(sdir, ec) || !fs::is_directory(sdir, ec)) continue;
        for (const auto& ent : fs::directory_iterator(sdir, ec)) {
            if (!ent.is_regular_file(ec)) continue;
            std::wstring fn = ent.path().filename().wstring();
            std::wstring low = fn;
            for (auto& ch : low) ch = (wchar_t)towlower(ch);
            if (low.find(L"unins") != std::wstring::npos || low.find(L"setup") != std::wstring::npos ||
                low.find(L"defender") != std::wstring::npos || low.find(L"update-from") != std::wstring::npos ||
                low.find(L"configure") != std::wstring::npos) {
                continue;
            }
            if (is_launchable_file_ext(ent.path())) {
                out_target = ent.path();
                out_is_script = is_script_ext(ent.path());
                out_proc = out_is_script ? L"" : fn;
                return true;
            }
        }
    }
    return false;
}

inline std::vector<fs::path> candidate_port_dirs(const fs::path& game_dir, const std::wstring& port_id) {
    std::vector<fs::path> out;
    if (!game_dir.empty()) {
        // 1) Managed auto-install folder first: <game_dir>\ports\<port_id>
        out.push_back(game_dir / L"ports" / port_id);
    }
    std::vector<fs::path> bases;
    if (!game_dir.empty()) {
        bases.push_back(game_dir);
        if (game_dir.has_parent_path()) bases.push_back(game_dir.parent_path());
    }
    fs::path ed = exe_directory();
    if (!ed.empty() && ed != game_dir) bases.push_back(ed);

    std::vector<const wchar_t*> names;
    if (port_id == L"vodka")              names = { L"vodka", L"Vodka", L"VODKA" };
    else if (port_id == L"vodka-rdna")    names = { L"vodka-rdna", L"vodka_rdna", L"VODKA-RDNA" };
    else if (port_id == L"clancy-larp")   names = { L"clancy-larp", L"Clancy", L"clancy" };
    else if (port_id == L"kelvaroq")      names = { L"kelvaroq", L"Kelvaroq" };
    else if (port_id == L"larpcity")      names = { L"Larp", L"larp", L"LarpCity", L"larpcity" };
    else if (port_id == L"victory-bogdy") names = { L"victory-bogdy", L"victory-bogdy-engine", L"VIctory-Bogdy" };
    else if (port_id == L"revive")        names = { L"Revive", L"revive" };

    for (const auto& b : bases) {
        for (const wchar_t* n : names) {
            out.push_back(b / n);
        }
    }
    return out;
}

// Syncs Audacity6 Mod API (AudacityHook.dll, a6modloader.dll, multiplayer.asi, mods/a6/, dictionaries)
// into any external port directory so all Audacity6 & ScriptHookVI/ViceHook mods work seamlessly across ports!
inline bool sync_mod_api_to_port(
    const fs::path& game_dir,
    const fs::path& port_dir,
    const std::function<void(const std::wstring&)>& log_cb,
    std::wstring& msg
) {
    if (game_dir.empty() || port_dir.empty()) {
        msg = L"Game directory or port directory not set.";
        return false;
    }
    std::error_code ec;
    fs::path src_mods = game_dir / L"mods";
    if (!fs::exists(src_mods, ec)) {
        msg = L"Source mods\\ folder not found in game directory.";
        return false;
    }
    // Avoid copying onto ourselves
    if (fs::equivalent(game_dir, port_dir, ec)) {
        msg = L"Audacity6 Mod API is already native in this folder.";
        return true;
    }

    fs::path dst_mods = port_dir / L"mods";
    fs::create_directories(dst_mods, ec);

    int copied = 0;
    const wchar_t* core_files[] = {
        L"a6modloader.dll",
        L"multiplayer.asi",
        L"multiplayer.toml",
        L"hash_dictionary.tsv",
        L"native_dictionary.tsv"
    };
    for (const wchar_t* fn : core_files) {
        fs::path s = src_mods / fn;
        if (fs::exists(s, ec) && fs::is_regular_file(s, ec)) {
            fs::copy_file(s, dst_mods / fn, fs::copy_options::overwrite_existing, ec);
            if (!ec) ++copied;
            ec.clear();
        }
    }

    // Hook DLL strategy (prevents double-hooking crashes on ViceHook-based ports like VODKA / Larp):
    // - If the port already ships its own ViceHook.dll in mods/, keep it and remove any duplicate AudacityHook.dll
    //   (multiplayer.asi and a6modloader.dll dynamically resolve ViceHook.dll via GetModuleHandleA).
    // - Otherwise install AudacityHook.dll (which includes ScriptHookVI + ViceHook ABI exports).
    fs::path hook_src = src_mods / L"AudacityHook.dll";
    fs::path port_vicehook = dst_mods / L"ViceHook.dll";
    bool has_native_vicehook = fs::exists(port_vicehook, ec) && fs::is_regular_file(port_vicehook, ec);
    if (has_native_vicehook) {
        fs::remove(dst_mods / L"AudacityHook.dll", ec);
        ec.clear();
    } else if (fs::exists(hook_src, ec) && fs::is_regular_file(hook_src, ec)) {
        fs::copy_file(hook_src, dst_mods / L"AudacityHook.dll", fs::copy_options::overwrite_existing, ec);
        if (!ec) ++copied;
        ec.clear();
        fs::copy_file(hook_src, port_dir / L"AudacityHook.dll", fs::copy_options::overwrite_existing, ec);
        ec.clear();
        if (fs::exists(port_dir / L"bin", ec) && fs::is_directory(port_dir / L"bin", ec)) {
            fs::copy_file(hook_src, port_dir / L"bin" / L"AudacityHook.dll", fs::copy_options::overwrite_existing, ec);
            ec.clear();
        }
    }

    // Some ports launch from port_dir/bin/ and scan bin/mods/: mirror multiplayer.asi + multiplayer.toml there too
    if (fs::exists(port_dir / L"bin", ec) && fs::is_directory(port_dir / L"bin", ec)) {
        fs::path bin_mods = port_dir / L"bin" / L"mods";
        if (fs::exists(bin_mods, ec) && fs::is_directory(bin_mods, ec)) {
            for (const wchar_t* fn : { L"multiplayer.asi", L"multiplayer.toml", L"a6modloader.dll" }) {
                fs::path s = src_mods / fn;
                if (fs::exists(s, ec) && fs::is_regular_file(s, ec)) {
                    fs::copy_file(s, bin_mods / fn, fs::copy_options::overwrite_existing, ec);
                    ec.clear();
                }
            }
        }
    }

    // Sync managed a6modloader packages (mods/a6/ and mods/a6config/)
    for (const wchar_t* sub : { L"a6", L"a6config" }) {
        fs::path sdir = src_mods / sub;
        if (!fs::exists(sdir, ec) || !fs::is_directory(sdir, ec)) continue;
        fs::path ddir = dst_mods / sub;
        fs::create_directories(ddir, ec);
        for (const auto& ent : fs::recursive_directory_iterator(sdir, ec)) {
            if (ec) break;
            fs::path rel = fs::relative(ent.path(), sdir, ec);
            fs::path dst = ddir / rel;
            if (ent.is_directory(ec)) {
                fs::create_directories(dst, ec);
            } else if (ent.is_regular_file(ec)) {
                fs::create_directories(dst.parent_path(), ec);
                fs::copy_file(ent.path(), dst, fs::copy_options::overwrite_existing, ec);
                if (!ec) ++copied;
                ec.clear();
            }
        }
    }

    // Sync any server_mods/ into the port's mods/ folder as well
    fs::path srv_mods = game_dir / L"server_mods";
    if (fs::exists(srv_mods, ec) && fs::is_directory(srv_mods, ec)) {
        for (const auto& ent : fs::directory_iterator(srv_mods, ec)) {
            if (!ent.is_regular_file(ec)) continue;
            std::wstring ext = ent.path().extension().wstring();
            for (auto& ch : ext) ch = (wchar_t)towlower(ch);
            if (ext == L".dll" || ext == L".asi") {
                fs::copy_file(ent.path(), dst_mods / ent.path().filename(), fs::copy_options::overwrite_existing, ec);
                if (!ec) ++copied;
                ec.clear();
            }
        }
    }

    msg = L"Synced Audacity6 Mod API (" + std::to_wstring(copied) + L" files) into " + port_dir.filename().wstring() + L"\\mods\\.";
    if (log_cb) log_cb(msg);
    return copied > 0;
}

inline std::vector<PortStatus> scan_available_ports(const LauncherConfig& cfg, const VerifyResult& audacity_verify) {
    std::vector<PortStatus> out;
    fs::path gdir = cfg.game_dir;
    std::error_code ec;

    for (const auto& spec : builtin_port_catalog()) {
        PortStatus st;
        st.spec = spec;
        st.configured_path = get_configured_port_path(cfg, spec.id);

        if (spec.built_in) {
            st.detected_dir = cfg.game_dir;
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
            st.mod_api_synced = !gdir.empty() && fs::exists(gdir / L"mods" / L"AudacityHook.dll", ec);
            out.push_back(std::move(st));
            continue;
        }

        fs::path target;
        std::wstring proc;
        bool is_scr = false;

        if (!st.configured_path.empty()) {
            fs::path cp(st.configured_path);
            if (probe_port_in_dir(cp, spec.id, cfg.console_target, target, proc, is_scr)) {
                st.installed = true;
                st.launch_target = target.wstring();
                st.detected_dir = fs::is_regular_file(cp, ec) ? cp.parent_path().wstring() : cp.wstring();
                st.process_name = proc;
                st.using_script = is_scr;
            }
        }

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

        if (st.installed && !st.detected_dir.empty()) {
            fs::path pmods = fs::path(st.detected_dir) / L"mods";
            bool has_hook = fs::exists(pmods / L"AudacityHook.dll", ec) || fs::exists(pmods / L"ViceHook.dll", ec);
            bool has_mp   = fs::exists(pmods / L"multiplayer.asi", ec);
            st.mod_api_synced = has_hook && has_mp;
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

// Finds an executable on PATH or common developer paths (e.g. ~/.cargo/bin/cargo.exe).
inline fs::path find_tool_exe(const wchar_t* exe_name) {
    wchar_t buf[MAX_PATH] = {};
    if (SearchPathW(nullptr, exe_name, nullptr, MAX_PATH, buf, nullptr) > 0) {
        return fs::path(buf);
    }
    wchar_t profile[MAX_PATH] = {};
    if (GetEnvironmentVariableW(L"USERPROFILE", profile, MAX_PATH) > 0) {
        fs::path cargo_bin = fs::path(profile) / L".cargo" / L"bin" / exe_name;
        std::error_code ec;
        if (fs::exists(cargo_bin, ec)) return cargo_bin;
    }
    return {};
}

// Automatically downloads & installs a port (GitHub Release ZIP or git clone + cargo build --release)
// into <game_dir>\ports\<port_id>\, writes game-dir.txt, and syncs Audacity6 Mod API!
inline bool auto_install_port(
    const PortSpec& spec,
    const fs::path& game_dir,
    const std::function<void(const std::wstring&)>& log_cb,
    const std::function<void(float)>& on_progress,
    fs::path& out_install_dir,
    std::wstring& err_msg
) {
    if (game_dir.empty()) {
        err_msg = L"Select your Game Directory in the Install tab first.";
        return false;
    }
    std::error_code ec;
    fs::path dest_dir = game_dir / L"ports" / spec.id;
    fs::create_directories(dest_dir, ec);
    out_install_dir = dest_dir;

    auto write_game_dir_txt = [&]() {
        std::ofstream out(dest_dir / L"game-dir.txt", std::ios::binary | std::ios::trunc);
        if (out) out << wide_to_utf8(game_dir.wstring()) << "\n";
    };

    if (spec.install_kind == PortInstallKind::GitHubReleaseZip && !spec.github_slug.empty()) {
        if (log_cb) log_cb(L"Fetching latest release for " + spec.name + L" (" + spec.github_slug + L")...");
        if (on_progress) on_progress(0.10f);
        std::string body, err;
        std::wstring api_url = L"https://api.github.com/repos/" + spec.github_slug + L"/releases/latest";
        if (http_get_string(api_url, body, err)) {
            std::string preferred_u8 = wide_to_utf8(spec.asset_prefer);
            for (char& c : preferred_u8) c = (char)tolower((unsigned char)c);

            std::string best_url;
            std::string fallback_url;
            size_t search = 0;
            while ((search = body.find("\"browser_download_url\"", search)) != std::string::npos) {
                size_t q1 = body.find('"', search + 22);
                if (q1 == std::string::npos) break;
                size_t q2 = body.find('"', q1 + 1);
                if (q2 == std::string::npos) break;
                std::string u = body.substr(q1 + 1, q2 - q1 - 1);
                search = q2 + 1;
                if (u.rfind("https://github.com/", 0) != 0) continue;
                std::string low = u;
                for (char& c : low) c = (char)tolower((unsigned char)c);
                if (!low.ends_with(".zip")) continue;
                if (low.find("linux") != std::string::npos || low.find("macos") != std::string::npos ||
                    low.find("darwin") != std::string::npos || low.find("source") != std::string::npos) {
                    continue;
                }
                if (!preferred_u8.empty() && low.find(preferred_u8) != std::string::npos) {
                    best_url = u;
                    break;
                }
                if (fallback_url.empty()) fallback_url = u;
            }
            if (best_url.empty()) best_url = fallback_url;

            if (!best_url.empty()) {
                fs::path zip_path = dest_dir / L"_port_release.zip";
                if (log_cb) log_cb(L"Downloading " + spec.name + L" release ZIP...");
                if (!http_download_file(utf8_to_wide(best_url), zip_path, [&](float p) {
                    if (on_progress) on_progress(0.15f + p * 0.65f);
                }, err)) {
                    err_msg = L"Download failed: " + utf8_to_wide(err);
                    return false;
                }

                if (log_cb) log_cb(L"Extracting " + spec.name + L"...");
                if (on_progress) on_progress(0.84f);
                fs::path stage = dest_dir / L"_extract";
                fs::remove_all(stage, ec);
                fs::create_directories(stage, ec);
                DWORD code = 0;
                std::wstring cmd = L"tar.exe -xf \"" + zip_path.wstring() + L"\" -C \"" + stage.wstring() + L"\"";
                if (!run_hidden_command(cmd, stage, code)) {
                    fs::remove_all(stage, ec);
                    fs::remove(zip_path, ec);
                    err_msg = L"Extraction failed (tar exit " + std::to_wstring(code) + L").";
                    return false;
                }
                fs::remove(zip_path, ec);

                // If archive extracted into a single top-level directory, flatten it into dest_dir
                fs::path src_root = stage;
                int top_dirs = 0, top_files = 0;
                fs::path only_dir;
                for (const auto& ent : fs::directory_iterator(stage, ec)) {
                    if (ent.is_directory(ec)) { ++top_dirs; only_dir = ent.path(); }
                    else ++top_files;
                }
                if (top_dirs == 1 && top_files == 0) src_root = only_dir;

                for (const auto& ent : fs::recursive_directory_iterator(src_root, ec)) {
                    if (ec) break;
                    fs::path rel = fs::relative(ent.path(), src_root, ec);
                    fs::path dst = dest_dir / rel;
                    if (ent.is_directory(ec)) {
                        fs::create_directories(dst, ec);
                    } else if (ent.is_regular_file(ec)) {
                        fs::create_directories(dst.parent_path(), ec);
                        fs::copy_file(ent.path(), dst, fs::copy_options::overwrite_existing, ec);
                        ec.clear();
                    }
                }
                fs::remove_all(stage, ec);
                write_game_dir_txt();
                std::wstring smsg;
                sync_mod_api_to_port(game_dir, dest_dir, log_cb, smsg);
                if (on_progress) on_progress(1.0f);
                if (log_cb) log_cb(spec.name + L" installed & Mod API synced! Ready to launch.");
                return true;
            }
        }
        // Fall through to git clone + cargo build if no prebuilt Windows ZIP was found
    }

    if (!spec.git_clone_url.empty()) {
        fs::path git_exe = find_tool_exe(L"git.exe");
        fs::path cargo_exe = find_tool_exe(L"cargo.exe");
        if (git_exe.empty() || cargo_exe.empty()) {
            err_msg = L"Source build for " + spec.name + L" requires git.exe and Rust cargo.exe installed.";
            return false;
        }
        DWORD code = 0;
        if (on_progress) on_progress(0.20f);
        if (fs::exists(dest_dir / L".git", ec)) {
            if (log_cb) log_cb(L"Updating " + spec.name + L" repository via git pull...");
            std::wstring cmd = L"\"" + git_exe.wstring() + L"\" -C \"" + dest_dir.wstring() + L"\" pull --ff-only";
            run_hidden_command(cmd, dest_dir, code);
        } else {
            fs::remove_all(dest_dir, ec);
            if (log_cb) log_cb(L"Cloning " + spec.name + L" (" + spec.git_clone_url + L")...");
            std::wstring cmd = L"\"" + git_exe.wstring() + L"\" clone --depth 1 \"" + spec.git_clone_url + L"\" \"" + dest_dir.wstring() + L"\"";
            if (!run_hidden_command(cmd, game_dir, code)) {
                err_msg = L"git clone failed (exit " + std::to_wstring(code) + L").";
                return false;
            }
        }
        if (on_progress) on_progress(0.55f);
        if (log_cb) log_cb(L"Compiling " + spec.name + L" with cargo build --release (may take a few minutes)...");
        std::wstring bcmd = L"\"" + cargo_exe.wstring() + L"\" build --release";
        if (!run_hidden_command(bcmd, dest_dir, code)) {
            err_msg = L"cargo build --release failed for " + spec.name + L" (exit " + std::to_wstring(code) + L").";
            return false;
        }
        write_game_dir_txt();
        std::wstring smsg;
        sync_mod_api_to_port(game_dir, dest_dir, log_cb, smsg);
        if (on_progress) on_progress(1.0f);
        if (log_cb) log_cb(spec.name + L" built & Mod API synced! Ready to launch.");
        return true;
    }

    err_msg = L"Automatic install is not available for " + spec.name + L". Use Set Folder or Pick .exe/.cmd.";
    return false;
}

// Launches any non-Audacity6 port cleanly, syncing Audacity6 Mod API and bootstrapping game-dir.txt.
inline bool launch_external_port(const PortStatus& port, const LauncherConfig& cfg, std::wstring& msg) {
    if (!port.installed || port.launch_target.empty()) {
        msg = port.spec.name + L" is not installed yet. Click 'Auto-Install Port' in the Ports tab!";
        return false;
    }

    fs::path target(port.launch_target);
    fs::path cwd = port.detected_dir.empty() ? target.parent_path() : fs::path(port.detected_dir);
    std::error_code ec;

    if (!cfg.game_dir.empty()) {
        fs::path gd_txt = cwd / L"game-dir.txt";
        if (!fs::exists(gd_txt, ec)) {
            std::ofstream out(gd_txt, std::ios::binary | std::ios::trunc);
            if (out) out << wide_to_utf8(cfg.game_dir) << "\n";
        }
        if (cfg.sync_mod_api_on_launch) {
            std::wstring smsg;
            sync_mod_api_to_port(cfg.game_dir, cwd, nullptr, smsg);
        }
        SetEnvironmentVariableW(L"AUDACITY_GAME_DIR", cfg.game_dir.c_str());
        SetEnvironmentVariableW(L"AUDACITY_MODS_DIR", (cwd / L"mods").c_str());
        SetEnvironmentVariableW(L"AUDACITY_HOOK_BRIDGE", L"1");
    }

    std::wstring args;
    if (!port.using_script && port.spec.id != L"kelvaroq" && port.spec.id != L"custom") {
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
        msg = L"Launched " + port.spec.name + L" (" + target.filename().wstring() + L") with Mod API bridge!";
        return true;
    }
    msg = L"Failed to launch " + port.spec.name + L" at " + port.launch_target;
    return false;
}

} // namespace audacity
