// server_card — how a server is shown, the same everywhere: its logo (or its
// name's first letter), its name and who provides it, as a screen's head or as
// a large card; and the pieces its screens share (sign-in, server, account,
// messages): a line to press, how something ended, a time in words. A name and
// a logo are what the server says of itself: they never stand for a check, the
// key does.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <aurore.hpp>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "util/server_space.hpp"

namespace server_card
{
// How often a screen that says the access is suspended asks again.
constexpr long SUSPENDED_LOOK_MS = 60000;


aurore::Label* add_label(aurore::Box* box, const std::string& text, float size, const char* color, float top = 0);

// `inside` centred in a square of `side` px.
aurore::Box* badge(aurore::View* inside, float side, float radius, const char* background);

// The logo in a rounded square of `side` px. The bytes are checked again
// (server_space::logo_ok), decoded at once and not kept; one that is not taken
// leaves the first letter of `name`.
aurore::Box* logo(const std::vector<uint8_t>& file, const std::string& name, float side);

// Fills `box` (a row at the top of a screen) with `mark`, the name, and
// `line` under it.
void fill_head(aurore::Box* box, aurore::View* mark, const std::string& name, const std::string& line);
// The logo, the name, "address · provided by …".
void fill_head(aurore::Box* box, const server_space::Server& server);
std::string provided_by(const server_space::Server& server);   // that line; may be empty

// "Not encrypted", in amber: beside a server reached in plain HTTP, wherever it is shown.
aurore::Box* clear_pill();

// The server on a card of its own: the logo large, "Provided by", its text,
// and whether its key was checked.
aurore::Box* card(const server_space::Server& server);

// A line to press, on a card: an icon (nullptr: none), a title, a text under
// it (may be empty). `act` runs once the press is over, since the line may go
// with what it does, and only while `alive` holds.
struct Action
{
    const char*           icon = nullptr;
    std::string           title;
    std::string           text;
    std::function<void()> run;
    bool                  danger = false;
};
aurore::Box* action(const Action& what, const std::shared_ptr<bool>& alive);

// A line of a list card: an icon, a title and what it is worth at the end, both
// cut when a server's words are too long. `value_max` px at most for the value.
void line(aurore::Box* card, const char* icon, const std::string& title, const std::string& value, float value_max);

// How something ended, or that it goes on: a card with an icon, a title, a
// text and a reason in small (a server's words or a system's, cleaned here).
struct Outcome
{
    const char* icon = "refresh";
    const char* ink = "cadran/teal";
    const char* ground = "cadran/teal_soft";
    std::string title;
    std::string text;
    std::string detail;
    // A suspension's: the words of who suspended, their lines kept, and until when.
    std::string reason{};
    std::string until{};
};
// The caller may add labels (add_centred) to the box it returns.
aurore::Box* outcome(const Outcome& how, float min_height = 316);
void         add_centred(aurore::Box* card, const std::string& text, float size, const char* color, float top);
// The same for an answer that is not OK: no answer, signed out, not allowed…
// `suspended`: what a SUSPENDED answer says of the suspension, empty from a server of before.
Outcome outcome_of(server_space::Got got, const std::string& server, const std::string& detail, const suspension::Notice& suspended = {});
// "Living room shelf is in maintenance", then until when and why (`detail`,
// lantern_kit::maintenance::words) when it said so.
std::string in_maintenance(const std::string& server, const std::string& detail);
// A dialog's reason for an answer that is not OK: no answer, in maintenance, else `detail`.
std::string reason_of(server_space::Got got, const std::string& server, const std::string& detail);

// "Now", "5 min ago", "3 h ago", "Yesterday, 19:05", "Fri, Dec 4, 19:05"; ""
// for 0. The console's clock and time zone.
std::string ago(int64_t posix);
// The same for a message: its time of day rather than how long ago.
std::string clock(int64_t posix);
// Its day alone, as every date on a screen is written; "" for 0.
std::string date(int64_t posix);
// "October 2026", worded by "account/since".
std::string since(int64_t posix);
// "Until 5 Jan. 14:00", on the console's clock; "" for 0.
std::string suspended_until(int64_t posix);

}   // namespace server_card
