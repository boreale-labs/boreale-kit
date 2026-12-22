// outgoing — the one way out for a text that leaves the console: the
// diagnostic report (saved, sent online or shown as QR codes) with the files
// attached to it, a journal shared or exported, a list sent. clean() takes
// out what privacy::hide() knows, with the values of this console it finds in
// link.conf (the broker's address, the console id), then what the app adds.
// The kit's flows call it themselves; an app that sends a text its own way
// calls it too.
// Plain C++ (no Aurore): host-tested (tests/outgoing).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <functional>
#include <string>
#include <vector>

#include "util/log_upload.hpp"
#include "util/privacy.hpp"

namespace outgoing
{

std::string clean(const std::string& text);

// The same on the content of each part, the values looked up once.
void clean(std::vector<log_upload::Part>& parts);

// What the app knows that the kit does not: values to replace by a mark (its
// servers' addresses, a name the user typed), and rules of its own, each given
// a whole text after the common rules and returning it cleaned. Added once at
// start-up, before any screen opens; called for each text sent, from the UI
// thread or a worker, so they lock what they read.
// No common word as a value (a user name such as "mqtt"): the marks in the
// place of every such word would tell it.
void add_words(std::function<std::vector<privacy::Word>()> words);
void add_rule(std::function<std::string(const std::string& text)> rule);

}   // namespace outgoing
