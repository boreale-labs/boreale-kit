// AppBackupsActivity — the app's own backups on a server, encrypted on this
// console, the same screen in every app: how they stand, back up now, the
// list (restore one, erase one), the recovery phrase, and stopping. The first
// backup asks for the person's yes, naming the server, and shows the phrase of
// a key just made; a console that signed in before the right existed is told
// to sign in again, and why.
//
// The app gives a Service (action/app_backup_flow does it over Lantern);
// nothing of the protocol is known here. What may block runs off the UI
// thread.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <aurore.hpp>
#include <functional>
#include <string>

#include <aurore/cadran/ui/guarded.hpp>

#include "activity/recovery_phrase_activity.hpp"
#include "util/app_backup.hpp"
#include "util/server_space.hpp"

class AppBackupsActivity : public aurore::Activity
{
  public:
    CONTENT_FROM_XML_RES("activity/app_backups.xml");

    struct Service
    {
        server_space::Server server;
        // What a backup holds, in the person's language, a short list in the middle of a
        // sentence: "play history, limits, settings".
        std::string what;

        // Blocking, off the UI thread; `why` for a person or a report, never a
        // secret.
        std::function<app_backup::State()>                                     load;
        std::function<app_backup::Sent(std::string* why)>                      send;   // makes it too; after UNREACHABLE, the same again
        std::function<app_backup::Opened(const std::string& id, std::string* why)> restore;
        std::function<server_space::Got(const std::string& id, std::string* why)>  erase;
        std::function<server_space::Got(bool erase, std::string* why)>             stop;

        // On the UI thread: a small file each.
        std::function<bool(std::string* why)> agree;
        std::function<bool(std::string* why)> make_key;
        std::function<std::string()>          phrase;
        std::function<bool(std::string* why)> checked;
        std::function<recovery_phrase::Answer(const std::string& phrase, const std::string& key_id, std::string* why)> take_phrase;

        // Opens the sign-in screen, once this one has closed. Unset: not offered.
        std::function<void()> sign_in_again;
        // Shows what the server requires, when a call says it waits for the
        // agreement (server_space::owes, Sent::TERMS, Opened::TERMS): then what
        // was asked is done again. Unset: said, without a way from here.
        server_space::Agreement agreement;
        // A backup was put back: the app reads its files again.
        std::function<void()> restored;
    };

    explicit AppBackupsActivity(Service s);
    void onContentAvailable() override;

  private:
    void load(bool quiet = false);
    void watch();
    void fill();
    void fill_main();
    void fill_side();
    void add_entries();
    void add_action(const char* icon, const std::string& title, const std::string& text, std::function<void()> run, bool danger = false);
    void busy(const char* text);   // a card in place of the list, "" for none
    void back_up();
    void after_key();
    void write_down();
    void enter(const std::string& key_id, std::function<void()> then, std::function<void()> lost = nullptr);
    void send();
    void open_entry(const app_backup::Entry& entry);
    void restore(const app_backup::Entry& entry);
    void ask_restore(const app_backup::Entry& entry);
    void erase(const app_backup::Entry& entry);
    void show_phrase();
    // The screen of what the server requires, `then` once answered.
    void agree(std::function<void()> then);
    // What was asked failed for the agreement: its screen, then `retry`, and
    // true; else false, the caller says the error. One screen until a read
    // that waits for none.
    bool led_to_agree(bool owed, std::function<void()> retry);
    void restore_id(const std::string& id);
    void erase_id(const std::string& id);
    void ask_stop();
    void ask_erase_all();
    void stop(bool erase);

    Service            service;
    server_space::Lead lead;
    app_backup::State state;
    bool              loaded = false;
    std::string       working;   // what is under way, "" when nothing is
    ui::Alive         alive = ui::make_alive();

    AURORE_BIND(aurore::Box, head, "ab_head");
    AURORE_BIND(aurore::Box, main, "ab_main");
    AURORE_BIND(aurore::Box, side, "ab_side");
};
