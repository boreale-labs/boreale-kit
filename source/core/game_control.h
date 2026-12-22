// game_control — what the console says of an installed game: its name, in the
// console's language, the version it shows and its icon (a JPEG), from ns'
// control data (its cache first, as the HOME menu reads it, then the
// storage), and the room it takes. Blocking, off the UI thread: the storage
// takes about a quarter of a second a game.
//
// On the Switch this is game_control.c, through nacp.h; the desktop build of
// an app that asks for a game answers with its simulated ones. What an app
// does to a game (deleting it) stays in the app, with its own checks.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <string.h>

#include "nx_types.h"

#ifdef __cplusplus
extern "C" {
#endif

// The icon's largest size (NsApplicationControlData's).
#define CORE_GAME_ICON_MAX 0x20000
// Room for any name, its '\0' counted (a title entry's is 0x200).
#define CORE_GAME_NAME_MAX 0x201

// `app_id`'s name into `name` (empty when it has none), the version it
// shows ("1.2.0", the control data's DisplayVersion: an update's once
// installed) into `version`, and its icon into `icon` (CORE_GAME_ICON_MAX
// bytes; *icon_size 0 when it has none). Any of the three may be NULL, for
// what the caller does not need. False when the console has no control data
// for it, everything asked then empty.
bool core_game_control(u64 app_id, char *name, size_t name_size, char *version, size_t version_size, void *icon,
                       size_t *icon_size);

// The console language as the Boréale homebrews' shared cache keeps it
// (boreale-link's bl_cache): SetLanguage + 1, 0 when it cannot be read.
u8 core_game_language(void);

// The bytes `app_id` takes on the console, its base game, update and
// add-ons on every storage together (ns' CalculateApplicationOccupiedSize).
// False when the console does not say.
bool core_game_size(u64 app_id, u64 *bytes);

// The sum in an NsApplicationOccupiedSize: four entries of 0x20 bytes, one
// per storage, each its id (a byte, 0: no storage, whatever follows), then
// the base game's, the update's and the add-ons' sizes (s64 each, at 8; a
// negative one is not a size).
#define CORE_GAME_OCCUPIED_SIZE 0x80
static inline u64 core_game_occupied_sum(const u8 raw[CORE_GAME_OCCUPIED_SIZE])
{
    u64 total = 0;
    for (int i = 0; i < 4; i++) {
        const u8 *entry = raw + i * 0x20;
        if (entry[0] == 0) continue;
        for (int k = 1; k <= 3; k++) {
            int64_t size;
            memcpy(&size, entry + k * 8, sizeof(size));
            if (size > 0) total += (u64)size;
        }
    }
    return total;
}

#ifdef __cplusplus
}
#endif
