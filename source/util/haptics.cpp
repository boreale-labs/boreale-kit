// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/haptics.hpp"

#include <cstddef>

namespace haptics
{

namespace
{
constexpr Pulse CONFIRM_P[] = { { 40, 0, 0x3000 } };
constexpr Pulse DONE_P[]    = { { 45, 0, 0x3000 }, { 70, 0, 0 }, { 45, 0, 0x3000 } };
constexpr Pulse ERROR_P[]   = { { 140, 0x5000, 0x2000 }, { 80, 0, 0 }, { 140, 0x5000, 0x2000 } };

template <size_t N>
constexpr Pattern make(const Pulse (&p)[N])
{
    return { p, static_cast<int>(N) };
}
}   // namespace

Pattern pattern(Event e)
{
    switch (e)
    {
        case Event::CONFIRM: return make(CONFIRM_P);
        case Event::DONE:    return make(DONE_P);
        case Event::ERROR:   return make(ERROR_P);
        default:             return { nullptr, 0 };
    }
}

const char* name(Event e)
{
    switch (e)
    {
        case Event::CONFIRM: return "confirm";
        case Event::DONE:    return "done";
        case Event::ERROR:   return "error";
        default:             return "?";
    }
}

int total_ms(Pattern p)
{
    int total = 0;
    for (int i = 0; i < p.count; i++)
        total += p.pulses[i].ms;
    return total;
}

Gate::Verdict Gate::admit(Event e, int64_t now_ms, bool enabled)
{
    const int i = static_cast<int>(e);
    if (!enabled) return Verdict::OFF;
    if (i < 0 || i >= static_cast<int>(Event::COUNT_)) return Verdict::OFF;
    if (now_ms - last_any_ < MIN_GAP_MS) return Verdict::TOO_SOON;
    if (now_ms - last_[i] < SAME_EVENT_MS) return Verdict::REPEAT;
    last_any_ = now_ms;
    last_[i]  = now_ms;
    return Verdict::PLAY;
}

void Gate::reset()
{
    last_any_ = INT64_MIN / 2;
    for (auto& t : last_) t = INT64_MIN / 2;
}

const char* verdict_name(Gate::Verdict v)
{
    switch (v)
    {
        case Gate::Verdict::PLAY:     return "play";
        case Gate::Verdict::OFF:      return "off";
        case Gate::Verdict::TOO_SOON: return "too soon";
        case Gate::Verdict::REPEAT:   return "repeat";
    }
    return "?";
}

}   // namespace haptics
