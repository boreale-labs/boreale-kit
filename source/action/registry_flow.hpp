// registry_flow — the app in the Boréale homebrews' registry
// (sd:/config/boreale/apps/<app>.conf, action/shared_bell_logic), and what has
// to follow it at start: link.conf's password, sealed for this console or in
// clear (action/link_seal_flow) by what every entry says.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <string>

namespace registry_flow
{

// The app's entry: `version` as the registry takes it (app::build(BL_APP_VERSION_MAX)
// in an app that has it), where its .nro is, `publish` as in
// shared_bell_logic::app_text (1, 0, or -1 to keep what the entry says), and
// that it opens a sealed link.conf. Written off the UI thread, only when it
// changed; a file that is there but cannot be read is left as it is. Again
// after a change of `publish`. UI thread.
void write(const std::string& version, int publish);

// Once at start, when the card may be written: write(), waits for the entry to
// be on the card, then link_seal_flow::settle(), which goes by it. UI thread.
void start(const std::string& version, int publish);

}   // namespace registry_flow
