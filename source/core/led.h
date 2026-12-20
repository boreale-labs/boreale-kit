// led — the controllers' HOME light as a status: while something long runs
// (work), when it ended (done), when it failed (error), and when the console
// must restart (restart). The app says what it is doing; this module picks the
// pattern (util/led_pattern), puts it on, renews it, and takes it off when the
// work is over, the setting is off, or the app closes.
//
//     led_set_enabled(true);        // the setting; off by default until the console test
//     led_work_begin();             // a pulse
//     …
//     led_work_end(ok);             // two flashes, or three blinks until led_ack()
//     led_tick();                   // from the app's loop, about every second
//     led_shutdown();               // when the app closes (the restart light stays)
//
// Every failure (no controller, service refused) is silent for the user and
// told in the journal. Plain C, no allocation, one thread (the app's loop).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "util/led_pattern.h"

#ifdef __cplusplus
extern "C" {
#endif

// Journal: `on` says whether a level is wanted (so a line is not formatted for
// nothing), `write` takes the line (level E/W/I/D/V, module "led").
typedef bool (*LedLogOn)(char level);
typedef void (*LedLogWrite)(char level, const char *text);
void led_set_logger(LedLogOn on, LedLogWrite write);

// The setting. Turning it off takes the light off at once.
void led_set_enabled(bool enabled);
bool led_enabled(void);

// A long task starts / ends (they nest: the pulse stops with the last one).
// `ok` false makes the error blinks, kept until led_ack().
void led_work_begin(void);
void led_work_end(bool ok);
void led_ack(void);                     // the user saw the error
void led_set_restart(bool needed);      // the console must restart: steady light

// A single flash of the end pattern, to show what the setting does.
void led_preview(void);

// The state the app is in now, and what the light does about it.
LedState led_state(void);
void led_tick(void);
void led_shutdown(void);

#ifdef __cplusplus
}
#endif
