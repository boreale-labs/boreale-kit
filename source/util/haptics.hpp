// haptics — the controller's feedback, apart from the motors (ui/haptics): the
// three moments an app marks with a short vibration (a confirmation, a task
// done, an error), the pulses of each, and the gate that keeps them rare
// (never two at once, never the same one again and again). Never on
// navigation. Plain C++ so the host tests can run it (tests/haptics).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <cstdint>

namespace haptics
{

enum class Event
{
    CONFIRM,   // an important choice taken (a restore, an install started)
    DONE,      // a long task finished well
    ERROR,     // a task failed, or a write the system refused
    COUNT_
};

// One pulse: the motors' strengths (0..0xFFFF, as Aurore's sendRumble), for
// `ms` milliseconds; both at 0, a pause.
struct Pulse
{
    int            ms;
    unsigned short low;
    unsigned short high;
};

struct Pattern
{
    const Pulse* pulses;
    int          count;
};

// No strength goes above this (about a third): the feedback is felt, never
// a shock for the player in the next seat or at night.
constexpr unsigned short MAX_STRENGTH = 0x5555;
// The whole of a pattern never lasts longer than this.
constexpr int MAX_TOTAL_MS = 500;
// Nothing starts less than this after the last one started; the same event
// not before SAME_EVENT_MS (a failing loop must not buzz).
constexpr int MIN_GAP_MS    = 300;
constexpr int SAME_EVENT_MS = 2000;

Pattern     pattern(Event e);
const char* name(Event e);
int         total_ms(Pattern p);

// Decides whether a feedback may start now. Not thread-safe: the UI thread
// owns it.
class Gate
{
public:
    enum class Verdict
    {
        PLAY,
        OFF,        // the setting is off
        TOO_SOON,   // another one started less than MIN_GAP_MS ago
        REPEAT      // the same one started less than SAME_EVENT_MS ago
    };
    // `now_ms`: any monotonic clock. Records the start when it answers PLAY.
    Verdict admit(Event e, int64_t now_ms, bool enabled);
    // Forgets what played (a test, or after the setting was turned on).
    void reset();

private:
    int64_t last_any_  = INT64_MIN / 2;
    int64_t last_[3]   = { INT64_MIN / 2, INT64_MIN / 2, INT64_MIN / 2 };
};

const char* verdict_name(Gate::Verdict v);

}   // namespace haptics
