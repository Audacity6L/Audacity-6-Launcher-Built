#pragma once

#include "config.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

namespace audacity {

struct LanguagePack {
    std::string code;
    std::wstring display_name;
    bool rtl = false;
    std::unordered_map<std::string, std::wstring> strings;
};

class I18n {
public:
    void init() {
        packs_.clear();
        register_builtins();
        load_external_locales();
    }

    const std::vector<LanguagePack>& packs() const { return packs_; }

    int index_of(const std::wstring& code_w) const {
        std::string code = wide_to_utf8(code_w);
        for (int i = 0; i < (int)packs_.size(); ++i) {
            if (packs_[i].code == code) return i;
        }
        return 0;
    }

    void set_language(const std::wstring& code_w) {
        active_ = index_of(code_w);
    }

    std::wstring active_code() const {
        if (packs_.empty()) return L"en";
        return utf8_to_wide(packs_[active_].code);
    }

    std::wstring active_display() const {
        if (packs_.empty()) return L"English";
        return packs_[active_].display_name;
    }

    bool is_rtl() const {
        if (packs_.empty()) return false;
        return packs_[active_].rtl;
    }

    std::wstring cycle(int delta) {
        if (packs_.empty()) return L"en";
        int n = (int)packs_.size();
        active_ = (active_ + delta % n + n) % n;
        return active_code();
    }

    std::wstring tr(const char* key) const {
        if (packs_.empty()) return utf8_to_wide(key);
        std::string k(key);
        auto it = packs_[active_].strings.find(k);
        if (it != packs_[active_].strings.end() && !it->second.empty()) {
            return it->second;
        }
        auto en = packs_[0].strings.find(k);
        if (en != packs_[0].strings.end()) return en->second;
        return utf8_to_wide(key);
    }

private:
    std::vector<LanguagePack> packs_;
    int active_ = 0;

    static void add_pack(
        std::vector<LanguagePack>& out,
        const char* code,
        const char* display_utf8,
        bool rtl,
        std::initializer_list<std::pair<const char*, const char*>> entries
    ) {
        LanguagePack p;
        p.code = code;
        p.display_name = utf8_to_wide(display_utf8);
        p.rtl = rtl;
        for (const auto& [k, v] : entries) {
            p.strings[k] = utf8_to_wide(v);
        }
        out.push_back(std::move(p));
    }

    void register_builtins() {
        // 1. English (default fallback)
        add_pack(packs_, "en", "English", false, {
            {"nav_play", "Play"},
            {"nav_ports", "Ports"},
            {"nav_mp", "Multiplayer"},
            {"nav_settings", "Settings"},
            {"nav_profiles", "Profiles"},
            {"nav_install", "Install"},
            {"nav_console", "Console"},
            {"btn_launch", "\xE2\x96\xB6  LAUNCH"},
            {"btn_host", "Host :30120"},
            {"btn_stop", "Stop"},
            {"btn_sp", "Play Singleplayer"},
            {"btn_join_mp", "Join Multiplayer"},
            {"btn_connect_dc", "Connect Discord (MP)"},
            {"btn_waiting_dc", "Waiting for Discord..."},
            {"btn_install_now", "Install Now"},
            {"btn_update_now", "Update Now"},
            {"btn_install_sync", "Install / Sync"},
            {"btn_downloading", "Downloading..."},
            {"btn_browse", "Browse..."},
            {"btn_verify", "Verify"},
            {"btn_warm", "Warm Shaders Now"},
            {"status_ready", "Build Verified"},
            {"status_setup", "Setup Required"},
            {"status_hosting", "Hosting :30120"},
            {"status_downloading", "Downloading..."},
            {"bar_ready", "READY  |  PROFILE: "},
            {"bar_setup", "SETUP REQUIRED  |  OPEN INSTALL TAB"},
            {"hero_sub_ok", "Installation verified. Use Launch below for your active profile, or pick Singleplayer / Multiplayer directly."},
            {"hero_sub_missing", "Core Audacity6 files are missing. Open the Install tab to select your folder or fetch missing files."},
            {"banner_update", "UPDATE AVAILABLE"},
            {"banner_install", "NEW INSTALL READY"},
            {"col_profile", "SAVE PROFILE"},
            {"col_display", "DISPLAY & UPSCALING"},
            {"col_status", "STATUS"},
            {"col_target", "TARGET"},
            {"ready_to_play", "Ready to play"},
            {"missing_files", "Missing files"},
            {"hdr_settings", "Settings"},
            {"sub_settings", "Configure display, upscaling, shader cache, logo placement, and launcher language."},
            {"lbl_language", "LAUNCHER LANGUAGE (DROP locales/*.json FOR ANY LANGUAGE)"},
            {"lbl_logo_pos", "LOGO POSITION (ALWAYS VISIBLE)"},
            {"hdr_install", "Install & Verification"},
            {"sub_install", "Select your target directory, verify required Audacity6 files, or pull updates from a remote manifest."},
            {"hdr_profiles", "Profiles"},
            {"hdr_mp", "Multiplayer"},
            {"hdr_console", "Console"},
            {"am_title", "AmericasM servers"},
            {"am_sub", "Public servers of AmericasM, a separate multiplayer for GTA VI. Join opens AmericasM, which starts the game with its own runner and settings, not this launcher's."},
            {"am_search", "SEARCH"},
            {"am_refresh", "Refresh"},
            {"am_join", "Join"},
            {"am_get", "Get AmericasM"},
            {"am_loading", "Loading servers..."},
            {"am_offline", "Can't reach americasm.tech"},
            {"am_answer", "americasm.tech sent an answer that is not a server list"},
            {"am_try_again", "Check your connection, then click Refresh."},
            {"am_empty", "No public servers online right now"},
            {"am_no_match", "No server matches your search"},
            {"am_players", "players"},
            {"am_whitelist", "Whitelist"},
            {"am_full", "Full"},
            {"am_missing", "AmericasM isn't installed on this PC. The button above opens americasm.tech in your browser."},
        });

        // 2. Finnish (Suomi)
        add_pack(packs_, "fi", "Suomi (Finnish)", false, {
            {"nav_play", "Pelaa"},
            {"nav_mp", "Moninpeli"},
            {"nav_settings", "Asetukset"},
            {"nav_profiles", "Profiilit"},
            {"nav_install", "Asennus"},
            {"nav_console", "Konsoli"},
            {"btn_launch", "\xE2\x96\xB6  K\xC3\x84YNNIST\xC3\x84"},
            {"btn_host", "Is\xC3\xA4nn\xC3\xB6i :30120"},
            {"btn_stop", "Pys\xC3\xA4yt\xC3\xA4"},
            {"btn_sp", "Yksinpeli"},
            {"btn_join_mp", "Liity moninpeliin"},
            {"btn_connect_dc", "Yhdist\xC3\xA4 Discord (MP)"},
            {"btn_waiting_dc", "Odotetaan Discordia..."},
            {"btn_install_now", "Asenna nyt"},
            {"btn_update_now", "P\xC3\xA4ivit\xC3\xA4 nyt"},
            {"btn_install_sync", "Asenna / Synkronoi"},
            {"btn_downloading", "Ladataan..."},
            {"btn_browse", "Selaa..."},
            {"btn_verify", "Tarkista"},
            {"btn_warm", "Esik\xC3\xA4\xC3\xA4nn\xC3\xA4 varjostimet"},
            {"status_ready", "Asennus OK"},
            {"status_setup", "Asennus vaaditaan"},
            {"status_hosting", "Palvelin :30120"},
            {"status_downloading", "Ladataan..."},
            {"bar_ready", "VALMIS  |  PROFIILI: "},
            {"bar_setup", "ASENNUS VAADITAAN  |  AVAA ASENNUS"},
            {"hero_sub_ok", "Asennus vahvistettu. K\xC3\xA4ynnist\xC3\xA4 alhaalta aktiivisella profiililla tai valitse yksinpeli / moninpeli."},
            {"hero_sub_missing", "Audacity6-tiedostoja puuttuu. Avaa Asennus-v\xC3\xA4lilehti ja lataa puuttuvat tiedostot."},
            {"banner_update", "P\xC3\x84IVITYS SAATAVILLA"},
            {"banner_install", "UUSI ASENNUS VALMIS"},
            {"col_profile", "PROFIILI"},
            {"col_display", "N\xC3\x84YTT\xC3\x96 & SKAALAUS"},
            {"col_status", "TILA"},
            {"col_target", "KOHDE"},
            {"ready_to_play", "Valmis pelattavaksi"},
            {"missing_files", "Tiedostoja puuttuu"},
            {"hdr_settings", "Asetukset"},
            {"sub_settings", "M\xC3\xA4\xC3\xA4rit\xC3\xA4 n\xC3\xA4ytt\xC3\xB6, skaalaus, varjostinv\xC3\xA4limuisti, logon sijainti ja kieli."},
            {"lbl_language", "K\xC3\x84YNNISTIMEN KIELI (LIS\xC3\x84\xC3\x84 locales/*.json)"},
            {"lbl_logo_pos", "LOGON SIJAINTI (AINA N\xC3\x84KYVISS\xC3\x84)"},
            {"hdr_install", "Asennus & tarkistus"},
            {"sub_install", "Valitse kansio, tarkista Audacity6-tiedostot tai lataa p\xC3\xA4ivitykset."},
            {"hdr_profiles", "Profiilit"},
            {"hdr_mp", "Moninpeli"},
            {"hdr_console", "Konsoli"},
            {"am_title", "AmericasM-palvelimet"},
            {"am_sub", "Julkiset palvelimet AmericasM:ssä, joka on erillinen GTA VI -moninpeli. Liity avaa AmericasM:n, joka käynnistää pelin omilla asetuksillaan, ei tämän launcherin."},
            {"am_search", "HAE"},
            {"am_refresh", "Päivitä"},
            {"am_join", "Liity"},
            {"am_get", "Hanki AmericasM"},
            {"am_loading", "Ladataan palvelimia..."},
            {"am_offline", "Ei yhteyttä osoitteeseen americasm.tech"},
            {"am_answer", "americasm.tech lähetti vastauksen, joka ei ole palvelinlista"},
            {"am_try_again", "Tarkista yhteytesi ja napsauta Päivitä."},
            {"am_empty", "Ei julkisia palvelimia juuri nyt"},
            {"am_no_match", "Mikään palvelin ei vastaa hakua"},
            {"am_players", "pelaajaa"},
            {"am_whitelist", "Valkolista"},
            {"am_full", "Täynnä"},
            {"am_missing", "AmericasM ei ole asennettuna tälle tietokoneelle. Yllä oleva painike avaa sivun americasm.tech selaimessa."},
        });

        // 3. Arabic (العربية)
        add_pack(packs_, "ar", "\xD8\xA7\xD9\x84\xD8\xB9\xD8\xB1\xD8\xA8\xD9\x8A\xD8\xA9 (Arabic)", true, {
            {"nav_play", "\xD9\x84\xD8\xB9\xD8\xA8"},
            {"nav_mp", "\xD9\x84\xD8\xB9\xD8\xA8 \xD8\xAC\xD9\x85\xD8\xA7\xD8\xB9\xD9\x8A"},
            {"nav_settings", "\xD8\xA7\xD9\x84\xD8\xA5\xD8\xB9\xD8\xAF\xD8\xA7\xD8\xAF\xD8\xA7\xD8\xAA"},
            {"nav_profiles", "\xD8\xA7\xD9\x84\xD9\x85\xD9\x84\xD9\x81\xD8\xA7\xD8\xAA"},
            {"nav_install", "\xD8\xA7\xD9\x84\xD8\xAA\xD8\xAB\xD8\xA8\xD9\x8A\xD8\xAA"},
            {"nav_console", "\xD8\xA7\xD9\x84\xD8\xB3\xD8\xAC\xD9\x84"},
            {"btn_launch", "\xE2\x96\xB6  \xD8\xAA\xD8\xB4\xD8\xBA\xD9\x8A\xD9\x84"},
            {"btn_host", "\xD8\xA7\xD8\xB3\xD8\xAA\xD8\xB6\xD8\xA7\xD9\x81\xD8\xA9 :30120"},
            {"btn_stop", "\xD8\xA5\xD9\x8A\xD9\x82\xD8\xA7\xD9\x81"},
            {"btn_sp", "\xD9\x84\xD8\xB9\xD8\xA8 \xD9\x81\xD8\xB1\xD8\xAF\xD9\x8A"},
            {"btn_join_mp", "\xD8\xA7\xD9\x86\xD8\xB6\xD9\x85\xD8\xA7\xD9\x85 \xD9\x84\xD9\x84\xD8\xB3\xD9\x8A\xD8\xB1\xD9\x81\xD8\xB1"},
            {"btn_connect_dc", "\xD8\xB1\xD8\xA8\xD8\xB7 Discord"},
            {"btn_waiting_dc", "\xD8\xAC\xD8\xA7\xD8\xB1\xD9\x8A \xD8\xA7\xD9\x84\xD8\xA7\xD9\x86\xD8\xAA\xD8\xB8\xD8\xA7\xD8\xB1..."},
            {"btn_install_now", "\xD8\xAA\xD8\xAB\xD8\xA8\xD9\x8A\xD8\xAA \xD8\xA7\xD9\x84\xD8\xA2\xD9\x86"},
            {"btn_update_now", "\xD8\xAA\xD8\xAD\xD8\xAF\xD9\x8A\xD8\xAB \xD8\xA7\xD9\x84\xD8\xA2\xD9\x86"},
            {"btn_install_sync", "\xD8\xAA\xD8\xAB\xD8\xA8\xD9\x8A\xD8\xAA / \xD9\x85\xD8\xB2\xD8\xA7\xD9\x85\xD9\x86\xD8\xA9"},
            {"btn_downloading", "\xD8\xAC\xD8\xA7\xD8\xB1\xD9\x8A \xD8\xA7\xD9\x84\xD8\xAA\xD8\xAD\xD9\x85\xD9\x8A\xD9\x84..."},
            {"btn_browse", "\xD8\xA7\xD8\xB3\xD8\xAA\xD8\xB9\xD8\xB1\xD8\xA7\xD8\xB6..."},
            {"btn_verify", "\xD8\xAA\xD8\xAD\xD9\x82\xD9\x82"},
            {"btn_warm", "\xD8\xAA\xD8\xAC\xD9\x87\xD9\x8A\xD8\xB2 \xD8\xA7\xD9\x84\xD8\xB4\xD9\x8A\xD8\xAF\xD8\xB1\xD8\xB2"},
            {"status_ready", "\xD8\xAC\xD8\xA7\xD9\x87\xD8\xB2 \xD9\x84\xD9\x84\xD8\xB9\xD8\xA8"},
            {"status_setup", "\xD9\x8A\xD8\xAA\xD8\xB7\xD9\x84\xD8\xA8 \xD8\xA7\xD9\x84\xD8\xAA\xD8\xAB\xD8\xA8\xD9\x8A\xD8\xAA"},
            {"status_hosting", "\xD8\xB3\xD9\x8A\xD8\xB1\xD9\x81\xD8\xB1 :30120"},
            {"status_downloading", "\xD8\xAC\xD8\xA7\xD8\xB1\xD9\x8A \xD8\xA7\xD9\x84\xD8\xAA\xD8\xAD\xD9\x85\xD9\x8A\xD9\x84..."},
            {"bar_ready", "\xD8\xAC\xD8\xA7\xD9\x87\xD8\xB2  |  \xD8\xA7\xD9\x84\xD9\x85\xD9\x84\xD9\x81: "},
            {"bar_setup", "\xD8\xA7\xD9\x81\xD8\xAA\xD8\xAD \xD9\x82\xD8\xB3\xD9\x85 \xD8\xA7\xD9\x84\xD8\xAA\xD8\xAB\xD8\xA8\xD9\x8A\xD8\xAA"},
            {"hero_sub_ok", "\xD8\xAA\xD9\x85 \xD8\xA7\xD9\x84\xD8\xAA\xD8\xAD\xD9\x82\xD9\x82 \xD9\x85\xD9\x86 \xD8\xA7\xD9\x84\xD9\x85\xD9\x84\xD9\x81\xD8\xA7\xD8\xAA. \xD8\xA7\xD8\xB6\xD8\xBA\xD8\xB7 \xD8\xAA\xD8\xB4\xD8\xBA\xD9\x8A\xD9\x84 \xD8\xA3\xD8\xAF\xD9\x86\xD8\xA7\xD9\x87 \xD9\x84\xD9\x84\xD8\xA8\xD8\xAF\xD8\xA1."},
            {"hero_sub_missing", "\xD8\xA8\xD8\xB9\xD8\xB6 \xD9\x85\xD9\x84\xD9\x81\xD8\xA7\xD8\xAA Audacity6 \xD9\x85\xD9\x81\xD9\x82\xD9\x88\xD8\xAF\xD8\xA9. \xD8\xA7\xD9\x81\xD8\xAA\xD8\xAD \xD8\xA7\xD9\x84\xD8\xAA\xD8\xAB\xD8\xA8\xD9\x8A\xD8\xAA \xD9\x84\xD8\xAA\xD8\xAD\xD9\x85\xD9\x8A\xD9\x84\xD9\x87\xD8\xA7."},
            {"banner_update", "\xD8\xAA\xD8\xAD\xD8\xAF\xD9\x8A\xD8\xAB \xD8\xAC\xD8\xAF\xD9\x8A\xD8\xAF \xD9\x85\xD8\xAA\xD8\xA7\xD8\xAD"},
            {"banner_install", "\xD8\xAA\xD8\xAB\xD8\xA8\xD9\x8A\xD8\xAA \xD8\xAC\xD8\xAF\xD9\x8A\xD8\xAF \xD8\xAC\xD8\xA7\xD9\x87\xD8\xB2"},
            {"col_profile", "\xD8\xA7\xD9\x84\xD9\x85\xD9\x84\xD9\x81"},
            {"col_display", "\xD8\xA7\xD9\x84\xD8\xB9\xD8\xB1\xD8\xB6"},
            {"col_status", "\xD8\xA7\xD9\x84\xD8\xAD\xD8\xA7\xD9\x84\xD8\xA9"},
            {"col_target", "\xD8\xA7\xD9\x84\xD9\x88\xD8\xB6\xD8\xB9"},
            {"ready_to_play", "\xD8\xAC\xD8\xA7\xD9\x87\xD8\xB2 \xD9\x84\xD9\x84\xD8\xB9\xD8\xA8"},
            {"missing_files", "\xD9\x85\xD9\x84\xD9\x81\xD8\xA7\xD8\xAA \xD9\x85\xD9\x81\xD9\x82\xD9\x88\xD8\xAF\xD8\xA9"},
            {"hdr_settings", "\xD8\xA7\xD9\x84\xD8\xA5\xD8\xB9\xD8\xAF\xD8\xA7\xD8\xAF\xD8\xA7\xD8\xAA"},
            {"sub_settings", "\xD8\xB6\xD8\xA8\xD8\xB7 \xD8\xA7\xD9\x84\xD8\xB9\xD8\xB1\xD8\xB6 \xD9\x88\xD8\xA7\xD9\x84\xD8\xA3\xD8\xAF\xD8\xA7\xD8\xA1 \xD9\x88\xD8\xA7\xD9\x84\xD8\xB4\xD8\xB9\xD8\xA7\xD8\xB1 \xD9\x88\xD8\xA7\xD9\x84\xD9\x84\xD8\xBA\xD8\xA9."},
            {"lbl_language", "\xD9\x84\xD8\xBA\xD8\xA9 \xD8\xA7\xD9\x84\xD9\x85\xD8\xB4\xD8\xBA\xD9\x84 (locales/*.json)"},
            {"lbl_logo_pos", "\xD9\x85\xD9\x88\xD9\x82\xD8\xB9 \xD8\xA7\xD9\x84\xD8\xB4\xD8\xB9\xD8\xA7\xD8\xB1"},
            {"hdr_install", "\xD8\xA7\xD9\x84\xD8\xAA\xD8\xAB\xD8\xA8\xD9\x8A\xD8\xAA \xD9\x88\xD8\xA7\xD9\x84\xD8\xAA\xD8\xAD\xD9\x82\xD9\x82"},
            {"sub_install", "\xD8\xA7\xD8\xAE\xD8\xAA\xD8\xB1 \xD8\xA7\xD9\x84\xD9\x85\xD8\xAC\xD9\x84\xD8\xAF \xD8\xA3\xD9\x88 \xD9\x82\xD9\x85 \xD8\xA8\xD8\xAA\xD8\xAD\xD9\x85\xD9\x8A\xD9\x84 \xD8\xA7\xD9\x84\xD8\xAA\xD8\xAD\xD8\xAF\xD9\x8A\xD8\xAB\xD8\xA7\xD8\xAA."},
            {"hdr_profiles", "\xD8\xA7\xD9\x84\xD9\x85\xD9\x84\xD9\x81\xD8\xA7\xD8\xAA"},
            {"hdr_mp", "\xD9\x84\xD8\xB9\xD8\xA8 \xD8\xAC\xD9\x85\xD8\xA7\xD8\xB9\xD9\x8A"},
            {"hdr_console", "\xD8\xA7\xD9\x84\xD8\xB3\xD8\xAC\xD9\x84"},
            {"am_title", "خوادم AmericasM"},
            {"am_sub", "الخوادم العامة في AmericasM، وهو لعب جماعي منفصل للعبة GTA VI. يفتح زر الانضمام AmericasM الذي يشغّل اللعبة بمشغّله وإعداداته الخاصة، لا بإعدادات هذا اللانشر."},
            {"am_search", "بحث"},
            {"am_refresh", "تحديث"},
            {"am_join", "انضمام"},
            {"am_get", "احصل على AmericasM"},
            {"am_loading", "جارٍ تحميل الخوادم..."},
            {"am_offline", "تعذّر الاتصال بـ americasm.tech"},
            {"am_answer", "أرسل americasm.tech ردًا ليس قائمة خوادم"},
            {"am_try_again", "تحقق من اتصالك ثم اضغط على تحديث."},
            {"am_empty", "لا توجد خوادم عامة متصلة الآن"},
            {"am_no_match", "لا يوجد خادم يطابق بحثك"},
            {"am_players", "لاعبين"},
            {"am_whitelist", "قائمة بيضاء"},
            {"am_full", "ممتلئ"},
            {"am_missing", "AmericasM غير مثبّت على هذا الجهاز. يفتح الزر أعلاه americasm.tech في المتصفح."},
        });

        // 4. German (Deutsch)
        add_pack(packs_, "de", "Deutsch (German)", false, {
            {"nav_play", "Spielen"},
            {"nav_ports", "Ports"},
            {"nav_mp", "Multiplayer"},
            {"nav_settings", "Einstellungen"},
            {"nav_profiles", "Profile"},
            {"nav_install", "Installation"},
            {"nav_console", "Konsole"},
            {"btn_launch", "\xE2\x96\xB6  STARTEN"},
            {"btn_host", "Hosten :30120"},
            {"btn_stop", "Stopp"},
            {"btn_sp", "Einzelspieler"},
            {"btn_join_mp", "Multiplayer beitreten"},
            {"btn_connect_dc", "Discord verbinden (MP)"},
            {"btn_waiting_dc", "Warte auf Discord..."},
            {"btn_install_now", "Jetzt installieren"},
            {"btn_update_now", "Jetzt updaten"},
            {"btn_install_sync", "Installieren / Sync"},
            {"btn_downloading", "Lädt herunter..."},
            {"btn_browse", "Durchsuchen..."},
            {"btn_verify", "Prüfen"},
            {"btn_warm", "Shader vorwärmen"},
            {"status_ready", "Build verifiziert"},
            {"status_setup", "Setup nötig"},
            {"status_hosting", "Hostet :30120"},
            {"status_downloading", "Lädt herunter..."},
            {"bar_ready", "BEREIT  |  PROFIL: "},
            {"bar_setup", "SETUP NÖTIG  |  INSTALLATION ÖFFNEN"},
            {"hero_sub_ok", "Installation verifiziert. Klicke unten auf Starten oder wähle Einzelspieler / Multiplayer."},
            {"hero_sub_missing", "Audacity6-Dateien fehlen. Öffne den Installations-Tab zum Herunterladen."},
            {"banner_update", "UPDATE VERFÜGBAR"},
            {"banner_install", "NEUE INSTALLATION BEREIT"},
            {"col_profile", "PROFIL"},
            {"col_display", "ANZEIGE & UPSCALING"},
            {"col_status", "STATUS"},
            {"col_target", "ZIEL"},
            {"ready_to_play", "Spielbereit"},
            {"missing_files", "Dateien fehlen"},
            {"hdr_settings", "Einstellungen"},
            {"sub_settings", "Konfiguriere Anzeige, Upscaling, Shader-Cache, Logo-Position und Sprache."},
            {"lbl_language", "LAUNCHER-SPRACHE (locales/*.json FÜR JEDE SPRACHE)"},
            {"lbl_logo_pos", "LOGO-POSITION (IMMER SICHTBAR)"},
            {"hdr_install", "Installation & Prüfung"},
            {"sub_install", "Wähle den Zielordner, prüfe Dateien oder lade Updates vom Update-Node."},
            {"hdr_profiles", "Profile"},
            {"hdr_mp", "Multiplayer"},
            {"hdr_console", "Konsole"},
            {"am_title", "AmericasM-Server"},
            {"am_sub", "Öffentliche Server von AmericasM, einem eigenständigen Multiplayer für GTA VI. Beitreten öffnet AmericasM. Es startet das Spiel mit eigenem Runner und eigenen Einstellungen, nicht mit denen dieses Launchers."},
            {"am_search", "SUCHE"},
            {"am_refresh", "Aktualisieren"},
            {"am_join", "Beitreten"},
            {"am_get", "AmericasM holen"},
            {"am_loading", "Server werden geladen..."},
            {"am_offline", "americasm.tech ist nicht erreichbar"},
            {"am_answer", "Die Antwort von americasm.tech ist keine Serverliste"},
            {"am_try_again", "Prüfe deine Verbindung und klicke auf Aktualisieren."},
            {"am_empty", "Gerade sind keine öffentlichen Server online"},
            {"am_no_match", "Kein Server passt zu deiner Suche"},
            {"am_players", "Spieler"},
            {"am_whitelist", "Whitelist"},
            {"am_full", "Voll"},
            {"am_missing", "AmericasM ist auf diesem PC nicht installiert. Der Button oben öffnet americasm.tech im Browser."},
        });

        // 5. Spanish (Español)
        add_pack(packs_, "es", "Espa\xC3\xB1ol (Spanish)", false, {
            {"nav_play", "Jugar"},
            {"nav_mp", "Multijugador"},
            {"nav_settings", "Ajustes"},
            {"nav_profiles", "Perfiles"},
            {"nav_install", "Instalar"},
            {"nav_console", "Consola"},
            {"btn_launch", "\xE2\x96\xB6  INICIAR"},
            {"btn_sp", "Un jugador"},
            {"btn_join_mp", "Unirse a Multijugador"},
            {"btn_connect_dc", "Conectar Discord (MP)"},
            {"btn_install_now", "Instalar ahora"},
            {"btn_update_now", "Actualizar ahora"},
            {"btn_install_sync", "Instalar / Sincronizar"},
            {"btn_browse", "Explorar..."},
            {"btn_verify", "Verificar"},
            {"hdr_settings", "Ajustes"},
            {"lbl_language", "IDIOMA DEL LANZADOR (locales/*.json)"},
            {"hdr_install", "Instalaci\xC3\xB3n y verificaci\xC3\xB3n"},
            {"hdr_profiles", "Perfiles"},
            {"hdr_mp", "Multijugador"},
            {"hdr_console", "Consola"},
            {"am_title", "Servidores de AmericasM"},
            {"am_sub", "Servidores públicos de AmericasM, un multijugador aparte para GTA VI. Unirse abre AmericasM, que inicia el juego con su propio ejecutor y sus ajustes, no con los de este launcher."},
            {"am_search", "BUSCAR"},
            {"am_refresh", "Actualizar"},
            {"am_join", "Unirse"},
            {"am_get", "Obtener AmericasM"},
            {"am_loading", "Cargando servidores..."},
            {"am_offline", "No se puede conectar con americasm.tech"},
            {"am_answer", "La respuesta de americasm.tech no es una lista de servidores"},
            {"am_try_again", "Comprueba tu conexión y pulsa Actualizar."},
            {"am_empty", "No hay servidores públicos en línea ahora mismo"},
            {"am_no_match", "Ningún servidor coincide con tu búsqueda"},
            {"am_players", "jugadores"},
            {"am_whitelist", "Lista blanca"},
            {"am_full", "Lleno"},
            {"am_missing", "AmericasM no está instalado en este PC. El botón de arriba abre americasm.tech en tu navegador."},
        });

        // 6. French (Français)
        add_pack(packs_, "fr", "Français (French)", false, {
            {"nav_play", "Jouer"},
            {"nav_mp", "Multijoueur"},
            {"nav_settings", "Param\xC3\xA8tres"},
            {"nav_profiles", "Profils"},
            {"nav_install", "Installer"},
            {"nav_console", "Console"},
            {"btn_launch", "\xE2\x96\xB6  LANCER"},
            {"btn_sp", "Solo"},
            {"btn_join_mp", "Rejoindre Multijoueur"},
            {"btn_connect_dc", "Lier Discord (MP)"},
            {"btn_install_now", "Installer"},
            {"btn_update_now", "Mettre \xC3\xA0 jour"},
            {"btn_browse", "Parcourir..."},
            {"btn_verify", "V\xC3\xA9rifier"},
            {"hdr_settings", "Param\xC3\xA8tres"},
            {"lbl_language", "LANGUE DU LANCEUR (locales/*.json)"},
            {"hdr_install", "Installation & V\xC3\xA9rification"},
            {"hdr_profiles", "Profils"},
            {"hdr_mp", "Multijoueur"},
            {"hdr_console", "Console"},
            {"am_title", "Serveurs AmericasM"},
            {"am_sub", "Serveurs publics d'AmericasM, un multijoueur distinct pour GTA VI. Rejoindre ouvre AmericasM, qui lance le jeu avec son propre moteur et ses réglages, pas ceux de ce launcher."},
            {"am_search", "RECHERCHE"},
            {"am_refresh", "Actualiser"},
            {"am_join", "Rejoindre"},
            {"am_get", "Obtenir AmericasM"},
            {"am_loading", "Chargement des serveurs..."},
            {"am_offline", "Impossible de joindre americasm.tech"},
            {"am_answer", "La réponse d'americasm.tech n'est pas une liste de serveurs"},
            {"am_try_again", "Vérifiez votre connexion, puis cliquez sur Actualiser."},
            {"am_empty", "Aucun serveur public en ligne pour le moment"},
            {"am_no_match", "Aucun serveur ne correspond à votre recherche"},
            {"am_players", "joueurs"},
            {"am_whitelist", "Liste blanche"},
            {"am_full", "Complet"},
            {"am_missing", "AmericasM n'est pas installé sur ce PC. Le bouton ci-dessus ouvre americasm.tech dans votre navigateur."},
        });

        // 7. Turkish (Türkçe)
        add_pack(packs_, "tr", "Türkçe (Turkish)", false, {
            {"nav_play", "Oyna"},
            {"nav_mp", "\xC3\x87ok Oyunculu"},
            {"nav_settings", "Ayarlar"},
            {"nav_profiles", "Profiller"},
            {"nav_install", "Kurulum"},
            {"nav_console", "Konsol"},
            {"btn_launch", "\xE2\x96\xB6  BA\xC5\x9ELAT"},
            {"btn_sp", "Tek Oyunculu"},
            {"btn_join_mp", "Sunucuya Kat\xC4\xB1l"},
            {"btn_connect_dc", "Discord Ba\xC4\x9Fla (MP)"},
            {"btn_install_now", "\xC5\x9Eimdi Kur"},
            {"btn_update_now", "\xC5\x9Eimdi G\xC3\xBCncelle"},
            {"btn_browse", "G\xC3\xB6zat..."},
            {"btn_verify", "Do\xC4\x9Frula"},
            {"hdr_settings", "Ayarlar"},
            {"lbl_language", "BA\xC5\x9ELATICI D\xC4\xB0L\xC4\xB0 (locales/*.json)"},
            {"hdr_install", "Kurulum & Do\xC4\x9Frulama"},
            {"hdr_profiles", "Profiller"},
            {"hdr_mp", "\xC3\x87ok Oyunculu"},
            {"hdr_console", "Konsol"},
            {"am_title", "AmericasM sunucuları"},
            {"am_sub", "GTA VI için ayrı bir çok oyunculu olan AmericasM'in herkese açık sunucuları. Katıl, AmericasM'i açar; oyunu bu launcher'ın değil, kendi çalıştırıcısı ve ayarlarıyla başlatır."},
            {"am_search", "ARA"},
            {"am_refresh", "Yenile"},
            {"am_join", "Katıl"},
            {"am_get", "AmericasM'i edin"},
            {"am_loading", "Sunucular yükleniyor..."},
            {"am_offline", "americasm.tech adresine ulaşılamıyor"},
            {"am_answer", "americasm.tech sunucu listesi olmayan bir yanıt gönderdi"},
            {"am_try_again", "Bağlantını kontrol et, sonra Yenile'ye tıkla."},
            {"am_empty", "Şu anda çevrimiçi herkese açık sunucu yok"},
            {"am_no_match", "Aramanla eşleşen sunucu yok"},
            {"am_players", "oyuncu"},
            {"am_whitelist", "Beyaz liste"},
            {"am_full", "Dolu"},
            {"am_missing", "AmericasM bu bilgisayarda yüklü değil. Yukarıdaki düğme americasm.tech sayfasını tarayıcında açar."},
        });

        // 8. Polish (Polski)
        add_pack(packs_, "pl", "Polski (Polish)", false, {
            {"nav_play", "Graj"},
            {"nav_mp", "Multiplayer"},
            {"nav_settings", "Ustawienia"},
            {"nav_profiles", "Profile"},
            {"nav_install", "Instalacja"},
            {"nav_console", "Konsola"},
            {"btn_launch", "\xE2\x96\xB6  URUCHOM"},
            {"btn_sp", "Gra jednoosobowa"},
            {"btn_join_mp", "Dołącz do serwera"},
            {"btn_connect_dc", "Połącz Discord (MP)"},
            {"btn_install_now", "Zainstaluj teraz"},
            {"btn_update_now", "Zaktualizuj teraz"},
            {"btn_browse", "Przeglądaj..."},
            {"btn_verify", "Sprawd\xC5\xBA"},
            {"hdr_settings", "Ustawienia"},
            {"lbl_language", "J\xC4\x98ZYK LAUNCHERA (locales/*.json)"},
            {"hdr_install", "Instalacja i weryfikacja"},
            {"hdr_profiles", "Profile"},
            {"hdr_mp", "Multiplayer"},
            {"hdr_console", "Konsola"},
            {"am_title", "Serwery AmericasM"},
            {"am_sub", "Publiczne serwery AmericasM, osobnego trybu multiplayer do GTA VI. Dołącz otwiera AmericasM, który uruchamia grę własnym programem i z własnymi ustawieniami, a nie tego launchera."},
            {"am_search", "SZUKAJ"},
            {"am_refresh", "Odśwież"},
            {"am_join", "Dołącz"},
            {"am_get", "Pobierz AmericasM"},
            {"am_loading", "Wczytywanie serwerów..."},
            {"am_offline", "Nie można połączyć się z americasm.tech"},
            {"am_answer", "Odpowiedź americasm.tech nie jest listą serwerów"},
            {"am_try_again", "Sprawdź połączenie i kliknij Odśwież."},
            {"am_empty", "Brak publicznych serwerów online"},
            {"am_no_match", "Żaden serwer nie pasuje do wyszukiwania"},
            {"am_players", "graczy"},
            {"am_whitelist", "Biała lista"},
            {"am_full", "Pełny"},
            {"am_missing", "AmericasM nie jest zainstalowany na tym komputerze. Przycisk powyżej otwiera americasm.tech w przeglądarce."},
        });

        // 9. Russian (Русский)
        add_pack(packs_, "ru", "\xD0\xA0\xD1\x83\xD1\x81\xD1\x81\xD0\xBA\xD0\xB8\xD0\xB9 (Russian)", false, {
            {"nav_play", "\xD0\x98\xD0\xB3\xD1\x80\xD0\xB0\xD1\x82\xD1\x8C"},
            {"nav_mp", "\xD0\x9C\xD1\x83\xD0\xBB\xD1\x8C\xD1\x82\xD0\xB8\xD0\xBF\xD0\xBB\xD0\xB5\xD0\xB5\xD1\x80"},
            {"nav_settings", "\xD0\x9D\xD0\xB0\xD1\x81\xD1\x82\xD1\x80\xD0\xBE\xD0\xB9\xD0\xBA\xD0\xB8"},
            {"nav_profiles", "\xD0\x9F\xD1\x80\xD0\xBE\xD1\x84\xD0\xB8\xD0\xBB\xD0\xB8"},
            {"nav_install", "\xD0\xA3\xD1\x81\xD1\x82\xD0\xB0\xD0\xBD\xD0\xBE\xD0\xB2\xD0\xBA\xD0\xB0"},
            {"nav_console", "\xD0\x9A\xD0\xBE\xD0\xBD\xD1\x81\xD0\xBE\xD0\xBB\xD1\x8C"},
            {"btn_launch", "\xE2\x96\xB6  \xD0\x97\xD0\x90\xD0\x9F\xD0\xA3\xD0\xA1\xD0\x9A"},
            {"btn_sp", "\xD0\x9E\xD0\xB4\xD0\xB8\xD0\xBD\xD0\xBE\xD1\x87\xD0\xBD\xD0\xB0\xD1\x8F \xD0\xB8\xD0\xB3\xD1\x80\xD0\xB0"},
            {"btn_join_mp", "\xD0\x92\xD0\xBE\xD0\xB9\xD1\x82\xD0\xB8 \xD0\xBD\xD0\xB0 \xD1\x81\xD0\xB5\xD1\x80\xD0\xB2\xD0\xB5\xD1\x80"},
            {"btn_connect_dc", "\xD0\x9F\xD1\x80\xD0\xB8\xD0\xB2\xD1\x8F\xD0\xB7\xD0\xB0\xD1\x82\xD1\x8C Discord"},
            {"btn_install_now", "\xD0\xA3\xD1\x81\xD1\x82\xD0\xB0\xD0\xBD\xD0\xBE\xD0\xB2\xD0\xB8\xD1\x82\xD1\x8C"},
            {"btn_update_now", "\xD0\x9E\xD0\xB1\xD0\xBD\xD0\xBE\xD0\xB2\xD0\xB8\xD1\x82\xD1\x8C"},
            {"btn_browse", "\xD0\x9E\xD0\xB1\xD0\xB7\xD0\xBE\xD1\x80..."},
            {"btn_verify", "\xD0\x9F\xD1\x80\xD0\xBE\xD0\xB2\xD0\xB5\xD1\x80\xD0\xB8\xD1\x82\xD1\x8C"},
            {"hdr_settings", "\xD0\x9D\xD0\xB0\xD1\x81\xD1\x82\xD1\x80\xD0\xBE\xD0\xB9\xD0\xBA\xD0\xB8"},
            {"lbl_language", "\xD0\xAF\xD0\x97\xD0\xAB\xD0\x9A \xD0\x9B\xD0\x90\xD0\xA3\xD0\x9D\xD0\xA7\xD0\x95\xD0\xA0\xD0\x90 (locales/*.json)"},
            {"hdr_install", "\xD0\xA3\xD1\x81\xD1\x82\xD0\xB0\xD0\xBD\xD0\xBE\xD0\xB2\xD0\xBA\xD0\xB0"},
            {"hdr_profiles", "\xD0\x9F\xD1\x80\xD0\xBE\xD1\x84\xD0\xB8\xD0\xBB\xD0\xB8"},
            {"hdr_mp", "\xD0\x9C\xD1\x83\xD0\xBB\xD1\x8C\xD1\x82\xD0\xB8\xD0\xBF\xD0\xBB\xD0\xB5\xD0\xB5\xD1\x80"},
            {"hdr_console", "\xD0\x9A\xD0\xBE\xD0\xBD\xD1\x81\xD0\xBE\xD0\xBB\xD1\x8C"},
            {"am_title", "Серверы AmericasM"},
            {"am_sub", "Публичные серверы AmericasM, отдельного мультиплеера для GTA VI. «Войти» открывает AmericasM: он запускает игру своим способом и со своими настройками, а не с настройками этого лаунчера."},
            {"am_search", "ПОИСК"},
            {"am_refresh", "Обновить"},
            {"am_join", "Войти"},
            {"am_get", "Получить AmericasM"},
            {"am_loading", "Загрузка серверов..."},
            {"am_offline", "Нет связи с americasm.tech"},
            {"am_answer", "Ответ americasm.tech не является списком серверов"},
            {"am_try_again", "Проверьте подключение и нажмите «Обновить»."},
            {"am_empty", "Сейчас нет публичных серверов онлайн"},
            {"am_no_match", "Нет серверов по вашему запросу"},
            {"am_players", "игроков"},
            {"am_whitelist", "Белый список"},
            {"am_full", "Заполнен"},
            {"am_missing", "AmericasM не установлен на этом ПК. Кнопка выше открывает americasm.tech в браузере."},
        });

        // 10. Portuguese (Português)
        add_pack(packs_, "pt", "Portugu\xC3\xAAs (Portuguese)", false, {
            {"nav_play", "Jogar"},
            {"nav_mp", "Multijogador"},
            {"nav_settings", "Configurações"},
            {"nav_profiles", "Perfis"},
            {"nav_install", "Instalar"},
            {"nav_console", "Console"},
            {"btn_launch", "\xE2\x96\xB6  INICIAR"},
            {"btn_sp", "Um Jogador"},
            {"btn_join_mp", "Entrar no Servidor"},
            {"btn_connect_dc", "Conectar Discord (MP)"},
            {"btn_install_now", "Instalar agora"},
            {"btn_update_now", "Atualizar agora"},
            {"btn_browse", "Procurar..."},
            {"btn_verify", "Verificar"},
            {"hdr_settings", "Configurações"},
            {"lbl_language", "IDIOMA DO LAUNCHER (locales/*.json)"},
            {"hdr_install", "Instalação e Verificação"},
            {"hdr_profiles", "Perfis"},
            {"hdr_mp", "Multijogador"},
            {"hdr_console", "Console"},
            {"am_title", "Servidores do AmericasM"},
            {"am_sub", "Servidores públicos do AmericasM, um multijogador separado para GTA VI. Entrar abre o AmericasM, que inicia o jogo com o próprio executor e as próprias configurações, não as deste launcher."},
            {"am_search", "BUSCAR"},
            {"am_refresh", "Atualizar"},
            {"am_join", "Entrar"},
            {"am_get", "Obter AmericasM"},
            {"am_loading", "Carregando servidores..."},
            {"am_offline", "Não foi possível acessar americasm.tech"},
            {"am_answer", "A resposta de americasm.tech não é uma lista de servidores"},
            {"am_try_again", "Verifique sua conexão e clique em Atualizar."},
            {"am_empty", "Nenhum servidor público online no momento"},
            {"am_no_match", "Nenhum servidor corresponde à sua busca"},
            {"am_players", "jogadores"},
            {"am_whitelist", "Lista branca"},
            {"am_full", "Cheio"},
            {"am_missing", "O AmericasM não está instalado neste PC. O botão acima abre americasm.tech no navegador."},
        });
    }

    // Loads any community-contributed locales/*.json placed next to AudacityLauncher.exe!
    void load_external_locales() {
        fs::path loc_dir = exe_directory() / L"locales";
        std::error_code ec;
        if (!fs::exists(loc_dir, ec) || !fs::is_directory(loc_dir, ec)) return;

        std::vector<fs::path> files;
        for (const auto& ent : fs::directory_iterator(loc_dir, ec)) {
            if (!ent.is_regular_file(ec)) continue;
            if (ent.path().extension() == L".json" && ent.path().stem() != L"template") {
                files.push_back(ent.path());
            }
        }
        std::sort(files.begin(), files.end());

        static const char* kKeys[] = {
            "nav_play", "nav_ports", "nav_mp", "nav_settings", "nav_profiles", "nav_install", "nav_console",
            "btn_launch", "btn_host", "btn_stop", "btn_sp", "btn_join_mp", "btn_connect_dc",
            "btn_waiting_dc", "btn_install_now", "btn_update_now", "btn_install_sync",
            "btn_downloading", "btn_browse", "btn_verify", "btn_warm",
            "status_ready", "status_setup", "status_hosting", "status_downloading",
            "bar_ready", "bar_setup", "hero_sub_ok", "hero_sub_missing",
            "banner_update", "banner_install", "col_profile", "col_display", "col_status", "col_target",
            "ready_to_play", "missing_files", "hdr_settings", "sub_settings",
            "lbl_language", "lbl_logo_pos", "hdr_install", "sub_install",
            "hdr_profiles", "hdr_mp", "hdr_console",
            "am_title", "am_sub", "am_search", "am_refresh", "am_join", "am_get", "am_loading", "am_offline",
            "am_answer", "am_try_again", "am_empty", "am_no_match", "am_players", "am_whitelist", "am_full", "am_missing"
        };

        for (const auto& f : files) {
            std::ifstream in(f, std::ios::binary);
            if (!in) continue;
            std::stringstream ss;
            ss << in.rdbuf();
            std::string raw = ss.str();
            std::string code = wide_to_utf8(f.stem().wstring());
            std::string disp = json_get_string(raw, "_name");
            if (disp.empty()) disp = code;
            bool rtl = json_get_bool(raw, "_rtl", false);

            // Merge into existing built-in pack or append as a brand-new language!
            LanguagePack* target = nullptr;
            for (auto& p : packs_) {
                if (p.code == code) { target = &p; break; }
            }
            if (!target) {
                LanguagePack np;
                np.code = code;
                np.display_name = utf8_to_wide(disp);
                np.rtl = rtl;
                packs_.push_back(std::move(np));
                target = &packs_.back();
            } else {
                target->display_name = utf8_to_wide(disp);
                target->rtl = rtl;
            }
            for (const char* k : kKeys) {
                std::string v = json_get_string(raw, k);
                if (!v.empty()) target->strings[k] = utf8_to_wide(v);
            }
        }
    }
};

} // namespace audacity
