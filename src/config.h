#pragma once

#include <windows.h>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace audacity {

inline constexpr const wchar_t* LAUNCHER_VERSION = L"v1.0.7";
inline constexpr const wchar_t* OFFICIAL_MANIFEST_URL = L"https://audacity-bot.auda6.workers.dev/manifest.json";

inline bool is_custom_manifest_url(const std::wstring& url) {
    auto trim = [](std::wstring s) {
        while (!s.empty() && (s.front() == L' ' || s.front() == L'\t' || s.front() == L'\r' || s.front() == L'\n')) s.erase(s.begin());
        while (!s.empty() && (s.back() == L' ' || s.back() == L'\t' || s.back() == L'\r' || s.back() == L'\n' || s.back() == L'/')) s.pop_back();
        for (auto& ch : s) ch = (wchar_t)towlower(ch);
        return s;
    };
    std::wstring u = trim(url);
    if (u.empty()) return false;
    return u != trim(OFFICIAL_MANIFEST_URL);
}

struct ProfileEntry {
    std::wstring name = L"Default";
    std::wstring player_name = L"Player";
    std::wstring server_addr = L"127.0.0.1:30120";
    bool auto_connect = false;
    std::wstring perf_mode = L"Performance"; // Performance | Quality | Safe
    std::wstring resolution = L"1920x1080";  // 1600x900 | 1920x1080 | 2560x1440
};

struct LauncherConfig {
    std::wstring game_dir;
    std::wstring manifest_url = OFFICIAL_MANIFEST_URL;
    std::wstring installed_version = L"";
    std::wstring server_addr = L"127.0.0.1:30120";
    std::wstring player_name = L"Player";
    std::wstring auth_token = L"";

    // Display, Upscaling & Cache Settings
    std::wstring resolution = L"1920x1080";
    std::wstring console_target = L"series-s"; // series-s | series-x | ps5-pro
    std::wstring perf_mode = L"Performance";   // Performance | Quality | Safe
    bool frame_gen = true;
    bool show_hud = true;
    bool skip_intro = false;
    bool auto_warm = false;
    bool auto_screenshot = false;             // 1-minute gameplay screenshots with top-right stats HUD
    int fps_cap = 60;                         // 30 | 60 | 90 | 120 | 144 | 0 (Uncapped)
    std::wstring logo_position = L"top-right"; // top-right | bottom-right | top-left | bottom-left (never off)
    std::wstring language = L"en";           // en | fi | ar | de | es | fr | tr | pl | ru | pt | custom locales/*.json

    // Startup Discord availability check & OAuth2 Auth Backend (zero secrets in launcher!)
    std::wstring auth_api_url = L"https://audacity-bot.auda6.workers.dev";
    std::wstring discord_id = L"";
    std::wstring discord_username = L"";
    std::wstring discord_invite = L"";
    std::wstring rip_message = L"Our Discord server is offline or no longer reachable. Check back later for updates.";

    // Profiles
    int active_profile = 0;
    std::vector<ProfileEntry> profiles;

    // Multi-Port / Compatibility Host Selection
    std::wstring active_port = L"audacity6"; // audacity6 | vodka | vodka-rdna | clancy-larp | kelvaroq | larpcity | victory-bogdy | revive | custom
    std::wstring port_path_vodka;
    std::wstring port_path_vodka_rdna;
    std::wstring port_path_clancy_larp;
    std::wstring port_path_kelvaroq;
    std::wstring port_path_larpcity;
    std::wstring port_path_victory_bogdy;
    std::wstring port_path_revive;
    std::wstring port_path_custom;
    bool sync_mod_api_on_launch = true;

    // Easy Server Creator settings
    std::wstring host_server_name = L"My Audacity6 Server";
    std::wstring host_room_code = L"";
    int host_max_players = 32;
    std::wstring host_mode = L"freeroam"; // freeroam | cops-robbers | racing | roleplay

    // Non-persisted snapshot used when --profile-temp is active so saving unrelated settings
    // never overwrites the user's saved default profile.
    int temp_saved_active_profile = -1;
    std::wstring temp_saved_player_name;
    std::wstring temp_saved_server_addr;
};

struct ManifestInfo {
    std::string version;
    std::string notes;
    std::string magnet;
    std::string torrent_url;
    std::string zip_url;
    std::string default_server;
};

struct CheckItem {
    std::wstring label;
    std::wstring rel_path;
    bool present = false;
    bool required = true;
};

struct VerifyResult {
    std::vector<CheckItem> items;
    bool ready_to_play = false;
    bool server_available = false;
    int passed = 0;
    int total = 0;
};

struct CacheStats {
    size_t shader_files = 0;
    size_t pipeline_files = 0;
    uint64_t cache_mb = 0;
};

struct LastRunInfo {
    bool has_error = false;
    std::wstring title;
    std::wstring detail;
};

inline std::string wide_to_utf8(const std::wstring& w) {
    if (w.empty()) return {};
    int len = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string out(len, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), out.data(), len, nullptr, nullptr);
    return out;
}

inline std::wstring utf8_to_wide(const std::string& s) {
    if (s.empty()) return {};
    int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring out(len, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), out.data(), len);
    return out;
}

inline std::string json_escape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (char c : s) {
        if (c == '\\') out += "\\\\";
        else if (c == '"') out += "\\\"";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else out += c;
    }
    return out;
}

inline std::string json_get_string(const std::string& json, const std::string& key) {
    std::string needle = "\"" + key + "\"";
    size_t pos = json.find(needle);
    if (pos == std::string::npos) return {};
    pos = json.find(':', pos + needle.size());
    if (pos == std::string::npos) return {};
    pos = json.find('"', pos + 1);
    if (pos == std::string::npos) return {};
    ++pos;
    std::string out;
    while (pos < json.size()) {
        char c = json[pos++];
        if (c == '\\' && pos < json.size()) {
            char esc = json[pos++];
            if (esc == 'n') out += '\n';
            else if (esc == 'r') out += '\r';
            else if (esc == 't') out += '\t';
            else out += esc;
        } else if (c == '"') {
            break;
        } else {
            out += c;
        }
    }
    return out;
}

inline bool json_get_bool(const std::string& json, const std::string& key, bool def_val) {
    std::string needle = "\"" + key + "\"";
    size_t pos = json.find(needle);
    if (pos == std::string::npos) return def_val;
    pos = json.find(':', pos + needle.size());
    if (pos == std::string::npos) return def_val;
    while (pos + 1 < json.size() && (json[pos + 1] == ' ' || json[pos + 1] == '\t')) ++pos;
    if (json.compare(pos + 1, 4, "true") == 0) return true;
    if (json.compare(pos + 1, 5, "false") == 0) return false;
    return def_val;
}

inline int json_get_int(const std::string& json, const std::string& key, int def_val) {
    std::string needle = "\"" + key + "\"";
    size_t pos = json.find(needle);
    if (pos == std::string::npos) return def_val;
    pos = json.find(':', pos + needle.size());
    if (pos == std::string::npos) return def_val;
    try {
        return std::stoi(json.substr(pos + 1));
    } catch (...) {
        return def_val;
    }
}

inline ManifestInfo parse_manifest_json(const std::string& raw) {
    ManifestInfo m;
    m.version = json_get_string(raw, "version");
    m.notes = json_get_string(raw, "notes");
    m.magnet = json_get_string(raw, "magnet");
    m.torrent_url = json_get_string(raw, "torrent_url");
    m.zip_url = json_get_string(raw, "zip_url");
    m.default_server = json_get_string(raw, "default_server");
    return m;
}

inline fs::path exe_directory() {
    wchar_t buf[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, buf, MAX_PATH);
    return fs::path(buf).parent_path();
}

inline fs::path config_file_path() {
    return exe_directory() / L"audacity_launcher.json";
}

inline std::vector<ProfileEntry> default_profiles() {
    return {
        { L"Default (Singleplayer)", L"Player",  L"127.0.0.1:30120", false, L"Performance", L"1920x1080" },
        { L"Multiplayer RP",         L"Player",  L"127.0.0.1:30120", true,  L"Performance", L"1920x1080" },
        { L"Low-VRAM Safe",          L"Player",  L"127.0.0.1:30120", false, L"Safe",        L"1600x900"  },
    };
}

inline LauncherConfig load_launcher_config() {
    LauncherConfig cfg;
    cfg.profiles = default_profiles();

    fs::path exe_dir = exe_directory();
    if (fs::exists(exe_dir / L"mods") || fs::exists(exe_dir / L"console_audacity6.bat")) {
        cfg.game_dir = exe_dir.wstring();
    }

    std::ifstream in(config_file_path(), std::ios::binary);
    if (!in) return cfg;
    std::stringstream ss;
    ss << in.rdbuf();
    std::string raw = ss.str();

    auto load_w = [&](const char* k, std::wstring& dst) {
        std::string v = json_get_string(raw, k);
        if (!v.empty()) dst = utf8_to_wide(v);
    };

    load_w("game_dir", cfg.game_dir);
    load_w("manifest_url", cfg.manifest_url);
    if (cfg.manifest_url.empty()) cfg.manifest_url = OFFICIAL_MANIFEST_URL;
    load_w("installed_version", cfg.installed_version);
    load_w("server_addr", cfg.server_addr);
    load_w("player_name", cfg.player_name);
    load_w("auth_token", cfg.auth_token);
    load_w("resolution", cfg.resolution);
    load_w("console_target", cfg.console_target);
    load_w("perf_mode", cfg.perf_mode);
    load_w("logo_position", cfg.logo_position);
    load_w("language", cfg.language);
    load_w("auth_api_url", cfg.auth_api_url);
    load_w("discord_id", cfg.discord_id);
    load_w("discord_username", cfg.discord_username);
    load_w("discord_invite", cfg.discord_invite);
    load_w("rip_message", cfg.rip_message);
    load_w("active_port", cfg.active_port);
    if (cfg.active_port.empty()) cfg.active_port = L"audacity6";
    load_w("port_path_vodka", cfg.port_path_vodka);
    load_w("port_path_vodka_rdna", cfg.port_path_vodka_rdna);
    load_w("port_path_clancy_larp", cfg.port_path_clancy_larp);
    load_w("port_path_kelvaroq", cfg.port_path_kelvaroq);
    load_w("port_path_larpcity", cfg.port_path_larpcity);
    load_w("port_path_victory_bogdy", cfg.port_path_victory_bogdy);
    load_w("port_path_revive", cfg.port_path_revive);
    load_w("port_path_custom", cfg.port_path_custom);
    cfg.sync_mod_api_on_launch = json_get_bool(raw, "sync_mod_api_on_launch", true);
    load_w("host_server_name", cfg.host_server_name);
    load_w("host_room_code", cfg.host_room_code);
    load_w("host_mode", cfg.host_mode);
    if (cfg.host_mode != L"freeroam" && cfg.host_mode != L"cops-robbers" &&
        cfg.host_mode != L"racing" && cfg.host_mode != L"roleplay") {
        cfg.host_mode = L"freeroam";
    }
    cfg.host_max_players = json_get_int(raw, "host_max_players", 32);
    if (cfg.host_max_players != 8 && cfg.host_max_players != 16 && cfg.host_max_players != 32 && cfg.host_max_players != 64) {
        cfg.host_max_players = 32;
    }
    if (cfg.logo_position != L"top-right" && cfg.logo_position != L"bottom-right" &&
        cfg.logo_position != L"top-left" && cfg.logo_position != L"bottom-left") {
        cfg.logo_position = L"top-right";
    }

    cfg.frame_gen = json_get_bool(raw, "frame_gen", true);
    cfg.show_hud = json_get_bool(raw, "show_hud", true);
    cfg.skip_intro = json_get_bool(raw, "skip_intro", false);
    cfg.auto_warm = json_get_bool(raw, "auto_warm", false);
    cfg.auto_screenshot = json_get_bool(raw, "auto_screenshot", false);
    cfg.fps_cap = json_get_int(raw, "fps_cap", 60);
    if (cfg.fps_cap != 0 && cfg.fps_cap != 30 && cfg.fps_cap != 60 && cfg.fps_cap != 90 && cfg.fps_cap != 120 && cfg.fps_cap != 144) {
        cfg.fps_cap = 60;
    }
    cfg.active_profile = json_get_int(raw, "active_profile", 0);
    if (cfg.active_profile < 0 || cfg.active_profile >= (int)cfg.profiles.size()) {
        cfg.active_profile = 0;
    }
    // Sync active profile's editable player/server fields
    cfg.profiles[cfg.active_profile].player_name = cfg.player_name;
    cfg.profiles[cfg.active_profile].server_addr = cfg.server_addr;
    return cfg;
}

inline void save_launcher_config(const LauncherConfig& cfg) {
    const int out_profile = (cfg.temp_saved_active_profile >= 0) ? cfg.temp_saved_active_profile : cfg.active_profile;
    const std::wstring& out_player = (cfg.temp_saved_active_profile >= 0) ? cfg.temp_saved_player_name : cfg.player_name;
    const std::wstring& out_server = (cfg.temp_saved_active_profile >= 0) ? cfg.temp_saved_server_addr : cfg.server_addr;
    std::ofstream out(config_file_path(), std::ios::binary | std::ios::trunc);
    if (!out) return;
    out << "{\n"
        << "  \"game_dir\": \"" << json_escape(wide_to_utf8(cfg.game_dir)) << "\",\n"
        << "  \"manifest_url\": \"" << json_escape(wide_to_utf8(cfg.manifest_url)) << "\",\n"
        << "  \"installed_version\": \"" << json_escape(wide_to_utf8(cfg.installed_version)) << "\",\n"
        << "  \"server_addr\": \"" << json_escape(wide_to_utf8(out_server)) << "\",\n"
        << "  \"player_name\": \"" << json_escape(wide_to_utf8(out_player)) << "\",\n"
        << "  \"auth_token\": \"" << json_escape(wide_to_utf8(cfg.auth_token)) << "\",\n"
        << "  \"resolution\": \"" << json_escape(wide_to_utf8(cfg.resolution)) << "\",\n"
        << "  \"console_target\": \"" << json_escape(wide_to_utf8(cfg.console_target)) << "\",\n"
        << "  \"perf_mode\": \"" << json_escape(wide_to_utf8(cfg.perf_mode)) << "\",\n"
        << "  \"frame_gen\": " << (cfg.frame_gen ? "true" : "false") << ",\n"
        << "  \"show_hud\": " << (cfg.show_hud ? "true" : "false") << ",\n"
        << "  \"skip_intro\": " << (cfg.skip_intro ? "true" : "false") << ",\n"
        << "  \"auto_warm\": " << (cfg.auto_warm ? "true" : "false") << ",\n"
        << "  \"auto_screenshot\": " << (cfg.auto_screenshot ? "true" : "false") << ",\n"
        << "  \"fps_cap\": " << cfg.fps_cap << ",\n"
        << "  \"logo_position\": \"" << json_escape(wide_to_utf8(cfg.logo_position)) << "\",\n"
        << "  \"language\": \"" << json_escape(wide_to_utf8(cfg.language)) << "\",\n"
        << "  \"auth_api_url\": \"" << json_escape(wide_to_utf8(cfg.auth_api_url)) << "\",\n"
        << "  \"discord_id\": \"" << json_escape(wide_to_utf8(cfg.discord_id)) << "\",\n"
        << "  \"discord_username\": \"" << json_escape(wide_to_utf8(cfg.discord_username)) << "\",\n"
        << "  \"discord_invite\": \"" << json_escape(wide_to_utf8(cfg.discord_invite)) << "\",\n"
        << "  \"rip_message\": \"" << json_escape(wide_to_utf8(cfg.rip_message)) << "\",\n"
        << "  \"active_profile\": " << out_profile << ",\n"
        << "  \"active_port\": \"" << json_escape(wide_to_utf8(cfg.active_port)) << "\",\n"
        << "  \"port_path_vodka\": \"" << json_escape(wide_to_utf8(cfg.port_path_vodka)) << "\",\n"
        << "  \"port_path_vodka_rdna\": \"" << json_escape(wide_to_utf8(cfg.port_path_vodka_rdna)) << "\",\n"
        << "  \"port_path_clancy_larp\": \"" << json_escape(wide_to_utf8(cfg.port_path_clancy_larp)) << "\",\n"
        << "  \"port_path_kelvaroq\": \"" << json_escape(wide_to_utf8(cfg.port_path_kelvaroq)) << "\",\n"
        << "  \"port_path_larpcity\": \"" << json_escape(wide_to_utf8(cfg.port_path_larpcity)) << "\",\n"
        << "  \"port_path_victory_bogdy\": \"" << json_escape(wide_to_utf8(cfg.port_path_victory_bogdy)) << "\",\n"
        << "  \"port_path_revive\": \"" << json_escape(wide_to_utf8(cfg.port_path_revive)) << "\",\n"
        << "  \"port_path_custom\": \"" << json_escape(wide_to_utf8(cfg.port_path_custom)) << "\",\n"
        << "  \"sync_mod_api_on_launch\": " << (cfg.sync_mod_api_on_launch ? "true" : "false") << ",\n"
        << "  \"host_server_name\": \"" << json_escape(wide_to_utf8(cfg.host_server_name)) << "\",\n"
        << "  \"host_room_code\": \"" << json_escape(wide_to_utf8(cfg.host_room_code)) << "\",\n"
        << "  \"host_mode\": \"" << json_escape(wide_to_utf8(cfg.host_mode)) << "\",\n"
        << "  \"host_max_players\": " << cfg.host_max_players << "\n"
        << "}\n";
}

inline bool write_multiplayer_toml(
    const fs::path& game_dir,
    const std::wstring& server_addr,
    const std::wstring& player_name,
    const std::wstring& auth_token,
    bool auto_connect
) {
    fs::path mods_dir = game_dir / L"mods";
    std::error_code ec;
    fs::create_directories(mods_dir, ec);
    std::ofstream out(mods_dir / L"multiplayer.toml", std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out << "# Managed by Audacity6 Launcher\n"
        << "server = \"" << wide_to_utf8(server_addr) << "\"\n"
        << "player_name = \"" << wide_to_utf8(player_name) << "\"\n"
        << "auth_token = \"" << wide_to_utf8(auth_token) << "\"\n"
        << "auto_connect = " << (auto_connect ? "true" : "false") << "\n";
    return true;
}

} // namespace audacity
