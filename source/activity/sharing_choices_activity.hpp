// SharingChoicesActivity — what a person shares with a server, one switch a
// line: what the console sends, what the server does with it, and whether it
// is told which messages were seen. The same screen for the question's
// "Choose", where nothing is on beforehand, and for the setting, where what is
// on is turned off as easily as on, and says that it is erased.
//
// A third use: what a server requires, before it gives a code or later on. The
// required lines are locked and marked, the proposed ones start at yes and are
// marked, and the answers are to agree or to refuse. In the setting, a required
// line can still be turned off, after a warning: stopping is always possible,
// and the app then no longer uses that server.
//
// The app gives a Service (action/sharing_flow does it over Lantern); nothing
// of the protocol is known here. What may block runs off the UI thread.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <aurore.hpp>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include <aurore/cadran/ui/guarded.hpp>

#include "util/server_space.hpp"
#include "util/services.hpp"
#include "util/sharing.hpp"

class SharingChoicesActivity : public aurore::Activity
{
  public:
    CONTENT_FROM_XML_RES("activity/sharing_choices.xml");

    struct Service
    {
        server_space::Server server;

        // For a question: what it asks, and what is done with the choices once
        // this screen has closed. Unset: the setting, which does it itself.
        std::function<void(sharing::Items yes)> picked;
        sharing::State                          asked;

        // A question about what the server requires (SPEC.md § 5.10): the
        // required lines are locked and say so, the proposed ones start at yes
        // and say so, and the two answers are to agree or to refuse, which
        // calls `refused` once the screen has closed. Before a code, nothing
        // was sent and a refusal sends nothing; NOW is for a server that asks
        // for more than the person agreed to (`asked.held`, `asked.held_from`).
        enum class Asks { CHOICES, BEFORE_CODE, NOW } terms = Asks::CHOICES;
        std::function<void()> refused;
        // BEFORE_CODE: the services of § 5.12, one switch each below what is
        // shared: the required ones locked, the proposed ones on. `picked_services`
        // is told those accepted, just before `picked`.
        services::Ask                      services;
        std::function<void(services::Set)> picked_services;
        std::string                        backups_elsewhere;   // SignInActivity::Service
        // Asking right after an agreement given before the code (SharingAskActivity).
        bool follows = false;

        // The setting's. Blocking, off the UI thread.
        std::function<sharing::State()>                                               load;
        std::function<sharing::Reply(const sharing::State& shown, sharing::Items yes)> change;
        // On the UI thread, after a change was kept: something may be sent.
        std::function<void()> changed;
        // Opens the sign-in screen, once this one has closed. Unset: not offered.
        std::function<void()> sign_in_again;

        // Whether the person may start sharing (a parent's code); on the UI
        // thread. Unset: yes. Stopping never asks.
        std::function<bool()> allowed;
    };

    explicit SharingChoicesActivity(Service s);
    void onContentAvailable() override;

  private:
    bool asking() const { return (bool)service.picked; }
    void load();
    void busy(const char* text);   // a card in place of the lines, "" for none
    void fill();
    void fill_main();
    void fill_side();
    void fill_note();
    void add_section(const std::string& title, sharing::Items items);
    void add_services();
    void check_all();
    void validate();
    void save(sharing::Items to);
    void leave();
    void refuse();
    bool terms() const { return service.terms != Service::Asks::CHOICES; }
    std::string head_line() const;

    Service        service;
    sharing::State state;
    sharing::Items shown;    // the lines
    sharing::Items chosen;   // the switches
    bool           loaded = false;
    std::string    working;
    ui::Alive      alive = ui::make_alive();
    aurore::Label* note = nullptr;
    std::vector<std::pair<sharing::Item, aurore::BooleanCell*>> cells;
    std::vector<aurore::BooleanCell*>                           service_cells;
    services::Set                                               service_chosen;

    AURORE_BIND(aurore::Box, head, "sc_head");
    AURORE_BIND(aurore::Box, main, "sc_main");
    AURORE_BIND(aurore::Box, side, "sc_side");
};
