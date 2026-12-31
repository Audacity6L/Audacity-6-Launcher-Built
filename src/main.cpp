#include "americasm.h"
#include "backend.h"
#include "config.h"
#include "i18n.h"
#include "logo_data.h"
#include "ports.h"
#include "server_browser.h"

#include <windows.h>
#include <windowsx.h>
#include <d2d1.h>
#include <dwrite.h>
#include <dwmapi.h>
#include <shobjidl.h>
#include <wincodec.h>

#include <algorithm>
#include <atomic>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using namespace audacity;

constexpr int WIN_W = 1040;
constexpr int WIN_H = 660;
constexpr float SIDEBAR_W = 224.0f;
constexpr float BOTTOM_BAR_Y = 582.0f;
constexpr UINT WM_APP_REFRESH = WM_APP + 10;

constexpr int ID_EDIT_MANIFEST  = 1001;
constexpr int ID_EDIT_SERVER    = 1002;
constexpr int ID_EDIT_NAME      = 1003;
constexpr int ID_EDIT_HOST_NAME = 1004;
constexpr int ID_EDIT_HOST_ROOM = 1005;
constexpr int ID_EDIT_AM_SEARCH = 1006;

enum class Tab {
    Play,
    Ports,
    Multiplayer,
    AmericasM,
    Settings,
    Profiles,
    Saves,
    Install,
    Logs,
};

enum class BtnId {
    None,
    TabPlay,
    TabPorts,
    TabMultiplayer,
    TabAmericasM,
    TabSettings,
    TabProfiles,
    TabSaves,
    TabInstall,
    TabLogs,
    // Actions
    LaunchPrimary,
    PlaySingleplayer,
    QuickJoin,
    HostServer,
    Disconnect,
    BrowseFolder,
    Reverify,
    DownloadUpdate,
    WarmShaders,
    // Quick links on 4-col strip
    LinkProfiles,
    LinkSettings,
    LinkInstall,
    LinkPorts,
    // Multi-Port / Compatibility Host actions
    CopyTunnelCode,
    MpSubBrowser,
    MpSubHost,
    MpSubMods,
    MpRefreshServers,
    MpJoinSelected,
    MpSrvCard0,
    MpSrvCard1,
    MpSrvCard2,
    MpSrvCard3,
    MpSrvPrevPage,
    MpSrvNextPage,
    AmRefresh,
    AmJoin,
    AmGet,
    AmCard0,
    AmCard1,
    AmCard2,
    AmCard3,
    AmPrevPage,
    AmNextPage,
    HostMax8,
    HostMax16,
    HostMax32,
    HostMax64,
    HostModeFreeroam,
    HostModeCops,
    HostModeRacing,
    HostModeRP,
    SrvModCard0,
    SrvModCard1,
    SrvModCard2,
    SrvModCard3,
    SrvModAddLocal,
    SrvModRemove,
    SrvModOpenDir,
    PwModPrev,
    PwModNext,
    PwModInstall,
    PwModRefresh,
    PortCard0,
    PortCard1,
    PortCard2,
    PortCard3,
    PortCard4,
    PortCard5,
    PortCard6,
    PortCard7,
    PortCard8,
    PortAutoDetect,
    PortAutoInstall,
    PortSyncModApi,
    PortBrowseFolder,
    PortBrowseFile,
    PortOpenRepo,
    PortOpenFolder,
    PortClearPath,
    // Settings toggles
    Res900p,
    Res1080p,
    Res1440p,
    ResUltrawide,
    CycleFpsCap,
    TargetSeriesS,
    TargetSeriesX,
    TargetPs5Pro,
    ModePerf,
    ModeQuality,
    ModeSafe,
    ToggleFrameGen,
    ToggleHud,
    ToggleSkipIntro,
    ToggleAutoWarm,
    ToggleAutoScreenshot,
    // Logo position (always visible, cannot be disabled)
    LogoTopRight,
    LogoBottomRight,
    LogoTopLeft,
    LogoBottomLeft,
    // R.I.P. overlay dismiss
    DismissRip,
    // Discord OAuth2 Account Link (required for Online Multiplayer)
    ConnectDiscord,
    UnlinkDiscord,
    // Profile selectors
    Profile0,
    Profile1,
    Profile2,
    // Update Node actions
    BannerInstallAction,
    ResetOfficialNode,
    // Language switcher
    LangPrev,
    LangNext,
    // Post-session telemetry overview modal
    ShowSessionSummary,
    CopySessionSummary,
    SaveGameplayClips,
    OpenSessionLogs,
    ZipSupportLogs,
    DismissSessionSummary,
    // Save-File Manager & Inspector
    SaveSlot0,
    SaveSlot1,
    SaveSlot2,
    SaveSlot3,
    SavePrevPage,
    SaveNextPage,
    SaveImport,
    SaveExport,
    SaveBackupAll,
    SaveOpenFolder,
    SaveRefresh,
};

enum class BtnStyle {
    NavItem,
    PrimaryAccent,
    SecondaryDark,
    DangerSubtle,
    PillToggle,
    TextLink,
    ProfileCard,
    PortCard,
};

struct UiButton {
    BtnId id = BtnId::None;
    D2D1_RECT_F rect = {};
    std::wstring label;
    std::wstring sublabel;
    BtnStyle style = BtnStyle::SecondaryDark;
    bool enabled = true;
    bool active = false;
    bool ok_dot = false;
};

static D2D1_COLOR_F rgba(uint32_t rgb, float a = 1.0f) {
    return D2D1::ColorF(
        ((rgb >> 16) & 0xFF) / 255.0f,
        ((rgb >> 8) & 0xFF) / 255.0f,
        (rgb & 0xFF) / 255.0f,
        a
    );
}

class LauncherApp {
public:
    HWND hwnd = nullptr;
    HWND edit_manifest = nullptr;
    HWND edit_server = nullptr;
    HWND edit_name = nullptr;
    HWND edit_host_name = nullptr;
    HWND edit_host_room = nullptr;
    HWND edit_am_search = nullptr;
    HFONT edit_font = nullptr;
    HBRUSH edit_bg_brush = nullptr;

    ID2D1Factory* d2d_factory = nullptr;
    ID2D1HwndRenderTarget* rt = nullptr;
    ID2D1Bitmap* logo_bmp = nullptr;
    IWICImagingFactory* wic_factory = nullptr;
    IDWriteFactory* dw_factory = nullptr;

    IDWriteTextFormat* tf_hero = nullptr;
    IDWriteTextFormat* tf_h1 = nullptr;
    IDWriteTextFormat* tf_h2 = nullptr;
    IDWriteTextFormat* tf_body = nullptr;
    IDWriteTextFormat* tf_muted = nullptr;
    IDWriteTextFormat* tf_label = nullptr;
    IDWriteTextFormat* tf_btn = nullptr;
    IDWriteTextFormat* tf_btn_center = nullptr;
    IDWriteTextFormat* tf_mono = nullptr;

    LauncherConfig cfg;
    I18n i18n;
    VerifyResult verify;
    CacheStats cache_stats;
    LastRunInfo last_run;
    std::wstring gpu_label;
    ProcessController procs;

    Tab active_tab = Tab::Play;
    std::vector<UiButton> buttons;
    BtnId hovered = BtnId::None;
    BtnId pressed = BtnId::None;

    std::atomic<bool> busy{ false };
    std::atomic<bool> auth_polling{ false };
    std::atomic<float> progress{ 0.0f };
    std::atomic<bool> discord_offline{ false };
    std::atomic<bool> discord_verified{ false };
    std::atomic<bool> manifest_loaded{ false };
    std::atomic<bool> update_available{ false };
    ManifestInfo remote_manifest;
    bool rip_dismissed = false;
    bool game_was_running = false;
    bool show_session_summary = false;
    bool summary_copied = false;
    SessionTelemetry curr_session;
    SessionTelemetry prev_session;
    std::vector<SaveFileEntry> save_files;
    int selected_save = 0;
    int save_page = 0;
    std::wstring save_status_msg;
    std::vector<PortStatus> available_ports;
    // Multiplayer Server Browser & Server Mods state
    int mp_view = 0; // 0 = Server Browser, 1 = Create & Host, 2 = Server Mods
    std::vector<LiveServerEntry> live_servers;
    int selected_server = 0;
    int server_page = 0;
    std::wstring server_browser_status;
    std::vector<ServerModEntry> server_mods;
    int selected_srv_mod = 0;
    std::vector<PortWatchMod> pw_mods;
    int selected_pw_mod = 0;
    std::wstring pw_status_msg;
    // AmericasM servers page state (UI thread only, except am_incoming)
    AmericasmList am_list;
    std::vector<int> am_shown; // Indices into am_list.servers that match the search
    std::wstring am_selected;  // Server id
    int am_page = 0;
    bool am_loading = false;
    bool am_installed = false;
    AmericasmList am_incoming; // Written by the worker, guarded by state_mu
    std::mutex state_mu;
    std::deque<std::wstring> logs;

    bool init(HINSTANCE hinst) {
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &d2d_factory);
        CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                         IID_PPV_ARGS(&wic_factory));
        DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                            reinterpret_cast<IUnknown**>(&dw_factory));

        auto make_tf = [&](const wchar_t* font, DWRITE_FONT_WEIGHT w, float sz,
                           DWRITE_TEXT_ALIGNMENT align = DWRITE_TEXT_ALIGNMENT_LEADING,
                           DWRITE_PARAGRAPH_ALIGNMENT valign = DWRITE_PARAGRAPH_ALIGNMENT_NEAR) {
            IDWriteTextFormat* tf = nullptr;
            dw_factory->CreateTextFormat(font, nullptr, w, DWRITE_FONT_STYLE_NORMAL,
                DWRITE_FONT_STRETCH_NORMAL, sz, L"en-us", &tf);
            if (tf) {
                tf->SetTextAlignment(align);
                tf->SetParagraphAlignment(valign);
            }
            return tf;
        };

        tf_hero       = make_tf(L"Segoe UI Variable Display", DWRITE_FONT_WEIGHT_SEMI_BOLD, 32.0f);
        tf_h1         = make_tf(L"Segoe UI Variable Display", DWRITE_FONT_WEIGHT_SEMI_BOLD, 19.0f);
        tf_h2         = make_tf(L"Segoe UI", DWRITE_FONT_WEIGHT_SEMI_BOLD, 14.0f);
        tf_body       = make_tf(L"Segoe UI", DWRITE_FONT_WEIGHT_NORMAL, 13.0f);
        tf_muted      = make_tf(L"Segoe UI", DWRITE_FONT_WEIGHT_NORMAL, 12.0f);
        tf_label      = make_tf(L"Segoe UI", DWRITE_FONT_WEIGHT_SEMI_BOLD, 10.5f);
        tf_btn        = make_tf(L"Segoe UI", DWRITE_FONT_WEIGHT_SEMI_BOLD, 13.0f,
                                DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        tf_btn_center = make_tf(L"Segoe UI", DWRITE_FONT_WEIGHT_SEMI_BOLD, 13.0f,
                                DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        tf_mono       = make_tf(L"Consolas", DWRITE_FONT_WEIGHT_NORMAL, 11.5f);

        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = wnd_proc;
        wc.hInstance = hinst;
        wc.hIcon = LoadIconW(hinst, MAKEINTRESOURCEW(101));
        wc.hIconSm = LoadIconW(hinst, MAKEINTRESOURCEW(101));
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = L"Audacity6LauncherPro";
        RegisterClassExW(&wc);

        RECT wr = { 0, 0, WIN_W, WIN_H };
        DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
        AdjustWindowRect(&wr, style, FALSE);
        int ww = wr.right - wr.left;
        int wh = wr.bottom - wr.top;
        int sx = (GetSystemMetrics(SM_CXSCREEN) - ww) / 2;
        int sy = (GetSystemMetrics(SM_CYSCREEN) - wh) / 2;

        hwnd = CreateWindowExW(
            0, wc.lpszClassName, L"Audacity6", style,
            sx, sy, ww, wh, nullptr, nullptr, hinst, this
        );
        if (!hwnd) return false;

        BOOL dark = TRUE;
        DwmSetWindowAttribute(hwnd, 20, &dark, sizeof(dark));
        COLORREF caption_col = RGB(10, 9, 12);
        DwmSetWindowAttribute(hwnd, 35, &caption_col, sizeof(caption_col));

        edit_bg_brush = CreateSolidBrush(RGB(20, 18, 24));
        edit_font = CreateFontW(-15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
            DEFAULT_PITCH | FF_SWISS, L"Segoe UI");

        cfg = load_launcher_config();
        i18n.init();
        i18n.set_language(cfg.language);
        gpu_label = detect_primary_gpu_label();

        edit_server = CreateWindowExW(0, L"EDIT", cfg.server_addr.c_str(),
            WS_CHILD | ES_AUTOHSCROLL,
            274, 174, 320, 22, hwnd, (HMENU)(INT_PTR)ID_EDIT_SERVER, hinst, nullptr);
        edit_name = CreateWindowExW(0, L"EDIT", cfg.player_name.c_str(),
            WS_CHILD | ES_AUTOHSCROLL,
            638, 174, 344, 22, hwnd, (HMENU)(INT_PTR)ID_EDIT_NAME, hinst, nullptr);
        edit_host_name = CreateWindowExW(0, L"EDIT", cfg.host_server_name.c_str(),
            WS_CHILD | ES_AUTOHSCROLL,
            274, 194, 356, 22, hwnd, (HMENU)(INT_PTR)ID_EDIT_HOST_NAME, hinst, nullptr);
        edit_host_room = CreateWindowExW(0, L"EDIT", cfg.host_room_code.c_str(),
            WS_CHILD | ES_AUTOHSCROLL,
            666, 194, 320, 22, hwnd, (HMENU)(INT_PTR)ID_EDIT_HOST_ROOM, hinst, nullptr);
        edit_manifest = CreateWindowExW(0, L"EDIT", cfg.manifest_url.c_str(),
            WS_CHILD | ES_AUTOHSCROLL,
            274, 488, 514, 22, hwnd, (HMENU)(INT_PTR)ID_EDIT_MANIFEST, hinst, nullptr);

        edit_am_search = CreateWindowExW(0, L"EDIT", L"",
            WS_CHILD | ES_AUTOHSCROLL,
            274, 150, 336, 22, hwnd, (HMENU)(INT_PTR)ID_EDIT_AM_SEARCH, hinst, nullptr);
        SendMessageW(edit_am_search, EM_SETLIMITTEXT, 80, 0);

        SendMessageW(edit_server, WM_SETFONT, (WPARAM)edit_font, TRUE);
        SendMessageW(edit_name, WM_SETFONT, (WPARAM)edit_font, TRUE);
        SendMessageW(edit_host_name, WM_SETFONT, (WPARAM)edit_font, TRUE);
        SendMessageW(edit_host_room, WM_SETFONT, (WPARAM)edit_font, TRUE);
        SendMessageW(edit_manifest, WM_SETFONT, (WPARAM)edit_font, TRUE);
        SendMessageW(edit_am_search, WM_SETFONT, (WPARAM)edit_font, TRUE);

        refresh_verification();
        sync_tab_controls();
        add_log(std::wstring(L"Audacity6 ") + LAUNCHER_VERSION + L" ready. GPU: " + gpu_label);

        // Background startup Discord & Auth Backend status check
        check_remote_manifest_async();
        {
            std::wstring api = cfg.auth_api_url;
            std::wstring did = cfg.discord_id;
            std::wstring inv = cfg.discord_invite;
            std::thread([this, api, did, inv]() {
                if (!api.empty()) {
                    auto st = query_backend_auth_status(api, did);
                    if (st.reachable) {
                        if (!st.guild_online) {
                            discord_offline.store(true);
                            add_log(L"Discord server reported offline by auth backend.");
                        } else if (st.verified && !did.empty()) {
                            discord_verified.store(true);
                            {
                                std::lock_guard<std::mutex> lk(state_mu);
                                if (!st.username.empty()) {
                                    cfg.discord_username = st.username;
                                    cfg.player_name = st.username;
                                }
                                if (!st.auth_token.empty()) cfg.auth_token = st.auth_token;
                            }
                            add_log(L"Discord Verified Account active (" + st.username + L"). Online Multiplayer unlocked!");
                        } else if (!did.empty()) {
                            discord_verified.store(false);
                            add_log(L"Linked Discord account is no longer verified. Run /verify in Discord.");
                        }
                        PostMessageW(hwnd, WM_APP_REFRESH, 1, 0);
                        return;
                    }
                }
                if (!inv.empty() && !check_discord_invite_online(inv)) {
                    discord_offline.store(true);
                    add_log(L"Discord invite check failed (offline or revoked).");
                    PostMessageW(hwnd, WM_APP_REFRESH, 1, 0);
                }
            }).detach();
        }

        SetTimer(hwnd, 1, 2000, nullptr);
        ShowWindow(hwnd, SW_SHOW);
        UpdateWindow(hwnd);
        return true;
    }

    ~LauncherApp() {
        auto rel = [](auto*& p) { if (p) { p->Release(); p = nullptr; } };
        rel(logo_bmp); rel(rt); rel(wic_factory); rel(tf_hero); rel(tf_h1); rel(tf_h2); rel(tf_body);
        rel(tf_muted); rel(tf_label); rel(tf_btn); rel(tf_btn_center); rel(tf_mono);
        rel(dw_factory); rel(d2d_factory);
        if (edit_font) DeleteObject(edit_font);
        if (edit_bg_brush) DeleteObject(edit_bg_brush);
        CoUninitialize();
    }

    const ProfileEntry& current_profile() const {
        int idx = std::clamp(cfg.active_profile, 0, (int)cfg.profiles.size() - 1);
        return cfg.profiles[idx];
    }

    const PortStatus* active_port_status() const {
        return find_port_status(available_ports, cfg.active_port);
    }

    bool active_port_ready() const {
        const PortStatus* ps = active_port_status();
        if (!ps) return verify.ready_to_play;
        return ps->installed;
    }

    std::wstring active_port_name() const {
        const PortStatus* ps = active_port_status();
        return ps ? ps->spec.name : L"Audacity6";
    }

    std::wstring read_active_tunnel_code() const {
        if (cfg.game_dir.empty()) return L"";
        fs::path p = fs::path(cfg.game_dir) / L"logs" / L"tunnel_room.txt";
        std::ifstream in(p, std::ios::binary);
        if (!in) return L"";
        std::string line;
        std::getline(in, line);
        while (!line.empty() && (line.back() == '\r' || line.back() == '\n' || line.back() == ' ')) line.pop_back();
        return utf8_to_wide(line);
    }

    std::wstring read_edit(HWND h) {
        int len = GetWindowTextLengthW(h);
        std::wstring s(len, L'\0');
        if (len > 0) GetWindowTextW(h, s.data(), len + 1);
        return s;
    }

    void sync_config_from_ui() {
        cfg.manifest_url = read_edit(edit_manifest);
        cfg.server_addr = read_edit(edit_server);
        cfg.player_name = read_edit(edit_name);
        if (edit_host_name) {
            std::wstring hn = read_edit(edit_host_name);
            if (!hn.empty()) cfg.host_server_name = hn;
        }
        if (edit_host_room) {
            cfg.host_room_code = read_edit(edit_host_room);
        }
        if (cfg.server_addr.empty()) cfg.server_addr = L"127.0.0.1:30120";
        if (cfg.player_name.empty()) cfg.player_name = L"Player";
        if (cfg.active_profile >= 0 && cfg.active_profile < (int)cfg.profiles.size()) {
            cfg.profiles[cfg.active_profile].server_addr = cfg.server_addr;
            cfg.profiles[cfg.active_profile].player_name = cfg.player_name;
        }
        save_launcher_config(cfg);
    }

    bool is_rip_active() const {
        return discord_offline.load() && !rip_dismissed;
    }

    void sync_tab_controls() {
        bool hide_all = is_rip_active() || show_session_summary;
        ShowWindow(edit_server,    (!hide_all && active_tab == Tab::Multiplayer && mp_view == 0) ? SW_SHOW : SW_HIDE);
        ShowWindow(edit_name,      SW_HIDE);
        ShowWindow(edit_host_name, (!hide_all && active_tab == Tab::Multiplayer && mp_view == 1) ? SW_SHOW : SW_HIDE);
        ShowWindow(edit_host_room, (!hide_all && active_tab == Tab::Multiplayer && mp_view == 1) ? SW_SHOW : SW_HIDE);
        ShowWindow(edit_manifest,  (!hide_all && active_tab == Tab::Install) ? SW_SHOW : SW_HIDE);
        ShowWindow(edit_am_search, (!hide_all && active_tab == Tab::AmericasM) ? SW_SHOW : SW_HIDE);
    }

    void refresh_americasm_async() {
        if (am_loading) return;
        am_loading = true;
        std::thread([this]() {
            AmericasmList list = fetch_americasm_servers();
            {
                std::lock_guard<std::mutex> lk(state_mu);
                am_incoming = std::move(list);
            }
            if (hwnd) PostMessageW(hwnd, WM_APP_REFRESH, 1, 0);
        }).detach();
    }

    // Takes over a list the worker has finished, applies the search and keeps the selection valid.
    void update_americasm_view() {
        {
            std::lock_guard<std::mutex> lk(state_mu);
            if (am_incoming.state != AmericasmState::None) {
                am_list = std::move(am_incoming);
                am_incoming = {};
                am_loading = false;
            }
        }
        am_installed = is_americasm_installed();

        const std::wstring search = clean_server_text(read_edit(edit_am_search), 80);
        am_shown.clear();
        bool still_there = false;
        for (int i = 0; i < (int)am_list.servers.size(); ++i) {
            if (!americasm_server_matches(am_list.servers[i], search)) continue;
            am_shown.push_back(i);
            still_there = still_there || am_list.servers[i].id == am_selected;
        }
        if (!still_there) am_selected = am_shown.empty() ? L"" : am_list.servers[am_shown[0]].id;
        am_page = am_shown.empty() ? 0 : std::clamp(am_page, 0, ((int)am_shown.size() - 1) / 4);
    }

    const AmericasmServer* selected_americasm_server() const {
        for (int i : am_shown) {
            if (am_list.servers[i].id == am_selected) return &am_list.servers[i];
        }
        return nullptr;
    }

    // A sentence that mixes Arabic with Latin names keeps its word order only inside a right-to-left embedding.
    std::wstring tr_sentence(const char* key) const {
        return i18n.is_rtl() ? L"\u202B" + i18n.tr(key) + L"\u202C" : i18n.tr(key);
    }

    std::wstring americasm_players(const AmericasmServer& s) const {
        std::wstring out = std::to_wstring(s.players) + L"/" + std::to_wstring(s.max_players) + L" " + i18n.tr("am_players");
        if (s.full()) out += L"  |  " + i18n.tr("am_full");
        if (s.whitelisted) out += L"  |  " + i18n.tr("am_whitelist");
        return out;
    }

    void join_americasm_server() {
        const AmericasmServer* s = selected_americasm_server();
        const std::wstring link = s ? americasm_link(s->id) : L"";
        if (link.empty()) return;
        if (is_game_process_running()) {
            add_log(L"Close the running game first, then join with AmericasM.");
            return;
        }
        HINSTANCE r = ShellExecuteW(nullptr, L"open", link.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        add_log((INT_PTR)r > 32 ? (L"Opening AmericasM for '" + s->name + L"'...") : L"Could not open AmericasM.");
    }

    void refresh_live_servers_async() {
        std::wstring api = cfg.auth_api_url;
        {
            std::lock_guard<std::mutex> lk(state_mu);
            server_browser_status = L"Refreshing live server list...";
        }
        InvalidateRect(hwnd, nullptr, FALSE);
        std::thread([this, api]() {
            std::vector<LiveServerEntry> list;
            std::wstring err;
            bool ok = fetch_live_servers(api, list, err);
            {
                std::lock_guard<std::mutex> lk(state_mu);
                if (ok) {
                    live_servers = std::move(list);
                    if (selected_server >= (int)live_servers.size()) selected_server = 0;
                    server_browser_status = live_servers.empty()
                        ? L"No public tunneled servers online yet — switch to 'Create & Host Server' to start one!"
                        : (L"Found " + std::to_wstring(live_servers.size()) + L" live server(s).");
                } else {
                    server_browser_status = L"Relay unreachable: " + err;
                }
            }
            if (hwnd) PostMessageW(hwnd, WM_APP_REFRESH, 1, 0);
        }).detach();
    }

    void refresh_portwatch_mods_async() {
        {
            std::lock_guard<std::mutex> lk(state_mu);
            pw_status_msg = L"Loading verified catalog from portwatch-vi.xyz...";
        }
        InvalidateRect(hwnd, nullptr, FALSE);
        std::thread([this]() {
            std::vector<PortWatchMod> list;
            std::wstring err;
            bool ok = fetch_portwatch_mods(list, err);
            {
                std::lock_guard<std::mutex> lk(state_mu);
                if (ok) {
                    pw_mods = std::move(list);
                    if (selected_pw_mod >= (int)pw_mods.size()) selected_pw_mod = 0;
                    pw_status_msg = L"Loaded " + std::to_wstring(pw_mods.size()) + L" verified PortWatch VI mods.";
                } else {
                    pw_status_msg = L"Could not load PortWatch catalog: " + err;
                }
            }
            if (hwnd) PostMessageW(hwnd, WM_APP_REFRESH, 1, 0);
        }).detach();
    }

    void install_selected_pw_mod_async() {
        PortWatchMod target;
        {
            std::lock_guard<std::mutex> lk(state_mu);
            if (selected_pw_mod < 0 || selected_pw_mod >= (int)pw_mods.size()) return;
            target = pw_mods[selected_pw_mod];
            pw_status_msg = L"Downloading & verifying " + target.name + L"...";
        }
        if (busy.exchange(true)) return;
        fs::path gdir = cfg.game_dir;
        rebuild_buttons();
        InvalidateRect(hwnd, nullptr, FALSE);
        std::thread([this, target, gdir]() {
            std::wstring msg;
            install_portwatch_server_mod(target, gdir, [this](const std::wstring& l) { add_log(l); }, msg);
            add_log(msg);
            auto mods = scan_and_verify_server_mods(gdir);
            {
                std::lock_guard<std::mutex> lk(state_mu);
                pw_status_msg = msg;
                server_mods = std::move(mods);
            }
            busy.store(false);
            if (hwnd) PostMessageW(hwnd, WM_APP_REFRESH, 1, 0);
        }).detach();
    }

    void open_session_summary(bool bring_to_front) {
        load_recent_sessions(cfg.game_dir, cfg.installed_version, cfg.resolution, gpu_label, curr_session, prev_session);
        if (!curr_session.valid) {
            add_log(L"No completed session logs found in logs\\ yet.");
            return;
        }
        show_session_summary = true;
        summary_copied = false;
        sync_tab_controls();
        rebuild_buttons();
        if (bring_to_front && hwnd) {
            if (IsIconic(hwnd)) ShowWindow(hwnd, SW_RESTORE);
            SetForegroundWindow(hwnd);
        }
        InvalidateRect(hwnd, nullptr, FALSE);
    }

    void poll_game_lifecycle() {
        bool running = is_game_process_running();
        if (running) {
            if (!game_was_running) {
                game_was_running = true;
                add_log(L"Game session active — telemetry overview will appear when you close the game.");
            }
        } else if (game_was_running) {
            game_was_running = false;
            add_log(L"Game session ended — generating Session Telemetry Overview...");
            open_session_summary(true);
        }
    }

    void add_log(const std::wstring& msg) {
        SYSTEMTIME st = {};
        GetLocalTime(&st);
        wchar_t ts[32];
        swprintf_s(ts, L"%02d:%02d:%02d  ", st.wHour, st.wMinute, st.wSecond);
        std::lock_guard<std::mutex> lk(state_mu);
        logs.push_back(std::wstring(ts) + msg);
        while (logs.size() > 24) logs.pop_front();
        if (hwnd) PostMessageW(hwnd, WM_APP_REFRESH, 0, 0);
    }

    void check_remote_manifest_async() {
        std::wstring url = cfg.manifest_url;
        if (url.empty()) return;
        std::thread([this, url]() {
            std::string body, err;
            if (!http_get_string(url, body, err)) {
                discord_offline.store(true);
                add_log(L"Update node unreachable (" + utf8_to_wide(err) + L") — showing R.I.P. screen.");
                if (hwnd) PostMessageW(hwnd, WM_APP_REFRESH, 1, 0);
                return;
            }
            ManifestInfo m = parse_manifest_json(body);
            if (m.version.empty() && m.notes.empty()) return;
            bool is_newer = false;
            {
                std::lock_guard<std::mutex> lk(state_mu);
                remote_manifest = m;
                std::wstring rv = utf8_to_wide(m.version);
                if (!rv.empty() && rv != cfg.installed_version) {
                    is_newer = true;
                }
            }
            manifest_loaded.store(true);
            update_available.store(is_newer);
            if (is_newer) {
                add_log(L"Update node v" + utf8_to_wide(m.version) + L": " + utf8_to_wide(m.notes));
            }
            if (hwnd) PostMessageW(hwnd, WM_APP_REFRESH, 1, 0);
        }).detach();
    }

    std::wstring live_manifest_url() const {
        if (edit_manifest && IsWindow(edit_manifest)) {
            wchar_t buf[512] = {};
            GetWindowTextW(edit_manifest, buf, 512);
            return buf;
        }
        return cfg.manifest_url;
    }

    void rebuild_buttons() {
        bool ready = active_port_ready() && !busy.load();
        bool mp_ready = verify.ready_to_play && !busy.load() && discord_verified.load();
        bool server_ok = verify.server_available && !busy.load();
        bool hosting = procs.is_server_running();

        buttons.clear();

        if (is_rip_active()) {
            buttons.push_back({ BtnId::DismissRip, { 420, 468, 620, 510 }, L"Continue Offline", L"", BtnStyle::SecondaryDark, true, false });
            return;
        }

        if (show_session_summary) {
            buttons.push_back({ BtnId::CopySessionSummary,    { 118, 550, 268, 592 }, summary_copied ? L"Copied!" : L"Copy Summary", L"", BtnStyle::SecondaryDark, true, summary_copied });
            buttons.push_back({ BtnId::SaveGameplayClips,     { 276, 550, 488, 592 }, L"Save Gameplay Clips & Data", L"", BtnStyle::PrimaryAccent, true, false });
            buttons.push_back({ BtnId::ZipSupportLogs,        { 496, 550, 636, 592 }, L"Zip Support Logs", L"", BtnStyle::SecondaryDark, true, false });
            buttons.push_back({ BtnId::OpenSessionLogs,       { 644, 550, 760, 592 }, L"Open Logs", L"", BtnStyle::SecondaryDark, true, false });
            buttons.push_back({ BtnId::DismissSessionSummary, { 768, 550, 922, 592 }, L"Close Overview", L"", BtnStyle::SecondaryDark, true, false });
            return;
        }

        // Sidebar Navigation
        buttons.push_back({ BtnId::TabPlay,        { 14, 92,  SIDEBAR_W - 14, 128 }, i18n.tr("nav_play"),     L"", BtnStyle::NavItem, true, active_tab == Tab::Play });
        buttons.push_back({ BtnId::TabPorts,       { 14, 132, SIDEBAR_W - 14, 168 }, i18n.tr("nav_ports"),    L"", BtnStyle::NavItem, true, active_tab == Tab::Ports });
        buttons.push_back({ BtnId::TabMultiplayer, { 14, 172, SIDEBAR_W - 14, 208 }, i18n.tr("nav_mp"),       L"", BtnStyle::NavItem, true, active_tab == Tab::Multiplayer });
        buttons.push_back({ BtnId::TabAmericasM,   { 14, 212, SIDEBAR_W - 14, 248 }, L"AmericasM",            L"", BtnStyle::NavItem, true, active_tab == Tab::AmericasM });
        buttons.push_back({ BtnId::TabSettings,    { 14, 252, SIDEBAR_W - 14, 288 }, i18n.tr("nav_settings"), L"", BtnStyle::NavItem, true, active_tab == Tab::Settings });
        buttons.push_back({ BtnId::TabProfiles,    { 14, 292, SIDEBAR_W - 14, 328 }, i18n.tr("nav_profiles"), L"", BtnStyle::NavItem, true, active_tab == Tab::Profiles });
        buttons.push_back({ BtnId::TabSaves,       { 14, 332, SIDEBAR_W - 14, 368 }, L"Saves",                L"", BtnStyle::NavItem, true, active_tab == Tab::Saves });
        buttons.push_back({ BtnId::TabInstall,     { 14, 372, SIDEBAR_W - 14, 408 }, i18n.tr("nav_install"),  L"", BtnStyle::NavItem, true, active_tab == Tab::Install });
        buttons.push_back({ BtnId::TabLogs,        { 14, 412, SIDEBAR_W - 14, 448 }, i18n.tr("nav_console"),  L"", BtnStyle::NavItem, true, active_tab == Tab::Logs });

        // Persistent Bottom Launch Bar (across all tabs!)
        buttons.push_back({ BtnId::LaunchPrimary, { 846, BOTTOM_BAR_Y + 15, 1004, BOTTOM_BAR_Y + 61 },
            i18n.tr("btn_launch"), L"", BtnStyle::PrimaryAccent, ready, false });
        if (hosting) {
            buttons.push_back({ BtnId::Disconnect, { 746, BOTTOM_BAR_Y + 15, 836, BOTTOM_BAR_Y + 61 },
                i18n.tr("btn_stop"), L"", BtnStyle::DangerSubtle, !busy.load(), false });
        } else {
            buttons.push_back({ BtnId::HostServer, { 730, BOTTOM_BAR_Y + 15, 836, BOTTOM_BAR_Y + 61 },
                i18n.tr("btn_host"), L"", BtnStyle::SecondaryDark, server_ok, false });
        }

        if (active_tab == Tab::Play) {
            // Quick action buttons on hero
            buttons.push_back({ BtnId::PlaySingleplayer, { 264, 286, 464, 330 }, i18n.tr("btn_sp"), L"", BtnStyle::SecondaryDark, ready, false });
            if (discord_verified.load()) {
                buttons.push_back({ BtnId::QuickJoin, { 476, 286, 676, 330 }, i18n.tr("btn_join_mp"), L"", BtnStyle::SecondaryDark, mp_ready, false });
            } else {
                buttons.push_back({ BtnId::ConnectDiscord, { 476, 286, 686, 330 },
                    auth_polling.load() ? i18n.tr("btn_waiting_dc") : i18n.tr("btn_connect_dc"),
                    L"", BtnStyle::SecondaryDark, !auth_polling.load(), false });
            }
            if (curr_session.valid) {
                buttons.push_back({ BtnId::ShowSessionSummary, { 698, 286, 856, 330 }, L"Session Stats", L"", BtnStyle::SecondaryDark, true, false });
            }
            if (!verify.ready_to_play || update_available.load()) {
                buttons.push_back({ BtnId::BannerInstallAction, { 846, 360, 990, 398 },
                    verify.ready_to_play ? i18n.tr("btn_update_now") : i18n.tr("btn_install_now"),
                    L"", BtnStyle::PrimaryAccent, !busy.load(), false });
            }
            // Quick links inside 4-column info strip
            buttons.push_back({ BtnId::LinkProfiles, { 384, 444, 444, 464 }, L"Manage >",    L"", BtnStyle::TextLink, true, false });
            buttons.push_back({ BtnId::LinkSettings, { 576, 444, 646, 464 }, L"Configure >", L"", BtnStyle::TextLink, true, false });
            buttons.push_back({ BtnId::LinkInstall,  { 768, 444, 830, 464 }, L"Inspect >",   L"", BtnStyle::TextLink, true, false });
            buttons.push_back({ BtnId::LinkPorts,    { 936, 444, 994, 464 }, L"Switch >",    L"", BtnStyle::TextLink, true, false });
        } else if (active_tab == Tab::Ports) {
            const PortStatus* sel = active_port_status();
            bool can_cfg = sel && !sel->spec.built_in && !busy.load();
            bool can_auto_install = sel && !sel->spec.built_in && !sel->spec.is_custom && !busy.load();
            bool can_sync_api = sel && sel->installed && !sel->spec.built_in && !busy.load();
            bool has_repo = sel && !sel->spec.repo_url.empty();
            bool has_dir = sel && !sel->detected_dir.empty();

            std::wstring inst_lbl = busy.load()
                ? L"Installing..."
                : ((sel && sel->installed) ? L"Update Port" : L"Auto-Install Port");
            buttons.push_back({ BtnId::PortAutoInstall,  { 264, 122, 418, 156 }, inst_lbl,          L"", BtnStyle::PrimaryAccent, can_auto_install, false });
            buttons.push_back({ BtnId::PortSyncModApi,   { 426, 122, 558, 156 }, L"Sync Mod API",   L"", BtnStyle::SecondaryDark, can_sync_api, sel && sel->mod_api_synced });
            buttons.push_back({ BtnId::PortAutoDetect,   { 566, 122, 666, 156 }, L"Detect",         L"", BtnStyle::SecondaryDark, !busy.load(), false });
            buttons.push_back({ BtnId::PortBrowseFolder, { 674, 122, 764, 156 }, L"Folder...",      L"", BtnStyle::SecondaryDark, can_cfg, false });
            buttons.push_back({ BtnId::PortBrowseFile,   { 772, 122, 850, 156 }, L".exe",           L"", BtnStyle::SecondaryDark, can_cfg, false });
            buttons.push_back({ BtnId::PortOpenRepo,     { 858, 122, 924, 156 }, L"Repo",           L"", BtnStyle::SecondaryDark, has_repo, false });
            buttons.push_back({ BtnId::PortOpenFolder,   { 932, 122, 996, 156 }, L"Dir",            L"", BtnStyle::SecondaryDark, has_dir, false });

            static const BtnId kPortBtns[9] = {
                BtnId::PortCard0, BtnId::PortCard1, BtnId::PortCard2,
                BtnId::PortCard3, BtnId::PortCard4, BtnId::PortCard5,
                BtnId::PortCard6, BtnId::PortCard7, BtnId::PortCard8
            };
            for (int i = 0; i < (int)available_ports.size() && i < 9; ++i) {
                const auto& ps = available_ports[i];
                int col = i % 3;
                int row = i / 3;
                float x0 = 264.0f + col * 248.0f;
                float y0 = 172.0f + row * 92.0f;
                std::wstring sub = ps.spec.tag + L"  |  " + (ps.installed ? L"Ready" : L"Not Found");
                buttons.push_back({
                    kPortBtns[i],
                    { x0, y0, x0 + 236.0f, y0 + 82.0f },
                    ps.spec.name,
                    sub,
                    BtnStyle::PortCard,
                    true,
                    cfg.active_port == ps.spec.id,
                    ps.installed
                });
            }
        } else if (active_tab == Tab::Multiplayer) {
            // Sub-mode switcher pills
            buttons.push_back({ BtnId::MpSubBrowser, { 264, 112, 424, 144 }, L"Server Browser",      L"", BtnStyle::PillToggle, true, mp_view == 0 });
            buttons.push_back({ BtnId::MpSubHost,    { 434, 112, 622, 144 }, L"Create & Host Server", L"", BtnStyle::PillToggle, true, mp_view == 1 });
            buttons.push_back({ BtnId::MpSubMods,    { 632, 112, 792, 144 }, L"Server Mods",          L"", BtnStyle::PillToggle, true, mp_view == 2 });
            if (discord_verified.load()) {
                buttons.push_back({ BtnId::UnlinkDiscord, { 812, 112, 996, 144 }, L"Discord Verified (Unlink)", L"", BtnStyle::SecondaryDark, true, true });
            } else {
                buttons.push_back({ BtnId::ConnectDiscord, { 812, 112, 996, 144 },
                    auth_polling.load() ? L"Waiting for Browser..." : L"Connect Discord",
                    L"", BtnStyle::PrimaryAccent, !auth_polling.load(), false });
            }

            if (mp_view == 0) {
                // Direct connect + Browser toolbar
                buttons.push_back({ BtnId::QuickJoin,        { 614, 166, 756, 202 }, L"Join Address",  L"", BtnStyle::SecondaryDark, mp_ready, false });
                buttons.push_back({ BtnId::MpRefreshServers, { 764, 166, 874, 202 }, L"Refresh",       L"", BtnStyle::SecondaryDark, true, false });
                bool has_sel = false;
                {
                    std::lock_guard<std::mutex> lk(state_mu);
                    has_sel = (selected_server >= 0 && selected_server < (int)live_servers.size());
                    static const BtnId kSrvIds[4] = { BtnId::MpSrvCard0, BtnId::MpSrvCard1, BtnId::MpSrvCard2, BtnId::MpSrvCard3 };
                    int start_idx = server_page * 4;
                    float sy = 216.0f;
                    for (int i = 0; i < 4; ++i) {
                        int idx = start_idx + i;
                        if (idx >= (int)live_servers.size()) break;
                        const auto& s = live_servers[idx];
                        bool is_ver = (s.trust != L"community");
                        std::wstring badge = is_ver ? L"[VERIFIED]" : L"[COMMUNITY BUILT]";
                        std::wstring sub = badge + L"  |  " + std::to_wstring(s.players) + L"/" + std::to_wstring(s.max_players)
                            + L" players  |  tunnel://" + s.room
                            + (s.mods_summary.empty() ? L"  |  Vanilla" : (L"  |  Mods: " + s.mods_summary));
                        buttons.push_back({ kSrvIds[i], { 264, sy, 996, sy + 72 }, s.server_name, sub, BtnStyle::PortCard, true, selected_server == idx, is_ver });
                        sy += 80.0f;
                    }
                    if (live_servers.size() > 4) {
                        buttons.push_back({ BtnId::MpSrvPrevPage, { 264, 540, 344, 566 }, L"< Prev", L"", BtnStyle::SecondaryDark, server_page > 0, false });
                        buttons.push_back({ BtnId::MpSrvNextPage, { 354, 540, 434, 566 }, L"Next >", L"", BtnStyle::SecondaryDark, (server_page + 1) * 4 < (int)live_servers.size(), false });
                    }
                }
                buttons.push_back({ BtnId::MpJoinSelected, { 882, 166, 996, 202 }, L"Join Selected", L"", BtnStyle::PrimaryAccent, mp_ready && has_sel, false });
            } else if (mp_view == 1) {
                // Easy Server Creator controls (Slots + 1-Click Mode Presets)
                buttons.push_back({ BtnId::HostMax8,  { 264, 250, 314, 282 }, L"8",  L"", BtnStyle::PillToggle, true, cfg.host_max_players == 8 });
                buttons.push_back({ BtnId::HostMax16, { 320, 250, 370, 282 }, L"16", L"", BtnStyle::PillToggle, true, cfg.host_max_players == 16 });
                buttons.push_back({ BtnId::HostMax32, { 376, 250, 426, 282 }, L"32", L"", BtnStyle::PillToggle, true, cfg.host_max_players == 32 });
                buttons.push_back({ BtnId::HostMax64, { 432, 250, 482, 282 }, L"64", L"", BtnStyle::PillToggle, true, cfg.host_max_players == 64 });

                buttons.push_back({ BtnId::HostModeFreeroam, { 504, 250, 616, 282 }, L"Freeroam",     L"", BtnStyle::PillToggle, true, cfg.host_mode == L"freeroam" });
                buttons.push_back({ BtnId::HostModeCops,     { 622, 250, 766, 282 }, L"Cops & Robbers", L"", BtnStyle::PillToggle, true, cfg.host_mode == L"cops-robbers" });
                buttons.push_back({ BtnId::HostModeRacing,   { 772, 250, 878, 282 }, L"Racing",       L"", BtnStyle::PillToggle, true, cfg.host_mode == L"racing" });
                buttons.push_back({ BtnId::HostModeRP,       { 884, 250, 996, 282 }, L"Roleplay",     L"", BtnStyle::PillToggle, true, cfg.host_mode == L"roleplay" });

                buttons.push_back({ BtnId::HostServer, { 264, 316, 584, 362 },
                    hosting ? L"Server Running (Live Tunnel Active)" : L"Create & Start Server (Tunnel)",
                    L"", BtnStyle::PrimaryAccent, server_ok && !hosting, hosting });
                buttons.push_back({ BtnId::Disconnect, { 596, 316, 764, 362 }, L"Stop Server", L"", BtnStyle::DangerSubtle, hosting, false });
                buttons.push_back({ BtnId::CopyTunnelCode, { 776, 316, 996, 362 }, L"Copy Tunnel Code", L"", BtnStyle::SecondaryDark, hosting && !read_active_tunnel_code().empty(), false });
            } else {
                // Server Mods manager
                bool has_mod_sel = false;
                bool has_pw = false;
                {
                    std::lock_guard<std::mutex> lk(state_mu);
                    has_mod_sel = (selected_srv_mod >= 0 && selected_srv_mod < (int)server_mods.size());
                    has_pw = !pw_mods.empty();
                    static const BtnId kModIds[4] = { BtnId::SrvModCard0, BtnId::SrvModCard1, BtnId::SrvModCard2, BtnId::SrvModCard3 };
                    float my = 216.0f;
                    for (int i = 0; i < (int)server_mods.size() && i < 4; ++i) {
                        const auto& m = server_mods[i];
                        std::wstring sub = (m.verified ? L"VERIFIED (PortWatch)  |  " : L"COMMUNITY BUILT  |  ") + m.filename;
                        buttons.push_back({ kModIds[i], { 264, my, 620, my + 70 }, m.display_name, sub, BtnStyle::PortCard, true, selected_srv_mod == i, m.verified });
                        my += 78.0f;
                    }
                }
                buttons.push_back({ BtnId::SrvModAddLocal, { 264, 166, 468, 200 }, L"+ Add Local Mod (.dll/.asi)", L"", BtnStyle::SecondaryDark, !busy.load(), false });
                buttons.push_back({ BtnId::SrvModRemove,   { 478, 166, 620, 200 }, L"Remove Mod",                L"", BtnStyle::DangerSubtle, has_mod_sel && !busy.load(), false });
                buttons.push_back({ BtnId::PwModRefresh,   { 636, 166, 818, 200 }, L"Refresh PortWatch",         L"", BtnStyle::SecondaryDark, !busy.load(), false });
                buttons.push_back({ BtnId::SrvModOpenDir,  { 828, 166, 996, 200 }, L"Open Mods Folder",          L"", BtnStyle::SecondaryDark, true, false });

                buttons.push_back({ BtnId::PwModPrev,    { 654, 434, 738, 466 }, L"< Prev", L"", BtnStyle::SecondaryDark, has_pw && !busy.load(), false });
                buttons.push_back({ BtnId::PwModNext,    { 746, 434, 830, 466 }, L"Next >", L"", BtnStyle::SecondaryDark, has_pw && !busy.load(), false });
                buttons.push_back({ BtnId::PwModInstall, { 654, 476, 978, 514 }, busy.load() ? L"Downloading & Verifying..." : L"Install Verified Mod (SHA-256)", L"", BtnStyle::PrimaryAccent, has_pw && !busy.load(), false });
            }
        } else if (active_tab == Tab::AmericasM) {
            update_americasm_view();
            buttons.push_back({ BtnId::AmRefresh, { 636, 142, 806, 178 }, i18n.tr("am_refresh"), L"", BtnStyle::SecondaryDark, !am_loading, false });
            if (am_installed) {
                buttons.push_back({ BtnId::AmJoin, { 816, 142, 996, 178 }, i18n.tr("am_join"), L"", BtnStyle::PrimaryAccent, selected_americasm_server() != nullptr, false });
            } else {
                buttons.push_back({ BtnId::AmGet, { 816, 142, 996, 178 }, tr_sentence("am_get"), L"", BtnStyle::PrimaryAccent, true, false });
            }
            static const BtnId kAmIds[4] = { BtnId::AmCard0, BtnId::AmCard1, BtnId::AmCard2, BtnId::AmCard3 };
            float ay = 190.0f;
            for (int i = 0; i < 4 && am_page * 4 + i < (int)am_shown.size(); ++i) {
                const auto& s = am_list.servers[am_shown[am_page * 4 + i]];
                std::wstring sub = americasm_players(s) + (s.tags.empty() ? L"" : L"  |  " + s.tags);
                buttons.push_back({ kAmIds[i], { 264, ay, 620, ay + 72 }, fit_line(s.name, tf_h2, 262), fit_line(sub, tf_muted, 326),
                    BtnStyle::PortCard, true, s.id == am_selected, !s.full() && !s.whitelisted });
                ay += 80.0f;
            }
            if (am_shown.size() > 4) {
                buttons.push_back({ BtnId::AmPrevPage, { 264, 514, 344, 544 }, L"<", L"", BtnStyle::SecondaryDark, am_page > 0, false });
                buttons.push_back({ BtnId::AmNextPage, { 540, 514, 620, 544 }, L">", L"", BtnStyle::SecondaryDark, (am_page + 1) * 4 < (int)am_shown.size(), false });
            }
        } else if (active_tab == Tab::Settings) {
            // Row 1: Resolution pills (incl. 3440x1440 Ultrawide)
            buttons.push_back({ BtnId::Res900p,      { 264, 152, 344, 184 }, L"1600x900",  L"", BtnStyle::PillToggle, true, cfg.resolution == L"1600x900" });
            buttons.push_back({ BtnId::Res1080p,     { 350, 152, 434, 184 }, L"1920x1080", L"", BtnStyle::PillToggle, true, cfg.resolution == L"1920x1080" });
            buttons.push_back({ BtnId::Res1440p,     { 440, 152, 524, 184 }, L"2560x1440", L"", BtnStyle::PillToggle, true, cfg.resolution == L"2560x1440" });
            buttons.push_back({ BtnId::ResUltrawide, { 530, 152, 616, 184 }, L"3440x1440", L"", BtnStyle::PillToggle, true, cfg.resolution == L"3440x1440" });
            // Target Console pills (Xbox Series S | Xbox Series X | PS5 Pro)
            buttons.push_back({ BtnId::TargetSeriesS, { 646, 152, 758, 184 }, L"Series S", L"", BtnStyle::PillToggle, true, cfg.console_target == L"series-s" });
            buttons.push_back({ BtnId::TargetSeriesX, { 764, 152, 876, 184 }, L"Series X", L"", BtnStyle::PillToggle, true, cfg.console_target == L"series-x" });
            buttons.push_back({ BtnId::TargetPs5Pro,  { 882, 152, 996, 184 }, L"PS5 Pro",  L"", BtnStyle::PillToggle, true, cfg.console_target == L"ps5-pro" });
            // Row 2: Mode pills + FPS Cap + FrameGen + HUD toggles
            buttons.push_back({ BtnId::ModePerf,    { 264, 224, 360, 256 }, L"Performance", L"", BtnStyle::PillToggle, true, cfg.perf_mode == L"Performance" });
            buttons.push_back({ BtnId::ModeQuality, { 366, 224, 442, 256 }, L"Quality",     L"", BtnStyle::PillToggle, true, cfg.perf_mode == L"Quality" });
            buttons.push_back({ BtnId::ModeSafe,    { 448, 224, 506, 256 }, L"Safe",        L"", BtnStyle::PillToggle, true, cfg.perf_mode == L"Safe" });
            std::wstring fps_lbl = (cfg.fps_cap == 0) ? L"FPS: Max" : (L"FPS: " + std::to_wstring(cfg.fps_cap));
            buttons.push_back({ BtnId::CycleFpsCap, { 514, 224, 616, 256 }, fps_lbl,        L"", BtnStyle::PillToggle, true, cfg.fps_cap != 60 });
            buttons.push_back({ BtnId::ToggleFrameGen, { 646, 224, 814, 256 }, cfg.frame_gen ? L"FSR 3 FrameGen: ON" : L"FSR 3 FrameGen: OFF", L"", BtnStyle::PillToggle, true, cfg.frame_gen });
            buttons.push_back({ BtnId::ToggleHud,      { 822, 224, 996, 256 }, cfg.show_hud  ? L"F3 Perf HUD: ON"    : L"F3 Perf HUD: OFF",    L"", BtnStyle::PillToggle, true, cfg.show_hud });
            // Row 3: Game, Cache & 1m Auto-Screenshot toggles + Warm Shaders button
            buttons.push_back({ BtnId::ToggleSkipIntro,      { 264, 330, 440, 366 }, cfg.skip_intro      ? L"Skip Intro: ON"      : L"Skip Intro: OFF",      L"", BtnStyle::PillToggle, true, cfg.skip_intro });
            buttons.push_back({ BtnId::ToggleAutoWarm,       { 449, 330, 625, 366 }, cfg.auto_warm       ? L"Auto-Warm: ON"       : L"Auto-Warm: OFF",       L"", BtnStyle::PillToggle, true, cfg.auto_warm });
            buttons.push_back({ BtnId::ToggleAutoScreenshot, { 634, 330, 822, 366 }, cfg.auto_screenshot ? L"1m Screenshots: ON"  : L"1m Screenshots: OFF",  L"", BtnStyle::PillToggle, true, cfg.auto_screenshot });
            buttons.push_back({ BtnId::WarmShaders,          { 831, 330, 996, 366 }, L"Warm Shaders", L"", BtnStyle::SecondaryDark, ready, false });
            // Bottom-Left of Settings: Language Selector (supports 10 built-ins + any locales/*.json)
            buttons.push_back({ BtnId::LangPrev, { 264, 536, 308, 566 }, L"<", L"", BtnStyle::SecondaryDark, true, false });
            buttons.push_back({ BtnId::LangNext, { 558, 536, 602, 566 }, L">", L"", BtnStyle::SecondaryDark, true, false });
            // Bottom-Right of Settings: Logo Position (cannot be turned off)
            buttons.push_back({ BtnId::LogoTopRight,    { 646, 536, 730, 566 }, L"Top-R",    L"", BtnStyle::PillToggle, true, cfg.logo_position == L"top-right" });
            buttons.push_back({ BtnId::LogoBottomRight, { 736, 536, 820, 566 }, L"Bot-R",    L"", BtnStyle::PillToggle, true, cfg.logo_position == L"bottom-right" });
            buttons.push_back({ BtnId::LogoTopLeft,     { 826, 536, 908, 566 }, L"Top-L",    L"", BtnStyle::PillToggle, true, cfg.logo_position == L"top-left" });
            buttons.push_back({ BtnId::LogoBottomLeft,  { 914, 536, 996, 566 }, L"Bot-L",    L"", BtnStyle::PillToggle, true, cfg.logo_position == L"bottom-left" });
        } else if (active_tab == Tab::Profiles) {
            float py = 138.0f;
            BtnId pids[3] = { BtnId::Profile0, BtnId::Profile1, BtnId::Profile2 };
            for (int i = 0; i < (int)cfg.profiles.size() && i < 3; ++i) {
                const auto& p = cfg.profiles[i];
                std::wstring sub = p.resolution + L"  |  " + p.perf_mode + L"  |  " +
                                   (p.auto_connect ? (L"Auto-Join " + p.server_addr) : L"Offline Singleplayer");
                buttons.push_back({ pids[i], { 264, py, 996, py + 94 }, p.name, sub, BtnStyle::ProfileCard, true, cfg.active_profile == i });
                py += 110.0f;
            }
        } else if (active_tab == Tab::Saves) {
            // Action toolbar at top
            buttons.push_back({ BtnId::SaveImport,     { 264, 126, 404, 162 }, L"Import Save",    L"", BtnStyle::PrimaryAccent, true, false });
            buttons.push_back({ BtnId::SaveExport,     { 414, 126, 548, 162 }, L"Export Save",    L"", BtnStyle::SecondaryDark, !save_files.empty(), false });
            buttons.push_back({ BtnId::SaveBackupAll,  { 558, 126, 714, 162 }, L"Backup All ZIP", L"", BtnStyle::SecondaryDark, !save_files.empty(), false });
            buttons.push_back({ BtnId::SaveOpenFolder, { 724, 126, 874, 162 }, L"Open Folder",    L"", BtnStyle::SecondaryDark, true, false });
            buttons.push_back({ BtnId::SaveRefresh,    { 884, 126, 996, 162 }, L"Refresh",        L"", BtnStyle::SecondaryDark, true, false });

            // Left column: up to 4 clickable save cards per page
            BtnId sids[4] = { BtnId::SaveSlot0, BtnId::SaveSlot1, BtnId::SaveSlot2, BtnId::SaveSlot3 };
            int start_idx = save_page * 4;
            float sy = 182.0f;
            for (int i = 0; i < 4; ++i) {
                int idx = start_idx + i;
                if (idx >= (int)save_files.size()) break;
                const auto& sf = save_files[idx];
                wchar_t ssub[128];
                swprintf_s(ssub, L"%s  |  %llu KB  |  %s", sf.category.c_str(), (unsigned long long)((sf.size_bytes + 1023) / 1024), sf.modified_str.c_str());
                buttons.push_back({ sids[i], { 264, sy, 618, sy + 72 }, sf.name, ssub, BtnStyle::ProfileCard, true, selected_save == idx });
                sy += 82.0f;
            }
            if (save_files.size() > 4) {
                buttons.push_back({ BtnId::SavePrevPage, { 264, 514, 344, 544 }, L"< Prev", L"", BtnStyle::SecondaryDark, save_page > 0, false });
                buttons.push_back({ BtnId::SaveNextPage, { 538, 514, 618, 544 }, L"Next >", L"", BtnStyle::SecondaryDark, (save_page + 1) * 4 < (int)save_files.size(), false });
            }
        } else if (active_tab == Tab::Install) {
            buttons.push_back({ BtnId::BrowseFolder,   { 766, 130, 878, 166 }, i18n.tr("btn_browse"), L"", BtnStyle::SecondaryDark, !busy.load(), false });
            buttons.push_back({ BtnId::Reverify,       { 888, 130, 996, 166 }, i18n.tr("btn_verify"), L"", BtnStyle::SecondaryDark, !busy.load(), false });
            buttons.push_back({ BtnId::DownloadUpdate, { 810, 478, 996, 518 }, busy.load() ? i18n.tr("btn_downloading") : (verify.ready_to_play ? i18n.tr("btn_update_now") : i18n.tr("btn_install_sync")), L"", BtnStyle::PrimaryAccent, !busy.load(), false });
            if (is_custom_manifest_url(live_manifest_url())) {
                buttons.push_back({ BtnId::ResetOfficialNode, { 684, 452, 798, 472 }, L"Reset Official >", L"", BtnStyle::TextLink, true, false });
            }
        }
    }

    void refresh_verification() {
        verify = verify_installation(cfg.game_dir);
        available_ports = scan_available_ports(cfg, verify);
        cache_stats = scan_cache_stats(cfg.game_dir);
        last_run = read_last_run_info(cfg.game_dir);
        if (!show_session_summary) {
            load_recent_sessions(cfg.game_dir, cfg.installed_version, cfg.resolution, gpu_label, curr_session, prev_session);
        }
        rebuild_buttons();
        InvalidateRect(hwnd, nullptr, FALSE);
    }

    void start_port_install_worker() {
        const PortStatus* sel = active_port_status();
        if (!sel || sel->spec.built_in || sel->spec.is_custom) return;
        if (busy.exchange(true)) return;
        PortSpec spec = sel->spec;
        fs::path gdir = cfg.game_dir;
        progress.store(0.05f);
        rebuild_buttons();
        InvalidateRect(hwnd, nullptr, FALSE);

        std::thread([this, spec, gdir]() {
            fs::path installed_dir;
            std::wstring err;
            bool ok = auto_install_port(
                spec,
                gdir,
                [this](const std::wstring& l) { add_log(l); },
                [this](float p) {
                    progress.store(p);
                    if (hwnd) PostMessageW(hwnd, WM_APP_REFRESH, 0, 0);
                },
                installed_dir,
                err
            );
            if (ok) {
                std::lock_guard<std::mutex> lk(state_mu);
                set_configured_port_path(cfg, spec.id, installed_dir.wstring());
                save_launcher_config(cfg);
            } else {
                add_log(L"[PORT INSTALL] " + err);
            }
            busy.store(false);
            progress.store(0.0f);
            if (hwnd) PostMessageW(hwnd, WM_APP_REFRESH, 1, 0);
        }).detach();
    }

    void pick_port_folder() {
        const PortStatus* sel = active_port_status();
        if (!sel || sel->spec.built_in) return;
        std::wstring pid = sel->spec.id;
        std::wstring pname = sel->spec.name;
        IFileOpenDialog* dlg = nullptr;
        if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&dlg)))) {
            DWORD opts = 0;
            dlg->GetOptions(&opts);
            dlg->SetOptions(opts | FOS_PICKFOLDERS | FOS_PATHMUSTEXIST);
            std::wstring title = L"Select " + pname + L" installation folder";
            dlg->SetTitle(title.c_str());
            if (SUCCEEDED(dlg->Show(hwnd))) {
                IShellItem* item = nullptr;
                if (SUCCEEDED(dlg->GetResult(&item))) {
                    PWSTR path = nullptr;
                    if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
                        set_configured_port_path(cfg, pid, path);
                        CoTaskMemFree(path);
                        save_launcher_config(cfg);
                        add_log(pname + L" folder set to: " + get_configured_port_path(cfg, pid));
                        refresh_verification();
                    }
                    item->Release();
                }
            }
            dlg->Release();
        }
    }

    void pick_port_file() {
        const PortStatus* sel = active_port_status();
        if (!sel || sel->spec.built_in) return;
        std::wstring pid = sel->spec.id;
        std::wstring pname = sel->spec.name;
        IFileOpenDialog* dlg = nullptr;
        if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&dlg)))) {
            COMDLG_FILTERSPEC filters[2] = {
                { L"Port Executables & Scripts (*.exe;*.cmd;*.bat)", L"*.exe;*.cmd;*.bat" },
                { L"All Files (*.*)", L"*.*" }
            };
            dlg->SetFileTypes(2, filters);
            std::wstring title = L"Select " + pname + L" executable or launch script";
            dlg->SetTitle(title.c_str());
            if (SUCCEEDED(dlg->Show(hwnd))) {
                IShellItem* item = nullptr;
                if (SUCCEEDED(dlg->GetResult(&item))) {
                    PWSTR path = nullptr;
                    if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
                        set_configured_port_path(cfg, pid, path);
                        CoTaskMemFree(path);
                        save_launcher_config(cfg);
                        add_log(pname + L" executable set to: " + get_configured_port_path(cfg, pid));
                        refresh_verification();
                    }
                    item->Release();
                }
            }
            dlg->Release();
        }
    }

    void launch_active_port(bool auto_mp) {
        std::wstring msg;
        const PortStatus* sel = active_port_status();
        if (!sel || sel->spec.built_in) {
            if (auto_mp && !discord_verified.load()) {
                add_log(L"Online Multiplayer requires a linked Verified Discord Account! Click Connect Discord.");
                switch_tab(Tab::Multiplayer);
                return;
            }
            write_multiplayer_toml(cfg.game_dir, cfg.server_addr, cfg.player_name, cfg.auth_token, auto_mp);
            procs.launch_game(cfg.game_dir, cfg, msg);
            add_log(msg);
            return;
        }
        launch_external_port(*sel, cfg, msg);
        add_log(msg);
    }

    void pick_folder() {
        IFileOpenDialog* dlg = nullptr;
        if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&dlg)))) {
            DWORD opts = 0;
            dlg->GetOptions(&opts);
            dlg->SetOptions(opts | FOS_PICKFOLDERS | FOS_PATHMUSTEXIST);
            dlg->SetTitle(L"Select your Audacity6 target folder");
            if (SUCCEEDED(dlg->Show(hwnd))) {
                IShellItem* item = nullptr;
                if (SUCCEEDED(dlg->GetResult(&item))) {
                    PWSTR path = nullptr;
                    if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
                        cfg.game_dir = path;
                        CoTaskMemFree(path);
                        sync_config_from_ui();
                        add_log(L"Directory set to: " + cfg.game_dir);
                        refresh_verification();
                    }
                    item->Release();
                }
            }
            dlg->Release();
        }
    }

    void start_download_worker() {
        sync_config_from_ui();
        if (cfg.game_dir.empty()) { add_log(L"Select a target folder before downloading."); return; }
        if (cfg.manifest_url.empty()) { add_log(L"Enter a manifest URL (e.g. https://pastebin.com/raw/...) first."); return; }
        if (busy.exchange(true)) return;
        progress.store(0.08f);
        rebuild_buttons();
        InvalidateRect(hwnd, nullptr, FALSE);

        std::wstring url = cfg.manifest_url;
        fs::path target_dir = cfg.game_dir;

        std::thread([this, url, target_dir]() {
            std::string body, err;
            add_log(L"Fetching manifest: " + url);
            if (!http_get_string(url, body, err)) {
                add_log(L"Manifest error: " + utf8_to_wide(err));
                busy.store(false);
                progress.store(0.0f);
                PostMessageW(hwnd, WM_APP_REFRESH, 1, 0);
                return;
            }
            ManifestInfo m = parse_manifest_json(body);
            add_log(L"Manifest loaded (version " + utf8_to_wide(m.version.empty() ? "latest" : m.version) + L").");

            bool ok = false;
            bool has_torrent = !m.magnet.empty() || !m.torrent_url.empty();
            bool has_aria2 = !find_aria2c().empty();
            // Prefer in-app aria2c BitTorrent if aria2c.exe is present (or if no zip_url fallback exists).
            // Otherwise use built-in HTTPS zip_url download so 100% of users get automatic in-app install!
            if (has_torrent && (has_aria2 || m.zip_url.empty())) {
                std::wstring t = !m.magnet.empty() ? utf8_to_wide(m.magnet) : utf8_to_wide(m.torrent_url);
                progress.store(0.35f);
                ok = download_via_torrent(t, target_dir, [this](const std::wstring& l) { add_log(l); }, err);
                if (ok) {
                    progress.store(0.85f);
                    ok = install_downloaded_bundle(target_dir, [this](const std::wstring& l) { add_log(l); }, err);
                    if (!ok) add_log(L"Install/unpack failed: " + utf8_to_wide(err));
                } else {
                    add_log(L"Torrent failed: " + utf8_to_wide(err));
                }
            }
            if (!ok && !m.zip_url.empty()) {
                fs::path tmp_zip = target_dir / L"_audacity_update.zip";
                add_log(L"Downloading bundle via HTTPS...");
                ok = http_download_file(utf8_to_wide(m.zip_url), tmp_zip, [this](float p) {
                    progress.store(0.1f + p * 0.72f);
                    PostMessageW(hwnd, WM_APP_REFRESH, 0, 0);
                }, err);
                if (ok) {
                    add_log(L"Unpacking archive...");
                    progress.store(0.90f);
                    ok = unpack_archive(tmp_zip, target_dir, err);
                    std::error_code ec;
                    fs::remove(tmp_zip, ec);
                    if (ok) ok = install_downloaded_bundle(target_dir, [this](const std::wstring& l) { add_log(l); }, err);
                    if (!ok) add_log(L"Unpack failed: " + utf8_to_wide(err));
                } else {
                    add_log(L"Download failed: " + utf8_to_wide(err));
                }
            }
            if (ok) {
                progress.store(1.0f);
                if (!m.version.empty()) {
                    std::lock_guard<std::mutex> lk(state_mu);
                    cfg.installed_version = utf8_to_wide(m.version);
                    if (!m.default_server.empty() && cfg.server_addr == L"127.0.0.1:30120") {
                        cfg.server_addr = utf8_to_wide(m.default_server);
                    }
                    save_launcher_config(cfg);
                }
                update_available.store(false);
                add_log(L"Install / Update complete (v" + utf8_to_wide(m.version.empty() ? "latest" : m.version) + L"). Re-verifying files...");
            } else if (m.magnet.empty() && m.torrent_url.empty() && m.zip_url.empty()) {
                add_log(L"Manifest contains no magnet, torrent_url, or zip_url.");
            }
            busy.store(false);
            PostMessageW(hwnd, WM_APP_REFRESH, 1, 0);
        }).detach();
    }

    void switch_tab(Tab t) {
        if (active_tab == t) return;
        sync_config_from_ui();
        active_tab = t;
        sync_tab_controls();
        rebuild_buttons();
        InvalidateRect(hwnd, nullptr, FALSE);
    }

    void select_profile(int idx) {
        if (idx < 0 || idx >= (int)cfg.profiles.size()) return;
        cfg.active_profile = idx;
        const auto& p = cfg.profiles[idx];
        cfg.perf_mode = p.perf_mode;
        cfg.resolution = p.resolution;
        save_launcher_config(cfg);
        add_log(L"Switched active profile to: " + p.name);
        rebuild_buttons();
        InvalidateRect(hwnd, nullptr, FALSE);
    }

    void start_discord_oauth() {
        if (auth_polling.exchange(true)) return;
        std::wstring api = cfg.auth_api_url;
        while (!api.empty() && api.back() == L'/') api.pop_back();
        if (api.empty()) {
            add_log(L"No auth_api_url configured in audacity_launcher.json.");
            auth_polling.store(false);
            return;
        }
        rebuild_buttons();
        InvalidateRect(hwnd, nullptr, FALSE);
        add_log(L"Starting Discord OAuth2 login...");

        std::thread([this, api]() {
            std::string start_body, err;
            if (!http_post_string(api + L"/api/auth/start", start_body, err)) {
                add_log(L"Discord Auth backend unreachable: " + utf8_to_wide(err));
                auth_polling.store(false);
                PostMessageW(hwnd, WM_APP_REFRESH, 1, 0);
                return;
            }
            std::string sid = json_get_string(start_body, "session_id");
            std::string login_url = json_get_string(start_body, "login_url");
            if (sid.empty() || login_url.empty()) {
                add_log(L"Auth backend returned invalid OAuth2 session.");
                auth_polling.store(false);
                PostMessageW(hwnd, WM_APP_REFRESH, 1, 0);
                return;
            }

            std::wstring wurl = utf8_to_wide(login_url);
            ShellExecuteW(nullptr, L"open", wurl.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            add_log(L"Browser opened — complete Discord login to link your Verified Account.");

            std::wstring poll_url = api + L"/api/auth/poll?session=" + utf8_to_wide(sid);
            for (int attempt = 0; attempt < 60; ++attempt) {
                Sleep(2000);
                std::string pbody, perr;
                if (!http_get_string(poll_url, pbody, perr)) continue;
                std::string st = json_get_string(pbody, "status");
                if (st == "pending") continue;
                if (st == "verified") {
                    std::wstring did = utf8_to_wide(json_get_string(pbody, "discord_id"));
                    std::wstring uname = utf8_to_wide(json_get_string(pbody, "username"));
                    std::wstring tok = utf8_to_wide(json_get_string(pbody, "auth_token"));
                    {
                        std::lock_guard<std::mutex> lk(state_mu);
                        cfg.discord_id = did;
                        cfg.discord_username = uname;
                        if (!uname.empty()) cfg.player_name = uname;
                        cfg.auth_token = tok;
                        save_launcher_config(cfg);
                    }
                    discord_verified.store(true);
                    SetWindowTextW(edit_name, cfg.player_name.c_str());
                    add_log(L"Discord Linked & Verified: " + uname + L" (ID: " + did + L")!");
                } else if (st == "not_verified") {
                    add_log(L"Discord account not verified yet! Run /verify with gameplay media in Discord first.");
                } else {
                    add_log(L"Discord login cancelled or expired.");
                }
                break;
            }
            auth_polling.store(false);
            PostMessageW(hwnd, WM_APP_REFRESH, 1, 0);
        }).detach();
    }

    void handle_click(BtnId id) {
        sync_config_from_ui();
        std::wstring msg;
        switch (id) {
            case BtnId::TabPlay:        switch_tab(Tab::Play); break;
            case BtnId::TabPorts:
                available_ports = scan_available_ports(cfg, verify);
                switch_tab(Tab::Ports);
                break;
            case BtnId::TabMultiplayer:
                {
                    auto mods = scan_and_verify_server_mods(cfg.game_dir);
                    std::lock_guard<std::mutex> lk(state_mu);
                    server_mods = std::move(mods);
                }
                switch_tab(Tab::Multiplayer);
                refresh_live_servers_async();
                break;
            case BtnId::TabAmericasM:
                // The list is asked for only here and on Refresh; one younger than a minute is shown again.
                if (am_list.state != AmericasmState::Ok || GetTickCount64() - am_list.fetched_at > 60000) refresh_americasm_async();
                switch_tab(Tab::AmericasM);
                break;
            case BtnId::AmRefresh:
                refresh_americasm_async();
                rebuild_buttons();
                InvalidateRect(hwnd, nullptr, FALSE);
                break;
            case BtnId::AmCard0: case BtnId::AmCard1: case BtnId::AmCard2: case BtnId::AmCard3: {
                size_t idx = (size_t)am_page * 4 + ((int)id - (int)BtnId::AmCard0);
                if (idx < am_shown.size()) am_selected = am_list.servers[am_shown[idx]].id;
                rebuild_buttons();
                InvalidateRect(hwnd, nullptr, FALSE);
                break;
            }
            case BtnId::AmPrevPage: case BtnId::AmNextPage:
                am_page += id == BtnId::AmNextPage ? 1 : -1;
                rebuild_buttons();
                InvalidateRect(hwnd, nullptr, FALSE);
                break;
            case BtnId::AmJoin: join_americasm_server(); break;
            case BtnId::AmGet:  ShellExecuteW(nullptr, L"open", AMERICASM_SITE, nullptr, nullptr, SW_SHOWNORMAL); break;
            case BtnId::MpSubBrowser:
                mp_view = 0;
                sync_tab_controls();
                rebuild_buttons();
                refresh_live_servers_async();
                break;
            case BtnId::MpSubHost:
                mp_view = 1;
                {
                    auto mods = scan_and_verify_server_mods(cfg.game_dir);
                    std::lock_guard<std::mutex> lk(state_mu);
                    server_mods = std::move(mods);
                }
                sync_tab_controls();
                rebuild_buttons();
                InvalidateRect(hwnd, nullptr, FALSE);
                break;
            case BtnId::MpSubMods:
                mp_view = 2;
                {
                    auto mods = scan_and_verify_server_mods(cfg.game_dir);
                    std::lock_guard<std::mutex> lk(state_mu);
                    server_mods = std::move(mods);
                }
                sync_tab_controls();
                rebuild_buttons();
                if (pw_mods.empty()) refresh_portwatch_mods_async();
                InvalidateRect(hwnd, nullptr, FALSE);
                break;
            case BtnId::MpRefreshServers:
                refresh_live_servers_async();
                break;
            case BtnId::MpSrvCard0: case BtnId::MpSrvCard1: case BtnId::MpSrvCard2: case BtnId::MpSrvCard3:
                selected_server = server_page * 4 + ((int)id - (int)BtnId::MpSrvCard0);
                rebuild_buttons();
                InvalidateRect(hwnd, nullptr, FALSE);
                break;
            case BtnId::MpSrvPrevPage:
                if (server_page > 0) --server_page;
                rebuild_buttons();
                InvalidateRect(hwnd, nullptr, FALSE);
                break;
            case BtnId::MpSrvNextPage:
                if ((server_page + 1) * 4 < (int)live_servers.size()) ++server_page;
                rebuild_buttons();
                InvalidateRect(hwnd, nullptr, FALSE);
                break;
            case BtnId::MpJoinSelected: {
                LiveServerEntry chosen;
                bool has_chosen = false;
                {
                    std::lock_guard<std::mutex> lk(state_mu);
                    if (selected_server >= 0 && selected_server < (int)live_servers.size()) {
                        chosen = live_servers[selected_server];
                        has_chosen = true;
                    }
                }
                if (has_chosen && !chosen.room.empty()) {
                    std::wstring target_addr = L"tunnel://" + chosen.room;
                    cfg.server_addr = target_addr;
                    if (edit_server) SetWindowTextW(edit_server, target_addr.c_str());
                    save_launcher_config(cfg);
                    // Auto-download missing PortWatch SHA-256 verified mods if joining a VERIFIED server
                    if (chosen.trust == L"verified" && !chosen.mods_summary.empty()) {
                        int synced = auto_sync_verified_server_mods(chosen, cfg.game_dir, [&](const std::wstring& l) {
                            add_log(l);
                        });
                        if (synced > 0) {
                            add_log(L"Auto-installed " + std::to_wstring(synced) + L" verified server mod(s).");
                        }
                    }
                    write_multiplayer_toml(cfg.game_dir, cfg.server_addr, cfg.player_name, cfg.auth_token, true);
                    add_log(L"Joining '" + chosen.server_name + L"' (" + target_addr + L")...");
                    procs.launch_game(cfg.game_dir, cfg, msg);
                    add_log(msg);
                }
                break;
            }
            case BtnId::HostMax8:  cfg.host_max_players = 8;  save_launcher_config(cfg); rebuild_buttons(); InvalidateRect(hwnd, nullptr, FALSE); break;
            case BtnId::HostMax16: cfg.host_max_players = 16; save_launcher_config(cfg); rebuild_buttons(); InvalidateRect(hwnd, nullptr, FALSE); break;
            case BtnId::HostMax32: cfg.host_max_players = 32; save_launcher_config(cfg); rebuild_buttons(); InvalidateRect(hwnd, nullptr, FALSE); break;
            case BtnId::HostMax64: cfg.host_max_players = 64; save_launcher_config(cfg); rebuild_buttons(); InvalidateRect(hwnd, nullptr, FALSE); break;
            case BtnId::HostModeFreeroam: cfg.host_mode = L"freeroam";     save_launcher_config(cfg); rebuild_buttons(); InvalidateRect(hwnd, nullptr, FALSE); break;
            case BtnId::HostModeCops:     cfg.host_mode = L"cops-robbers"; save_launcher_config(cfg); rebuild_buttons(); InvalidateRect(hwnd, nullptr, FALSE); break;
            case BtnId::HostModeRacing:   cfg.host_mode = L"racing";       save_launcher_config(cfg); rebuild_buttons(); InvalidateRect(hwnd, nullptr, FALSE); break;
            case BtnId::HostModeRP:       cfg.host_mode = L"roleplay";     save_launcher_config(cfg); rebuild_buttons(); InvalidateRect(hwnd, nullptr, FALSE); break;
            case BtnId::SrvModCard0: case BtnId::SrvModCard1: case BtnId::SrvModCard2: case BtnId::SrvModCard3:
                selected_srv_mod = (int)id - (int)BtnId::SrvModCard0;
                rebuild_buttons();
                InvalidateRect(hwnd, nullptr, FALSE);
                break;
            case BtnId::SrvModAddLocal: {
                IFileOpenDialog* dlg = nullptr;
                if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&dlg)))) {
                    COMDLG_FILTERSPEC filters[1] = { { L"Server Mods (*.dll;*.asi)", L"*.dll;*.asi" } };
                    dlg->SetFileTypes(1, filters);
                    dlg->SetTitle(L"Add Local Community Mod (.dll / .asi)");
                    if (SUCCEEDED(dlg->Show(hwnd))) {
                        IShellItem* item = nullptr;
                        if (SUCCEEDED(dlg->GetResult(&item))) {
                            PWSTR path = nullptr;
                            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
                                std::wstring mmsg;
                                install_local_server_mod(fs::path(path), cfg.game_dir, mmsg);
                                add_log(mmsg);
                                CoTaskMemFree(path);
                                auto mods = scan_and_verify_server_mods(cfg.game_dir);
                                {
                                    std::lock_guard<std::mutex> lk(state_mu);
                                    server_mods = std::move(mods);
                                }
                                rebuild_buttons();
                                InvalidateRect(hwnd, nullptr, FALSE);
                            }
                            item->Release();
                        }
                    }
                    dlg->Release();
                }
                break;
            }
            case BtnId::SrvModRemove: {
                std::wstring fn;
                {
                    std::lock_guard<std::mutex> lk(state_mu);
                    if (selected_srv_mod >= 0 && selected_srv_mod < (int)server_mods.size()) {
                        fn = server_mods[selected_srv_mod].filename;
                    }
                }
                if (!fn.empty()) {
                    std::error_code ec;
                    fs::remove(server_mods_dir(cfg.game_dir) / fn, ec);
                    add_log(L"Removed server mod: " + fn);
                    auto mods = scan_and_verify_server_mods(cfg.game_dir);
                    {
                        std::lock_guard<std::mutex> lk(state_mu);
                        server_mods = std::move(mods);
                        if (selected_srv_mod >= (int)server_mods.size()) selected_srv_mod = 0;
                    }
                    rebuild_buttons();
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                break;
            }
            case BtnId::SrvModOpenDir: {
                fs::path d = server_mods_dir(cfg.game_dir);
                std::error_code ec;
                fs::create_directories(d, ec);
                ShellExecuteW(nullptr, L"open", d.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                break;
            }
            case BtnId::PwModPrev: {
                std::lock_guard<std::mutex> lk(state_mu);
                if (!pw_mods.empty()) selected_pw_mod = (selected_pw_mod - 1 + (int)pw_mods.size()) % (int)pw_mods.size();
                InvalidateRect(hwnd, nullptr, FALSE);
                break;
            }
            case BtnId::PwModNext: {
                std::lock_guard<std::mutex> lk(state_mu);
                if (!pw_mods.empty()) selected_pw_mod = (selected_pw_mod + 1) % (int)pw_mods.size();
                InvalidateRect(hwnd, nullptr, FALSE);
                break;
            }
            case BtnId::PwModRefresh:
                refresh_portwatch_mods_async();
                break;
            case BtnId::PwModInstall:
                install_selected_pw_mod_async();
                break;
            case BtnId::TabSettings:    switch_tab(Tab::Settings); break;
            case BtnId::TabProfiles:    switch_tab(Tab::Profiles); break;
            case BtnId::TabSaves:
                save_files = scan_save_files();
                if (selected_save >= (int)save_files.size()) selected_save = 0;
                switch_tab(Tab::Saves);
                break;
            case BtnId::TabInstall:     switch_tab(Tab::Install); break;
            case BtnId::TabLogs:        switch_tab(Tab::Logs); break;
            case BtnId::LinkProfiles:   switch_tab(Tab::Profiles); break;
            case BtnId::LinkSettings:   switch_tab(Tab::Settings); break;
            case BtnId::LinkInstall:    switch_tab(Tab::Install); break;
            case BtnId::LinkPorts:
                available_ports = scan_available_ports(cfg, verify);
                switch_tab(Tab::Ports);
                break;
            case BtnId::PortCard0: case BtnId::PortCard1: case BtnId::PortCard2:
            case BtnId::PortCard3: case BtnId::PortCard4: case BtnId::PortCard5:
            case BtnId::PortCard6: case BtnId::PortCard7: case BtnId::PortCard8: {
                int idx = (int)id - (int)BtnId::PortCard0;
                if (idx >= 0 && idx < (int)available_ports.size()) {
                    cfg.active_port = available_ports[idx].spec.id;
                    save_launcher_config(cfg);
                    add_log(L"Selected port: " + available_ports[idx].spec.name);
                    rebuild_buttons();
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                break;
            }
            case BtnId::PortAutoDetect: {
                available_ports = scan_available_ports(cfg, verify);
                int found = 0;
                for (const auto& p : available_ports) if (p.installed) ++found;
                add_log(L"Port scan complete: " + std::to_wstring(found) + L" / " + std::to_wstring(available_ports.size()) + L" ports ready.");
                rebuild_buttons();
                InvalidateRect(hwnd, nullptr, FALSE);
                break;
            }
            case BtnId::PortAutoInstall:
                start_port_install_worker();
                break;
            case BtnId::PortSyncModApi: {
                const PortStatus* sel = active_port_status();
                if (sel && sel->installed && !sel->detected_dir.empty()) {
                    std::wstring smsg;
                    sync_mod_api_to_port(cfg.game_dir, fs::path(sel->detected_dir), [this](const std::wstring& l) { add_log(l); }, smsg);
                    refresh_verification();
                }
                break;
            }
            case BtnId::PortBrowseFolder: pick_port_folder(); break;
            case BtnId::PortBrowseFile:   pick_port_file(); break;
            case BtnId::PortOpenRepo: {
                const PortStatus* sel = active_port_status();
                if (sel && !sel->spec.repo_url.empty()) {
                    ShellExecuteW(nullptr, L"open", sel->spec.repo_url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                    add_log(L"Opened repository: " + sel->spec.repo_url);
                }
                break;
            }
            case BtnId::PortOpenFolder: {
                const PortStatus* sel = active_port_status();
                if (sel && !sel->detected_dir.empty()) {
                    ShellExecuteW(nullptr, L"open", sel->detected_dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                }
                break;
            }
            case BtnId::PortClearPath: {
                const PortStatus* sel = active_port_status();
                if (sel && !sel->spec.built_in) {
                    set_configured_port_path(cfg, sel->spec.id, L"");
                    save_launcher_config(cfg);
                    add_log(L"Cleared custom path for " + sel->spec.name + L".");
                    refresh_verification();
                }
                break;
            }
            case BtnId::BrowseFolder:   pick_folder(); break;
            case BtnId::Reverify:
                refresh_verification();
                add_log(verify.ready_to_play ? L"Verification passed." : L"Verification: required files missing.");
                break;
            case BtnId::DownloadUpdate:
                start_download_worker();
                break;
            case BtnId::WarmShaders:
                procs.warm_shaders(cfg.game_dir, msg);
                add_log(msg);
                break;
            case BtnId::LaunchPrimary:
                launch_active_port(current_profile().auto_connect);
                break;
            case BtnId::ConnectDiscord:
                start_discord_oauth();
                break;
            case BtnId::UnlinkDiscord:
                cfg.discord_id.clear();
                cfg.discord_username.clear();
                cfg.auth_token.clear();
                discord_verified.store(false);
                save_launcher_config(cfg);
                add_log(L"Discord account unlinked. Online Multiplayer locked.");
                rebuild_buttons();
                InvalidateRect(hwnd, nullptr, FALSE);
                break;
            case BtnId::PlaySingleplayer:
                launch_active_port(false);
                break;
            case BtnId::QuickJoin:
                write_multiplayer_toml(cfg.game_dir, cfg.server_addr, cfg.player_name, cfg.auth_token, true);
                add_log(L"Joining " + cfg.server_addr + L" as " + cfg.player_name + L"...");
                procs.launch_game(cfg.game_dir, cfg, msg);
                add_log(msg);
                break;
            case BtnId::CopyTunnelCode: {
                std::wstring code = read_active_tunnel_code();
                if (!code.empty()) {
                    copy_text_to_clipboard(hwnd, code);
                    add_log(L"Copied tunnel code to clipboard: " + code);
                }
                break;
            }
            case BtnId::HostServer: {
                auto mods = scan_and_verify_server_mods(cfg.game_dir);
                bool verified = is_server_mod_set_verified(mods);
                std::wstring mods_csv = join_server_mod_names(mods);
                {
                    std::lock_guard<std::mutex> lk(state_mu);
                    server_mods = mods;
                }
                procs.start_server(
                    cfg.game_dir,
                    msg,
                    cfg.host_server_name,
                    cfg.host_max_players,
                    cfg.host_room_code,
                    verified ? L"verified" : L"community",
                    mods_csv,
                    cfg.host_mode
                );
                add_log(msg);
                refresh_verification();
                break;
            }
            case BtnId::Disconnect: {
                bool stopped = procs.stop_server();
                if (!cfg.game_dir.empty()) {
                    write_multiplayer_toml(cfg.game_dir, cfg.server_addr, cfg.player_name, cfg.auth_token, false);
                }
                add_log(stopped ? L"Server stopped and auto-connect disabled." : L"Disconnected.");
                refresh_verification();
                break;
            }
            // Settings buttons
            case BtnId::Res900p:       cfg.resolution = L"1600x900";  save_launcher_config(cfg); rebuild_buttons(); InvalidateRect(hwnd, nullptr, FALSE); break;
            case BtnId::Res1080p:      cfg.resolution = L"1920x1080"; save_launcher_config(cfg); rebuild_buttons(); InvalidateRect(hwnd, nullptr, FALSE); break;
            case BtnId::Res1440p:      cfg.resolution = L"2560x1440"; save_launcher_config(cfg); rebuild_buttons(); InvalidateRect(hwnd, nullptr, FALSE); break;
            case BtnId::ResUltrawide:  cfg.resolution = L"3440x1440"; save_launcher_config(cfg); rebuild_buttons(); InvalidateRect(hwnd, nullptr, FALSE); break;
            case BtnId::CycleFpsCap: {
                static const int caps[] = { 30, 60, 90, 120, 144, 0 };
                int next = 60;
                for (int i = 0; i < 6; ++i) {
                    if (caps[i] == cfg.fps_cap) { next = caps[(i + 1) % 6]; break; }
                }
                cfg.fps_cap = next;
                save_launcher_config(cfg);
                rebuild_buttons();
                InvalidateRect(hwnd, nullptr, FALSE);
                break;
            }
            case BtnId::TargetSeriesS: cfg.console_target = L"series-s"; save_launcher_config(cfg); rebuild_buttons(); InvalidateRect(hwnd, nullptr, FALSE); break;
            case BtnId::TargetSeriesX: cfg.console_target = L"series-x"; save_launcher_config(cfg); rebuild_buttons(); InvalidateRect(hwnd, nullptr, FALSE); break;
            case BtnId::TargetPs5Pro:  cfg.console_target = L"ps5-pro";  save_launcher_config(cfg); rebuild_buttons(); InvalidateRect(hwnd, nullptr, FALSE); break;
            case BtnId::ModePerf:      cfg.perf_mode = L"Performance"; save_launcher_config(cfg); rebuild_buttons(); InvalidateRect(hwnd, nullptr, FALSE); break;
            case BtnId::ModeQuality:   cfg.perf_mode = L"Quality";     save_launcher_config(cfg); rebuild_buttons(); InvalidateRect(hwnd, nullptr, FALSE); break;
            case BtnId::ModeSafe:      cfg.perf_mode = L"Safe";        save_launcher_config(cfg); rebuild_buttons(); InvalidateRect(hwnd, nullptr, FALSE); break;
            case BtnId::ToggleFrameGen:  cfg.frame_gen  = !cfg.frame_gen;  save_launcher_config(cfg); rebuild_buttons(); InvalidateRect(hwnd, nullptr, FALSE); break;
            case BtnId::ToggleHud:       cfg.show_hud   = !cfg.show_hud;   save_launcher_config(cfg); rebuild_buttons(); InvalidateRect(hwnd, nullptr, FALSE); break;
            case BtnId::ToggleSkipIntro:      cfg.skip_intro      = !cfg.skip_intro;      save_launcher_config(cfg); rebuild_buttons(); InvalidateRect(hwnd, nullptr, FALSE); break;
            case BtnId::ToggleAutoWarm:       cfg.auto_warm       = !cfg.auto_warm;       save_launcher_config(cfg); rebuild_buttons(); InvalidateRect(hwnd, nullptr, FALSE); break;
            case BtnId::ToggleAutoScreenshot: cfg.auto_screenshot = !cfg.auto_screenshot; save_launcher_config(cfg); rebuild_buttons(); InvalidateRect(hwnd, nullptr, FALSE); break;
            // Logo position (always visible)
            case BtnId::LogoTopRight:    cfg.logo_position = L"top-right";    save_launcher_config(cfg); rebuild_buttons(); InvalidateRect(hwnd, nullptr, FALSE); break;
            case BtnId::LogoBottomRight: cfg.logo_position = L"bottom-right"; save_launcher_config(cfg); rebuild_buttons(); InvalidateRect(hwnd, nullptr, FALSE); break;
            case BtnId::LogoTopLeft:     cfg.logo_position = L"top-left";     save_launcher_config(cfg); rebuild_buttons(); InvalidateRect(hwnd, nullptr, FALSE); break;
            case BtnId::LogoBottomLeft:  cfg.logo_position = L"bottom-left";  save_launcher_config(cfg); rebuild_buttons(); InvalidateRect(hwnd, nullptr, FALSE); break;
            case BtnId::DismissRip:
                rip_dismissed = true;
                sync_tab_controls();
                rebuild_buttons();
                InvalidateRect(hwnd, nullptr, FALSE);
                break;
            // Profiles
            case BtnId::Profile0: select_profile(0); break;
            case BtnId::Profile1: select_profile(1); break;
            case BtnId::Profile2: select_profile(2); break;
            // Update Node actions
            case BtnId::BannerInstallAction:
                switch_tab(Tab::Install);
                break;
            case BtnId::ResetOfficialNode:
                cfg.manifest_url = OFFICIAL_MANIFEST_URL;
                if (edit_manifest) SetWindowTextW(edit_manifest, cfg.manifest_url.c_str());
                save_launcher_config(cfg);
                add_log(L"Reset Update Node to official Audacity6 manifest.");
                check_remote_manifest_async();
                rebuild_buttons();
                InvalidateRect(hwnd, nullptr, FALSE);
                break;
            case BtnId::ShowSessionSummary:
                open_session_summary(false);
                break;
            case BtnId::CopySessionSummary:
                copy_text_to_clipboard(hwnd, redact_ips_in_text(format_session_clipboard_text(curr_session, prev_session)));
                summary_copied = true;
                add_log(L"Session telemetry summary copied to clipboard (IPs redacted).");
                rebuild_buttons();
                InvalidateRect(hwnd, nullptr, FALSE);
                break;
            case BtnId::SaveGameplayClips: {
                fs::path out_png;
                std::wstring pmsg;
                if (export_gameplay_clips_png(cfg.game_dir, curr_session, prev_session, out_png, pmsg)) {
                    add_log(pmsg);
                    std::wstring arg = L"/select,\"" + out_png.wstring() + L"\"";
                    ShellExecuteW(nullptr, L"open", L"explorer.exe", arg.c_str(), nullptr, SW_SHOWNORMAL);
                } else {
                    add_log(L"[WARN] " + pmsg);
                }
                InvalidateRect(hwnd, nullptr, FALSE);
                break;
            }
            case BtnId::OpenSessionLogs: {
                fs::path log_dir = fs::path(cfg.game_dir) / L"logs";
                ShellExecuteW(nullptr, L"open", log_dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                break;
            }
            case BtnId::ZipSupportLogs: {
                fs::path out_zip;
                std::wstring zmsg;
                if (zip_support_logs(cfg.game_dir, out_zip, zmsg)) {
                    add_log(zmsg);
                    std::wstring arg = L"/select,\"" + out_zip.wstring() + L"\"";
                    ShellExecuteW(nullptr, L"open", L"explorer.exe", arg.c_str(), nullptr, SW_SHOWNORMAL);
                } else {
                    add_log(zmsg);
                }
                break;
            }
            case BtnId::DismissSessionSummary:
                show_session_summary = false;
                sync_tab_controls();
                rebuild_buttons();
                InvalidateRect(hwnd, nullptr, FALSE);
                break;
            // Save-File Manager actions
            case BtnId::SaveSlot0: selected_save = save_page * 4 + 0; rebuild_buttons(); InvalidateRect(hwnd, nullptr, FALSE); break;
            case BtnId::SaveSlot1: selected_save = save_page * 4 + 1; rebuild_buttons(); InvalidateRect(hwnd, nullptr, FALSE); break;
            case BtnId::SaveSlot2: selected_save = save_page * 4 + 2; rebuild_buttons(); InvalidateRect(hwnd, nullptr, FALSE); break;
            case BtnId::SaveSlot3: selected_save = save_page * 4 + 3; rebuild_buttons(); InvalidateRect(hwnd, nullptr, FALSE); break;
            case BtnId::SavePrevPage:
                if (save_page > 0) --save_page;
                rebuild_buttons();
                InvalidateRect(hwnd, nullptr, FALSE);
                break;
            case BtnId::SaveNextPage:
                if ((save_page + 1) * 4 < (int)save_files.size()) ++save_page;
                rebuild_buttons();
                InvalidateRect(hwnd, nullptr, FALSE);
                break;
            case BtnId::SaveRefresh:
                save_files = scan_save_files();
                if (selected_save >= (int)save_files.size()) selected_save = 0;
                save_status_msg = L"Refreshed " + std::to_wstring(save_files.size()) + L" local save/settings files.";
                rebuild_buttons();
                InvalidateRect(hwnd, nullptr, FALSE);
                break;
            case BtnId::SaveOpenFolder: {
                fs::path sd = detect_active_save_dir();
                if (!sd.empty()) ShellExecuteW(nullptr, L"open", sd.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                break;
            }
            case BtnId::SaveBackupAll: {
                fs::path out_zip;
                if (backup_all_saves(cfg.game_dir, out_zip, save_status_msg)) {
                    add_log(save_status_msg);
                    std::wstring arg = L"/select,\"" + out_zip.wstring() + L"\"";
                    ShellExecuteW(nullptr, L"open", L"explorer.exe", arg.c_str(), nullptr, SW_SHOWNORMAL);
                } else {
                    add_log(save_status_msg);
                }
                InvalidateRect(hwnd, nullptr, FALSE);
                break;
            }
            case BtnId::SaveImport: {
                IFileOpenDialog* dlg = nullptr;
                if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&dlg)))) {
                    dlg->SetTitle(L"Select a Save File or .zip Save Bundle to Import");
                    if (SUCCEEDED(dlg->Show(hwnd))) {
                        IShellItem* item = nullptr;
                        if (SUCCEEDED(dlg->GetResult(&item))) {
                            PWSTR path = nullptr;
                            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
                                import_save_from_path(fs::path(path), cfg.game_dir, save_status_msg);
                                add_log(save_status_msg);
                                CoTaskMemFree(path);
                                save_files = scan_save_files();
                                rebuild_buttons();
                                InvalidateRect(hwnd, nullptr, FALSE);
                            }
                            item->Release();
                        }
                    }
                    dlg->Release();
                }
                break;
            }
            case BtnId::SaveExport: {
                if (selected_save >= 0 && selected_save < (int)save_files.size()) {
                    const auto& sf = save_files[selected_save];
                    IFileSaveDialog* dlg = nullptr;
                    if (SUCCEEDED(CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&dlg)))) {
                        dlg->SetTitle(L"Export Save File to Share");
                        dlg->SetFileName(sf.name.c_str());
                        if (SUCCEEDED(dlg->Show(hwnd))) {
                            IShellItem* item = nullptr;
                            if (SUCCEEDED(dlg->GetResult(&item))) {
                                PWSTR path = nullptr;
                                if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
                                    std::error_code ec;
                                    fs::copy_file(sf.full_path, fs::path(path), fs::copy_options::overwrite_existing, ec);
                                    save_status_msg = ec ? L"Export failed." : (L"Exported save to " + fs::path(path).filename().wstring());
                                    add_log(save_status_msg);
                                    CoTaskMemFree(path);
                                    InvalidateRect(hwnd, nullptr, FALSE);
                                }
                                item->Release();
                            }
                        }
                        dlg->Release();
                    }
                }
                break;
            }
            case BtnId::LangPrev:
                cfg.language = i18n.cycle(-1);
                save_launcher_config(cfg);
                rebuild_buttons();
                InvalidateRect(hwnd, nullptr, FALSE);
                break;
            case BtnId::LangNext:
                cfg.language = i18n.cycle(1);
                save_launcher_config(cfg);
                rebuild_buttons();
                InvalidateRect(hwnd, nullptr, FALSE);
                break;
            default: break;
        }
    }

    void load_logo_bitmap() {
        if (logo_bmp || !rt || !wic_factory) return;
        IWICStream* stream = nullptr;
        IWICBitmapDecoder* decoder = nullptr;
        IWICBitmapFrameDecode* frame = nullptr;
        IWICFormatConverter* conv = nullptr;
        if (SUCCEEDED(wic_factory->CreateStream(&stream)) &&
            SUCCEEDED(stream->InitializeFromMemory(const_cast<BYTE*>(LOGO_PNG_DATA), (DWORD)LOGO_PNG_SIZE)) &&
            SUCCEEDED(wic_factory->CreateDecoderFromStream(stream, nullptr, WICDecodeMetadataCacheOnLoad, &decoder)) &&
            SUCCEEDED(decoder->GetFrame(0, &frame)) &&
            SUCCEEDED(wic_factory->CreateFormatConverter(&conv)) &&
            SUCCEEDED(conv->Initialize(frame, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone,
                                       nullptr, 0.0, WICBitmapPaletteTypeCustom))) {
            rt->CreateBitmapFromWicBitmap(conv, nullptr, &logo_bmp);
        }
        if (conv) conv->Release();
        if (frame) frame->Release();
        if (decoder) decoder->Release();
        if (stream) stream->Release();
    }

    void ensure_rt() {
        if (rt) return;
        RECT rc;
        GetClientRect(hwnd, &rc);
        D2D1_SIZE_U sz = D2D1::SizeU(rc.right - rc.left, rc.bottom - rc.top);
        d2d_factory->CreateHwndRenderTarget(D2D1::RenderTargetProperties(),
            D2D1::HwndRenderTargetProperties(hwnd, sz), &rt);
        load_logo_bitmap();
    }

    void fill_round(D2D1_RECT_F r, uint32_t bg, float radius = 8.0f, float alpha = 1.0f) {
        ID2D1SolidColorBrush* br = nullptr;
        rt->CreateSolidColorBrush(rgba(bg, alpha), &br);
        rt->FillRoundedRectangle(D2D1::RoundedRect(r, radius, radius), br);
        br->Release();
    }

    void fill_round_gradient(D2D1_RECT_F r, uint32_t col_top, uint32_t col_bot, float radius = 8.0f, float alpha = 1.0f) {
        D2D1_GRADIENT_STOP stops[2] = { { 0.0f, rgba(col_top, alpha) }, { 1.0f, rgba(col_bot, alpha) } };
        ID2D1GradientStopCollection* gsc = nullptr;
        rt->CreateGradientStopCollection(stops, 2, &gsc);
        ID2D1LinearGradientBrush* lg = nullptr;
        rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(r.left, r.top), D2D1::Point2F(r.right, r.bottom)), gsc, &lg);
        rt->FillRoundedRectangle(D2D1::RoundedRect(r, radius, radius), lg);
        lg->Release();
        gsc->Release();
    }

    void stroke_round(D2D1_RECT_F r, uint32_t col, float radius = 8.0f, float width = 1.0f, float alpha = 1.0f) {
        ID2D1SolidColorBrush* br = nullptr;
        rt->CreateSolidColorBrush(rgba(col, alpha), &br);
        rt->DrawRoundedRectangle(D2D1::RoundedRect(r, radius, radius), br, width);
        br->Release();
    }

    void draw_line(float x1, float y1, float x2, float y2, uint32_t col, float alpha = 1.0f) {
        ID2D1SolidColorBrush* br = nullptr;
        rt->CreateSolidColorBrush(rgba(col, alpha), &br);
        rt->DrawLine(D2D1::Point2F(x1, y1), D2D1::Point2F(x2, y2), br, 1.0f);
        br->Release();
    }

    void draw_text(const std::wstring& s, D2D1_RECT_F r, IDWriteTextFormat* tf, uint32_t col, float alpha = 1.0f) {
        ID2D1SolidColorBrush* br = nullptr;
        rt->CreateSolidColorBrush(rgba(col, alpha), &br);
        rt->DrawTextW(s.c_str(), (UINT32)s.size(), tf, r, br);
        br->Release();
    }

    void draw_text_clipped(const std::wstring& s, D2D1_RECT_F r, IDWriteTextFormat* tf, uint32_t col) {
        rt->PushAxisAlignedClip(r, D2D1_ANTIALIAS_MODE_ALIASED);
        draw_text(s, r, tf, col);
        rt->PopAxisAlignedClip();
    }

    DWRITE_TEXT_METRICS measure(const std::wstring& s, IDWriteTextFormat* tf, float width) {
        DWRITE_TEXT_METRICS tm = {};
        IDWriteTextLayout* layout = nullptr;
        if (SUCCEEDED(dw_factory->CreateTextLayout(s.c_str(), (UINT32)s.size(), tf, width, 1000.0f, &layout))) {
            layout->GetMetrics(&tm);
            layout->Release();
        }
        return tm;
    }

    // Shortens `s` with an ellipsis until it fits on one line of `width`.
    std::wstring fit_line(const std::wstring& s, IDWriteTextFormat* tf, float width) {
        std::wstring cut = s, shown = s;
        while (!cut.empty() && measure(shown, tf, 10000.0f).widthIncludingTrailingWhitespace > width) {
            if (IS_LOW_SURROGATE(cut.back()) && cut.size() > 1) cut.pop_back();
            cut.pop_back();
            shown = cut + L"\u2026";
        }
        return shown;
    }

    void draw_dot(float cx, float cy, float rad, uint32_t col) {
        ID2D1SolidColorBrush* br = nullptr;
        rt->CreateSolidColorBrush(rgba(col), &br);
        rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), rad, rad), br);
        br->Release();
    }

    void render_sidebar() {
        ID2D1SolidColorBrush* br_sb = nullptr;
        rt->CreateSolidColorBrush(rgba(0x0F0D11), &br_sb);
        rt->FillRectangle(D2D1::RectF(0, 0, SIDEBAR_W, (float)WIN_H), br_sb);
        br_sb->Release();
        draw_line(SIDEBAR_W, 0, SIDEBAR_W, (float)WIN_H, 0x241E28);

        if (logo_bmp) {
            rt->DrawBitmap(logo_bmp, D2D1::RectF(20, 22, 60, 62), 1.0f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
        }
        draw_text(L"AUDACITY", { 68, 20, 206, 46 }, tf_h1, 0xFDF2F4);
        draw_text(std::wstring(L"Launcher ") + LAUNCHER_VERSION, { 69, 45, 206, 64 }, tf_muted, 0xD9A3AE);

        // Hardware GPU badge in sidebar bottom
        draw_line(18, 566, SIDEBAR_W - 18, 566, 0x241E28);
        bool hosting = procs.is_server_running();
        uint32_t dot_col = busy.load() ? 0xE8B5B8 : (hosting ? 0xD47493 : (verify.ready_to_play ? 0x34D399 : 0xF59E0B));
        std::wstring st_title = busy.load() ? i18n.tr("status_downloading") : (hosting ? i18n.tr("status_hosting") : (verify.ready_to_play ? i18n.tr("status_ready") : i18n.tr("status_setup")));

        draw_dot(26, 591, 4.0f, dot_col);
        draw_text(st_title, { 38, 581, 212, 601 }, tf_h2, 0xF5E6EA);
        draw_text(gpu_label, { 24, 606, 212, 640 }, tf_muted, 0x8F7C88);
    }

    void render_bottom_bar() {
        ID2D1SolidColorBrush* br = nullptr;
        rt->CreateSolidColorBrush(rgba(0x0D0B10), &br);
        rt->FillRectangle(D2D1::RectF(SIDEBAR_W + 1, BOTTOM_BAR_Y, (float)WIN_W, (float)WIN_H), br);
        br->Release();
        draw_line(SIDEBAR_W + 1, BOTTOM_BAR_Y, (float)WIN_W, BOTTOM_BAR_Y, 0x241E28);

        if (last_run.has_error) {
            fill_round({ 256, BOTTOM_BAR_Y + 16, 260, BOTTOM_BAR_Y + 58 }, 0xF43F5E, 2.0f);
            draw_text(last_run.title,  { 272, BOTTOM_BAR_Y + 15, 718, BOTTOM_BAR_Y + 34 }, tf_label, 0xFB7185);
            draw_text(last_run.detail, { 272, BOTTOM_BAR_Y + 35, 718, BOTTOM_BAR_Y + 58 }, tf_muted, 0xFDA4AF);
        } else {
            bool pr = active_port_ready();
            fill_round({ 256, BOTTOM_BAR_Y + 18, 260, BOTTOM_BAR_Y + 56 }, pr ? 0xC66381 : 0xF59E0B, 2.0f);
            std::wstring hdr = pr
                ? (L"READY  |  PORT: " + active_port_name() + L"  |  " + current_profile().name)
                : (L"SETUP REQUIRED  |  PORT: " + active_port_name() + L" (OPEN PORTS OR INSTALL)");
            draw_text(hdr, { 272, BOTTOM_BAR_Y + 16, 718, BOTTOM_BAR_Y + 34 }, tf_label, 0xD9A3AE);
            std::wstring last = L"Click Launch to start " + active_port_name() + L" with your active profile.";
            {
                std::lock_guard<std::mutex> lk(state_mu);
                if (!logs.empty()) last = logs.back();
            }
            draw_text(last, { 272, BOTTOM_BAR_Y + 36, 718, BOTTOM_BAR_Y + 58 }, tf_mono, 0x8F7C88);
        }
    }

    void render_play_tab() {
        D2D1_GRADIENT_STOP stops[3] = {
            { 0.0f, rgba(0xE8B5B8, 0.16f) },
            { 0.45f, rgba(0x9A2B5B, 0.14f) },
            { 1.0f, rgba(0x0A090C, 0.0f)  }
        };
        ID2D1GradientStopCollection* gsc = nullptr;
        rt->CreateGradientStopCollection(stops, 3, &gsc);
        ID2D1RadialGradientBrush* rad = nullptr;
        rt->CreateRadialGradientBrush(
            D2D1::RadialGradientBrushProperties(D2D1::Point2F(860.0f, 148.0f), D2D1::Point2F(0, 0), 340.0f, 220.0f),
            gsc, &rad);
        rt->FillRectangle(D2D1::RectF(SIDEBAR_W + 1, 0, (float)WIN_W, 340.0f), rad);
        rad->Release();
        gsc->Release();

        // Position the A6 hero emblem according to Settings -> Logo Position (always visible)
        D2D1_RECT_F logo_rect = { 786, 52, 976, 242 };
        if (cfg.logo_position == L"bottom-right")      logo_rect = { 846, 266, 984, 404 };
        else if (cfg.logo_position == L"top-left")     logo_rect = { 264, 22,  352, 110 };
        else if (cfg.logo_position == L"bottom-left")  logo_rect = { 264, 342, 348, 426 };
        if (logo_bmp) {
            rt->DrawBitmap(logo_bmp, logo_rect, 0.92f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
        }

        draw_text(L"AUDACITY6 RUNTIME  /  MOD LOADER", { 264, 96, 740, 116 }, tf_label, 0xD9A3AE);
        draw_text(L"Audacity6 Client", { 264, 122, 760, 172 }, tf_hero, 0xFDF2F4);

        std::wstring sub = verify.ready_to_play
            ? i18n.tr("hero_sub_ok")
            : i18n.tr("hero_sub_missing");
        draw_text(sub, { 264, 178, 750, 232 }, tf_body, 0xB39FA9);

        // Live Install / Update Banner (powered by Update Node manifest.json)
        if (!verify.ready_to_play || update_available.load()) {
            ManifestInfo mcopy;
            {
                std::lock_guard<std::mutex> lk(state_mu);
                mcopy = remote_manifest;
            }
            bool is_update = verify.ready_to_play && update_available.load();
            uint32_t bdr = is_update ? 0x38BDF8 : 0xC66381;
            fill_round({ 264, 348, 1004, 412 }, 0x16121C, 10.0f);
            stroke_round({ 264, 348, 1004, 412 }, bdr, 10.0f);
            fill_round({ 264, 358, 268, 402 }, bdr, 2.0f);
            std::wstring ver = mcopy.version.empty() ? L"" : (L"  v" + utf8_to_wide(mcopy.version));
            std::wstring btitle = is_update
                ? (i18n.tr("banner_update") + ver)
                : (i18n.tr("banner_install") + ver);
            std::wstring bnotes = mcopy.notes.empty()
                ? (is_update ? L"A newer Audacity6 build is ready on your Update Node." : L"Click Install Now to download the latest Audacity6 bundle via Torrent or HTTPS.")
                : utf8_to_wide(mcopy.notes);
            draw_text(btitle, { 282, 356, 830, 376 }, tf_label, is_update ? 0x7DD3FC : 0xF4B6C8);
            draw_text(bnotes, { 282, 378, 830, 404 }, tf_muted, 0xE5D5DC);
        }

        // 4-Column Info Strip (Profile | Display & Upscaling | Status | Target)
        float sy = 432.0f;
        fill_round({ 264, sy, 1004, sy + 124 }, 0x141218, 10.0f);
        stroke_round({ 264, sy, 1004, sy + 124 }, 0x28202D, 10.0f);
        draw_line(456, sy + 14, 456, sy + 110, 0x241E28);
        draw_line(654, sy + 14, 654, sy + 110, 0x241E28);
        draw_line(838, sy + 14, 838, sy + 110, 0x241E28);

        // Col 1: Profile
        draw_text(L"SAVE PROFILE", { 280, sy + 16, 380, sy + 34 }, tf_label, 0x9C8894);
        draw_text(current_profile().name, { 280, sy + 44, 448, sy + 72 }, tf_h2, 0xFDF2F4);
        draw_text(L"Player: " + cfg.player_name, { 280, sy + 76, 448, sy + 98 }, tf_muted, 0x8F7C88);

        // Col 2: Display & Upscaling
        draw_text(L"DISPLAY & UPSCALING", { 472, sy + 16, 580, sy + 34 }, tf_label, 0x9C8894);
        draw_text(cfg.resolution + L"  |  " + cfg.perf_mode, { 472, sy + 44, 646, sy + 72 }, tf_h2, 0xFDF2F4);
        draw_text(cfg.frame_gen ? L"FSR 3 Native  |  Frame Gen ON" : L"FSR 3 Native  |  Frame Gen OFF",
                  { 472, sy + 76, 646, sy + 98 }, tf_muted, 0x8F7C88);

        // Col 3: Status
        draw_text(L"STATUS", { 670, sy + 16, 760, sy + 34 }, tf_label, 0x9C8894);
        draw_text(verify.ready_to_play ? L"Ready to play" : L"Missing files",
                  { 670, sy + 44, 830, sy + 72 }, tf_h2, verify.ready_to_play ? 0x34D399 : 0xF59E0B);
        wchar_t cbuf[64];
        swprintf_s(cbuf, L"%d/%d core  |  %llu MB cache", verify.passed, verify.total, (unsigned long long)cache_stats.cache_mb);
        draw_text(cbuf, { 670, sy + 76, 830, sy + 98 }, tf_muted, 0x8F7C88);

        // Col 4: Active Port & Target
        draw_text(L"ACTIVE PORT", { 854, sy + 16, 932, sy + 34 }, tf_label, 0x9C8894);
        draw_text(active_port_name(),
                  { 854, sy + 44, 994, sy + 72 }, tf_h2, active_port_ready() ? 0xFDF2F4 : 0xF59E0B);
        std::wstring target_sub = (cfg.console_target == L"ps5-pro" ? L"PS5 Pro" : (cfg.console_target == L"series-x" ? L"Series X" : L"Series S"))
                                + std::wstring(cfg.show_hud ? L"  |  F3 HUD" : L"  |  HUD Off");
        draw_text(target_sub,
                  { 854, sy + 76, 994, sy + 98 }, tf_muted, 0x8F7C88);
    }

    void render_ports_tab() {
        draw_text(L"Ports & Runners", { 264, 34, 720, 68 }, tf_hero, 0xFDF2F4);
        draw_text(L"Choose which compatibility host / port to launch. Auto-detects installed ports or set any folder / .exe / .cmd.", { 264, 76, 996, 100 }, tf_body, 0x9C8894);
        draw_line(264, 110, 1004, 110, 0x241E28);

        // Selected Port Details Card below the 3x3 grid
        const PortStatus* sel = active_port_status();
        fill_round({ 264, 452, 996, 566 }, 0x141218, 10.0f);
        stroke_round({ 264, 452, 996, 566 }, (sel && sel->installed) ? 0x34D399 : 0xC66381, 10.0f);
        if (sel) {
            fill_round({ 264, 466, 268, 552 }, sel->installed ? 0x34D399 : 0xF59E0B, 2.0f);
            draw_text(L"SELECTED PORT DETAILS", { 284, 464, 560, 480 }, tf_label, 0xD9A3AE);

            // Status pill on top-right of details card
            uint32_t pill_bg = sel->installed ? 0x112B1E : 0x2B1E10;
            uint32_t pill_bd = sel->installed ? 0x22C55E : 0xF59E0B;
            uint32_t pill_fg = sel->installed ? 0x86EFAC : 0xFCD34D;
            fill_round({ 848, 462, 980, 488 }, pill_bg, 6.0f);
            stroke_round({ 848, 462, 980, 488 }, pill_bd, 6.0f);
            draw_text(sel->installed ? L"READY TO LAUNCH" : L"PATH NOT SET", { 858, 468, 976, 486 }, tf_label, pill_fg);

            draw_text(sel->spec.name + L"   (" + sel->spec.tag + L")", { 284, 484, 848, 510 }, tf_h2, 0xFDF2F4);
            draw_text(sel->spec.description, { 284, 510, 980, 530 }, tf_muted, 0xB39FA9);

            std::wstring path_line;
            if (sel->installed && !sel->launch_target.empty()) {
                std::wstring api_tag = sel->mod_api_synced ? L"  [Mod API: Synced]" : L"  [Mod API: Auto-sync on launch]";
                path_line = L"Target: " + sel->launch_target + api_tag;
                if (path_line.size() > 102) path_line = L"Target: ..." + path_line.substr(path_line.size() - 92);
            } else if (!sel->configured_path.empty()) {
                path_line = L"Configured path invalid: " + sel->configured_path;
            } else if (sel->spec.built_in) {
                path_line = L"Open the Install tab to verify or download Audacity6 files.";
            } else if (!sel->spec.is_custom) {
                path_line = L"Click 'Auto-Install Port' above to automatically download/build & sync Mod API!";
            } else {
                path_line = L"Click 'Folder...' or '.exe' above to select any custom port.";
            }
            draw_text(path_line, { 284, 536, 980, 558 }, tf_mono, sel->installed ? 0x86EFAC : 0xFCD34D);

            float p = progress.load();
            if (busy.load() || p > 0.0f) {
                fill_round({ 264, 570, 996, 576 }, 0x201A24, 3.0f);
                fill_round_gradient({ 264, 570, 264.0f + 732.0f * std::clamp(p, 0.0f, 1.0f), 576 }, 0xF0C6C3, 0x9C2C5B, 3.0f);
            }
        }
    }

    void render_multiplayer_tab() {
        draw_text(L"Multiplayer", { 264, 34, 700, 68 }, tf_hero, 0xFDF2F4);
        draw_text(L"Browse live tunneled servers, host your own in 1 click (no port forwarding), or install PortWatch-verified server mods.", { 264, 76, 996, 100 }, tf_body, 0x9C8894);
        draw_line(264, 154, 1004, 154, 0x241E28);

        if (mp_view == 0) {
            // Direct Connect input box
            fill_round({ 264, 166, 604, 202 }, 0x141218, 8.0f);
            stroke_round({ 264, 166, 604, 202 }, 0x322838, 8.0f);

            std::lock_guard<std::mutex> lk(state_mu);
            if (live_servers.empty()) {
                fill_round({ 264, 218, 996, 360 }, 0x141218, 10.0f);
                stroke_round({ 264, 218, 996, 360 }, 0x28202D, 10.0f);
                draw_text(L"No live servers in the relay directory yet", { 286, 242, 960, 270 }, tf_h2, 0xFDF2F4);
                draw_text(server_browser_status.empty()
                    ? L"Click 'Create & Host Server' above to launch your own tunneled server — it appears here automatically!"
                    : server_browser_status,
                    { 286, 276, 960, 324 }, tf_body, 0x9C8894);
            } else {
                draw_text(server_browser_status, { 450, 546, 996, 566 }, tf_muted, 0x9C8894);
            }
        } else if (mp_view == 1) {
            // Easy Server Creator
            draw_text(L"SERVER NAME (SHOWN IN BROWSER)", { 264, 166, 620, 182 }, tf_label, 0xD9A3AE);
            fill_round({ 264, 186, 640, 222 }, 0x141218, 8.0f);
            stroke_round({ 264, 186, 640, 222 }, 0x322838, 8.0f);

            draw_text(L"CUSTOM ROOM CODE (LEAVE EMPTY FOR AUTO)", { 656, 166, 996, 182 }, tf_label, 0xD9A3AE);
            fill_round({ 656, 186, 996, 222 }, 0x141218, 8.0f);
            stroke_round({ 656, 186, 996, 222 }, 0x322838, 8.0f);

            draw_text(L"MAX PLAYERS", { 264, 232, 520, 248 }, tf_label, 0xD9A3AE);

            // Live Trust Badge Card
            bool all_ver = true;
            size_t mod_cnt = 0;
            {
                std::lock_guard<std::mutex> lk(state_mu);
                all_ver = is_server_mod_set_verified(server_mods);
                mod_cnt = server_mods.size();
            }
            fill_round({ 554, 234, 996, 298 }, 0x141218, 10.0f);
            stroke_round({ 554, 234, 996, 298 }, all_ver ? 0x34D399 : 0xF59E0B, 10.0f);
            draw_text(L"SERVER MOD TRUST BADGE", { 572, 242, 820, 258 }, tf_label, 0xD9A3AE);
            draw_text(all_ver ? L"VERIFIED (PortWatch Mods Only)" : L"COMMUNITY BUILT (Custom Mods)",
                      { 572, 260, 980, 286 }, tf_h2, all_ver ? 0x34D399 : 0xFCD34D);
            wchar_t mcnt[64];
            swprintf_s(mcnt, L"%zu mod(s) installed", mod_cnt);
            draw_text(mcnt, { 846, 242, 984, 258 }, tf_muted, 0x9C8894);

            // Live Tunnel Status Card
            bool hosting = procs.is_server_running();
            std::wstring tcode = hosting ? read_active_tunnel_code() : L"";
            fill_round({ 264, 382, 996, 558 }, 0x141218, 10.0f);
            stroke_round({ 264, 382, 996, 558 }, hosting ? 0x34D399 : 0x28202D, 10.0f);
            if (hosting && !tcode.empty()) {
                draw_text(L"TUNNEL LIVE — LISTED IN GLOBAL SERVER BROWSER", { 286, 398, 860, 416 }, tf_label, 0x34D399);
                draw_text(L"Tunnel Address:  " + tcode, { 286, 424, 960, 452 }, tf_h1, 0xFDF2F4);
                draw_text(L"Anyone can find your server in the Launcher & Website Server Browser or paste this code directly.",
                          { 286, 462, 972, 488 }, tf_body, 0xB39FA9);
                draw_text(L"Badge: " + std::wstring(all_ver ? L"VERIFIED" : L"COMMUNITY BUILT") + L"  |  No router port forwarding required.",
                          { 286, 496, 972, 520 }, tf_muted, 0x8F7C88);
            } else {
                draw_text(L"1-CLICK ZERO-PORT-FORWARDING SERVER HOSTING", { 286, 398, 860, 416 }, tf_label, 0xD9A3AE);
                draw_text(L"1. Pick a Server Name and Max Players above, then add mods in the 'Server Mods' tab if desired.", { 286, 428, 972, 452 }, tf_body, 0xE8D4DB);
                draw_text(L"2. Click 'Create & Start Server (Tunnel)' — your server automatically connects to our Cloudflare relay.", { 286, 458, 972, 482 }, tf_body, 0xE8D4DB);
                draw_text(L"3. Servers using only PortWatch VI mods get the green VERIFIED badge; custom mods show COMMUNITY BUILT.", { 286, 488, 972, 512 }, tf_body, 0xE8D4DB);
            }
        } else {
            // Server Mods view: Left = Installed Mods, Right = PortWatch VI Verified Catalog
            std::lock_guard<std::mutex> lk(state_mu);
            if (server_mods.empty()) {
                fill_round({ 264, 216, 620, 340 }, 0x141218, 10.0f);
                stroke_round({ 264, 216, 620, 340 }, 0x28202D, 10.0f);
                draw_text(L"No server mods installed (Vanilla)", { 282, 236, 600, 262 }, tf_h2, 0xFDF2F4);
                draw_text(L"Install a PortWatch mod on the right to keep your server VERIFIED, or add a local .dll/.asi (COMMUNITY BUILT).",
                          { 282, 268, 600, 326 }, tf_body, 0x9C8894);
            }

            // Right card: PortWatch VI Verified Catalog Installer
            fill_round({ 636, 216, 996, 528 }, 0x141218, 10.0f);
            stroke_round({ 636, 216, 996, 528 }, 0x34D399, 10.0f);
            draw_text(L"PORTWATCH VI — VERIFIED MOD CATALOG", { 654, 230, 978, 248 }, tf_label, 0x34D399);
            draw_text(L"https://portwatch-vi.xyz/mods/", { 654, 250, 978, 268 }, tf_mono, 0x8F7C88);
            draw_line(654, 276, 978, 276, 0x241E28);

            if (pw_mods.empty()) {
                draw_text(pw_status_msg.empty() ? L"Click 'Refresh PortWatch' to load verified mods." : pw_status_msg,
                          { 654, 294, 978, 360 }, tf_body, 0xB39FA9);
            } else {
                int idx = std::clamp(selected_pw_mod, 0, (int)pw_mods.size() - 1);
                const auto& m = pw_mods[idx];
                wchar_t cnt[48];
                swprintf_s(cnt, L"Mod %d of %zu  (%s)", idx + 1, pw_mods.size(), m.category.c_str());
                draw_text(cnt, { 654, 286, 978, 304 }, tf_muted, 0xD9A3AE);
                draw_text(m.name, { 654, 310, 978, 342 }, tf_h1, 0xFDF2F4);
                draw_text(L"Repo: github.com/" + m.repo, { 654, 346, 978, 368 }, tf_mono, 0x86EFAC);
                draw_text(L"Downloads only .dll/.asi from official GitHub release and verifies SHA-256.",
                          { 654, 376, 978, 424 }, tf_muted, 0xB39FA9);
            }

            bool all_ver = is_server_mod_set_verified(server_mods);
            std::wstring footer = !pw_status_msg.empty()
                ? pw_status_msg
                : (all_ver
                    ? L"Trust Status: VERIFIED — all server mods are SHA-256 verified from PortWatch VI."
                    : L"Trust Status: COMMUNITY BUILT — contains local/unverified mod files.");
            draw_text(footer, { 264, 542, 996, 566 }, tf_muted, all_ver ? 0x86EFAC : 0xFCD34D);
        }
    }

    void render_americasm_tab() {
        draw_text(tr_sentence("am_title"), { 264, 34, 996, 72 }, tf_hero, 0xFDF2F4);
        draw_text(tr_sentence("am_sub"), { 264, 76, 996, 114 }, tf_body, 0x9C8894);
        draw_text(i18n.tr("am_search"), { 264, 122, 620, 138 }, tf_label, 0xD9A3AE);
        fill_round({ 264, 142, 620, 178 }, 0x141218, 8.0f);
        stroke_round({ 264, 142, 620, 178 }, 0x322838, 8.0f);

        const AmericasmServer* s = selected_americasm_server();
        if (s) {
            fill_round({ 636, 190, 996, 502 }, 0x141218, 10.0f);
            stroke_round({ 636, 190, 996, 502 }, 0x28202D, 10.0f);
            draw_text(americasm_players(*s), { 654, 206, 978, 224 }, tf_h2, s->full() || s->whitelisted ? 0xFCD34D : 0x34D399);
            float y = 234 + std::clamp(measure(s->name, tf_h1, 324).height, 0.0f, 78.0f);
            draw_text_clipped(s->name, { 654, 234, 978, y }, tf_h1, 0xFDF2F4);
            if (!s->tags.empty()) {
                draw_text_clipped(s->tags, { 654, y + 6, 978, y + 38 }, tf_muted, 0xD9A3AE);
                y += 6 + std::clamp(measure(s->tags, tf_muted, 324).height, 0.0f, 32.0f);
            }
            if (!s->description.empty()) {
                draw_line(654, y + 10, 978, y + 10, 0x241E28);
                draw_text_clipped(s->description, { 654, y + 22, 978, 492 }, tf_body, 0xB39FA9);
            }
            if (am_shown.size() > 4) {
                draw_text(std::to_wstring(am_page + 1) + L" / " + std::to_wstring((am_shown.size() + 3) / 4),
                          { 344, 514, 540, 544 }, tf_btn_center, 0x9C8894);
            }
        } else {
            const char* title = "am_loading";
            const char* detail = nullptr;
            if (!am_loading) {
                switch (am_list.state) {
                    case AmericasmState::Offline: title = "am_offline"; detail = "am_try_again"; break;
                    case AmericasmState::Answer:  title = "am_answer"; break;
                    default: title = am_list.servers.empty() ? "am_empty" : "am_no_match"; break;
                }
            }
            fill_round({ 264, 190, 996, 286 }, 0x141218, 10.0f);
            stroke_round({ 264, 190, 996, 286 }, 0x28202D, 10.0f);
            draw_text(tr_sentence(title), { 286, 210, 974, 236 }, tf_h2, 0xFDF2F4);
            if (detail) draw_text(tr_sentence(detail), { 286, 240, 974, 276 }, tf_body, 0x9C8894);
        }
        if (!am_installed) draw_text(tr_sentence("am_missing"), { 636, 512, 996, 564 }, tf_muted, 0xFCD34D);
    }

    void render_settings_tab() {
        draw_text(L"Settings", { 264, 34, 700, 68 }, tf_hero, 0xFDF2F4);
        draw_text(L"Configure display resolution, upscaling, console target, and shader cache behavior.", { 264, 76, 980, 100 }, tf_body, 0x9C8894);
        draw_line(264, 110, 1004, 110, 0x241E28);

        draw_text(L"RESOLUTION", { 264, 128, 560, 146 }, tf_label, 0xD9A3AE);
        draw_text(L"CONSOLE TARGET", { 646, 128, 960, 146 }, tf_label, 0xD9A3AE);
        draw_text(L"PERFORMANCE MODE", { 264, 200, 560, 218 }, tf_label, 0xD9A3AE);
        draw_text(L"UPSCALING & OVERLAY", { 646, 200, 960, 218 }, tf_label, 0xD9A3AE);

        draw_line(264, 282, 1004, 282, 0x241E28);
        draw_text(L"GAME & SHADER CACHE", { 264, 302, 600, 320 }, tf_label, 0xD9A3AE);

        // Live Shader & Pipeline Cache cards
        float cy = 386.0f;
        fill_round({ 264, cy, 622, cy + 120 }, 0x141218, 10.0f);
        stroke_round({ 264, cy, 622, cy + 120 }, 0x28202D, 10.0f);
        fill_round({ 264, cy + 14, 267, cy + 106 }, 0xC66381, 1.5f);
        draw_text(L"TRANSLATED SHADERS & CACHE", { 284, cy + 14, 600, cy + 32 }, tf_label, 0x9C8894);
        wchar_t sbuf[96];
        swprintf_s(sbuf, L"%zu cached files (%llu MB)", cache_stats.shader_files + cache_stats.pipeline_files, (unsigned long long)cache_stats.cache_mb);
        draw_text(sbuf, { 284, cy + 40, 604, cy + 70 }, tf_h1, 0xFDF2F4);
        draw_text(L"Auto-tuned for: " + gpu_label, { 284, cy + 76, 604, cy + 100 }, tf_muted, 0x8F7C88);

        fill_round({ 638, cy, 996, cy + 120 }, 0x141218, 10.0f);
        stroke_round({ 638, cy, 996, cy + 120 }, 0x28202D, 10.0f);
        fill_round({ 638, cy + 14, 641, cy + 106 }, 0x34D399, 1.5f);
        draw_text(L"PIPELINE CACHE", { 658, cy + 14, 980, cy + 32 }, tf_label, 0x9C8894);
        wchar_t pbuf[96];
        swprintf_s(pbuf, L"%zu pipeline libraries", cache_stats.pipeline_files);
        draw_text(pbuf, { 658, cy + 40, 980, cy + 70 }, tf_h1, 0x34D399);
        draw_text(L"Click 'Warm Shaders Now' to pre-compile before launch", { 658, cy + 76, 980, cy + 100 }, tf_muted, 0x8F7C88);

        // Bottom-Left Language Picker + Bottom-Right Logo Position
        draw_text(i18n.tr("lbl_language"), { 264, 516, 636, 534 }, tf_label, 0xD9A3AE);
        fill_round({ 314, 536, 552, 566 }, 0x141218, 7.0f);
        stroke_round({ 314, 536, 552, 566 }, 0x322838, 7.0f);
        draw_text(i18n.active_display(), { 318, 536, 548, 566 }, tf_btn_center, 0xFDF2F4);

        // Bottom-Right Logo Position label (always visible)
        draw_text(i18n.tr("lbl_logo_pos"), { 646, 516, 996, 534 }, tf_label, 0xD9A3AE);
    }

    void render_profiles_tab() {
        draw_text(L"Profiles", { 264, 34, 700, 68 }, tf_hero, 0xFDF2F4);
        draw_text(L"Pick an active profile. The bottom Launch button automatically uses the selected profile.", { 264, 76, 980, 100 }, tf_body, 0x9C8894);
        draw_line(264, 114, 1004, 114, 0x241E28);
    }

    void render_saves_tab() {
        draw_text(L"Save-File Manager & Inspector", { 264, 34, 760, 68 }, tf_hero, 0xFDF2F4);
        draw_text(L"Browse local saves, inspect file headers, back up to ZIP, or import/export saves shared with friends.", { 264, 76, 996, 100 }, tf_body, 0x9C8894);
        draw_line(264, 114, 1004, 114, 0x241E28);

        if (save_files.empty()) {
            fill_round({ 264, 182, 996, 310 }, 0x141218, 10.0f);
            stroke_round({ 264, 182, 996, 310 }, 0x28202D, 10.0f);
            draw_text(L"No local save files found yet.", { 286, 206, 960, 236 }, tf_h2, 0xFDF2F4);
            draw_text(L"Launch the game once to create your local save directory, or click 'Import Save' above to install a save file or .zip bundle.", { 286, 242, 960, 286 }, tf_body, 0x9C8894);
        } else {
            // Pagination indicator under left save cards
            if (save_files.size() > 4) {
                int total_pages = ((int)save_files.size() + 3) / 4;
                wchar_t pbuf[48];
                swprintf_s(pbuf, L"Page %d / %d  (%zu files)", save_page + 1, total_pages, save_files.size());
                draw_text(pbuf, { 352, 520, 532, 540 }, tf_muted, 0x9C8894);
            }

            // Right column: Inspector & Hex/ASCII preview panel
            fill_round({ 634, 182, 996, 544 }, 0x141218, 10.0f);
            stroke_round({ 634, 182, 996, 544 }, 0x2F2230, 10.0f);
            draw_text(L"SAVE INSPECTOR & PREVIEW", { 654, 198, 976, 216 }, tf_label, 0xD9A3AE);

            if (selected_save >= 0 && selected_save < (int)save_files.size()) {
                const auto& sf = save_files[selected_save];
                draw_text(sf.name, { 654, 222, 976, 250 }, tf_h2, 0xFDF2F4);

                wchar_t mbuf[128];
                swprintf_s(mbuf, L"Type: %s   |   Size: %llu bytes (%.1f KB)",
                           sf.category.c_str(), (unsigned long long)sf.size_bytes, (double)sf.size_bytes / 1024.0);
                draw_text(mbuf, { 654, 256, 976, 276 }, tf_muted, 0xD4C5CE);
                draw_text(L"Modified: " + sf.modified_str + L"   |   CRC: " + sf.fingerprint, { 654, 278, 976, 298 }, tf_muted, 0x9C8894);

                draw_line(654, 308, 976, 308, 0x241E28);
                draw_text(L"HEADER HEX (FIRST 24 BYTES)", { 654, 320, 976, 338 }, tf_label, 0x9C8894);
                fill_round({ 654, 344, 976, 408 }, 0x0E0C12, 6.0f);
                draw_text(sf.hex_preview.empty() ? L"(empty file)" : sf.hex_preview, { 664, 352, 966, 400 }, tf_mono, 0xF4B6C8);

                draw_text(L"ASCII PREVIEW", { 654, 418, 976, 436 }, tf_label, 0x9C8894);
                fill_round({ 654, 442, 976, 480 }, 0x0E0C12, 6.0f);
                draw_text(sf.ascii_preview.empty() ? L"(none)" : sf.ascii_preview, { 664, 452, 966, 474 }, tf_mono, 0x86EFAC);

                draw_text(L"Importing a save automatically creates a ZIP backup first.", { 654, 494, 976, 534 }, tf_muted, 0x9C8894);
            }
        }

        if (!save_status_msg.empty()) {
            draw_text(save_status_msg, { 264, 552, 996, 574 }, tf_muted, 0x86EFAC);
        }
    }

    void render_install_tab() {
        draw_text(L"Install & Verification", { 264, 34, 700, 68 }, tf_hero, 0xFDF2F4);
        draw_text(L"Select your game directory, verify required Audacity6 files, or pull updates from a remote manifest.", { 264, 76, 980, 100 }, tf_body, 0x9C8894);

        draw_text(L"GAME DIRECTORY", { 264, 110, 500, 126 }, tf_label, 0xD9A3AE);
        fill_round({ 264, 130, 754, 166 }, 0x141218, 8.0f);
        stroke_round({ 264, 130, 754, 166 }, 0x322838, 8.0f);
        std::wstring dir_show = cfg.game_dir.empty() ? L"No folder selected" : cfg.game_dir;
        if (dir_show.size() > 58) dir_show = L"..." + dir_show.substr(dir_show.size() - 55);
        draw_text(dir_show, { 276, 140, 744, 162 }, tf_mono, 0xF5E6EA);

        fill_round({ 264, 188, 996, 424 }, 0x141218, 10.0f);
        stroke_round({ 264, 188, 996, 424 }, 0x28202D, 10.0f);
        draw_text(L"FILE CHECKLIST", { 284, 206, 500, 224 }, tf_label, 0xD9A3AE);

        float y = 238.0f;
        for (size_t i = 0; i < verify.items.size(); ++i) {
            const auto& it = verify.items[i];
            if (i > 0) draw_line(284, y - 6, 976, y - 6, 0x201A24);
            draw_dot(292, y + 10, 3.5f, it.present ? 0x34D399 : (it.required ? 0xF43F5E : 0xF59E0B));
            draw_text(it.label, { 308, y, 620, y + 22 }, tf_body, 0xF5E6EA);
            draw_text(it.rel_path, { 620, y + 2, 870, y + 22 }, tf_mono, 0x8F7C88);
            draw_text(it.present ? L"Verified" : (it.required ? L"Missing" : L"Optional"),
                      { 890, y + 1, 976, y + 22 }, tf_muted, it.present ? 0x34D399 : (it.required ? 0xF43F5E : 0xF59E0B));
            y += 34.0f;
        }

        draw_text(L"UPDATE NODE / MANIFEST URL (EDITABLE FOR CUSTOM FORKS)", { 264, 456, 680, 472 }, tf_label, 0xD9A3AE);
        fill_round({ 264, 478, 798, 518 }, 0x141218, 8.0f);
        stroke_round({ 264, 478, 798, 518 }, 0x322838, 8.0f);

        float p = progress.load();
        if (busy.load() || p > 0.0f) {
            fill_round({ 264, 536, 996, 542 }, 0x201A24, 3.0f);
            fill_round_gradient({ 264, 536, 264.0f + 732.0f * std::clamp(p, 0.0f, 1.0f), 542 }, 0xF0C6C3, 0x9C2C5B, 3.0f);
        }
    }

    void render_logs_tab() {
        draw_text(L"Console", { 264, 34, 700, 68 }, tf_hero, 0xFDF2F4);
        draw_text(L"Live launcher activity, download progress, and verification output.", { 264, 76, 960, 100 }, tf_body, 0x9C8894);

        fill_round({ 264, 120, 996, 558 }, 0x0F0D11, 10.0f);
        stroke_round({ 264, 120, 996, 558 }, 0x28202D, 10.0f);

        std::lock_guard<std::mutex> lk(state_mu);
        float ly = 136.0f;
        for (const auto& line : logs) {
            if (ly > 536.0f) break;
            draw_text(line, { 282, ly, 980, ly + 18 }, tf_mono, 0xB39FA9);
            ly += 19.0f;
        }
    }

    void render_buttons() {
        for (const auto& b : buttons) {
            bool is_hov = (hovered == b.id && b.enabled);
            if (b.style == BtnStyle::NavItem) {
                if (b.active) {
                    fill_round(b.rect, 0x1D1722, 7.0f);
                    fill_round_gradient({ b.rect.left, b.rect.top + 8, b.rect.left + 3, b.rect.bottom - 8 }, 0xF2CCC9, 0x9E2D5C, 1.5f);
                } else if (is_hov) {
                    fill_round(b.rect, 0x16121A, 7.0f);
                }
                draw_text(b.label, { b.rect.left + 16, b.rect.top, b.rect.right - 10, b.rect.bottom },
                          tf_btn, b.active ? 0xFDF2F4 : (is_hov ? 0xE8D4DB : 0x96838E));
            } else if (b.style == BtnStyle::PrimaryAccent) {
                if (!b.enabled) {
                    fill_round(b.rect, 0x1D1820, 8.0f);
                    draw_text(b.label, b.rect, tf_btn_center, 0x5C4D56);
                } else {
                    fill_round_gradient(b.rect, is_hov ? 0xD67A96 : 0xC66381, is_hov ? 0x9F2E5D : 0x89234D, 8.0f);
                    stroke_round(b.rect, 0xF0C6C3, 8.0f, 1.0f, 0.35f);
                    draw_text(b.label, b.rect, tf_btn_center, 0xFFF8FA);
                }
            } else if (b.style == BtnStyle::SecondaryDark) {
                uint32_t bg = !b.enabled ? 0x121015 : (is_hov ? 0x241D29 : 0x18141C);
                uint32_t bd = b.active ? 0xC66381 : (!b.enabled ? 0x201B24 : 0x322838);
                uint32_t fg = !b.enabled ? 0x5C4D56 : 0xF3E4E9;
                fill_round(b.rect, bg, 8.0f);
                stroke_round(b.rect, bd, 8.0f);
                draw_text(b.label, b.rect, tf_btn_center, fg);
            } else if (b.style == BtnStyle::DangerSubtle) {
                uint32_t bg = is_hov ? 0x2D131D : 0x1B1116;
                uint32_t bd = is_hov ? 0xE11D48 : 0x4A1D2C;
                fill_round(b.rect, bg, 8.0f);
                stroke_round(b.rect, bd, 8.0f);
                draw_text(b.label, b.rect, tf_btn_center, 0xFDA4AF);
            } else if (b.style == BtnStyle::PillToggle) {
                if (b.active) {
                    fill_round(b.rect, 0x281926, 7.0f);
                    stroke_round(b.rect, 0xC66381, 7.0f);
                    draw_text(b.label, b.rect, tf_btn_center, 0xFDF2F4);
                } else {
                    fill_round(b.rect, is_hov ? 0x1E1823 : 0x141218, 7.0f);
                    stroke_round(b.rect, 0x2B2331, 7.0f);
                    draw_text(b.label, b.rect, tf_btn_center, 0x9C8894);
                }
            } else if (b.style == BtnStyle::TextLink) {
                draw_text(b.label, b.rect, tf_muted, is_hov ? 0xF6D8D5 : 0xD47493);
            } else if (b.style == BtnStyle::ProfileCard) {
                fill_round(b.rect, b.active ? 0x1D1622 : (is_hov ? 0x18141E : 0x141218), 10.0f);
                stroke_round(b.rect, b.active ? 0xC66381 : 0x28202D, 10.0f);
                if (b.active) {
                    fill_round_gradient({ b.rect.left, b.rect.top + 16, b.rect.left + 4, b.rect.bottom - 16 }, 0xF0C6C3, 0x9A2B5B, 2.0f);
                    draw_text(L"ACTIVE", { b.rect.right - 90, b.rect.top + 18, b.rect.right - 16, b.rect.top + 38 }, tf_label, 0xE8B5B8);
                }
                draw_text(b.label,    { b.rect.left + 22, b.rect.top + 18, b.rect.right - 110, b.rect.top + 46 }, tf_h1, 0xFDF2F4);
                draw_text(b.sublabel, { b.rect.left + 22, b.rect.top + 52, b.rect.right - 24,  b.rect.bottom - 16 }, tf_body, 0x9C8894);
            } else if (b.style == BtnStyle::PortCard) {
                fill_round(b.rect, b.active ? 0x1F1624 : (is_hov ? 0x18141E : 0x141218), 10.0f);
                stroke_round(b.rect, b.active ? 0xC66381 : 0x28202D, 10.0f);
                if (b.active) {
                    fill_round_gradient({ b.rect.left, b.rect.top + 12, b.rect.left + 3.5f, b.rect.bottom - 12 }, 0xF0C6C3, 0x9A2B5B, 1.5f);
                    draw_text(L"ACTIVE", { b.rect.right - 56, b.rect.top + 14, b.rect.right - 10, b.rect.top + 30 }, tf_label, 0xE8B5B8);
                }
                draw_dot(b.rect.left + 20, b.rect.top + 26, 4.0f, b.ok_dot ? 0x34D399 : 0xF59E0B);
                draw_text(b.label,    { b.rect.left + 32, b.rect.top + 14, b.rect.right - 60, b.rect.top + 40 }, tf_h2, 0xFDF2F4);
                draw_text(b.sublabel, { b.rect.left + 16, b.rect.top + 46, b.rect.right - 12, b.rect.bottom - 10 }, tf_muted, b.ok_dot ? 0xB39FA9 : 0x8F7C88);
            }
        }
    }

    void render_rip_overlay() {
        // Full-window sleek R.I.P. screen when configured Discord invite is offline/unreachable
        fill_round({ 220, 106, 820, 542 }, 0x120F16, 16.0f);
        stroke_round({ 220, 106, 820, 542 }, 0x4A1D2C, 16.0f);

        if (logo_bmp) {
            rt->DrawBitmap(logo_bmp, D2D1::RectF(445, 134, 595, 284), 0.55f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
        }
        // Crisp "R.I.P." badge centered over/under emblem
        fill_round({ 466, 294, 574, 326 }, 0x2A131C, 6.0f);
        stroke_round({ 466, 294, 574, 326 }, 0xC66381, 6.0f);
        draw_text(L"R. I. P.", { 466, 294, 574, 326 }, tf_btn_center, 0xF6D8D5);

        draw_text(L"UPDATE NODE / DISCORD UNREACHABLE", { 260, 344, 780, 370 }, tf_btn_center, 0xD9A3AE);
        draw_text(cfg.rip_message, { 264, 382, 776, 452 }, tf_body, 0xE8D4DB);
    }

    void render_session_summary_overlay() {
        // Dimmed backdrop over launcher content
        ID2D1SolidColorBrush* dim = nullptr;
        rt->CreateSolidColorBrush(rgba(0x060509, 0.86f), &dim);
        rt->FillRectangle(D2D1::RectF(0, 0, (float)WIN_W, (float)WIN_H), dim);
        dim->Release();

        // Main modal surface
        fill_round({ 88, 36, 952, 616 }, 0x120F16, 16.0f);
        stroke_round({ 88, 36, 952, 616 }, 0x4A2130, 16.0f);

        // Header
        draw_text(L"SESSION TELEMETRY OVERVIEW", { 118, 56, 620, 88 }, tf_h1, 0xFDF2F4);
        std::wstring meta = curr_session.mode + L"  |  " + curr_session.resolution + L"  |  Duration: " +
                            format_duration_mmss(curr_session.duration_sec) + L"  |  " + curr_session.gpu_name;
        draw_text(meta, { 118, 88, 690, 110 }, tf_muted, 0x9C8894);

        // Version pill
        fill_round({ 696, 58, 796, 86 }, 0x261620, 6.0f);
        stroke_round({ 696, 58, 796, 86 }, 0xC66381, 6.0f);
        draw_text(curr_session.version, { 696, 58, 796, 86 }, tf_btn_center, 0xF6D8D5);

        // Exit status pill
        uint32_t st_bg = curr_session.crashed ? 0x35141C : 0x112B1E;
        uint32_t st_bd = curr_session.crashed ? 0xF43F5E : 0x22C55E;
        uint32_t st_fg = curr_session.crashed ? 0xFDA4AF : 0x86EFAC;
        fill_round({ 806, 58, 922, 86 }, st_bg, 6.0f);
        stroke_round({ 806, 58, 922, 86 }, st_bd, 6.0f);
        draw_text(curr_session.crashed ? L"CRASH" : L"CLEAN EXIT", { 806, 58, 922, 86 }, tf_btn_center, st_fg);

        draw_line(118, 118, 922, 118, 0x2B1E29);

        // Section title
        std::wstring cmp_hdr = prev_session.valid
            ? (L"THIS SESSION VS. LAST SESSION  (" + prev_session.mode + L")")
            : L"THIS SESSION PERFORMANCE  (NO PREVIOUS SESSION YET)";
        draw_text(cmp_hdr, { 118, 128, 922, 146 }, tf_label, 0xD9A3AE);

        // Helper to draw a 4-column FPS comparison card
        auto draw_fps_card = [&](float x0, float x1, const wchar_t* title, double cur_val, double prev_val,
                                 bool has_prev, const wchar_t* zero_label, const std::wstring& sub_line) {
            fill_round({ x0, 152, x1, 274 }, 0x18141E, 10.0f);
            stroke_round({ x0, 152, x1, 274 }, 0x2F2230, 10.0f);
            draw_text(title, { x0 + 14, 162, x1 - 12, 180 }, tf_label, 0x9C8894);

            wchar_t val_buf[48];
            if (cur_val <= 0.05 && zero_label) {
                swprintf_s(val_buf, L"%s", zero_label);
            } else {
                swprintf_s(val_buf, L"%.1f fps", cur_val);
            }
            draw_text(val_buf, { x0 + 14, 184, x1 - 12, 224 }, tf_h1, 0xFDF2F4);

            if (!sub_line.empty()) {
                draw_text(sub_line, { x0 + 14, 222, x1 - 12, 240 }, tf_muted, 0x9C8894);
            }

            // Delta vs. last session
            if (has_prev && cur_val > 0.05 && prev_val > 0.05) {
                double d = cur_val - prev_val;
                wchar_t dbuf[64];
                const wchar_t* arrow = (d >= 0.05) ? L"+" : (d <= -0.05 ? L"" : L"");
                swprintf_s(dbuf, L"%s%.1f fps vs %.1f", arrow, d, prev_val);
                uint32_t col = (d >= 0.3) ? 0x86EFAC : (d <= -0.3 ? 0xFDA4AF : 0xD4C5CE);
                draw_text(dbuf, { x0 + 14, 246, x1 - 12, 266 }, tf_label, col);
            } else if (has_prev && prev_val <= 0.05 && cur_val > 0.05) {
                draw_text(L"New this session", { x0 + 14, 246, x1 - 12, 266 }, tf_label, 0x86EFAC);
            } else {
                draw_text(L"Baseline recorded", { x0 + 14, 246, x1 - 12, 266 }, tf_label, 0x7A6874);
            }
        };

        wchar_t ms_buf[48] = {};
        if (curr_session.avg_frame_ms > 0.1) swprintf_s(ms_buf, L"%.1f ms/frame", curr_session.avg_frame_ms);
        draw_fps_card(118, 310, L"AVG GAMEPLAY FPS", curr_session.avg_fps, prev_session.avg_fps, prev_session.valid, L"N/A", ms_buf);
        draw_fps_card(322, 514, L"DISPLAY FPS (FSR FG)", curr_session.display_fps, prev_session.display_fps, prev_session.valid, L"OFF",
                      curr_session.display_fps > 0.1 ? L"Frame Generation ON" : L"Frame Generation OFF");
        draw_fps_card(526, 718, L"1% LOW FPS", curr_session.low_1pct_fps, prev_session.low_1pct_fps, prev_session.valid, L"N/A", L"Worst 1% frames");
        draw_fps_card(730, 922, L"PEAK FPS", curr_session.peak_fps, prev_session.peak_fps, prev_session.valid, L"N/A", L"Highest recorded");

        // 2x2 Detailed Diagnostics Grid (y = 290..532)
        // Card 1: GPU Utilization & Bottleneck
        fill_round({ 118, 290, 514, 404 }, 0x18141E, 10.0f);
        stroke_round({ 118, 290, 514, 404 }, 0x2F2230, 10.0f);
        draw_text(L"GPU UTILIZATION & BOTTLENECK", { 134, 302, 496, 320 }, tf_label, 0xD9A3AE);
        const wchar_t* bn_label = (curr_session.gpu_busy_pct >= 93) ? L"GPU-Bound"
                                : (curr_session.gpu_busy_pct >= 80 ? L"Balanced" : L"CPU-Bound");
        wchar_t gpu_buf[128];
        swprintf_s(gpu_buf, L"%d%% GPU Busy   (%s)", curr_session.gpu_busy_pct, bn_label);
        draw_text(gpu_buf, { 134, 326, 496, 350 }, tf_h2, 0xFDF2F4);
        // Progress bar
        fill_round({ 134, 356, 496, 366 }, 0x261E2A, 4.0f);
        float gpu_frac = std::clamp(curr_session.gpu_busy_pct / 100.0f, 0.0f, 1.0f);
        if (gpu_frac > 0.01f) {
            fill_round({ 134, 356, 134 + (496 - 134) * gpu_frac, 366 }, 0xC66381, 4.0f);
        }
        swprintf_s(gpu_buf, L"Avg Draws/Frame: %d   |   Last GPU Busy: %d%%",
                   curr_session.avg_draws, prev_session.valid ? prev_session.gpu_busy_pct : 0);
        draw_text(gpu_buf, { 134, 376, 496, 396 }, tf_muted, 0x9C8894);

        // Card 2: Hitches & Stability
        fill_round({ 526, 290, 922, 404 }, 0x18141E, 10.0f);
        stroke_round({ 526, 290, 922, 404 }, 0x2F2230, 10.0f);
        draw_text(L"HITCHES (>=250ms) & STABILITY", { 542, 302, 904, 320 }, tf_label, 0xD9A3AE);
        wchar_t hitch_buf[128];
        if (prev_session.valid) {
            int dh = curr_session.hitch_count - prev_session.hitch_count;
            swprintf_s(hitch_buf, L"%d Hitches   (%+d vs last %d)", curr_session.hitch_count, dh, prev_session.hitch_count);
        } else {
            swprintf_s(hitch_buf, L"%d Hitches detected", curr_session.hitch_count);
        }
        draw_text(hitch_buf, { 542, 326, 904, 350 }, tf_h2, 0xFDF2F4);
        swprintf_s(hitch_buf, L"Worst Hitch: %.0f ms   |   Exit: %s", curr_session.max_hitch_ms, curr_session.exit_status.c_str());
        draw_text(hitch_buf, { 542, 354, 904, 374 }, tf_body, curr_session.crashed ? 0xFDA4AF : 0xD4C5CE);
        draw_text(explain_crash_code(curr_session.exit_status), { 542, 376, 904, 398 }, tf_muted, curr_session.crashed ? 0xFDA4AF : 0x9C8894);

        // Card 3: System RAM & GPU VRAM
        fill_round({ 118, 416, 514, 530 }, 0x18141E, 10.0f);
        stroke_round({ 118, 416, 514, 530 }, 0x2F2230, 10.0f);
        draw_text(L"MEMORY & VRAM FOOTPRINT", { 134, 428, 496, 446 }, tf_label, 0xD9A3AE);
        wchar_t mem_buf[128];
        swprintf_s(mem_buf, L"Peak RAM: %.2f GB   |   VRAM: %d / %d MB",
                   curr_session.peak_ram_gb, curr_session.peak_vram_mb, curr_session.vram_budget_mb);
        draw_text(mem_buf, { 134, 452, 496, 476 }, tf_h2, 0xFDF2F4);
        // VRAM bar
        fill_round({ 134, 482, 496, 492 }, 0x261E2A, 4.0f);
        float vram_frac = (curr_session.vram_budget_mb > 0)
            ? std::clamp((float)curr_session.peak_vram_mb / (float)curr_session.vram_budget_mb, 0.0f, 1.0f)
            : 0.0f;
        if (vram_frac > 0.01f) {
            uint32_t vcol = (vram_frac > 0.88f) ? 0xF43F5E : 0x38BDF8;
            fill_round({ 134, 482, 134 + (496 - 134) * vram_frac, 492 }, vcol, 4.0f);
        }
        swprintf_s(mem_buf, L"Min Free RAM: %.2f GB   |   Peak Pagefile: %d MB",
                   curr_session.min_free_ram_gb, curr_session.peak_pagefile_mb);
        draw_text(mem_buf, { 134, 502, 496, 522 }, tf_muted, 0x9C8894);

        // Card 4: Texture Health & Build Info
        fill_round({ 526, 416, 922, 530 }, 0x18141E, 10.0f);
        stroke_round({ 526, 416, 922, 530 }, 0x2F2230, 10.0f);
        draw_text(L"TEXTURE HEALTH & PORT BUILD", { 542, 428, 904, 446 }, tf_label, 0xD9A3AE);
        wchar_t tex_buf[128];
        swprintf_s(tex_buf, L"Textures Streamed: %d OK   |   OOM Drops: %d",
                   curr_session.tex_flip_ok, curr_session.tex_null_no_room);
        draw_text(tex_buf, { 542, 452, 904, 476 }, tf_h2, curr_session.tex_null_no_room > 0 ? 0xFDA4AF : 0x86EFAC);
        std::wstring build_line = L"Port Version: " + curr_session.version + L"   |   Launcher: " + std::wstring(LAUNCHER_VERSION);
        draw_text(build_line, { 542, 482, 904, 502 }, tf_body, 0xD4C5CE);
        draw_text(L"100% local telemetry — click Copy Discord Summary to share.", { 542, 504, 904, 522 }, tf_muted, 0x9C8894);
    }

    void render() {
        ensure_rt();
        if (!rt) return;

        rt->BeginDraw();
        rt->Clear(rgba(0x0A090C));

        if (is_rip_active()) {
            render_rip_overlay();
            render_buttons();
        } else {
            render_sidebar();
            switch (active_tab) {
                case Tab::Play:        render_play_tab(); break;
                case Tab::Ports:       render_ports_tab(); break;
                case Tab::Multiplayer: render_multiplayer_tab(); break;
                case Tab::AmericasM:   render_americasm_tab(); break;
                case Tab::Settings:    render_settings_tab(); break;
                case Tab::Profiles:    render_profiles_tab(); break;
                case Tab::Saves:       render_saves_tab(); break;
                case Tab::Install:     render_install_tab(); break;
                case Tab::Logs:        render_logs_tab(); break;
            }
            render_bottom_bar();
            if (!show_session_summary) {
                render_buttons();
            }
            if (is_custom_manifest_url(live_manifest_url())) {
                ID2D1SolidColorBrush* wb = nullptr;
                rt->CreateSolidColorBrush(rgba(0x7F1D1D, 0.96f), &wb);
                rt->FillRectangle(D2D1::RectF(SIDEBAR_W + 1, 0.0f, (float)WIN_W, 28.0f), wb);
                wb->Release();
                draw_line(SIDEBAR_W + 1, 28.0f, (float)WIN_W, 28.0f, 0xF43F5E);
                draw_text(L"Make sure you are using the valid update nodes otherwise you might install malware without knowing it!",
                          { SIDEBAR_W + 14.0f, 5.0f, (float)WIN_W - 14.0f, 25.0f }, tf_label, 0xFFE4E6);
            }
            if (show_session_summary) {
                render_session_summary_overlay();
                render_buttons();
            }
        }

        if (rt->EndDraw() == D2DERR_RECREATE_TARGET) {
            if (logo_bmp) { logo_bmp->Release(); logo_bmp = nullptr; }
            rt->Release();
            rt = nullptr;
        }
    }

    BtnId hit_test(float x, float y) {
        for (const auto& b : buttons) {
            if (x >= b.rect.left && x <= b.rect.right && y >= b.rect.top && y <= b.rect.bottom) {
                return b.id;
            }
        }
        return BtnId::None;
    }

    static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        LauncherApp* app = reinterpret_cast<LauncherApp*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (msg == WM_NCCREATE) {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            app = reinterpret_cast<LauncherApp*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(app));
            return DefWindowProcW(hwnd, msg, wp, lp);
        }
        if (!app) return DefWindowProcW(hwnd, msg, wp, lp);

        switch (msg) {
            case WM_PAINT: {
                PAINTSTRUCT ps;
                BeginPaint(hwnd, &ps);
                app->render();
                EndPaint(hwnd, &ps);
                return 0;
            }
            case WM_COMMAND: {
                if (LOWORD(wp) == ID_EDIT_MANIFEST && HIWORD(wp) == EN_CHANGE) {
                    app->rebuild_buttons();
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                if (LOWORD(wp) == ID_EDIT_AM_SEARCH && HIWORD(wp) == EN_CHANGE) {
                    app->am_page = 0;
                    app->rebuild_buttons();
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                return 0;
            }
            case WM_CTLCOLOREDIT: {
                HDC hdc = (HDC)wp;
                SetTextColor(hdc, RGB(253, 242, 244));
                SetBkColor(hdc, RGB(20, 18, 24));
                return (LRESULT)app->edit_bg_brush;
            }
            case WM_SETCURSOR: {
                if (LOWORD(lp) == HTCLIENT && app->hovered != BtnId::None) {
                    SetCursor(LoadCursorW(nullptr, IDC_HAND));
                    return TRUE;
                }
                return DefWindowProcW(hwnd, msg, wp, lp);
            }
            case WM_MOUSEMOVE: {
                BtnId h = app->hit_test((float)GET_X_LPARAM(lp), (float)GET_Y_LPARAM(lp));
                if (h != app->hovered) {
                    app->hovered = h;
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                return 0;
            }
            case WM_LBUTTONDOWN:
                app->pressed = app->hit_test((float)GET_X_LPARAM(lp), (float)GET_Y_LPARAM(lp));
                return 0;
            case WM_LBUTTONUP: {
                BtnId h = app->hit_test((float)GET_X_LPARAM(lp), (float)GET_Y_LPARAM(lp));
                if (h != BtnId::None && h == app->pressed) {
                    for (const auto& b : app->buttons) {
                        if (b.id == h && b.enabled) {
                            app->handle_click(h);
                            break;
                        }
                    }
                }
                app->pressed = BtnId::None;
                return 0;
            }
            case WM_TIMER:
                app->poll_game_lifecycle();
                if (!app->show_session_summary) {
                    app->refresh_verification();
                }
                return 0;
            case WM_APP_REFRESH:
                if (wp == 1) {
                    app->sync_tab_controls();
                    app->refresh_verification();
                } else {
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                return 0;
            case WM_DESTROY:
                app->sync_config_from_ui();
                PostQuitMessage(0);
                return 0;
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
    void apply_cli_profile(const std::wstring& prof_name, bool temp_only) {
        if (prof_name.empty()) return;
        for (int i = 0; i < (int)cfg.profiles.size(); ++i) {
            if (_wcsicmp(cfg.profiles[i].name.c_str(), prof_name.c_str()) == 0) {
                if (temp_only && cfg.temp_saved_active_profile < 0) {
                    cfg.temp_saved_active_profile = cfg.active_profile;
                    cfg.temp_saved_player_name = cfg.player_name;
                    cfg.temp_saved_server_addr = cfg.server_addr;
                } else if (!temp_only) {
                    cfg.temp_saved_active_profile = -1;
                }
                cfg.active_profile = i;
                cfg.player_name = cfg.profiles[i].player_name;
                cfg.server_addr = cfg.profiles[i].server_addr;
                if (!temp_only) save_launcher_config(cfg);
                add_log(std::wstring(temp_only ? L"Temporary session profile: " : L"Active profile: ") + cfg.profiles[i].name);
                rebuild_buttons();
                InvalidateRect(hwnd, nullptr, FALSE);
                break;
            }
        }
    }

    void apply_quick_join_room(const std::wstring& room) {
        if (room.empty()) return;
        cfg.server_addr = L"tunnel://" + room;
        if (edit_server) SetWindowTextW(edit_server, cfg.server_addr.c_str());
        save_launcher_config(cfg);
        if (!cfg.game_dir.empty()) {
            write_multiplayer_toml(cfg.game_dir, cfg.server_addr, cfg.player_name, cfg.auth_token, true);
        }
        active_tab = Tab::Multiplayer;
        mp_view = 0;
        add_log(L"Quick-Join URI received: " + cfg.server_addr + L" (ready to launch!)");
        if (edit_server) ShowWindow(edit_server, SW_SHOW);
        rebuild_buttons();
        InvalidateRect(hwnd, nullptr, FALSE);
    }
};

int WINAPI wWinMain(HINSTANCE hinst, HINSTANCE, PWSTR cmdline, int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    audacity::register_audacity6_uri_protocol();
    LauncherApp app;
    if (!app.init(hinst)) return 1;
    std::wstring cli_prof;
    bool cli_prof_temp = false;
    if (audacity::parse_cli_profile_arg(cmdline, cli_prof, cli_prof_temp)) {
        app.apply_cli_profile(cli_prof, cli_prof_temp);
    }
    std::wstring qj_room = audacity::parse_quick_join_uri(cmdline);
    if (!qj_room.empty()) {
        app.apply_quick_join_room(qj_room);
    }

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}
