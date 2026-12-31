#pragma once

#include "config.h"

#include <windows.h>
#include <winhttp.h>

#include <algorithm>
#include <cwchar>
#include <filesystem>
#include <set>
#include <string>
#include <utility>
#include <vector>

// The public servers of AmericasM (https://americasm.tech), a multiplayer program apart from this launcher:
// its server list, and the link that opens one of them in the AmericasM already installed.
// The launcher neither bundles nor downloads AmericasM.
//
// Names, tags and descriptions are written by whoever runs a server: they are shortened, cleaned and shown as
// plain text, and only an id of the exact shape goes into the link.

namespace audacity {

inline constexpr const wchar_t* AMERICASM_SITE = L"https://americasm.tech";

struct AmericasmServer {
    std::wstring id;
    std::wstring name;
    std::wstring description;
    std::wstring tags; // "rp, eu"
    int players = 0;
    int max_players = 0;
    bool whitelisted = false;

    bool full() const { return max_players > 0 && players >= max_players; }
};

enum class AmericasmState {
    None,    // Not asked yet
    Ok,
    Offline, // No connection
    Answer,  // The answer is not a server list
};

struct AmericasmList {
    AmericasmState state = AmericasmState::None;
    std::vector<AmericasmServer> servers; // Fullest first
    ULONGLONG fetched_at = 0;             // GetTickCount64
};

// `cta:` and 32 lowercase hexadecimal digits.
inline bool is_americasm_id(const std::wstring& id) {
    if (id.size() != 36 || id.compare(0, 4, L"cta:") != 0) return false;
    return std::all_of(id.begin() + 4, id.end(), [](wchar_t c) {
        return (c >= L'0' && c <= L'9') || (c >= L'a' && c <= L'f');
    });
}

// Empty when the id is not well formed.
inline std::wstring americasm_link(const std::wstring& id) {
    return is_americasm_id(id) ? L"americasm://connect/" + id : std::wstring();
}

// One line of at most `most` characters, without control characters or those that turn the text's direction.
inline std::wstring clean_server_text(const std::wstring& text, size_t most) {
    auto is_high = [](wchar_t c) { return c >= 0xD800 && c <= 0xDBFF; };
    auto is_low = [](wchar_t c) { return c >= 0xDC00 && c <= 0xDFFF; };
    std::wstring out;
    size_t count = 0;
    bool space = false;
    for (size_t i = 0; i < text.size(); ++i) {
        const wchar_t c = text[i];
        if (c <= 0x20 || (c >= 0x7F && c <= 0xA0) || (c >= 0x2000 && c <= 0x200A) ||
            c == 0x2028 || c == 0x2029 || c == 0x202F || c == 0x205F || c == 0x3000) {
            space = !out.empty();
            continue;
        }
        if (c == 0x061C || (c >= 0x200B && c <= 0x200F) || (c >= 0x202A && c <= 0x202E) ||
            (c >= 0x2060 && c <= 0x206F) || c == 0xFEFF) {
            continue;
        }
        const bool pair = is_high(c) && i + 1 < text.size() && is_low(text[i + 1]);
        if (!pair && (is_high(c) || is_low(c))) continue; // Half of a character
        if (count + (space ? 1 : 0) >= most) return out + L"\u2026";
        if (space) {
            out += L' ';
            ++count;
            space = false;
        }
        out += c;
        if (pair) out += text[++i];
        ++count;
    }
    return out;
}

// A JSON value. The helpers in config.h look for a key anywhere in the text, which is not enough for text written
// by strangers.
struct JsonValue {
    enum class Kind { Null, Bool, Number, Text, List, Object };
    Kind kind = Kind::Null;
    bool flag = false;
    double number = 0;
    std::wstring text;
    std::vector<JsonValue> items;
    std::vector<std::wstring> keys; // Object only, one for each item

    const JsonValue* find(const wchar_t* key, Kind want) const {
        for (size_t i = 0; i < keys.size(); ++i) {
            if (keys[i] == key) return items[i].kind == want ? &items[i] : nullptr;
        }
        return nullptr;
    }
};

class JsonReader {
public:
    explicit JsonReader(const std::wstring& s) : s_(s) {}

    bool read(JsonValue& out) {
        if (!value(out, 0)) return false;
        skip();
        return i_ == s_.size();
    }

private:
    const std::wstring& s_;
    size_t i_ = 0;

    void skip() {
        while (i_ < s_.size() && (s_[i_] == L' ' || s_[i_] == L'\t' || s_[i_] == L'\r' || s_[i_] == L'\n')) ++i_;
    }

    bool take(wchar_t c) {
        skip();
        if (i_ >= s_.size() || s_[i_] != c) return false;
        ++i_;
        return true;
    }

    bool word(const wchar_t* w) {
        const size_t n = wcslen(w);
        if (s_.compare(i_, n, w) != 0) return false;
        i_ += n;
        return true;
    }

    bool string(std::wstring& out) {
        if (!take(L'"')) return false;
        while (i_ < s_.size()) {
            wchar_t c = s_[i_++];
            if (c == L'"') return true;
            if (c != L'\\') { out += c; continue; }
            if (i_ >= s_.size()) return false;
            c = s_[i_++];
            switch (c) {
                case L'"': case L'\\': case L'/': out += c; break;
                case L'b': out += L'\b'; break;
                case L'f': out += L'\f'; break;
                case L'n': out += L'\n'; break;
                case L'r': out += L'\r'; break;
                case L't': out += L'\t'; break;
                case L'u': {
                    unsigned v = 0;
                    for (int k = 0; k < 4; ++k) {
                        const wchar_t h = i_ < s_.size() ? s_[i_++] : L'\0';
                        if (h >= L'0' && h <= L'9') v = v * 16 + (h - L'0');
                        else if (h >= L'a' && h <= L'f') v = v * 16 + (h - L'a' + 10);
                        else if (h >= L'A' && h <= L'F') v = v * 16 + (h - L'A' + 10);
                        else return false;
                    }
                    out += (wchar_t)v;
                    break;
                }
                default: return false;
            }
        }
        return false;
    }

    bool value(JsonValue& out, int depth) {
        skip();
        if (i_ >= s_.size() || depth > 16) return false;
        const wchar_t c = s_[i_];
        if (c == L'"') {
            out.kind = JsonValue::Kind::Text;
            return string(out.text);
        }
        if (c == L'[' || c == L'{') {
            const bool object = c == L'{';
            const wchar_t end = object ? L'}' : L']';
            out.kind = object ? JsonValue::Kind::Object : JsonValue::Kind::List;
            ++i_;
            if (take(end)) return true;
            do {
                if (object) {
                    std::wstring key;
                    if (!string(key) || !take(L':')) return false;
                    out.keys.push_back(std::move(key));
                }
                JsonValue item;
                if (!value(item, depth + 1)) return false;
                out.items.push_back(std::move(item));
            } while (take(L','));
            return take(end);
        }
        if (word(L"null")) return true;
        if (word(L"true") || word(L"false")) {
            out.kind = JsonValue::Kind::Bool;
            out.flag = c == L't';
            return true;
        }
        size_t end = s_.find_first_not_of(L"+-.0123456789eE", i_);
        if (end == std::wstring::npos) end = s_.size();
        if (end == i_) return false;
        const std::wstring digits = s_.substr(i_, end - i_);
        wchar_t* stop = nullptr;
        out.kind = JsonValue::Kind::Number;
        out.number = wcstod(digits.c_str(), &stop);
        i_ = end;
        return *stop == L'\0';
    }
};

// Reads the answer of GET /v1/directory, fullest servers first. A server that is not well formed is left out;
// false when the answer is no list at all.
inline bool parse_americasm_servers(const std::string& body, std::vector<AmericasmServer>& out) {
    using Kind = JsonValue::Kind;
    constexpr size_t MOST_SERVERS = 500;
    out.clear();
    const std::wstring wide = utf8_to_wide(body);
    JsonValue root;
    if (!JsonReader(wide).read(root) || root.kind != Kind::List) return false;

    std::set<std::wstring> seen;
    for (const auto& s : root.items) {
        auto text = [&](const wchar_t* key, size_t most) {
            const JsonValue* v = s.find(key, Kind::Text);
            return v ? clean_server_text(v->text, most) : std::wstring();
        };
        auto count = [&](const wchar_t* key) {
            const JsonValue* v = s.find(key, Kind::Number);
            return v && v->number >= 0 && v->number <= 100000 ? (int)v->number : 0;
        };
        const JsonValue* id = s.find(L"server_id", Kind::Text);
        AmericasmServer e;
        e.name = text(L"name", 80);
        if (!id || !is_americasm_id(id->text) || e.name.empty() || !seen.insert(id->text).second) continue;
        e.id = id->text;
        e.description = text(L"description", 200);
        e.players = count(L"players");
        e.max_players = count(L"max_players");
        if (const JsonValue* v = s.find(L"whitelisted", Kind::Bool)) e.whitelisted = v->flag;
        if (const JsonValue* tags = s.find(L"tags", Kind::List)) {
            int kept = 0;
            for (const auto& t : tags->items) {
                const std::wstring tag = clean_server_text(t.text, 24);
                if (tag.empty()) continue;
                if (!e.tags.empty()) e.tags += L", ";
                e.tags += tag;
                if (++kept == 6) break;
            }
        }
        out.push_back(std::move(e));
        if (out.size() == MOST_SERVERS) break;
    }
    std::stable_sort(out.begin(), out.end(), [](const AmericasmServer& a, const AmericasmServer& b) {
        return a.players > b.players;
    });
    return true;
}

// Asks for the list once: no redirects, a time limit and a size limit. Nothing about the player or the PC is sent.
inline AmericasmList fetch_americasm_servers() {
    constexpr size_t MOST_BYTES = 2u << 20;
    constexpr ULONGLONG MOST_MS = 30000;
    const ULONGLONG start = GetTickCount64();
    AmericasmList list;
    list.state = AmericasmState::Offline;

    HINTERNET session = WinHttpOpen(L"AudacityLauncher/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (session) {
        WinHttpSetTimeouts(session, 10000, 10000, 15000, 15000);
        DWORD never = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
        WinHttpSetOption(session, WINHTTP_OPTION_REDIRECT_POLICY, &never, sizeof(never));
    }
    HINTERNET connect = session ? WinHttpConnect(session, L"americasm.tech", INTERNET_DEFAULT_HTTPS_PORT, 0) : nullptr;
    HINTERNET request = connect ? WinHttpOpenRequest(connect, L"GET", L"/v1/directory", nullptr, WINHTTP_NO_REFERER,
                                                     WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE) : nullptr;
    if (request &&
        WinHttpSendRequest(request, L"Accept: application/json\r\n", (DWORD)-1L, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
        WinHttpReceiveResponse(request, nullptr)) {
        DWORD status = 0, sz = sizeof(status);
        WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &status, &sz, WINHTTP_NO_HEADER_INDEX);
        std::string body;
        std::vector<char> chunk(65536);
        DWORD read = 0;
        bool whole = false;
        while (status == 200 && body.size() <= MOST_BYTES && GetTickCount64() - start < MOST_MS &&
               WinHttpReadData(request, chunk.data(), (DWORD)chunk.size(), &read)) {
            if (read == 0) { whole = true; break; }
            body.append(chunk.data(), read);
        }
        if (whole && parse_americasm_servers(body, list.servers)) list.state = AmericasmState::Ok;
        else if (whole || status != 200 || body.size() > MOST_BYTES) list.state = AmericasmState::Answer;
    }
    if (request) WinHttpCloseHandle(request);
    if (connect) WinHttpCloseHandle(connect);
    if (session) WinHttpCloseHandle(session);
    list.fetched_at = GetTickCount64();
    return list;
}

inline bool americasm_server_matches(const AmericasmServer& s, const std::wstring& search) {
    if (search.empty()) return true;
    for (const std::wstring* t : { &s.name, &s.tags, &s.description }) {
        if (!t->empty() &&
            FindNLSStringEx(LOCALE_NAME_USER_DEFAULT, FIND_FROMSTART | LINGUISTIC_IGNORECASE | LINGUISTIC_IGNOREDIACRITIC,
                            t->c_str(), (int)t->size(), search.c_str(), (int)search.size(),
                            nullptr, nullptr, nullptr, 0) >= 0) {
            return true;
        }
    }
    return false;
}

// The program in the command Windows keeps for a kind of link: "C:\...\AmericasM.exe" --connect-uri "%1"
inline std::wstring program_of_command(const std::wstring& command) {
    const size_t a = command.find_first_not_of(L" \t");
    if (a == std::wstring::npos) return {};
    if (command[a] == L'"') {
        const size_t b = command.find(L'"', a + 1);
        return b == std::wstring::npos ? std::wstring() : command.substr(a + 1, b - a - 1);
    }
    return command.substr(a, command.find_first_of(L" \t", a) - a);
}

// AmericasM is installed when Windows has a program for its links and that program is still there.
inline bool is_americasm_installed() {
    wchar_t command[1024] = {};
    DWORD bytes = sizeof(command);
    if (RegGetValueW(HKEY_CLASSES_ROOT, L"americasm\\shell\\open\\command", nullptr, RRF_RT_REG_SZ,
                     nullptr, command, &bytes) != ERROR_SUCCESS) {
        return false;
    }
    const std::wstring program = program_of_command(command);
    std::error_code ec;
    return !program.empty() && fs::is_regular_file(program, ec);
}

} // namespace audacity
