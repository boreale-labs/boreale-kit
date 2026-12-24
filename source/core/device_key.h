// device_key — a 16-byte key of this console's own, the same at every
// start, that another console cannot derive: what util/secret_box seals
// secrets with. On the Switch, spl derives it from the console's
// device-unique key (a fixed source, GenerateAesKek with the device-unique
// option, then GenerateAesKey); on a PC (sim/sim_device_key.cpp) it is a
// random key kept in the data folder.
//
// The key is the app's own: its name (APP_NAME) is in the sources it is made
// from, so another app of the same console has another key. What the Boréale
// apps share is sealed with device_key_of(BOREALE_KEY), the same in all.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once
#include "nx_types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define BOREALE_KEY "Boreale"

Result device_key(u8 out[16]);   // the app's own: device_key_of(APP_NAME)
// The key of that name (its first 8 characters at least tell it apart).
Result device_key_of(const char* name, u8 out[16]);

#ifdef __cplusplus
}
#endif
