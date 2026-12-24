// A console for the suites on what the Boréale apps share: core/device_key.h
// as the Switch answers it, one key for each name asked, so that a secret one
// app sealed with its own key does not open in another. (The simulator's,
// sim/sim_device_key.cpp, is one key whatever the name.)
//   fake_console::app = "Elder";      the app that device_key() stands for;
//   fake_console::id  = 2;            another console;
//   fake_console::no_key = true;      spl refuses.
#ifndef BOREALE_KIT_TESTS_FAKE_DEVICE_KEY_HPP
#define BOREALE_KIT_TESTS_FAKE_DEVICE_KEY_HPP

#include <algorithm>
#include <span>
#include <string>
#include <string_view>

#include "app_id.h"
#include "core/device_key.h"
#include "util/sha256.hpp"

namespace fake_console
{
inline std::string app    = APP_NAME;
inline int         id     = 1;
inline bool        no_key = false;
}   // namespace fake_console

extern "C" Result device_key_of(const char* name, u8 out[16])
{
    if (fake_console::no_key) return 1;
    const uint8_t console = (uint8_t)fake_console::id;
    const auto    key     = hmac_sha256(std::span(&console, 1), std::string_view(name));
    std::copy_n(key.begin(), 16, out);
    return 0;
}

extern "C" Result device_key(u8 out[16]) { return device_key_of(fake_console::app.c_str(), out); }

#endif
