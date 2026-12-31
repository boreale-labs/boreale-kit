// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "activity/server_account_activity.hpp"

#include <algorithm>
#include <utility>

#include <aurore/cadran/ui/cadran_kit.hpp>
#include <aurore/cadran/ui/cadran_list.hpp>

#include "kit_text.hpp"
#include "ui/haptics.hpp"
#include "ui/ui.hpp"
#include "util/klog.hpp"
#include "util/synced.hpp"
#include "view/server_card.hpp"

using server_space::Got;

namespace
{
const char* icon_of(server_space::Activity::Kind kind)
{
    using Kind = server_space::Activity::Kind;
    switch (kind) {
        case Kind::SIGNED_IN:  return "unlock";
        case Kind::SIGNED_OUT: return "lock";
        case Kind::SAVE:       return "save";
        case Kind::REQUEST:    return "plus";
        default:               return "download";
    }
}

std::string words_of(server_space::Activity::Kind kind)
{
    using Kind = server_space::Activity::Kind;
    switch (kind) {
        case Kind::SIGNED_IN:  return kit_text::str("account/did_sign_in");
        case Kind::SIGNED_OUT: return kit_text::str("account/did_sign_out");
        case Kind::SAVE:       return kit_text::str("account/did_save");
        case Kind::REQUEST:    return kit_text::str("account/did_request");
        default:               return kit_text::str("account/did_download");
    }
}

// A right in words, by its key of server_space::right_keys.
std::string right_of(const std::string& key)
{
    if (key == "library") return kit_text::str("account/right_library");
    if (key == "saves") return kit_text::str("account/right_saves");
    if (key == "cheats") return kit_text::str("account/right_cheats");
    if (key == "requests") return kit_text::str("account/right_requests");
    if (key == "account") return kit_text::str("account/right_account");
    if (key == "messages") return kit_text::str("account/right_messages");
    if (key == "pickups") return kit_text::str("account/right_pickups");
    if (key == "sync") return kit_text::str("account/right_sync");
    return kit_text::str("account/right_app_backups");
}

std::string joined(const std::string& a, const std::string& b) { return a.empty() ? b : b.empty() ? a : a + " · " + b; }

aurore::Label* section(aurore::Box* box, const std::string& title, float top)
{
    auto* label = new aurore::Label();
    cadran::kit::set_kicker(label, title);
    label->setMarginTop(top);
    label->setMarginBottom(14);
    label->setMarginLeft(4);
    box->addView(label);
    return label;
}

// The end of a line leaves a third of it to the title.
void add_line(aurore::Box* card, const char* icon, const std::string& title, const std::string& detail)
{
    server_card::line(card, icon, title, detail, 400);
}
}   // namespace

ServerAccountActivity::ServerAccountActivity(Service s) : service(std::move(s)) { server_space::sanitize(&service.server); }

void ServerAccountActivity::onContentAvailable()
{
    klog::info("account", "account screen opened: messages {}, sign-out {}", (bool)service.open_messages, (bool)service.sign_out);
    if (service.sync && !service.uid.empty()) this->updated = synced::load(service.uid);
    this->fill();
    this->load();
    this->watch();
}

// A suspension is lifted on the server's side: seen without the person asking.
void ServerAccountActivity::watch()
{
    aurore::delay(server_card::SUSPENDED_LOOK_MS, ui::guarded(this->alive, [this]() {
        if (this->loaded && this->reply.got == Got::SUSPENDED && ui::has_focus(this)) this->load(true);
        this->watch();
    }));
}

void ServerAccountActivity::onResume()
{
    aurore::Activity::onResume();
    if (!this->stale || this->syncing) return;   // synchronising reads it anyway
    this->stale = false;
    this->load();
}

void ServerAccountActivity::load(bool quiet)
{
    if (this->loading || this->leaving || !service.load) return;
    this->loading = true;
    klog::debug("account", "asking for the account");
    if (!quiet && this->loaded && this->reply.got != Got::OK) {   // a new try: said
        this->loaded = false;
        this->fill();
    }
    ui::in_background("Account", [this, weak = ui::Weak(alive), load = service.load, quiet]() {
        server_space::AccountReply answer = load();
        server_space::sanitize(&answer.account);
        aurore::sync(ui::guarded(weak, [this, answer = std::move(answer), quiet]() {
            this->loading = false;
            if (this->leaving) return;
            if (this->syncing && this->sync_done) this->synced_now(answer);
            else if (!service.sync && answer.got == Got::OK) this->updated = ui::now_stamp();
            const bool had = this->loaded && this->reply.got == Got::OK;
            if (answer.got == Got::OK)
                klog::debug("account", "account read: {} device(s), {} line(s) of activity, {} unread, limited {}",
                            answer.account.devices ? (int)answer.account.devices->size() : -1,
                            answer.account.activity ? (int)answer.account.activity->size() : -1, answer.account.unread, answer.account.limited);
            else klog::warn("account", "account not read: {}", server_space::name(answer.got));
            // Refreshed behind the person's back: an answer that failed for a
            // moment takes nothing away; a closed session does.
            const bool held = quiet && this->loaded && this->reply.got == Got::SUSPENDED;
            if ((had || held) && server_space::may_pass(answer.got)) return this->fill_side();
            this->reply  = answer;
            this->loaded = true;
            this->fill();
            if (this->lead.open(server_space::owes(answer.got) && service.agreement)) this->agree();
        }));
    });
}

void ServerAccountActivity::agree()
{
    if (!service.agreement) return;
    klog::info("account", "the server waits for an agreement: what it requires is shown");
    service.agreement(ui::guarded(this->alive, [this]() {
        klog::debug("account", "back from what the server requires: read again");
        this->load();
    }));
}

void ServerAccountActivity::fill()
{
    // The lines are built again: the focus stays on the action it was on.
    size_t focus = 0;
    for (size_t i = 0; i < side->getChildren().size(); i++)
        if (side->getChildren()[i] == aurore::Application::getCurrentFocus()) focus = i;

    ui::batch_layout(main, [this]() {
        head->clearViews(true);
        main->clearViews(true);
        if (this->loaded && this->reply.got == Got::OK) return this->fill_account();
        server_card::fill_head(head, service.server);
        if (!this->loaded)
            main->addView(server_card::outcome({ .title = kit_text::str(this->leaving ? "account/signing_out" : "account/loading"), .text = "", .detail = "" }));
        else main->addView(server_card::outcome(server_card::outcome_of(this->reply.got, service.server.name, this->reply.detail, this->reply.suspension)));
    });
    this->fill_side();
    if (ui::has_focus(this) || !aurore::Application::getCurrentFocus())
        aurore::Application::giveFocus(side->getChildren()[std::min(focus, side->getChildren().size() - 1)]);
}

void ServerAccountActivity::fill_account()
{
    const server_space::Account& a = this->reply.account;
    const std::string            who = a.name.empty() ? service.server.name : a.name;
    server_card::fill_head(head,
                           server_card::badge(cadran::kit::display(cadran::upper(server_space::initial(who)), 28, "cadran/teal"), 60, 30, "cadran/teal_soft"),
                           who, joined(service.server.name, server_card::since(a.since)));
    if (a.max_age > 0) head->addView(cadran::kit::pill(kit_text::str("account/max_age", a.max_age), "cadran/text3"));
    head->addView(server_card::logo(service.server.logo, service.server.name, 44));

    if (a.limited) {
        std::string rights;
        for (const std::string& key : server_space::right_keys(a.missing))
            rights += (rights.empty() ? "" : ", ") + right_of(key);
        aurore::Label* l = server_card::add_label(main, rights.empty() ? kit_text::str("account/limited") : kit_text::str("account/missing", rights),
                                                  cadran::kit::TEXT_NOTE, "cadran/amber");
        l->setMarginBottom(14);
        l->setMarginLeft(4);
    }
    this->add_devices();
    this->add_activity();
    if (!a.devices && !a.activity && !a.limited)
        main->addView(server_card::outcome({ "info", "cadran/text2", "cadran/surf2", kit_text::str("account/nothing"), "", "" }, 200));
}

void ServerAccountActivity::add_devices()
{
    const auto& devices = this->reply.account.devices;
    if (!devices) return;
    section(main, kit_text::str("account/devices", devices->size()), 0);
    auto* card = new cadran::Card();
    for (const server_space::Device& d : *devices)
        add_line(card, d.current || d.app == APP_NAME ? "gamepad" : "chip", d.name.empty() ? kit_text::str("account/device_unnamed") : d.name,
                 joined(d.app, d.current ? kit_text::str("account/this_console") : server_card::ago(d.used)));
    if (devices->empty()) add_line(card, "info", kit_text::str("account/no_devices"), "");
    main->addView(card);
}

void ServerAccountActivity::add_activity()
{
    const server_space::Account& a = this->reply.account;
    if (!a.activity) return;
    section(main, kit_text::str("account/activity"), a.devices ? 22 : 0);
    auto* card = new cadran::Card();
    for (const server_space::Activity& e : *a.activity)
        add_line(card, icon_of(e.kind), e.subject.empty() ? words_of(e.kind) : e.subject,
                 joined(e.subject.empty() ? "" : words_of(e.kind), server_card::ago(e.when)));
    if (a.activity->empty()) add_line(card, "info", kit_text::str("account/no_activity"), "");
    main->addView(card);
    // Said plainly: this list is on the server, not only here.
    aurore::Label* note = server_card::add_label(
        main, a.activity_days > 0 ? kit_text::str("account/activity_note_days", a.activity_days) : kit_text::str("account/activity_note"),
        cadran::kit::TEXT_META, "cadran/text3", 10);
    note->setMarginLeft(4);
}

void ServerAccountActivity::add_action(const char* icon, const std::string& title, const std::string& text, std::function<void()> run, bool danger)
{
    side->addView(server_card::action({ icon, title, text, std::move(run), danger }, this->alive));
}

void ServerAccountActivity::fill_side()
{
    side->clearViews(true);
    const server_space::Account& a = this->reply.account;
    const bool                   ok = this->loaded && this->reply.got == Got::OK;
    const bool                   closed = this->loaded && this->reply.got == Got::SIGNED_OUT;
    if (!this->leaving) {
        const bool again = closed || (this->loaded && this->reply.got == Got::NOT_ALLOWED) || (ok && a.limited);
        if (this->loaded && (server_space::may_pass(this->reply.got) || this->reply.got == Got::SUSPENDED))
            this->add_action("refresh", kit_text::str("signin/retry"), "", [this]() { this->load(); });
        if (this->loaded && server_space::owes(this->reply.got) && service.agreement)
            this->add_action("shield", kit_text::str("terms/see"), "", [this]() { this->agree(); });
        // While there is an access to read with: a closed session has nothing to synchronise.
        if (ok || this->syncing) {
            const char* title = this->syncing ? (service.sync ? "account/syncing" : "account/refreshing")
                                              : (service.sync ? "account/sync" : "account/refresh");
            this->add_action("refresh", kit_text::str(title),
                             this->updated.empty() ? "" : kit_text::str("account/updated", ui::moment_text(this->updated)),
                             [this]() { this->synchronise(); });
        }
        if (ok && service.open_messages)
            this->add_action("bell", kit_text::str("messages/title"),
                             a.unread > 0 ? kit_text::str("messages/unread", a.unread) : kit_text::str("messages/none_new"), [this]() {
                                 this->stale = true;   // they may be read there
                                 service.open_messages();
                             });
        // Suspended, the conversation stays open when the server says so.
        if (this->loaded && this->reply.got == Got::SUSPENDED && this->reply.suspension.messages && service.open_messages)
            this->add_action("bell", kit_text::str("messages/title"), "", [this]() {
                this->stale = true;
                service.open_messages();
            });
        if (again && service.sign_in_again)
            this->add_action("key", kit_text::str("account/again"), closed ? "" : kit_text::str("account/again_text"), [this]() { this->sign_in_again(); });
        if (ok && !service.server.account_url.empty())
            this->add_action("phone", kit_text::str("account/manage"), kit_text::str("account/manage_text"),
                             [url = service.server.account_url]() { ui::qr_dialog(kit_text::str("account/manage_scan"), url); });
        if (ok && service.clear_activity && a.activity && !a.activity->empty())
            this->add_action("trash", kit_text::str("account/clear"), "", [this]() { this->ask_clear(); });
        // Always there while there is an access, whatever the server answers.
        if (service.sign_out && !closed)
            this->add_action("lock", kit_text::str("account/sign_out"), "", [this]() { this->ask_sign_out(); }, true);
        if (ok && (a.saves >= 0 || a.requests >= 0)) {
            const std::string line = joined(a.saves >= 0 ? kit_text::str("account/saves", a.saves) : "",
                                            a.requests >= 0 ? kit_text::str("account/requests", a.requests) : "");
            server_card::add_label(side, line, cadran::kit::TEXT_META, "cadran/text3", 6)->setMarginLeft(4);
        }
    }
    if (side->getChildren().empty())   // the focus needs one
        this->add_action(nullptr, kit_text::str("signin/back"), "", []() { aurore::Application::popActivity(); });
}

void ServerAccountActivity::ask_sign_out()
{
    ui::confirm_danger(kit_text::str("account/sign_out_ask", service.server.name) + "\n\n" + kit_text::str("account/sign_out_text"),
                       kit_text::str("account/sign_out"), ui::guarded(this->alive, [this]() { this->sign_out(); }));
}

void ServerAccountActivity::sign_out()
{
    if (this->leaving) return;
    this->leaving = true;
    const bool had = this->loaded;
    this->loaded   = false;
    klog::info("account", "signing out");
    this->fill();
    ui::in_background("Sign out", [this, had, weak = ui::Weak(alive), run = service.sign_out, after = service.signed_out]() {
        const SignOutReply done = run();
        aurore::sync([this, had, weak, after, done]() {
            const bool here = !weak.expired();
            if (done.how == SignedOut::FAILED) {
                klog::error("account", "not signed out: {}", done.detail);
                ui::haptic(haptics::Event::ERROR);
                ui::error(kit_text::str("account/sign_out_failed"), done.detail);
                if (!here) return;
                this->leaving = false;
                this->loaded  = had;
                return this->fill();
            }
            const bool everywhere = done.how == SignedOut::EVERYWHERE, later = done.how == SignedOut::LATER;
            if (everywhere) klog::info("account", "signed out");
            else if (later) klog::info("account", "signed out here, the server in maintenance is told afterwards");
            else klog::warn("account", "signed out here only{}: {}", done.shared ? ", what it shared still there" : "", done.detail);
            // On whatever screen is there: it must be read when the access is
            // still listed on the server.
            const auto say = [everywhere, later, shared = done.shared, after]() {
                if (everywhere) ui::notify(kit_text::str("account/signed_out"), ui::Toast::Done);
                else if (later) ui::notice("tools", ui::Check::Ok, kit_text::str("account/signed_out"), kit_text::str("maintenance/signed_out"));
                else
                    ui::notice("alert", ui::Check::Warn, kit_text::str("account/signed_out_here"),
                               kit_text::str(shared ? "account/signed_out_here_shared" : "account/signed_out_here_text"));
                if (after) after();
            };
            if (here && ui::on_top(this)) aurore::Application::popActivity(aurore::TransitionAnimation::FADE, say);
            else say();
        });
    });
}

void ServerAccountActivity::ask_clear()
{
    ui::confirm_danger(
        kit_text::str("account/clear_ask") + "\n\n" + kit_text::str("account/clear_text"), kit_text::str("account/clear"),
        ui::guarded(this->alive, [this]() {
            klog::info("account", "clearing the activity");
            ui::in_background("Clear activity", [this, weak = ui::Weak(alive), clear = service.clear_activity]() {
                std::string why;
                const bool  ok = clear(&why);
                if (!ok) klog::warn("account", "activity not cleared: {}", why);
                aurore::sync([this, weak, ok, why]() {
                    if (ok) ui::notify(kit_text::str("account/cleared"), ui::Toast::Done);
                    else ui::error(kit_text::str("account/clear_failed"), why);
                    if (ok && !weak.expired()) this->load();
                });
            });
        }));
}

void ServerAccountActivity::synchronise()
{
    if (this->syncing || this->loading || this->leaving) return;
    this->syncing   = true;
    this->sync_done = false;
    this->sync_ok   = true;
    klog::info("account", "{} asked", service.sync ? "synchronising" : "refreshing");
    this->fill_side();
    if (!service.sync) {
        this->sync_done = true;
        return this->load();
    }
    service.sync(ui::guarded(this->alive, [this](bool ok) {
        this->sync_done = true;
        this->sync_ok   = ok;
        // A read started meanwhile may answer with what was there before.
        this->loading = false;
        this->load();
    }));
}

void ServerAccountActivity::synced_now(const server_space::AccountReply& answer)
{
    this->syncing = false;
    if (answer.got != Got::OK || !this->sync_ok) {
        klog::warn("account", "not all synchronised: account {}, the rest {}", server_space::name(answer.got), this->sync_ok);
        ui::haptic(haptics::Event::ERROR);
        return ui::notify(kit_text::str(service.sync ? "account/sync_partial" : "account/refresh_failed"), ui::Toast::Refused);
    }
    this->updated = ui::now_stamp();
    if (service.sync && !service.uid.empty()) synced::save(service.uid, this->updated);
    ui::notify(kit_text::str(service.sync ? "account/synced" : "account/refreshed"), ui::Toast::Done);
}

void ServerAccountActivity::sign_in_again()
{
    aurore::Application::popActivity(aurore::TransitionAnimation::FADE, service.sign_in_again);
}
