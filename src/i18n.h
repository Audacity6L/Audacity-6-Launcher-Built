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
            "hdr_profiles", "hdr_mp", "hdr_console"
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
