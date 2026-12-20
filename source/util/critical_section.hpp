// critical_section — marks a stretch where closing the app would leave the SD
// card half written (a restore, a build swap, a sysmodule update, a rollback).
// While at least one section is open:
//   * the HOME button is blocked (appletBeginBlockingHomeButton), and it is
//     let go again when the last one ends;
//   * the listener (set_listener) is told to hold the exit back: the app
//     wires it to aurore::Application::setQuitDeferred, so a close request
//     that arrives meanwhile is honoured at the end instead of cutting the job
//     (action/critical_section_flow::install).
// Use it as critical_section::Guard g("restore"): held for the scope, released
// whatever way it ends (return, exception, error). Sections nest and overlap:
// they are counted, the console and the listener are told only when the state
// changes. A console that refuses the block (applet mode, system too old) does
// not stop the job: the deferred exit still protects it; the journal says so
// once. Thread-safe; the listener runs under the lock and must not call back.
// Host-tested (tests/critical_section).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

namespace critical_section
{

class Guard
{
public:
    // `why` (a short word: "restore", "swap") is for the journal only.
    explicit Guard(const char* why) noexcept;
    ~Guard();
    Guard(const Guard&) = delete;
    Guard& operator=(const Guard&) = delete;

private:
    const char* why_;
};

// Told true when the first section opens, false when the last one ends.
// Called at once with the current state when set (so a late wiring is not
// missed); nullptr removes it.
using Listener = void (*)(bool critical);
void set_listener(Listener listener);

// A section is open.
bool active();
// The sections open now.
int  depth();
// The console really blocks HOME (it accepted the request).
bool home_blocked();

}   // namespace critical_section
