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
#include <vector>

#include <aurore/cadran/ui/cadran_kit.hpp>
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
        // The kinds of data they may hold, chosen on BackupPartsActivity. Empty: whole, nothing to choose.
        std::vector<app_backup::Part> parts;

        // Blocking, off the UI thread; `why` for a person or a report, never a
        // secret.
        std::function<app_backup::State()>                                     load;
        std::function<app_backup::Sent(std::string* why)>                      send;   // makes it too; after UNREACHABLE, the same again
        // The one left for the console's agent (State::waiting), sent now.
        // Unset: not offered.
        std::function<app_backup::Sent(std::string* why)>                      send_waiting;
        // `left_out`: the parts not to put back (empty: all of it).
        std::function<app_backup::Opened(const std::string& id, const std::vector<std::string>& left_out, std::string* why)> restore;
        // Blocking: the parts a listed backup holds, to choose before any is downloaded. Unset: restored whole.
        std::function<app_backup::Opened(const std::string& id, std::vector<app_backup::Held>* held, std::string* why)> held;
        std::function<server_space::Got(const std::string& id, std::string* why)>  erase;
        std::function<server_space::Got(bool erase, std::string* why)>             stop;

        // The backup on its way to this server, sent from here, from a screen
        // since left or by the day's; nothing when none is. Any thread.
        std::function<std::optional<app_backup::Progress>()> underway;
        // Blocking: what a listed backup holds. Unset: not offered.
        std::function<app_backup::Opened(const std::string& id, std::vector<app_backup::Item>* items, std::string* why)> contents;

        // On the UI thread: a small file each.
        std::function<bool(std::string* why)> agree;
        // The parts left out and, where the server was asked about, whether it is told what they hold.
        std::function<bool(const std::vector<std::string>& left_out, std::optional<bool> tell, std::string* why)> choose;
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
        // What to warn of before they are turned off, "" for nothing: the server
        // requires them and this app will no longer use it (SPEC.md § 5.12).
        // Asked with what load() last said the server requires.
        std::function<std::string(bool required)>  stop_warning;
        // They were turned off past that warning, what was to be erased is.
        std::function<void()>                      left;
        // A backup was put back: the app reads its files again.
        std::function<void()> restored;
    };

    explicit AppBackupsActivity(Service s);
    void onContentAvailable() override;

  private:
    void load(bool quiet = false);
    void look_again();   // at a suspended access, lifted on the server's side
    void fill();
    void fill_main();
    void fill_progress(const app_backup::Progress& progress);
    void show_bytes(const app_backup::Progress& progress);
    void add_contents(aurore::Box* card, const std::vector<app_backup::Item>& items);
    void watch();   // a tick: how far the backup on its way is
    std::optional<app_backup::Progress> on_its_way() const;
    void see_contents(const app_backup::Entry& entry);
    void fill_side();
    void add_entries();
    std::string what() const;   // what the next backup holds, as a list in a sentence
    std::string parts_line() const;
    // The screen of the parts; `asking`: before a backup, `then` once answered.
    void choose_parts(bool asking, std::function<void()> then = nullptr);
    void add_action(const char* icon, const std::string& title, const std::string& text, std::function<void()> run, bool danger = false);
    void busy(const char* text);   // a card in place of the list, "" for none
    void back_up();
    void after_key();
    void write_down();
    void enter(const std::string& key_id, std::function<void()> then, std::function<void()> lost = nullptr);
    void send(bool waiting = false);
    void open_entry(const app_backup::Entry& entry);
    void restore(const app_backup::Entry& entry);
    void ask_restore(const app_backup::Entry& entry);
    // The screen of the parts it holds, when it holds several; else ask_restore.
    void choose_restored(const app_backup::Entry& entry);
    void erase(const app_backup::Entry& entry);
    void show_phrase();
    // The screen of what the server requires, `then` once answered.
    void agree(std::function<void()> then);
    // What was asked failed for the agreement: its screen, then `retry`, and
    // true; else false, the caller says the error. One screen until a read
    // that waits for none.
    bool led_to_agree(bool owed, std::function<void()> retry);
    void restore_id(const std::string& id, const std::vector<std::string>& left_out = {});
    void erase_id(const std::string& id);
    void ask_stop();
    void choose_stop(bool required);   // `required`: by the server, which stopping then leaves
    void ask_erase_all();
    void stop(bool erase);

    Service            service;
    server_space::Lead lead;
    app_backup::State state;
    bool              loaded = false;
    std::string       working;   // what is under way, "" when nothing is
    ui::Alive         alive = ui::make_alive();
    bool              leaving = false;   // stopping them leaves the server
    bool              send_asked = false;   // this screen's own, until its answer is back
    // The progress card as it is shown: its step and what it names, then what
    // moves within a step (null without a card).
    bool                   watching = false;
    app_backup::Step       step_shown = app_backup::Step::PREPARE;
    size_t                 items_shown = 0;
    cadran::kit::Bar*      bar = nullptr;
    aurore::Label*         percent = nullptr;
    aurore::Label*         amount = nullptr;
    aurore::RepeatingTimer timer;

    AURORE_BIND(aurore::Box, head, "ab_head");
    AURORE_BIND(aurore::Box, main, "ab_main");
    AURORE_BIND(aurore::Box, side, "ab_side");
};

// BackupPartsActivity — what the backups hold, ticked one kind of data at a
// time, and, where the server asks (SPEC.md § 9.5), whether it is told: the
// setting of AppBackupsActivity, and its question before a backup. Also what to
// put back of one backup, before it is downloaded. B leaves it without an
// answer.
class BackupPartsActivity : public aurore::Activity
{
  public:
    CONTENT_FROM_XML_RES("activity/app_backups.xml");

    struct Ask
    {
        server_space::Server          server;
        std::vector<app_backup::Part> parts;
        std::vector<std::string>      left_out;
        app_backup::Asks              asks = app_backup::Asks::NONE;   // NONE: the server is not named
        bool                          tell = false;                    // how its box starts
        bool                          asking = false;                  // before a backup
        uint64_t                      kept = 0;                        // per console, 0: not said
        // Restoring: the date of the backup, its parts and their sizes, and what the restore does;
        // `choose` is not called, `done` gets what is left out. "": the backups' own choice.
        std::string                   restoring;
        std::vector<app_backup::Held> held;
        std::string                   effect;
        std::function<bool(const std::vector<std::string>& left_out, std::optional<bool> tell, std::string* why)> choose;
        std::function<void(const std::vector<std::string>& left_out, std::optional<bool> tell)> done;
    };

    explicit BackupPartsActivity(Ask a);
    void onContentAvailable() override;

  private:
    void fill();
    void fill_note();
    void confirm();
    std::vector<std::string> ticked() const;

    Ask                      ask;
    std::vector<std::string> left_out;
    bool                     tell;
    aurore::Label*           note = nullptr;
    ui::Alive                alive = ui::make_alive();

    AURORE_BIND(aurore::Box, head, "ab_head");
    AURORE_BIND(aurore::Box, main, "ab_main");
    AURORE_BIND(aurore::Box, side, "ab_side");
};
