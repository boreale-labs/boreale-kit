// servers_flow — the Lantern servers, one screen for every Boréale app
// (activity/servers_activity, activity/server_page_activity): the list with
// each one's state, adding one, and a page a server to sign in, rename it,
// change its addresses, its place, what is shared with it, or remove it. The
// servers are every app's (lantern_kit/shared_servers).
//
// The kit knows nothing of what an app does with a server: the app gives its
// own lines for a server's page (its catalogue, its backups, its messages…)
// and is told what changed (App).
//
// For an app linked with the Lantern SDK (README, "Using it"). UI thread only.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <functional>
#include <optional>
#include <string>

#include "action/app_backup_flow.hpp"
#include "lantern_kit/servers.hpp"
#include "util/server_list.hpp"
#include "util/settings_lines.hpp"

namespace servers_flow
{

struct App
{
    // What this app has of one server, as lines of its page: read once as the
    // page opens, shown while they apply. Unset: the app has nothing of its own.
    std::function<settings_lines::Lines(const lantern_kit::Server&)> offers;
    // A line of its own under a server on the list ("2 new messages"); "" for none.
    std::function<std::string(const lantern_kit::Server&)> note;

    // An app that talks to one server at a time: its id, and what makes another
    // one that. Unset: the app uses them all.
    std::function<std::string()>                    in_use;
    std::function<void(const lantern_kit::Server&)> use;

    // Asked before a server is added, signed in to, used, changed (name,
    // address, connection, place) or removed, from every screen of the kit,
    // companion_flow's included: a parent's code, which says itself why not.
    // Unset: yes.
    std::function<bool()> allowed;
    // Something still reads with a server's access: the one a new sign-in takes
    // the place of is left there (lantern_sign_in_flow::start). Unset: no.
    std::function<bool()> busy;

    // Signed in to, on the sign-in screen: what the app keeps of it is stale.
    std::function<void(const lantern_kit::Server&)> signed_in;
    // Off the list, signed out: the app forgets what it kept of it.
    std::function<void(const lantern_kit::Server&)> removed;
    // servers.json changed, or what is read of a server did.
    std::function<void()> changed;

    // The "Services" of a server's page (SPEC.md § 5.12): one line each, on or
    // off, proposed or required, opening what turns it on and off. None of the
    // three set: no such section, the app keeps lines of its own. What shared
    // lantern_kit::set_up() says the app has is shown with it.
    struct Services
    {
        // Its backups (lantern_kit::Setup::services has BACKUPS). Unset: no line.
        std::function<app_backup_flow::App(const lantern_kit::Server&)> backups;
        // Its saves (SAVES): what manages them, once they are on. Unset: the line
        // turns them on and off alone.
        std::function<void(const lantern_kit::Server&)> saves;
        // It shows the messages: the conversation of a server whose messages the
        // app reads (server_messages_flow), else its settings.
        bool messages = false;
        // The person turns one of the switches (lantern_kit::Setup::extras) off
        // or on again. The app calls `apply` once it may be kept: at once, or,
        // for games left for this console, after telling the server that it
        // accepts none (§ 23.1); not calling it leaves the switch as it was.
        // Unset: kept at once.
        std::function<void(const lantern_kit::Server&, services::Extra, bool on, std::function<void()> apply)> switching;
        // The section is shown for any of these, and for any switch.
        bool any() const { return backups || saves || messages; }
    };
    Services services;

    // The app honours lantern_kit::may_help(): "Also download elsewhere" is offered.
    bool elsewhere = false;
};

// Once at start-up, after lantern_sign_in_flow::share_servers().
void        set_app(App app);
const App&  app();

// Whether the app's `allowed` lets a server be added or changed now; true when
// it has none. Asked by every flow of the kit that does one of the two, as the
// person says so, never before.
bool allowed();

// The list.
void open();
// One server's page; nothing when there is no such server.
void open_server(const std::string& id);
// The line that opens the list, for an app's Connections or menu: the names,
// or what waits for the person, in amber.
settings_lines::Line line();

// The keyboard or the network, then the sign-in screen. `done` with the id of
// the server added (signed in or not), not called when none was.
void add_found(std::function<void(const std::string& id)> done = nullptr);
void add_typed(std::function<void(const std::string& id)> done = nullptr);

// Then what to share with it and the servers it names are asked.
void sign_in(const lantern_kit::Server& server, std::function<void(bool signed_in)> done = nullptr);
// Confirmed first; signed out, then off the list of every app.
void remove(const lantern_kit::Server& server, std::function<void()> confirmed = nullptr);

// What was last read of a server (nothing is asked: look()).
server_list::Seen  seen(const lantern_kit::Server& server);
server_list::State state(const lantern_kit::Server& server);
// Asks, in the background, those not asked yet and those whose answer is old
// (server_list::stale); `changed` of listen() once one answered.
void look();
// Asked again at the next look(): "" for all of them.
void forget_seen(const std::string& id = "");
// Asked again at the next look(), what was last read being shown meanwhile.
void ask_again(const std::string& id);
int  listen(std::function<void()> changed);
void unlisten(int id);

// servers.json as it is now, changed by `how` and written; false when nothing
// was, which is said if it had to be.
bool change(const std::function<bool(std::vector<lantern_kit::Server>&)>& how);

}   // namespace servers_flow
