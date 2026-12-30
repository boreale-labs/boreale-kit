// ServerAccountActivity — "My account" on a server, the same screen in every app:
// who the person is there, their devices and what was done from them lately,
// their messages, where the account is managed (a QR code: nothing is changed
// on the console), and signing out. It says when it is loading, when there is
// no answer, and when the server closed the session, with what to do next.
//
// The app gives a Service; the data is plain (util/server_space.hpp) and
// nothing of the protocol is known here. The calls that may block run off the
// UI thread.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <aurore.hpp>
#include <functional>
#include <string>

#include <aurore/cadran/ui/guarded.hpp>

#include "util/server_space.hpp"

class ServerAccountActivity : public aurore::Activity
{
  public:
    CONTENT_FROM_XML_RES("activity/server_account.xml");

    // How signing out ended. The console forgets its access in the first two.
    enum class SignedOut
    {
        EVERYWHERE,   // the server withdrew the access as well
        LATER,        // the same, for its maintenance: told once it is over (lantern_kit/leaving)
        HERE_ONLY,    // the server did not answer, or is too old to be told
        FAILED,       // the access could not be removed from the SD card
    };
    struct SignOutReply
    {
        SignedOut   how = SignedOut::FAILED;
        std::string detail{};
        bool        shared = false;   // HERE_ONLY: the server may still hold what this console shared
    };

    struct Service
    {
        server_space::Server server;
        // Blocking, off the UI thread.
        std::function<server_space::AccountReply()> load;
        std::function<SignOutReply()>               sign_out;
        // Blocking too: the server forgets the activity; false, with why.
        // Unset: no such line.
        std::function<bool(std::string* why)> clear_activity;
        // Everything the app holds of this server read again, and what is due
        // sent (server_sync_flow::of): called on the UI thread, `done` on it
        // too, false when a part did not get through. Unset: the button only
        // reads the account again, and is called "Refresh".
        std::function<void(std::function<void(bool ok)> done)> sync;
        // The server's uid: when it was last synchronised is kept by it
        // (util/synced). Empty: not kept.
        std::string uid;
        // Opens the messages. Unset: the server has none.
        std::function<void()> open_messages;
        // Opens the sign-in screen, once this one has closed. Unset: not offered.
        std::function<void()> sign_in_again;
        // Shows what the server requires, when load() says it waits for the
        // agreement (server_space::owes): sharing_flow::agreement_of. Unset:
        // the card says it, without a way from here.
        server_space::Agreement agreement;
        // Once the screen has closed after a sign-out.
        std::function<void()> signed_out;
    };

    explicit ServerAccountActivity(Service s);
    void onContentAvailable() override;
    void onResume() override;

  private:
    void load(bool quiet = false);
    void watch();
    void fill();
    void fill_account();
    void fill_side();
    void add_devices();
    void add_activity();
    void ask_sign_out();
    void sign_out();
    void ask_clear();
    void sign_in_again();
    void synchronise();
    void synced_now(const server_space::AccountReply& answer);   // the read that ends a synchronisation
    void agree();   // the screen of what the server requires, then read again
    void add_action(const char* icon, const std::string& title, const std::string& text, std::function<void()> run, bool danger = false);

    Service                    service;
    server_space::Lead         lead;
    server_space::AccountReply reply;
    bool                       loaded = false;    // `reply` is an answer
    bool                       loading = false;
    bool                       leaving = false;   // signing out
    bool                       stale = false;     // the messages were opened: read the account again after
    bool                       syncing = false;   // asked for, until the account is read again
    bool                       sync_done = false; // the app's part ended: the read under way ends it
    bool                       sync_ok = true;
    std::string                updated;           // when last synchronised or refreshed; "" never
    ui::Alive                  alive = ui::make_alive();

    AURORE_BIND(aurore::Box, head, "ac_head");
    AURORE_BIND(aurore::Box, main, "ac_main");
    AURORE_BIND(aurore::Box, side, "ac_side");
};
