// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/changelog_digest.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <sstream>
#include <string_view>

#include <aurore/cadran/util/emoji.hpp>
#include <aurore/cadran/util/text.hpp>

#include "util/update.hpp"

namespace changelog
{
namespace
{
// The parts of the apps, by the scopes their pull requests are titled with.
// `behind`: the work around the app, whatever list a change of it is in.
struct Known
{
    const char*      id;
    const char*      icon;
    bool             behind;
    std::string_view scopes;   // between spaces
};
constexpr std::array KNOWN = {
    Known{ "home", "home", false, " home today horizon mosaic mosaique charts " },
    Known{ "activity", "activity", false, " activity sessions covers " },
    Known{ "play_time", "timer", false, " play-timer timer play-time bedtime week limits " },
    Known{ "protection", "shield", false, " protection pin lock gate restrictions " },
    Known{ "library", "shelf", false, " library games game titles storage compress titledb insights atlas " },
    Known{ "catalogue", "search", false, " catalogue catalog shop search " },
    Known{ "downloads", "download", false, " downloads download queue install installer usb place " },
    Known{ "forwarders", "bolt", false, " forwarders forwarder hbmenu homebrew " },
    Known{ "backups", "restore", false, " history backup backups saves save restore " },
    Known{ "connections", "globe", false,
           " connections home-assistant ha server servers lantern sync remote-link link mqtt messages sharing github http network peers services " },
    Known{ "look", "palette", false, " look looks theme themes palette ui ux festive branding loading fonts screen tabs " },
    Known{ "settings", "settings", false, " settings prefs preferences " },
    Known{ "languages", "language", false, " i18n l10n languages translations " },
    Known{ "clock", "today", false, " clock time ntp " },
    Known{ "notices", "bell", false, " notifications notices bell alarm " },
    Known{ "updates", "refresh", false, " update updates components component agent rescue dev-builds rollback about whats-new dev " },
    Known{ "console", "gamepad", false, " console compat firmware startup system app perf boot core switch security data cache migration rename start " },
    Known{ "diagnostics", "file", false, " diagnostics diagnostic log logs journal report crash " },
    Known{ "site", "globe", true, " site web docs doc readme guide help simulator " },
    Known{ "workshop", "tools", true, " build ci smoke test tests tools deps release kit aurore boreale sim main repo chore source demo " },
};

const Known* known(const std::string& scope)
{
    if (scope.empty()) return nullptr;
    const std::string wanted = " " + text::lower_ascii(scope) + " ";
    for (const Known& k : KNOWN)
        if (k.scopes.contains(wanted)) return &k;
    return nullptr;
}

const Known& by_id(std::string_view id)
{
    return *std::ranges::find_if(KNOWN, [&](const Known& k) { return id == k.id; });
}

// "text (#12)" → "text", its number in `ref`: a commit's subject has it in
// plain, where release-please's lines link it.
void take_number(std::string& s, std::string& ref)
{
    if (s.empty() || s.back() != ')') return;
    const size_t open = s.rfind(" (#");
    if (open == std::string::npos || open == 0 || open + 4 >= s.size()) return;
    for (size_t i = open + 3; i + 1 < s.size(); i++)
        if (!std::isdigit((unsigned char)s[i])) return;
    if (ref.empty()) ref = s.substr(open + 2, s.size() - open - 3);
    s.resize(open);
}

Part& part_of(std::vector<Part>& parts, const std::string& id, const std::string& name, const char* icon)
{
    for (Part& p : parts)
        if (p.id == id && p.name == name) return p;
    parts.push_back({ id, name, icon, {} });
    return parts.back();
}

int count(const Part& p, List list)
{
    return (int)std::ranges::count(p.changes, list, &Change::list);
}

// Where the change of `l`, in `list`, goes.
Change& place(Digest& d, List list, const std::string& section, const Line& l)
{
    Change c{ list, l.text, l.ref, {} };
    const std::string mark = l.icon.empty() ? "" : emoji::text_of(l.icon) + " ";   // no picture of its own here
    if (l.text.empty()) c.text = l.title;   // "**Title**:" and nothing after it
    take_number(c.text, c.ref);
    c.text = text::capitalise_ascii(c.text);

    if (list == List::Notice) {
        if (!l.title.empty() && !l.text.empty()) c.text = text::capitalise_ascii(l.title) + ": " + l.text;
        take_number(c.text, c.ref);
        c.text = mark + c.text;
        d.notice.push_back(std::move(c));
        return d.notice.back();
    }
    if (list == List::None) {   // under a title we do not know: kept under it
        if (!l.title.empty() && !l.text.empty()) c.text = l.title + ": " + l.text;
        c.text  = mark + c.text;
        Part& p = part_of(d.parts, "", section, "list");
        p.changes.push_back(std::move(c));
        return p.changes.back();
    }
    c.text              = mark + c.text;
    const Known* k      = known(l.title);
    const bool   behind = list == List::Behind || (k && k->behind);
    Part* p             = nullptr;
    if (behind) {
        if (!k || !k->behind) k = &by_id(text::lower_ascii(section) == "documentation" ? "site" : "workshop");
        c.list = List::Behind;
        p      = &part_of(d.behind, k->id, "", k->icon);
    } else if (k) {
        p = &part_of(d.parts, k->id, "", k->icon);
    } else if (l.title.empty()) {
        p = &part_of(d.parts, "other", "", "list");
    } else {
        p = &part_of(d.parts, "", text::capitalise_ascii(l.title), "tag");
    }
    p->changes.push_back(std::move(c));
    return p->changes.back();
}

void finish(Digest& d)
{
    for (Part& p : d.parts) {
        std::ranges::stable_sort(p.changes, {}, [](const Change& c) { return c.list == List::None ? List::New : c.list; });
        d.other += count(p, List::None);
        d.fresh += count(p, List::New);
        d.better += count(p, List::Better);
        d.fixed += count(p, List::Fixed);
    }
    // The most new things first, then the most changes; what has no part, last.
    std::ranges::stable_sort(d.parts, [](const Part& a, const Part& b) {
        const bool other_a = a.id == "other", other_b = b.id == "other";
        if (other_a != other_b) return other_b;
        const int new_a = count(a, List::New), new_b = count(b, List::New);
        return new_a != new_b ? new_a > new_b : a.changes.size() > b.changes.size();
    });
}

Digest digest(const std::vector<Line>& lines)
{
    Digest d;
    size_t from = 0;
    if (!lines.empty() && lines[0].kind == Line::Release) {
        const size_t dot = lines[0].text.find(" · ");
        d.version        = lines[0].text.substr(0, dot);
        if (dot != std::string::npos) d.date = lines[0].text.substr(dot + std::string_view(" · ").size());
        from = 1;
    }
    const std::vector<Line> rest(lines.begin() + (long)from, lines.end());
    const size_t start = summary_end(rest);
    d.summary.assign(rest.begin(), rest.begin() + (long)start);

    List        list = List::None;
    std::string section;
    Change*     last = nullptr;   // what a nested line goes under
    for (size_t i = start; i < rest.size(); i++) {
        const Line& l = rest[i];
        if (l.kind == Line::Section) {
            list    = list_of(l.text);
            section = l.text;
            last    = nullptr;
        } else if (l.kind == Line::Item && l.depth > 0 && last) {
            last->more.push_back(l.ref.empty() ? l.text : l.text + " (" + l.ref + ")");
        } else {
            last = &place(d, list, section, l);
            if (l.kind == Line::Text) last = nullptr;
        }
    }
    finish(d);
    return d;
}

bool is_release_heading(const std::string& t)
{
    if (!text::starts_with(t, "## ")) return false;
    const std::vector<Line> line = parse(t, 0);
    int numbers[3];
    return line.size() == 1 && line[0].kind == Line::Release &&
           update::parse_version(line[0].text.substr(0, line[0].text.find(" · ")), numbers);
}

// What release-please says of itself around the changelog.
bool is_boilerplate(const std::string& t)
{
    return t.contains("I have created a release *beep* *boop*") || t.contains("This PR was generated with [Release Please]");
}
}   // namespace

int Digest::behind_count() const
{
    int n = 0;
    for (const Part& p : behind) n += (int)p.changes.size();
    return n;
}

int Digest::total() const { return (int)notice.size() + fresh + better + fixed + other + behind_count(); }

std::vector<Digest> digests(const std::vector<Line>& lines)
{
    std::vector<Digest> out;
    std::vector<Line>   one;
    for (const Line& l : lines) {
        if (l.kind == Line::Release && !one.empty()) {
            out.push_back(digest(one));
            one.clear();
        }
        one.push_back(l);
    }
    if (!one.empty()) out.push_back(digest(one));
    return out;
}

bool split_release(const std::string& md, ReleaseText* out)
{
    ReleaseText parts;
    enum { Before, Inside, After } at = Before;
    std::istringstream in(md);
    std::string raw;
    while (std::getline(in, raw)) {
        const std::string t = text::trim_space(raw);
        if (is_release_heading(t)) {
            if (at == After) return false;   // two changelogs apart: several packages, not one release
            at = Inside;
        } else if (at == Inside && (t == "---" || text::starts_with(t, "# ") || text::starts_with(t, "## "))) {
            at = After;
        }
        if (at != Inside && (is_boilerplate(t) || t == "---")) continue;
        (at == Before ? parts.before : at == Inside ? parts.changelog : parts.after) += raw + "\n";
    }
    const auto all = digests(parse(parts.changelog, 0));
    if (std::ranges::none_of(all, &Digest::any)) return false;
    parts.before = text::trim_space(parts.before);
    parts.after  = text::trim_space(parts.after);
    *out = std::move(parts);
    return true;
}

}   // namespace changelog
