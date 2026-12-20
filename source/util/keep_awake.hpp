// keep_awake — keeps the console from falling asleep in the middle of a long
// job (a download, an install, a restore): the system's automatic sleep is
// turned off while at least one job holds it, and back on when the last one
// lets go. Two ways to hold it:
//   * keep_awake::Guard g("install");   a job: held for the scope, released
//     whatever way it ends (return, exception, error);
//   * keep_awake::set_always(true);     Preferences › Keep the console awake
//     (Settings::keep_awake, off by default): held as long as the app runs.
// The holds are counted, so two jobs at once do not undo each other; the
// console is asked only when the state changes. If it refuses (a system older
// than 5.0.0), the jobs go on and the journal says so once.
// Nothing here touches the screen: the app keeps drawing when the TV's
// backlight is off (Aurore decides what is drawn; see docs/keep-awake.md).
// Thread-safe. Host-tested (tests/keep_awake).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

namespace keep_awake
{

// Holds for the scope. `why` (a short word: "install", "restore") is for the
// journal only.
class Guard
{
public:
    explicit Guard(const char* why) noexcept;
    ~Guard();
    Guard(const Guard&) = delete;
    Guard& operator=(const Guard&) = delete;

private:
    const char* why_;
};

// "Keep the console awake" (Settings::keep_awake): the same hold, for as long
// as it is on. Calling it with the value already set changes nothing.
void set_always(bool on);

// The console's automatic sleep is off because of this module.
bool active();
// The jobs holding it now (the option counts as one).
int  holds();

}   // namespace keep_awake
