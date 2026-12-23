// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/settings_lines.hpp"

#include <iterator>
#include <utility>

namespace settings_lines
{

Line toggle(std::string id, std::string icon, std::string title, std::function<bool()> on, std::function<void(bool)> set)
{
    Line l{ std::move(id), std::move(icon), std::move(title), Kind::SWITCH };
    l.on  = std::move(on);
    l.set = std::move(set);
    return l;
}

Line value(std::string id, std::string icon, std::string title, std::function<std::string()> value,
           std::function<void(std::function<void()>)> act)
{
    Line l{ std::move(id), std::move(icon), std::move(title), Kind::VALUE };
    l.value = std::move(value);
    l.act   = std::move(act);
    return l;
}

Line opens(std::string id, std::string icon, std::string title, std::function<std::string()> value, std::function<void()> open)
{
    Line l{ std::move(id), std::move(icon), std::move(title), Kind::OPENS };
    l.value = std::move(value);
    // What changed behind it is read again when its screen closes.
    l.act = [open = std::move(open)](const std::function<void()>&) { if (open) open(); };
    return l;
}

bool applies(const Line& line)
{
    return !line.applies || line.applies();
}

size_t shown(const Lines& lines)
{
    size_t n = 0;
    for (const Line& l : lines) n += applies(l);
    return n;
}

Count switches(const Lines& lines)
{
    Count c;
    for (const Line& l : lines) {
        if (l.kind != Kind::SWITCH || !applies(l)) continue;
        c.total++;
        c.on += l.on && l.on();
    }
    return c;
}

Lines join(Lines lines, Lines more)
{
    lines.insert(lines.end(), std::make_move_iterator(more.begin()), std::make_move_iterator(more.end()));
    return lines;
}

std::string summary(const std::vector<std::string>& parts)
{
    std::string out;
    for (const std::string& p : parts) {
        if (p.empty()) continue;
        if (!out.empty()) out += " · ";
        out += p;
    }
    return out;
}

}   // namespace settings_lines
