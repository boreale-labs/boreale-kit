// support_flow — at start-up, once the main screen is up with nothing in
// front of it (firmware screen, first steps, relock questions …): "What's
// new" once after an update, else the monthly "Support the app" reminder,
// unless it was turned off (Preferences › Notifications). util/support.hpp
// decides; this shows.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <aurore.hpp>

namespace support_flow
{

void at_start(aurore::Activity* main);

// For an app that opens "What's new" itself, among the screens of a start
// (action/start_path): whether it is due, and then handled, as at_start()
// would, the bell told too. After ui::claim_start_screen.
bool take_whats_new();

}   // namespace support_flow
