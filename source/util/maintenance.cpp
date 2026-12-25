// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/maintenance.hpp"

#include <aurore/cadran/util/safe_text.hpp>

#include "util/date.hpp"

namespace maintenance
{

Said read(bool active, const std::string& start, const std::string& end, const std::string& text, int64_t now)
{
    Said said;
    said.active = active;
    if (!date::iso_seconds(start, &said.start)) said.start = 0;
    if (!date::iso_seconds(end, &said.end)) said.end = 0;
    said.text = safe_text::clean(text, MAX_TEXT, false);
    said.seen = now;
    return said;
}

bool under_way(const Said& said, int64_t now)
{
    const bool begun = said.active || (said.start && now >= said.start);
    if (!begun) return false;
    if (said.end) return now < said.end + GRACE;
    return now < (said.active ? said.seen : said.start) + (said.active ? LONGEST : GRACE);
}

bool ahead(const Said& said, int64_t now) { return !said.active && said.start > now; }

Phrase phrase_of(const Said& said, int64_t now)
{
    if (ahead(said, now)) return said.end > said.start ? Phrase::PLANNED : Phrase::PLANNED_FROM;
    if (!under_way(said, now)) return Phrase::NONE;
    return said.end > now ? Phrase::NOW_UNTIL : Phrase::NOW;
}

}   // namespace maintenance
