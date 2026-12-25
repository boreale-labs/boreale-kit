// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "view/maintenance_text.hpp"

#include "core/local_time.h"
#include "kit_text.hpp"
#include "ui/ui.hpp"

namespace maintenance_text
{
namespace
{
int64_t now()
{
    u64 posix = 0;
    time_local_now(&posix, nullptr);
    return (int64_t)posix;
}

// "2026-12-28 22:30:00" on the console's clock.
std::string stamp(int64_t posix)
{
    char buf[48];
    time_format_local((u64)posix, buf, sizeof(buf));
    return buf;
}

std::string joined(const std::string& first, const std::string& second, const char* between)
{
    return first.empty() || second.empty() ? first + second : first + between + second;
}
}   // namespace

std::string moment(int64_t posix, int64_t beside)
{
    const std::string s = stamp(posix);
    if (s.size() < 16) return "";
    const std::string hour = kit_text::str("maintenance/hour", s.substr(11, 2), s.substr(14, 2));
    if (s.substr(0, 10) == stamp(beside ? beside : now()).substr(0, 10)) return hour;
    return kit_text::str("maintenance/day_hour", ui::day_text(s), hour);
}

std::string phrase(const maintenance::Said& said)
{
    using maintenance::Phrase;
    switch (maintenance::phrase_of(said, now())) {
        case Phrase::NOW:          return kit_text::str("maintenance/now");
        case Phrase::NOW_UNTIL:    return kit_text::str("maintenance/now_until", moment(said.end));
        case Phrase::PLANNED:      return kit_text::str("maintenance/planned", moment(said.start), moment(said.end, said.start));
        case Phrase::PLANNED_FROM: return kit_text::str("maintenance/planned_from", moment(said.start));
        case Phrase::NONE:         break;
    }
    return "";
}

std::string back(const maintenance::Said& said)
{
    return maintenance::phrase_of(said, now()) == maintenance::Phrase::NOW_UNTIL ? kit_text::str("maintenance/back_at", moment(said.end)) : "";
}

std::string quote(const maintenance::Said& said) { return said.text.empty() ? "" : kit_text::str("maintenance/quote", said.text); }

std::string phrase_and_quote(const maintenance::Said& said, const char* between) { return joined(phrase(said), quote(said), between); }
std::string back_and_quote(const maintenance::Said& said, const char* between) { return joined(back(said), quote(said), between); }

}   // namespace maintenance_text
