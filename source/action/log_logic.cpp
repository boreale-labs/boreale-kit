// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "action/log_logic.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>

#include "bl_log.h"

namespace log_logic
{

namespace
{
std::string lower(std::string_view s)
{
    std::string out(s);
    for (char& c : out) c = (char)std::tolower((unsigned char)c);
    return out;
}

bool alert_text(std::string_view t)
{
    return t.find("has not turned") != std::string_view::npos;
}
}   // namespace

Line parse(std::string_view raw)
{
    Line l;
    // bl_log_parse wants a C string and never writes into it.
    const std::string line(raw);
    BlLogLine p;
    if (!bl_log_parse(line.c_str(), &p)) {
        l.text = line;
        return l;
    }
    char time[16] = "";
    if (p.time_known) {
        // The older format has no milliseconds: it reads as .000, shown without them.
        const bool older = line.size() > 8 && line[8] == ' ';
        if (older) std::snprintf(time, sizeof(time), "%02u:%02u:%02u", p.h, p.m, p.s);
        else std::snprintf(time, sizeof(time), "%02u:%02u:%02u.%03u", p.h, p.m, p.s, p.ms);
    } else {
        std::snprintf(time, sizeof(time), "--:--:--.---");
    }
    l.time = time;
    l.level = (int)p.level;
    l.module = p.module;
    // "-" is the placeholder of a line written without a module.
    if (l.module == "-") l.module.clear();
    l.text = p.text ? p.text : "";
    // PlayGuard's older lines carry two spaces after the time.
    while (!l.text.empty() && l.text.front() == ' ') l.text.erase(0, 1);
    l.alert = l.level == ERROR || alert_text(l.text);
    return l;
}

std::vector<Line> parse_text(std::string_view text)
{
    std::vector<Line> out;
    for (size_t at = 0; at < text.size();) {
        size_t end = text.find('\n', at);
        if (end == std::string_view::npos) end = text.size();
        std::string_view raw = text.substr(at, end - at);
        at = end + 1;
        while (!raw.empty() && (raw.back() == '\r' || raw.back() == ' ')) raw.remove_suffix(1);
        if (raw.empty()) continue;
        const bool indented = raw.size() > 4 && raw.substr(0, 4) == "    ";
        Line l = parse(raw);
        if (l.time.empty()) {
            // Not a record: the next line of the message before it, or a
            // stray line (a header, an end line) kept as it is.
            if (indented && !out.empty()) {
                std::string_view more = raw.substr(4);
                out.back().text += " | ";
                out.back().text.append(more);
                continue;
            }
            l.level = INFO;
        }
        out.push_back(std::move(l));
    }
    return out;
}

std::string last_lines(std::string_view text, size_t max_lines)
{
    if (max_lines == 0 || text.empty()) return {};
    size_t pos = text.back() == '\n' ? text.size() - 1 : text.size();   // the last newline ends a line
    for (size_t count = 1; pos > 0; count++) {
        const size_t nl = text.rfind('\n', pos - 1);
        if (nl == std::string_view::npos) break;
        if (count == max_lines) return std::string(text.substr(nl + 1));
        pos = nl;
    }
    return std::string(text);
}

bool matches(const Line& l, const Filter& f)
{
    if (l.level > f.max_level) return false;
    if (!f.module.empty() && l.module != f.module) return false;
    if (!f.search.empty()) {
        const std::string needle = lower(f.search);
        if (lower(l.module).find(needle) == std::string::npos && lower(l.text).find(needle) == std::string::npos)
            return false;
    }
    return true;
}

std::string render_lines(const std::vector<Line>& lines, const Filter& f, size_t* kept)
{
    std::string out;
    size_t n = 0;
    for (const Line& l : lines) {
        if (!matches(l, f)) continue;
        out += render(l);
        out += '\n';
        n++;
    }
    if (kept) *kept = n;
    return out;
}

std::vector<Line> with_texts(std::vector<Line> lines, std::string_view rendered)
{
    for (Line& l : lines) {
        const size_t end = std::min(rendered.find('\n'), rendered.size());
        const std::string_view now = rendered.substr(0, end);
        rendered.remove_prefix(std::min(end + 1, rendered.size()));
        l.text.clear();
        const std::string start = render(l);
        l.text = now.substr(now.starts_with(start) ? start.size() : 0);
    }
    return lines;
}

int default_view_level(bool developer)
{
    return developer ? VERBOSE : INFO;
}

std::vector<Line> merge(std::vector<Line> a, char origin_a, std::vector<Line> b, char origin_b)
{
    struct Keyed
    {
        std::string key;
        Line        line;
    };
    std::vector<Keyed> all;
    for (int pass = 0; pass < 2; pass++) {
        std::vector<Line>& src = pass == 0 ? a : b;
        std::string last;
        for (Line& l : src) {
            l.origin = pass == 0 ? origin_a : origin_b;
            if (!l.time.empty()) last = l.time;
            all.push_back({ last, std::move(l) });
        }
    }
    std::stable_sort(all.begin(), all.end(), [](const Keyed& x, const Keyed& y) { return x.key < y.key; });
    std::vector<Line> out;
    out.reserve(all.size());
    for (Keyed& k : all) out.push_back(std::move(k.line));
    return out;
}

bool is_marker(const Line& l) { return l.module == "session"; }

std::vector<std::string> modules(const std::vector<Line>& lines)
{
    std::vector<std::string> out;
    for (const Line& l : lines)
        if (!l.module.empty()) out.push_back(l.module);
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

std::string render(const Line& l)
{
    std::string out = l.time.empty() ? std::string() : l.time + " ";
    out += level_char(l.level);
    out += ' ';
    out += l.module.empty() ? "-" : l.module;
    out += ' ';
    out += l.text;
    return out;
}

namespace
{
// The multi-word prefixes the app registered (set_prefixes), none by default.
const Prefix* s_prefixes = nullptr;
size_t        s_prefix_count = 0;
}   // namespace

void set_prefixes(const Prefix* table, size_t count)
{
    s_prefixes = table;
    s_prefix_count = count;
}

Routed route(char level, const std::string& text)
{
    static const std::string focus = "focus: ";
    if (text.compare(0, focus.size(), focus) == 0) return { 'V', "focus", text.substr(focus.size()) };
    for (size_t i = 0; i < s_prefix_count; i++) {
        const Prefix& p = s_prefixes[i];
        const std::string from = p.from;
        if (text.compare(0, from.size(), from) != 0) continue;
        // Kept whole when the prefix is the beginning of the sentence itself
        // ("NTP host: error", "pctl_get_pin returned …", "main screen opened").
        const bool label = from.size() > 2 && from.compare(from.size() - 2, 2, ": ") == 0;
        return { level, p.module, label ? text.substr(from.size()) : text };
    }
    return { level, {}, text };
}

Routed from_sink(char level, const std::string& module, const std::string& line)
{
    if (module.empty()) return route(level, line);
    const std::string marker = module + ": ";
    const size_t at = line.find(marker);
    return { level, module, at == std::string::npos ? line : line.substr(at + marker.size()) };
}

char level_char(int level)
{
    return bl_log_level_char((BlLogLevel)level);
}

const char* level_name(int level)
{
    return bl_log_level_name((BlLogLevel)level);
}

}   // namespace log_logic
