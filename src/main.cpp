#include "backend.h"
#include "config.h"
#include "logo_data.h"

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

constexpr int ID_EDIT_MANIFEST = 1001;
constexpr int ID_EDIT_SERVER   = 1002;
constexpr int ID_EDIT_NAME     = 1003;

enum class Tab {
    Play,
    Multiplayer,
    Settings,
    Profiles,
    Install,
    Logs,
};

enum class BtnId {
    None,
    TabPlay,
    TabMultiplayer,
    TabSettings,
    TabProfiles,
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
    // Settings toggles
    Res900p,
    Res1080p,
    Res1440p,
    TargetSeriesS,
    TargetSeriesX,
    ModePerf,
    ModeQuality,
    ModeSafe,
    ToggleFrameGen,
    ToggleHud,
    ToggleSkipIntro,
    ToggleAutoWarm,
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
};

enum class BtnStyle {
    NavItem,
    PrimaryAccent,
    SecondaryDark,
    DangerSubtle,
    PillToggle,
    TextLink,
    ProfileCard,
};

struct UiButton {
    BtnId id = BtnId::None;
    D2D1_RECT_F rect = {};
    std::wstring label;
    std::wstring sublabel;
    BtnStyle style = BtnStyle::SecondaryDark;
    bool enabled = true;
    bool active = false;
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
        gpu_label = detect_primary_gpu_label();

        edit_server = CreateWindowExW(0, L"EDIT", cfg.server_addr.c_str(),
            WS_CHILD | ES_AUTOHSCROLL,
            274, 174, 330, 22, hwnd, (HMENU)(INT_PTR)ID_EDIT_SERVER, hinst, nullptr);
        edit_name = CreateWindowExW(0, L"EDIT", cfg.player_name.c_str(),
            WS_CHILD | ES_AUTOHSCROLL,
            638, 174, 344, 22, hwnd, (HMENU)(INT_PTR)ID_EDIT_NAME, hinst, nullptr);
        edit_manifest = CreateWindowExW(0, L"EDIT", cfg.manifest_url.c_str(),
            WS_CHILD | ES_AUTOHSCROLL,
            274, 488, 514, 22, hwnd, (HMENU)(INT_PTR)ID_EDIT_MANIFEST, hinst, nullptr);

        SendMessageW(edit_server, WM_SETFONT, (WPARAM)edit_font, TRUE);
        SendMessageW(edit_name, WM_SETFONT, (WPARAM)edit_font, TRUE);
        SendMessageW(edit_manifest, WM_SETFONT, (WPARAM)edit_font, TRUE);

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
        bool rip = is_rip_active();
        ShowWindow(edit_server,   (!rip && active_tab == Tab::Multiplayer) ? SW_SHOW : SW_HIDE);
        ShowWindow(edit_name,     (!rip && active_tab == Tab::Multiplayer) ? SW_SHOW : SW_HIDE);
        ShowWindow(edit_manifest, (!rip && active_tab == Tab::Install)     ? SW_SHOW : SW_HIDE);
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
        bool ready = verify.ready_to_play && !busy.load();
        bool mp_ready = ready && discord_verified.load();
        bool server_ok = verify.server_available && !busy.load();
        bool hosting = procs.is_server_running();

        buttons.clear();

        if (is_rip_active()) {
            buttons.push_back({ BtnId::DismissRip, { 420, 468, 620, 510 }, L"Continue Offline", L"", BtnStyle::SecondaryDark, true, false });
            return;
        }

        // Sidebar Navigation
        buttons.push_back({ BtnId::TabPlay,        { 14, 92,  SIDEBAR_W - 14, 128 }, L"Play",        L"", BtnStyle::NavItem, true, active_tab == Tab::Play });
        buttons.push_back({ BtnId::TabMultiplayer, { 14, 132, SIDEBAR_W - 14, 168 }, L"Multiplayer", L"", BtnStyle::NavItem, true, active_tab == Tab::Multiplayer });
        buttons.push_back({ BtnId::TabSettings,    { 14, 172, SIDEBAR_W - 14, 208 }, L"Settings",    L"", BtnStyle::NavItem, true, active_tab == Tab::Settings });
        buttons.push_back({ BtnId::TabProfiles,    { 14, 212, SIDEBAR_W - 14, 248 }, L"Profiles",    L"", BtnStyle::NavItem, true, active_tab == Tab::Profiles });
        buttons.push_back({ BtnId::TabInstall,     { 14, 252, SIDEBAR_W - 14, 288 }, L"Install",     L"", BtnStyle::NavItem, true, active_tab == Tab::Install });
        buttons.push_back({ BtnId::TabLogs,        { 14, 292, SIDEBAR_W - 14, 328 }, L"Console",     L"", BtnStyle::NavItem, true, active_tab == Tab::Logs });

        // Persistent Bottom Launch Bar (across all tabs!)
        buttons.push_back({ BtnId::LaunchPrimary, { 846, BOTTOM_BAR_Y + 15, 1004, BOTTOM_BAR_Y + 61 },
            L"\x25B6  LAUNCH", L"", BtnStyle::PrimaryAccent, ready, false });
        if (hosting) {
            buttons.push_back({ BtnId::Disconnect, { 746, BOTTOM_BAR_Y + 15, 836, BOTTOM_BAR_Y + 61 },
                L"Stop", L"", BtnStyle::DangerSubtle, !busy.load(), false });
        } else {
            buttons.push_back({ BtnId::HostServer, { 730, BOTTOM_BAR_Y + 15, 836, BOTTOM_BAR_Y + 61 },
                L"Host :30120", L"", BtnStyle::SecondaryDark, server_ok, false });
        }

        if (active_tab == Tab::Play) {
            // Quick action buttons on hero
            buttons.push_back({ BtnId::PlaySingleplayer, { 264, 286, 464, 330 }, L"Play Singleplayer", L"", BtnStyle::SecondaryDark, ready, false });
            if (discord_verified.load()) {
                buttons.push_back({ BtnId::QuickJoin, { 476, 286, 676, 330 }, L"Join Multiplayer", L"", BtnStyle::SecondaryDark, mp_ready, false });
            } else {
                buttons.push_back({ BtnId::ConnectDiscord, { 476, 286, 686, 330 },
                    auth_polling.load() ? L"Waiting for Discord..." : L"Connect Discord (MP)",
                    L"", BtnStyle::SecondaryDark, !auth_polling.load(), false });
            }
            if (!verify.ready_to_play || update_available.load()) {
                buttons.push_back({ BtnId::BannerInstallAction, { 846, 360, 990, 398 },
                    verify.ready_to_play ? L"Update Now" : L"Install Now",
                    L"", BtnStyle::PrimaryAccent, !busy.load(), false });
            }
            // Quick links inside 4-column info strip
            buttons.push_back({ BtnId::LinkProfiles, { 384, 444, 444, 464 }, L"Manage >",    L"", BtnStyle::TextLink, true, false });
            buttons.push_back({ BtnId::LinkSettings, { 576, 444, 646, 464 }, L"Configure >", L"", BtnStyle::TextLink, true, false });
            buttons.push_back({ BtnId::LinkInstall,  { 768, 444, 830, 464 }, L"Inspect >",   L"", BtnStyle::TextLink, true, false });
        } else if (active_tab == Tab::Multiplayer) {
            buttons.push_back({ BtnId::QuickJoin,  { 264, 238, 488, 282 },
                discord_verified.load() ? L"Join Server" : L"Link Discord to Join",
                L"", BtnStyle::PrimaryAccent, mp_ready, false });
            buttons.push_back({ BtnId::HostServer, { 502, 238, 738, 282 }, hosting ? L"Server Running (:30120)" : L"Host Dedicated Server", L"", BtnStyle::SecondaryDark, server_ok, hosting });
            buttons.push_back({ BtnId::Disconnect, { 752, 238, 996, 282 }, L"Disconnect / Stop", L"", BtnStyle::DangerSubtle, !busy.load(), false });
            if (discord_verified.load()) {
                buttons.push_back({ BtnId::UnlinkDiscord, { 836, 330, 976, 366 }, L"Unlink Discord", L"", BtnStyle::DangerSubtle, true, false });
            } else {
                buttons.push_back({ BtnId::ConnectDiscord, { 776, 330, 976, 366 },
                    auth_polling.load() ? L"Waiting for Browser..." : L"Connect Discord",
                    L"", BtnStyle::PrimaryAccent, !auth_polling.load(), false });
            }
        } else if (active_tab == Tab::Settings) {
            // Row 1: Resolution pills
            buttons.push_back({ BtnId::Res900p,  { 264, 152, 366, 184 }, L"1600x900",  L"", BtnStyle::PillToggle, true, cfg.resolution == L"1600x900" });
            buttons.push_back({ BtnId::Res1080p, { 374, 152, 484, 184 }, L"1920x1080", L"", BtnStyle::PillToggle, true, cfg.resolution == L"1920x1080" });
            buttons.push_back({ BtnId::Res1440p, { 492, 152, 602, 184 }, L"2560x1440", L"", BtnStyle::PillToggle, true, cfg.resolution == L"2560x1440" });
            // Target Console pills
            buttons.push_back({ BtnId::TargetSeriesS, { 646, 152, 814, 184 }, L"Profile S (Balanced)", L"", BtnStyle::PillToggle, true, cfg.console_target == L"series-s" });
            buttons.push_back({ BtnId::TargetSeriesX, { 822, 152, 996, 184 }, L"Profile X (High)",     L"", BtnStyle::PillToggle, true, cfg.console_target == L"series-x" });
            // Row 2: Mode pills + FrameGen + HUD toggles
            buttons.push_back({ BtnId::ModePerf,    { 264, 224, 378, 256 }, L"Performance", L"", BtnStyle::PillToggle, true, cfg.perf_mode == L"Performance" });
            buttons.push_back({ BtnId::ModeQuality, { 386, 224, 486, 256 }, L"Quality",     L"", BtnStyle::PillToggle, true, cfg.perf_mode == L"Quality" });
            buttons.push_back({ BtnId::ModeSafe,    { 494, 224, 586, 256 }, L"Safe",        L"", BtnStyle::PillToggle, true, cfg.perf_mode == L"Safe" });
            buttons.push_back({ BtnId::ToggleFrameGen, { 646, 224, 814, 256 }, cfg.frame_gen ? L"FSR 3 FrameGen: ON" : L"FSR 3 FrameGen: OFF", L"", BtnStyle::PillToggle, true, cfg.frame_gen });
            buttons.push_back({ BtnId::ToggleHud,      { 822, 224, 996, 256 }, cfg.show_hud  ? L"F3 Perf HUD: ON"    : L"F3 Perf HUD: OFF",    L"", BtnStyle::PillToggle, true, cfg.show_hud });
            // Row 3: Game & Cache toggles + Warm Shaders button
            buttons.push_back({ BtnId::ToggleSkipIntro, { 264, 330, 504, 366 }, cfg.skip_intro ? L"Skip Starting Intro: ON"  : L"Skip Starting Intro: OFF",  L"", BtnStyle::PillToggle, true, cfg.skip_intro });
            buttons.push_back({ BtnId::ToggleAutoWarm,  { 520, 330, 774, 366 }, cfg.auto_warm  ? L"Auto-Warm Shaders: ON"   : L"Auto-Warm Shaders: OFF",   L"", BtnStyle::PillToggle, true, cfg.auto_warm });
            buttons.push_back({ BtnId::WarmShaders,     { 792, 330, 996, 366 }, L"Warm Shaders Now", L"", BtnStyle::SecondaryDark, ready, false });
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
        } else if (active_tab == Tab::Install) {
            buttons.push_back({ BtnId::BrowseFolder,   { 766, 130, 878, 166 }, L"Browse...", L"", BtnStyle::SecondaryDark, !busy.load(), false });
            buttons.push_back({ BtnId::Reverify,       { 888, 130, 996, 166 }, L"Verify",    L"", BtnStyle::SecondaryDark, !busy.load(), false });
            buttons.push_back({ BtnId::DownloadUpdate, { 810, 478, 996, 518 }, busy.load() ? L"Downloading..." : (verify.ready_to_play ? L"Update Now" : L"Install / Sync"), L"", BtnStyle::PrimaryAccent, !busy.load(), false });
            if (is_custom_manifest_url(live_manifest_url())) {
                buttons.push_back({ BtnId::ResetOfficialNode, { 684, 452, 798, 472 }, L"Reset Official >", L"", BtnStyle::TextLink, true, false });
            }
        }
    }

    void refresh_verification() {
        verify = verify_installation(cfg.game_dir);
        cache_stats = scan_cache_stats(cfg.game_dir);
        last_run = read_last_run_info(cfg.game_dir);
        rebuild_buttons();
        InvalidateRect(hwnd, nullptr, FALSE);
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
            case BtnId::TabMultiplayer: switch_tab(Tab::Multiplayer); break;
            case BtnId::TabSettings:    switch_tab(Tab::Settings); break;
            case BtnId::TabProfiles:    switch_tab(Tab::Profiles); break;
            case BtnId::TabInstall:     switch_tab(Tab::Install); break;
            case BtnId::TabLogs:        switch_tab(Tab::Logs); break;
            case BtnId::LinkProfiles:   switch_tab(Tab::Profiles); break;
            case BtnId::LinkSettings:   switch_tab(Tab::Settings); break;
            case BtnId::LinkInstall:    switch_tab(Tab::Install); break;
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
            case BtnId::LaunchPrimary: {
                bool auto_mp = current_profile().auto_connect;
                if (auto_mp && !discord_verified.load()) {
                    add_log(L"Online Multiplayer requires a linked Verified Discord Account! Click Connect Discord.");
                    switch_tab(Tab::Multiplayer);
                    break;
                }
                write_multiplayer_toml(cfg.game_dir, cfg.server_addr, cfg.player_name, cfg.auth_token, auto_mp);
                procs.launch_game(cfg.game_dir, cfg, msg);
                add_log(msg);
                break;
            }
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
                write_multiplayer_toml(cfg.game_dir, cfg.server_addr, cfg.player_name, cfg.auth_token, false);
                procs.launch_game(cfg.game_dir, cfg, msg);
                add_log(msg);
                break;
            case BtnId::QuickJoin:
                write_multiplayer_toml(cfg.game_dir, cfg.server_addr, cfg.player_name, cfg.auth_token, true);
                add_log(L"Joining " + cfg.server_addr + L" as " + cfg.player_name + L"...");
                procs.launch_game(cfg.game_dir, cfg, msg);
                add_log(msg);
                break;
            case BtnId::HostServer:
                procs.start_server(cfg.game_dir, msg);
                add_log(msg);
                refresh_verification();
                break;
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
            case BtnId::TargetSeriesS: cfg.console_target = L"series-s"; save_launcher_config(cfg); rebuild_buttons(); InvalidateRect(hwnd, nullptr, FALSE); break;
            case BtnId::TargetSeriesX: cfg.console_target = L"series-x"; save_launcher_config(cfg); rebuild_buttons(); InvalidateRect(hwnd, nullptr, FALSE); break;
            case BtnId::ModePerf:      cfg.perf_mode = L"Performance"; save_launcher_config(cfg); rebuild_buttons(); InvalidateRect(hwnd, nullptr, FALSE); break;
            case BtnId::ModeQuality:   cfg.perf_mode = L"Quality";     save_launcher_config(cfg); rebuild_buttons(); InvalidateRect(hwnd, nullptr, FALSE); break;
            case BtnId::ModeSafe:      cfg.perf_mode = L"Safe";        save_launcher_config(cfg); rebuild_buttons(); InvalidateRect(hwnd, nullptr, FALSE); break;
            case BtnId::ToggleFrameGen:  cfg.frame_gen  = !cfg.frame_gen;  save_launcher_config(cfg); rebuild_buttons(); InvalidateRect(hwnd, nullptr, FALSE); break;
            case BtnId::ToggleHud:       cfg.show_hud   = !cfg.show_hud;   save_launcher_config(cfg); rebuild_buttons(); InvalidateRect(hwnd, nullptr, FALSE); break;
            case BtnId::ToggleSkipIntro: cfg.skip_intro = !cfg.skip_intro; save_launcher_config(cfg); rebuild_buttons(); InvalidateRect(hwnd, nullptr, FALSE); break;
            case BtnId::ToggleAutoWarm:  cfg.auto_warm  = !cfg.auto_warm;  save_launcher_config(cfg); rebuild_buttons(); InvalidateRect(hwnd, nullptr, FALSE); break;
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
        std::wstring st_title = busy.load() ? L"Downloading..." : (hosting ? L"Hosting :30120" : (verify.ready_to_play ? L"Build Verified" : L"Setup Required"));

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
            fill_round({ 256, BOTTOM_BAR_Y + 18, 260, BOTTOM_BAR_Y + 56 }, verify.ready_to_play ? 0xC66381 : 0xF59E0B, 2.0f);
            std::wstring hdr = verify.ready_to_play
                ? (L"READY  |  PROFILE: " + current_profile().name)
                : L"SETUP REQUIRED  |  OPEN INSTALL TAB";
            draw_text(hdr, { 272, BOTTOM_BAR_Y + 16, 718, BOTTOM_BAR_Y + 34 }, tf_label, 0xD9A3AE);
            std::wstring last = L"Click Launch to start Audacity6 with your active profile.";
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
            ? L"Installation verified. Use Launch below for your active profile, or pick Singleplayer / Multiplayer directly."
            : L"Core Audacity6 files are missing. Open the Install tab to select your folder or fetch missing files.";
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
                ? (L"UPDATE AVAILABLE" + ver)
                : (L"NEW INSTALL READY" + ver);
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

        // Col 4: Target
        draw_text(L"TARGET", { 854, sy + 16, 990, sy + 34 }, tf_label, 0x9C8894);
        draw_text(cfg.console_target == L"series-x" ? L"Profile X (High)" : L"Profile S (Balanced)",
                  { 854, sy + 44, 994, sy + 72 }, tf_h2, 0xFDF2F4);
        draw_text(cfg.show_hud ? L"Auto-Tuned  |  F3 HUD" : L"Auto-Tuned  |  HUD Off",
                  { 854, sy + 76, 994, sy + 98 }, tf_muted, 0x8F7C88);
    }

    void render_multiplayer_tab() {
        draw_text(L"Multiplayer", { 264, 34, 700, 68 }, tf_hero, 0xFDF2F4);
        draw_text(L"Connect to a dedicated Audacity6 UDP server or host one locally for friends.", { 264, 76, 960, 100 }, tf_body, 0x9C8894);
        draw_line(264, 114, 1004, 114, 0x241E28);

        draw_text(L"SERVER ADDRESS (IP : PORT)", { 264, 138, 580, 156 }, tf_label, 0xD9A3AE);
        fill_round({ 264, 164, 614, 204 }, 0x141218, 8.0f);
        stroke_round({ 264, 164, 614, 204 }, 0x322838, 8.0f);

        draw_text(L"PLAYER NAME", { 628, 138, 980, 156 }, tf_label, 0xD9A3AE);
        fill_round({ 628, 164, 996, 204 }, 0x141218, 8.0f);
        stroke_round({ 628, 164, 996, 204 }, 0x322838, 8.0f);

        fill_round({ 264, 310, 996, 404 }, 0x141218, 10.0f);
        stroke_round({ 264, 310, 996, 404 }, discord_verified.load() ? 0x34D399 : 0xC66381, 10.0f);
        draw_text(L"DISCORD ACCOUNT (REQUIRED FOR ONLINE MULTIPLAYER)", { 286, 324, 760, 342 }, tf_label, 0xD9A3AE);
        if (discord_verified.load()) {
            draw_dot(292, 366, 4.5f, 0x34D399);
            draw_text(L"Verified Account Linked: " + cfg.discord_username + L" (ID: " + cfg.discord_id + L")",
                      { 308, 355, 820, 380 }, tf_h2, 0x34D399);
        } else {
            draw_dot(292, 366, 4.5f, 0xF59E0B);
            draw_text(L"Not connected — click Connect Discord to unlock Online Multiplayer",
                      { 308, 355, 766, 380 }, tf_body, 0xF5E6EA);
        }

        fill_round({ 264, 420, 996, 558 }, 0x141218, 10.0f);
        stroke_round({ 264, 420, 996, 558 }, 0x28202D, 10.0f);
        draw_text(L"MULTIPLAYER GUIDE", { 286, 436, 600, 454 }, tf_label, 0xD9A3AE);
        draw_text(L"1. Run /verify with a gameplay screenshot or video in our Discord to get the Verified Account role.", { 286, 462, 976, 484 }, tf_body, 0xE8D4DB);
        draw_text(L"2. Click Connect Discord above — your browser opens Discord OAuth2 and unlocks Join Server automatically.", { 286, 488, 976, 510 }, tf_body, 0xE8D4DB);
        draw_text(L"3. In-game, press F10 to connect/disconnect and F11 to send a live position ping to all players.", { 286, 514, 976, 536 }, tf_body, 0xE8D4DB);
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

        // Bottom-Right Logo Position label (always visible)
        draw_text(L"LOGO POSITION (ALWAYS VISIBLE)", { 646, 516, 996, 534 }, tf_label, 0xD9A3AE);
    }

    void render_profiles_tab() {
        draw_text(L"Profiles", { 264, 34, 700, 68 }, tf_hero, 0xFDF2F4);
        draw_text(L"Pick an active profile. The bottom Launch button automatically uses the selected profile.", { 264, 76, 980, 100 }, tf_body, 0x9C8894);
        draw_line(264, 114, 1004, 114, 0x241E28);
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
                case Tab::Multiplayer: render_multiplayer_tab(); break;
                case Tab::Settings:    render_settings_tab(); break;
                case Tab::Profiles:    render_profiles_tab(); break;
                case Tab::Install:     render_install_tab(); break;
                case Tab::Logs:        render_logs_tab(); break;
            }
            render_bottom_bar();
            render_buttons();
            if (is_custom_manifest_url(live_manifest_url())) {
                ID2D1SolidColorBrush* wb = nullptr;
                rt->CreateSolidColorBrush(rgba(0x7F1D1D, 0.96f), &wb);
                rt->FillRectangle(D2D1::RectF(SIDEBAR_W + 1, 0.0f, (float)WIN_W, 28.0f), wb);
                wb->Release();
                draw_line(SIDEBAR_W + 1, 28.0f, (float)WIN_W, 28.0f, 0xF43F5E);
                draw_text(L"Make sure you are using the valid update nodes otherwise you might install malware without knowing it!",
                          { SIDEBAR_W + 14.0f, 5.0f, (float)WIN_W - 14.0f, 25.0f }, tf_label, 0xFFE4E6);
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
                app->refresh_verification();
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
};

int WINAPI wWinMain(HINSTANCE hinst, HINSTANCE, PWSTR, int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    LauncherApp app;
    if (!app.init(hinst)) return 1;

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}
