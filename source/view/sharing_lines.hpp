// sharing_lines — how each thing a server may be told is worded and drawn, the
// same where it is asked (activity/sharing_ask_activity) and where it is
// chosen (activity/sharing_choices_activity): what SPEC.md § 5.10 wants said
// before a yes is in these texts.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <aurore.hpp>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "util/sharing.hpp"

namespace sharing_lines
{

const char* icon(sharing::Item item);
std::string title(sharing::Item item);
std::string titles(sharing::Items items);   // "The games · The time played"
// `agreed`: as it was agreed to when it is on, rather than as the server asks now.
std::string text(sharing::Item item, const sharing::State& state, bool agreed);
// What it was before, when it is asked again because it changed; else "".
std::string before(sharing::Item item, const sharing::State& state);

// A line to read, in a card: A or a tap runs `act`.
aurore::Box* told(const char* icon, const std::string& title, const std::string& text, const std::string& before,
                  std::function<void()> act, const std::shared_ptr<bool>& alive);
// A line that cannot be turned off here, with why under its text: what a server
// requires before its code. A or a tap runs `act`.
aurore::Box* locked(const char* icon, const std::string& title, const std::string& text, const std::string& why,
                    std::function<void()> act, const std::shared_ptr<bool>& alive);
// What a line says of the server's wish for it: "Required by this server", "Proposed by this server", or "".
std::string wish(sharing::Wish wish);
// A line to turn on or off, for a card of the lists.
aurore::BooleanCell* choice(const char* icon, const std::string& title, const std::string& text, bool on, std::function<void(bool)> set);

// How fast the downloads went, as the server is told: a dialog.
void show_speeds(const std::vector<sharing::Speeds>& speeds, const std::string& server);

}   // namespace sharing_lines
