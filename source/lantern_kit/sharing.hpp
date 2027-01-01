// sharing — what this app tells a Lantern server of its console and of the
// person (telemetry, SPEC.md § 5.10; the messages seen, § 5.9): what the
// server asks for, what the person said yes to, and the document of the day.
//
// What the protocol asks of a client is held here, so that no screen can
// forget it: nothing leaves before a yes, not even a refusal; a yes is for one
// server, this app and what the screen said (how long a history is kept, how
// many accounts a list needs); what was refused is not asked again; what is
// stopped is told to the server before anything else is sent, as soon as it
// can be; and signing out forgets the yes.
//
// How fast the downloads went is measured by the app and kept here, for a
// server whose user agreed to share it and from then on: no game, no day, the
// four weeks that are sent, gone with the yes.
//
// Kept in sharing.json of the app's data folder, by the server's uid. schema
// 1: with a newer file nothing is asked nor sent, and it is never written
// over; what this build does not know is kept. The console's id on a server
// is random, one for each account, and shared by the Boréale apps of this
// console (a server then counts it once), in
// sd:/config/boreale/console_ids.json, schema 1 too.
//
// Every call blocks, off the UI thread, except forget(), erased(),
// may_show(), shown() and measured(): a small file each.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <chrono>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>

#include <lantern/lantern.hpp>

#include "lantern_kit/servers.hpp"
#include "lantern_kit/sign_in_attempt.hpp"
#include "util/sharing.hpp"

namespace lantern_kit
{

constexpr int SHARING_SCHEMA = 1;
constexpr int CONSOLE_IDS_SCHEMA = 1;

enum class SharingSent : int
{
    OK,
    NOTHING,   // nothing may leave, or nothing is due
    STOPPED,   // the person stopped it all elsewhere: nothing leaves any more
    FAILED,
};
const char* name(SharingSent sent);

class Sharing
{
  public:
    // `homebrew`: the app's id on every server. `reads`: the sections it can
    // read, and Item::SEEN when it says which messages were seen: the rest is
    // never asked for. `today`: the console's own date, whose weeks are sent.
    using Today = std::function<std::chrono::year_month_day()>;
    Sharing(Server server, std::string homebrew, sharing::Items reads, std::function<SignInWorld()> make_world, Today today)
        : server_(std::move(server)), homebrew_(std::move(homebrew)), reads_(reads), make_world_(std::move(make_world)), today_(std::move(today))
    {
    }

    // Offline too: what is on, to stop it.
    sharing::State load();

    // What the person accepted of `shown.ask`, the rest being refused. What
    // they had said yes to before stands: a longer history refused leaves the
    // one they had.
    sharing::Reply answer(const sharing::State& shown, sharing::Items yes);
    // What is to be on of `shown.offered` and `shown.on`: the rest is stopped,
    // and erased from the server.
    sharing::Reply change(const sharing::State& shown, sharing::Items yes);

    // Whether a document is to be sent: once a day, and after a change.
    bool due(int64_t now) const;
    // Sends it when due. `fill` writes the sections it can read; those the
    // person did not agree to are left out here.
    SharingSent send(const std::string& app_name, const std::string& app_version, const std::function<void(lantern::Telemetry*)>& fill);

    // A download from this server, or from a mirror it names, that ended: kept
    // to be sent with the others when it is long enough to count and the person
    // agreed to Item::TRANSFERS. Its week is set here. Whether it was kept.
    bool measured(lantern::MeasuredDownload download);

    // Tells lantern_kit::stay_away() of the servers whose requirements the
    // person refused, as kept in sharing.json: once at start-up. How many.
    static size_t restore_away();

    // What the person turned off here for the server of this uid, and has not
    // turned on again.
    static sharing::Items stopped(const std::string& uid);

    // Whether this question may still be shown by itself, and that it was.
    bool may_show(const std::string& print) const;
    void shown(const std::string& print);

    // The person signed out of the server of this uid, or signed in to it
    // again: the server erased what it had, and the yes goes with it. What it
    // could not be told is kept, for the next time it answers. Whether the
    // server may still hold something of this console.
    static bool forget(const std::string& uid);
    // It heard of the sign-out: nothing is left to tell it.
    static void erased(const std::string& uid);

  private:
    // `told`: what the screen named; of it, what starts; and what is cut.
    sharing::Reply apply(const sharing::State& shown, sharing::Items told, sharing::Items start, sharing::Items cut);

    Server                       server_;
    std::string                  homebrew_;
    sharing::Items               reads_;
    std::function<SignInWorld()> make_world_;
    Today                        today_;
};

std::string sharing_file();
std::string console_ids_file();

}   // namespace lantern_kit
