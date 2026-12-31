// server_messages_flow — the messages of the Lantern servers this console is
// signed in to: read as the app opens and every few minutes, told of by
// message_flow (a poster, a banner on the main screen, a toast) and by the
// bell, one line per server, and their conversation. The same in every app:
// it says which servers, what its buttons open and when nothing may come over
// its screen.
//
// Nothing of them ever comes over anything but the main screen: no code being
// typed, no dialog, no game. What is held back shows once that screen is free.
//
// For an app linked with the Lantern SDK (README, "Using it"). UI thread only,
// but for App::servers.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <functional>
#include <string>
#include <vector>

#include "lantern_kit/servers.hpp"
#include "util/rich_message.hpp"
#include "util/server_space.hpp"

namespace server_messages_flow
{

// The bell's entries, by the server's id, for the app's notice table: its
// messages to read, and that signing in again would give them.
constexpr const char* NOTICE = "messages.";
constexpr const char* NOTICE_AGAIN = "messages_again.";

struct App
{
    // Those of servers.json as they are now, signed in to, one that waits for an
    // agreement or whose terms were refused included: the screens read them here,
    // say so and lead to the agreement. Any thread.
    std::function<std::vector<lantern_kit::Server>()> servers;
    // What the app read of one (its logo). Unset: its name and address.
    std::function<server_space::Server(const lantern_kit::Server& server)> known;
    // The name of the game `about` when it is a title id the app knows, for the
    // messages that speak of one. Unset: left as it is.
    std::function<std::string(const lantern_kit::Server& server, const std::string& about)> name_of;
    // message_view::Host's, for the messages of `server`.
    std::function<bool(const lantern_kit::Server& server, const rich_message::Button& button)> can;
    std::function<void(const lantern_kit::Server& server, const rich_message::Button& button)> press;
    // What this console shares with `server`, to see or to stop: on a message
    // chosen for this console from it. Unset: the message only says so.
    std::function<void(const lantern_kit::Server& server)> stop_targeting;
    // Runs `then` once the PIN that protects the app was given: before the
    // conversation, its settings and a button. Unset: no PIN.
    std::function<void(std::function<void()> then)> guard;
    // The main screen is on top: whether a message may come over it now (not
    // over an install, nor a tab of the parental controls). Unset: yes.
    std::function<bool()> may_show;
    // The app's way to sign in again, with what it keeps of that server;
    // `done` once it did. Unset: the conversation does not offer it.
    std::function<void(const lantern_kit::Server& server, std::function<void()> done)> sign_in_again;
    // Whether the bell says that signing in again would give the messages:
    // false for an app that says it along with other rights.
    bool tell_again = true;
};

// The main screen's last start-up step, once: the first look, the only one a
// poster may come of.
void start(App app);
// The main screen's minute, and each time it is back on top: a look when one
// is due, and what was held back.
void tick();

// Whether to name the messages of `server` in a menu: it has some, for this
// console or once it signs in again. False until it answered.
bool shown(const lantern_kit::Server& server);
bool again(const lantern_kit::Server& server);
int  unread(const lantern_kit::Server& server);   // as the settings count them on the bell
// Reads those of `server` if nothing was read yet; `changed` once it was.
void look(const lantern_kit::Server& server, std::function<void()> changed);
// Reads them again now, whatever was read before; `done` once answered, at
// once when there is nothing to ask.
void refresh(const lantern_kit::Server& server, std::function<void()> done);
// Its settings on this console: whether it tells of its messages, how and when.
void settings(const lantern_kit::Server& server);
// The conversation. `changed`: after signing in again there.
void open(const lantern_kit::Server& server, std::function<void()> changed = nullptr);

// Signed in to `server` again, or out of it, or it is no longer the app's: all
// of it is read afresh, and what was seen and not said is erased.
void forget(const lantern_kit::Server& server);

}   // namespace server_messages_flow
