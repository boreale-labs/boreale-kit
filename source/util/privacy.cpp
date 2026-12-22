// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/privacy.hpp"

#include <algorithm>
#include <array>
#include <optional>
#include <string_view>

namespace privacy
{

namespace
{
using std::string_view;
constexpr size_t npos = string_view::npos;

constexpr size_t SERIAL_LETTERS = 3, SERIAL_DIGITS = 11;
constexpr size_t CONSOLE_ID = 8, DEVICE_ID = 16, ACCOUNT_UID = 32;
constexpr size_t GITHUB_TOKEN_MIN = 20, MARK_MAX = 16, KEY_MAX = 64;
constexpr size_t ADDRESS_MAX = 320;   // the longest e-mail address: a longer run is no address, and is not read again at each of its words

// ASCII only, whatever the locale.
bool digit(char c) { return c >= '0' && c <= '9'; }
bool upper(char c) { return c >= 'A' && c <= 'Z'; }
bool alpha(char c) { return upper(c) || (c >= 'a' && c <= 'z'); }
bool alnum(char c) { return digit(c) || alpha(c); }
bool hex(char c) { return digit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }
char lower(char c) { return upper(c) ? (char)(c - 'A' + 'a') : c; }
bool same_letter(char a, char b) { return lower(a) == lower(b); }
// Part of the same word for privacy::Word: a name with an accent too.
bool word_char(char c) { return alnum(c) || c == '-' || c == '_' || (unsigned char)c >= 0x80; }

bool starts_with_ci(string_view s, string_view what)
{
    return s.size() >= what.size() && std::equal(what.begin(), what.end(), s.begin(), same_letter);
}
bool ends_with_ci(string_view s, string_view what)
{
    return s.size() >= what.size() && starts_with_ci(s.substr(s.size() - what.size()), what);
}
bool contains_ci(string_view s, string_view what)
{
    return std::search(s.begin(), s.end(), what.begin(), what.end(), same_letter) != s.end();
}

// The length of the run of characters `ok` at the start of `s`.
template <class Ok> size_t run(string_view s, Ok ok)
{
    return (size_t)(std::find_if_not(s.begin(), s.end(), ok) - s.begin());
}

// `keep` characters copied, then `drop` replaced by `mark`.
struct Hit
{
    size_t      keep = 0;
    size_t      drop = 0;
    string_view mark{};
};
using Match = std::optional<Hit>;

// ---- each looks at `rest`, what follows a word's start in `line`

bool is_serial(string_view word, string_view after)
{
    const string_view number = word.substr(std::min(SERIAL_LETTERS, word.size()));
    if (number.find_first_not_of('0') == npos) return false;   // blanked
    if (word.size() == SERIAL_LETTERS + SERIAL_DIGITS && std::all_of(word.begin(), word.begin() + SERIAL_LETTERS, upper) &&
        std::all_of(number.begin(), number.end(), digit))
        return true;
    // Another form of serial: known by the backup it names.
    return (after.starts_with("_PRODINFO") || after.starts_with("_BISKEYS")) && std::any_of(word.begin(), word.end(), digit);
}

// What comes just before the topic in the agent's and its library's lines
// (boreale-link: mqtt_client.c, bl_session.c, sync_engine.c, agent/source/main.c).
constexpr std::array<string_view, 7> TOPIC_LEADS = { "publish ",      "publish to ",     "message in: ",    "filter ", "base ",
                                                     "topics under ", "broker refused " };

// `before` ends where a console id stands in a name of the remote link:
//   "<prefix>/<id>/…"             a topic; the prefix is one level, the user's
//   "boreale_<id>", "playguard_"  Home Assistant's discovery, its entities
//   "bl-<id>-link", "pg-<id>-…"   the client's name on the broker
bool names_console(string_view before)
{
    for (const string_view name : { "boreale/", "playguard/", "boreale_", "playguard_", "bl-", "pg-" })
        if (ends_with_ci(before, name) && (before.size() == name.size() || !alnum(before[before.size() - name.size() - 1]))) return true;
    if (!before.ends_with('/')) return false;
    before.remove_suffix(1);
    size_t prefix = before.size();
    while (prefix > 0 && (alnum(before[prefix - 1]) || before[prefix - 1] == '_' || before[prefix - 1] == '-')) prefix--;
    const string_view lead = before.substr(0, prefix);
    return prefix < before.size() && std::ranges::any_of(TOPIC_LEADS, [lead](string_view l) { return lead.ends_with(l); });
}

bool is_id(string_view word, string_view before, string_view line)
{
    if (!std::all_of(word.begin(), word.end(), hex)) return false;
    switch (word.size()) {
        case CONSOLE_ID:
            for (const string_view said : { "console id", "console_id", "former_id", "link.conf says" })
                if (contains_ci(line, said)) return true;
            return names_console(before);
        case DEVICE_ID: return contains_ci(line, "device id") || contains_ci(line, "device_id");
        case ACCOUNT_UID: return contains_ci(line, "account") || contains_ci(line, "uid");
        default: return false;
    }
}

Match login(string_view rest, string_view before)
{
    if (!before.ends_with("://")) return {};
    const string_view authority = rest.substr(0, rest.find_first_of("/?# \t\r\n\"'"));
    const size_t at = authority.rfind('@');
    return at == npos ? Match{} : Hit{ 0, at, "<login>" };
}

Match email(string_view rest)
{
    const size_t local = run(rest, [](char c) { return alnum(c) || c == '.' || c == '_' || c == '%' || c == '+' || c == '-'; });
    if (local == rest.size() || rest[local] != '@') return {};
    string_view domain = rest.substr(local + 1);
    domain = domain.substr(0, run(domain, [](char c) { return alnum(c) || c == '.' || c == '-'; }));
    while (domain.ends_with('.')) domain.remove_suffix(1);
    const size_t dot = domain.rfind('.');
    if (dot == npos || dot == 0 || domain.size() - dot < 3 || !std::all_of(domain.begin() + (long)dot + 1, domain.end(), alpha))
        return {};
    return Hit{ 0, local + 1 + domain.size(), "<email>" };
}

Match ipv4(string_view rest, string_view before)
{
    if (before.ends_with('.')) return {};
    std::array<int, 4> part{};
    size_t at = 0;
    for (size_t i = 0; i < part.size(); i++) {
        if (i > 0 && (at >= rest.size() || rest[at++] != '.')) return {};
        const size_t digits = run(rest.substr(at), digit);
        if (digits == 0 || digits > 3) return {};
        for (size_t d = 0; d < digits; d++) part[i] = part[i] * 10 + (rest[at++] - '0');
        if (part[i] > 255) return {};
    }
    const string_view after = rest.substr(at);
    if (!after.empty() && (alnum(after[0]) || (after[0] == '.' && after.size() > 1 && digit(after[1])))) return {};   // a version
    if (part[0] == 127 || part[0] == 0 || part[0] == 255) return {};   // nobody's
    const bool lan = part[0] == 10 || (part[0] == 172 && part[1] >= 16 && part[1] < 32) || (part[0] == 192 && part[1] == 168) ||
                     (part[0] == 169 && part[1] == 254);
    return Hit{ 0, at, lan ? "<lan-ip>" : "<ip>" };
}

// A MAC address (six pairs) or an IPv6 address (eight groups, or fewer around a "::").
Match colons(string_view rest, string_view before)
{
    if (before.ends_with(':')) return {};
    const size_t size = run(rest, [](char c) { return hex(c) || c == ':'; });
    if (size < rest.size() && alnum(rest[size])) return {};
    string_view text = rest.substr(0, size);
    while (text.ends_with(':') && !text.ends_with("::")) text.remove_suffix(1);
    const auto count = std::count(text.begin(), text.end(), ':');
    if (count < 2) return {};
    const bool gap = text.contains("::");
    bool pairs = true, groups = true;
    for (size_t at = 0; at <= text.size();) {
        const size_t end = std::min(text.find(':', at), text.size());
        pairs &= end - at == 2;
        groups &= end - at <= 4;
        at = end + 1;
    }
    if (pairs && count == 5) return Hit{ 0, text.size(), "<mac>" };
    if (groups && (gap ? count <= 7 : count == 7) && std::any_of(text.begin(), text.end(), digit)) return Hit{ 0, text.size(), "<ip>" };
    return {};
}

Match lan_host(string_view rest)
{
    const size_t size = run(rest, [](char c) { return alnum(c) || c == '.' || c == '-'; });
    if (size < rest.size() && rest[size] == '_') return {};
    string_view name = rest.substr(0, size);
    while (name.ends_with('.')) name.remove_suffix(1);
    for (const string_view suffix : { ".local", ".lan", ".internal", ".localdomain", ".home.arpa", ".fritz.box" })
        if (name.size() > suffix.size() && ends_with_ci(name, suffix)) return Hit{ 0, name.size(), "<lan-host>" };
    return {};
}

constexpr std::array<string_view, 7> SECRET_KEYS = { "password", "passwd", "token", "access_token", "refresh_token", "secret", "api_key" };

// `before` without the start of a longer key: "mqtt_" of "mqtt_password". Only
// so far back: a long run of words is no key, and is not read again at each.
string_view before_key(string_view before)
{
    if (!before.ends_with('_') && !before.ends_with('-')) return before;
    for (size_t n = 0; n < KEY_MAX && !before.empty() && (alnum(before.back()) || before.back() == '_' || before.back() == '-'); n++)
        before.remove_suffix(1);
    return before;
}

// `rest` starts at a key followed by `after`: its length, 0 when it is none of ours.
size_t secret_key(string_view rest, char after)
{
    for (const string_view key : SECRET_KEYS)
        if (starts_with_ci(rest, key) && rest.size() > key.size() && rest[key.size()] == after) return key.size();
    return 0;
}

Match secret(string_view rest, string_view before)
{
    // GitHub's: "ghu_…", "gho_…", "github_pat_…".
    const size_t prefix = rest.starts_with("github_pat_")                                                      ? 11
                          : rest.size() > 4 && rest.starts_with("gh") && string_view("oprsu").contains(rest[2]) && rest[3] == '_' ? 4
                                                                                                                : 0;
    if (prefix) {
        const size_t size = run(rest.substr(prefix), [](char c) { return alnum(c) || c == '_'; });
        if (size >= GITHUB_TOKEN_MIN) return Hit{ 0, prefix + size, "<secret>" };
    }
    if (starts_with_ci(rest, "bearer ")) {
        const size_t size = run(rest.substr(7), [](char c) { return alnum(c) || string_view("-._~+/=").contains(c); });
        if (size) return Hit{ 7, size, "<secret>" };
    }
    before = before_key(before);
    if (before.ends_with('?') || before.ends_with('&')) {
        if (const size_t key = secret_key(rest, '=')) {
            const size_t end = std::min(rest.find_first_of("&# \t\r\n\"'<", key + 1), rest.size());
            if (end > key + 1) return Hit{ key + 1, end - key - 1, "<secret>" };
        }
    }
    if (before.ends_with('"')) {
        if (const size_t key = secret_key(rest, '"')) {
            size_t at = key + 1;
            const auto blank = [](char c) { return c == ' ' || c == '\t'; };
            at += run(rest.substr(at), blank);
            if (at >= rest.size() || rest[at++] != ':') return {};
            at += run(rest.substr(at), blank);
            if (at >= rest.size() || rest[at++] != '"') return {};
            size_t end = at;
            while (end < rest.size() && rest[end] != '"' && rest[end] != '\n') end += rest[end] == '\\' ? 2 : 1;
            end = std::min(end, rest.size());
            if (end > at) return Hit{ at, end - at, "<secret>" };
        }
    }
    return {};
}

// The address in the agent's lines that give it (boreale-link, agent/source/main.c):
//   "link started (<host>:<port>, tls)"
//   "conf sync.conf 9 B, link.conf 9 B: read, link on, <host>:<port> tls, …"
//   "link state 1 -> 2: cannot find <host>: no address", cut or not
// link.conf's own is known (util/outgoing), not the one of before, nor one
// the agent cut to fit its line.
string_view broker_of(string_view line)
{
    const auto up_to_port = [line](size_t from, string_view closing) -> string_view {
        const size_t end = line.find(closing, from);
        const size_t colon = end == npos ? npos : line.rfind(':', end);
        return colon == npos || colon <= from ? string_view{} : line.substr(from, colon - from);
    };
    constexpr string_view STARTED = "link started (", ON = ", link on, ", OFF = ", link off, ", FIND = "cannot find ";
    if (const size_t at = line.find(STARTED); at != npos) return up_to_port(at + STARTED.size(), ", t");
    if (const size_t at = line.find(ON); at != npos) return up_to_port(at + ON.size(), " t");
    if (const size_t at = line.find(OFF); at != npos) return up_to_port(at + OFF.size(), " t");
    if (const size_t at = line.find(FIND);
        at != npos && (line.contains(" link ") || line.contains(" sync ") || line.contains("last error"))) {
        const string_view rest = line.substr(at + FIND.size());
        return rest.substr(0, std::min(rest.find(": "), rest.find_first_of(" \r\n")));
    }
    return {};
}

class Cleaner
{
public:
    explicit Cleaner(std::vector<Word> given) : words(std::move(given))
    {
        std::erase_if(words, [](const Word& w) { return w.value.empty(); });
        std::stable_sort(words.begin(), words.end(), [](const Word& a, const Word& b) { return a.value.size() > b.value.size(); });
        for (const Word& w : words) starts[(unsigned char)lower(w.value[0])] = true;
    }

    void line(string_view text, std::string& out) const
    {
        const string_view broker = broker_of(text);
        for (size_t at = 0; at < text.size();) {
            const string_view rest = text.substr(at), before = text.substr(0, at);
            if (const size_t size = mark(rest)) {   // a text cleaned already
                out += rest.substr(0, size);
                at += size;
                continue;
            }
            const Match hit = !broker.empty() && rest.data() == broker.data() ? Hit{ 0, broker.size(), "<broker>" } : find(rest, before, text);
            if (hit) {
                out += rest.substr(0, hit->keep);
                out += hit->mark;
                at += hit->keep + hit->drop;
                continue;
            }
            const size_t size = std::max<size_t>(run(rest, alnum), 1);
            out += rest.substr(0, size);
            at += size;
        }
    }

private:
    static size_t mark(string_view rest)
    {
        if (rest[0] != '<') return 0;
        const size_t name = run(rest.substr(1, MARK_MAX), [](char c) { return (c >= 'a' && c <= 'z') || c == '-'; });
        return name && name + 1 < rest.size() && rest[name + 1] == '>' ? name + 2 : 0;
    }

    Match word(string_view rest, string_view before) const
    {
        if (!starts[(unsigned char)lower(rest[0])]) return {};
        for (const Word& w : words) {
            if (!starts_with_ci(rest, w.value)) continue;
            // An id ends at any separator: "boreale_<id>_…", "bl-<id>-link".
            const auto joins = w.mark == "<id>" ? alnum : word_char;
            if (joins(w.value.front()) && !before.empty() && joins(before.back())) continue;
            if (joins(w.value.back()) && rest.size() > w.value.size() && joins(rest[w.value.size()])) continue;
            return Hit{ 0, w.value.size(), w.mark };
        }
        return {};
    }

    Match find(string_view rest, string_view before, string_view text) const
    {
        if (const Match m = login(rest, before)) return m;
        if (const Match m = word(rest, before)) return m;
        if (!alnum(rest[0])) return {};
        if (const Match m = secret(rest, before)) return m;
        const string_view near = rest.substr(0, ADDRESS_MAX);
        if (const Match m = email(near)) return m;
        if (digit(rest[0]))
            if (const Match m = ipv4(rest, before)) return m;
        if (hex(rest[0]))
            if (const Match m = colons(near, before)) return m;
        if (const Match m = lan_host(near)) return m;
        constexpr string_view GIST = "gist.github.com/";
        if (rest.starts_with(GIST)) {
            const size_t size = run(rest.substr(GIST.size()), [](char c) { return alnum(c) || c == '-' || c == '/'; });
            if (size) return Hit{ GIST.size(), size, "<id>" };
        }
        const string_view token = rest.substr(0, run(rest, alnum));
        if (is_serial(token, rest.substr(token.size()))) return Hit{ 0, token.size(), "<serial>" };
        if (is_id(token, before, text)) return Hit{ 0, token.size(), "<id>" };
        return {};
    }

    std::vector<Word>     words;
    std::array<bool, 256> starts{};
};
}   // namespace

std::string hide(const std::string& text, std::vector<Word> words)
{
    const Cleaner cleaner(std::move(words));
    std::string out;
    out.reserve(text.size() + text.size() / 16);
    const string_view all = text;
    for (size_t at = 0; at < all.size();) {
        const size_t nl = all.find('\n', at);
        const size_t end = nl == npos ? all.size() : nl + 1;
        cleaner.line(all.substr(at, end - at), out);
        at = end;
    }
    return out;
}

}   // namespace privacy
