// sharing_flow — what an app tells a Lantern server of its console, over the
// shared screens (activity/sharing_ask_activity, sharing_choices_activity) and
// lantern_kit/sharing: the one question, the setting, and the document of the
// day. The app says which sections it can read and fills them; the consent,
// its memory and the protocol are here, the same for every app.
//
// For an app linked with the Lantern SDK (README, "Using it").
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <functional>
#include <string>

#include "lantern_kit/servers.hpp"
#include "util/server_space.hpp"
#include "util/sharing.hpp"

namespace aurore
{
class Activity;
}
namespace lantern
{
struct Telemetry;
struct MeasuredDownload;
}
namespace lantern_kit
{
enum class SharingSent : int;
}

namespace sharing_flow
{

struct App
{
    std::string homebrew;   // its id on every server, never changed: "dev.boreale.playguard"
    // The sections it reads (sharing::Item::SYSTEM to PLAY), Item::TRANSFERS
    // when it calls measured(), and Item::SEEN when it shows the messages:
    // nothing else is asked for.
    sharing::Items reads{};
    // Asked before anything is shared, on the UI thread: a parent's code. Never
    // to refuse nor to stop. Unset: yes.
    std::function<bool()> allowed;
    // Whether what `fill` writes is read by now; false: nothing is sent, the
    // next send_if_due() is asked again. Any thread, at once. Unset: yes.
    std::function<bool()> ready;
    // Writes the sections it reads in a document, those it could; leaves one it
    // could not read absent. Blocking, off the UI thread. What the person did
    // not agree to is left out after it. TRANSFERS is written by the kit.
    std::function<void(lantern::Telemetry*)> fill;
    // The person agreed to or refused what `server` requires, from whichever
    // screen led there: what waited for it may go on. UI thread.
    std::function<void(const lantern_kit::Server& server)> answered;
};

// The app, said once at start-up, before any server is called: what signing in
// needs to ask before a code what a server requires (lantern_sign_in_flow), and
// the servers this app stays away from are read again. app(): null before.
void set_app(App app);
const App* app();

// What the person accepted before a code (lantern_sign_in_flow, on the UI
// thread): agreed to with the server by the next ask() for it, without asking
// the same again.
void agreed_before(const std::string& uid, const sharing::State& shown, sharing::Items yes);

// "This server now asks…": for a server that requires more than the person
// agreed to, what it requires on the shared screen, with the day it starts to
// count or that this app is held already. Agreeing brings the access back;
// refusing, the app no longer calls this server. ask() and ask_at_start() show
// it by themselves; an app calls it when a server answers that it holds it
// (lantern_kit::agreement_required). `done` in any case, on the UI thread.
void held(const lantern_kit::Server& server, App app, std::function<void()> done = nullptr);

// held() as the shared screens take it (their Service's `agreement`), for a
// server that answers server_space::owes(); unset before set_app().
server_space::Agreement agreement_of(const lantern_kit::Server& server);

// The question, when there is something new to ask: nothing otherwise, nor
// once it was shown twice without an answer. `done` in any case, on the UI
// thread. To call after a sign-in.
void ask(const lantern_kit::Server& server, App app, std::function<void()> done = nullptr);
// What was turned off here (no PIN is asked for it), said by the bell, one
// entry per server; it goes when all is on again. ask_at_start() and every
// change call it. UI thread.
void tell_stopped();
// The same when the app starts, over its `main` screen, in the turn of the
// screens of their own at start-up (ui::claim_start_screen).
void ask_at_start(const lantern_kit::Server& server, App app, aurore::Activity* main);

// The setting. `server` is in servers.json, signed in to.
void open(const lantern_kit::Server& server, App app);
// What is on and what the server asks, requires and holds this app to
// (lantern_kit::Sharing::load), as the screens read it. Blocking, off the UI thread.
sharing::State read(const lantern_kit::Server& server, const App& app);

// Whether to name it in a menu: the server asks for something, or an access too
// old to tell. Blocking, off the UI thread; NONE without an answer.
sharing::Offer offer(const lantern_kit::Server& server, const App& app);

// A download that ended, as the app measured it: its bytes from this server and
// the mirrors it names, never from another console; how long it lasted without
// the pauses, the console's sleep and the waits the server asked for. Kept only
// for a person who agreed to share it, else nothing is written. Its week is set
// here. A small file, any thread.
void measured(const lantern_kit::Server& server, const App& app, const lantern::MeasuredDownload& download);

// The document of the day: sent when the person agreed to something, once a
// day and after a change. Also tells what was stopped while the server was
// away. Blocking, off the UI thread.
lantern_kit::SharingSent send_if_due(const lantern_kit::Server& server, const App& app);

}   // namespace sharing_flow
