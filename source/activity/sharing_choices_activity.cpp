// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "activity/sharing_choices_activity.hpp"

#include <algorithm>
#include <utility>

#include <aurore/cadran/ui/cadran_kit.hpp>
#include <aurore/cadran/ui/cadran_list.hpp>

#include "kit_text.hpp"
#include "ui/haptics.hpp"
#include "ui/ui.hpp"
#include "util/klog.hpp"
#include "view/server_card.hpp"
#include "view/sharing_lines.hpp"

using namespace aurore::literals;
using server_space::Got;
using sharing::Item;
using sharing::Items;
using sharing::Offer;

namespace
{
constexpr Items MESSAGES_SEEN{ Item::SEEN };
}   // namespace

SharingChoicesActivity::SharingChoicesActivity(Service s) : service(std::move(s)) { server_space::sanitize(&service.server); }

void SharingChoicesActivity::onContentAvailable()
{
    klog::info("sharing", "choices opened ({})", this->asking() ? "a question's" : "the setting");
    klog::debug("sharing", "required [{}], proposed [{}], not read [{}]", sharing::names(service.asked.required),
                sharing::names(service.asked.proposed), sharing::names(service.asked.unread));
    server_card::fill_head(head, server_card::logo(service.server.logo, service.server.name, 52), service.server.name, this->head_line());
    this->registerAction("hints/back"_i18n, aurore::BUTTON_B, [this](aurore::View*) {
        this->leave();
        return true;
    });
    if (this->asking()) {
        state  = service.asked;
        // None is on but what the server proposes or requires, which each line
        // says: the choice is still theirs to make (L-5.10-7), by closing the screen.
        shown  = state.ask;
        chosen = sharing::first_choices(state);
        service_chosen = service.services.required | service.services.proposed;
        loaded = true;
    }
    this->fill();
    if (!this->asking()) this->load();
}

std::string SharingChoicesActivity::head_line() const
{
    using Asks = Service::Asks;
    if (service.terms == Asks::BEFORE_CODE) return kit_text::str("terms/line_before");
    if (service.terms == Asks::NOW) {
        if (service.asked.held || service.asked.held_from <= 0) return kit_text::str("terms/line_held");
        return kit_text::str("terms/line_from", server_card::date(service.asked.held_from));
    }
    if (!this->asking()) return kit_text::str("sharing/settings_line");
    if (service.follows) return kit_text::str("terms/one_more");
    return kit_text::str(service.asked.on.empty() ? "sharing/choices_line" : "sharing/again_line");
}

void SharingChoicesActivity::load()
{
    if (!working.empty()) return;
    this->busy("sharing/loading");
    ui::in_background("Sharing", [this, weak = ui::Weak(alive), load = service.load]() {
        const sharing::State answer = load();
        aurore::sync(ui::guarded(weak, [this, answer]() {
            klog::debug("sharing", "read: {}, {}, on [{}]", server_space::name(answer.got), sharing::name(answer.offer), sharing::names(answer.on));
            this->state  = answer;
            this->shown  = answer.offered | answer.on;
            this->chosen = answer.on;
            this->loaded = true;
            this->busy("");
        }));
    });
}

void SharingChoicesActivity::busy(const char* text)
{
    this->working = *text ? kit_text::str(text) : "";
    this->fill();
}

void SharingChoicesActivity::fill()
{
    cells.clear();
    service_cells.clear();
    ui::batch_layout(main, [this]() {
        main->clearViews(true);
        this->fill_main();
    });
    this->fill_side();
    if (!ui::has_focus(this) && aurore::Application::getCurrentFocus()) return;
    aurore::View* first = !cells.empty()         ? static_cast<aurore::View*>(cells.front().second)
                          : !service_cells.empty() ? static_cast<aurore::View*>(service_cells.front())
                                                   : side->getChildren()[0];
    aurore::Application::giveFocus(first);
}

void SharingChoicesActivity::fill_main()
{
    const std::string& name = service.server.name;
    if (!working.empty() || !loaded)
        return main->addView(server_card::outcome({ .title = working.empty() ? kit_text::str("sharing/loading") : working, .text = "", .detail = "" }));
    if (shown.empty() && service.services.empty()) {
        if (state.got != Got::OK) return main->addView(server_card::outcome(server_card::outcome_of(state.got, name, state.detail, state.suspension)));
        if (state.offer == Offer::OLD_ACCESS)
            return main->addView(server_card::outcome(
                { "key", "cadran/amber", "cadran/amber_surf", kit_text::str("backup/old"), kit_text::str("sharing/old_text", name), "" }));
        return main->addView(server_card::outcome(
            { "info", "cadran/text2", "cadran/surf2", kit_text::str("sharing/none"), kit_text::str("sharing/none_text"), "" }));
    }
    this->add_section(kit_text::str("sharing/sends"), shown & sharing::SECTIONS);
    this->add_section(kit_text::str("sharing/does"), shown & sharing::USES);
    this->add_section(kit_text::str("sharing/your_messages"), shown & MESSAGES_SEEN);
    this->add_services();
    // Required, and nothing this app reads: said, never asked nor refused.
    if (!state.unread.empty() && (this->terms() || !this->asking())) {
        auto* label = new aurore::Label();
        cadran::kit::set_kicker(label, kit_text::str("terms/unread"));
        label->setMarginTop(20);
        label->setMarginBottom(14);
        label->setMarginLeft(4);
        main->addView(label);
        for (const Item i : sharing::ITEMS)
            if (state.unread.has(i))
                main->addView(sharing_lines::told(sharing_lines::icon(i), sharing_lines::title(i), kit_text::str("terms/unread_text"), "", []() {}, this->alive));
    }
}

void SharingChoicesActivity::add_section(const std::string& title, Items items)
{
    if (items.empty()) return;
    auto* label = new aurore::Label();
    cadran::kit::set_kicker(label, title);
    label->setMarginTop(main->getChildren().empty() ? 2 : 20);
    label->setMarginBottom(14);
    label->setMarginLeft(4);
    main->addView(label);
    auto* card = new cadran::Card();
    for (const Item i : sharing::ITEMS) {
        if (!items.has(i)) continue;
        // The setting tells what is on as it was agreed; a question, what is asked.
        const bool        agreed = !this->asking() && state.on.has(i);
        std::string       text = sharing_lines::text(i, state, agreed);
        const std::string before = agreed ? "" : sharing_lines::before(i, state);
        if (!before.empty()) text += " " + before;
        const sharing::Wish wish = sharing::wish_of(state, i);
        if (const std::string tag = sharing_lines::wish(wish); !tag.empty() && !(wish == sharing::Wish::REQUIRED && this->terms())) text += " " + tag;
        if (this->terms() && wish == sharing::Wish::REQUIRED) {
            // Not theirs to turn off here: refusing it is refusing the server, which the side says.
            if (!card->getChildren().empty()) {
                main->addView(card);
                card = new cadran::Card();
            }
            main->addView(sharing_lines::locked(sharing_lines::icon(i), sharing_lines::title(i), text, sharing_lines::wish(wish),
                                                []() { ui::notify(kit_text::str("terms/locked")); }, this->alive));
            continue;
        }
        aurore::BooleanCell* cell = sharing_lines::choice(sharing_lines::icon(i), sharing_lines::title(i), text, chosen.has(i), [this, i](bool on) {
            klog::debug("sharing", "{}: {}", sharing::name(i), on);
            // What the server requires can be stopped like the rest, once it is said what that does.
            if (!on && !this->asking() && state.required.has(i) && state.on.has(i)) {
                const auto at = std::ranges::find_if(cells, [i](const auto& c) { return c.first == i; });
                if (at != cells.end()) at->second->setOn(true);
                klog::info("sharing", "{} is required by the server: warned before it is turned off", sharing::name(i));
                ui::confirm_danger(kit_text::str("terms/stop_required", sharing_lines::title(i), service.server.name), kit_text::str("terms/stop_required_yes"),
                                   ui::guarded(this->alive, [this, i]() {
                                       klog::info("sharing", "{}: turned off all the same", sharing::name(i));
                                       chosen.remove(i);
                                       const auto cell_at = std::ranges::find_if(cells, [i](const auto& c) { return c.first == i; });
                                       if (cell_at != cells.end()) cell_at->second->setOn(false);
                                       this->fill_note();
                                   }));
                return;
            }
            chosen.set(i, on);
            this->fill_note();
        });
        cells.emplace_back(i, cell);
        card->addView(cell);
    }
    if (card->getChildren().empty()) delete card;
    else main->addView(card);
}

// The services of § 5.12, as the lines above: required ones locked.
void SharingChoicesActivity::add_services()
{
    const services::Ask& ask = service.services;
    if (ask.empty()) return;
    auto* label = new aurore::Label();
    cadran::kit::set_kicker(label, kit_text::str("services/title"));
    label->setMarginTop(main->getChildren().empty() ? 2 : 20);
    label->setMarginBottom(14);
    label->setMarginLeft(4);
    main->addView(label);
    auto* card = new cadran::Card();
    for (const services::Service one : services::ALL) {
        const bool required = ask.required.has(one), proposed = ask.proposed.has(one);
        if (!required && !proposed && !ask.optional.has(one)) continue;
        const bool  backups = one == services::Service::BACKUPS;
        const char* icon    = backups ? "upload" : "save";
        std::string title   = kit_text::str(backups ? "services/backups" : "services/saves");
        std::string text    = kit_text::str(backups ? "services/backups_text" : "services/saves_text");
        if (backups && !service.backups_elsewhere.empty()) text += " " + kit_text::str("services/moves", service.backups_elsewhere);
        if (required) {
            if (!card->getChildren().empty()) {
                main->addView(card);
                card = new cadran::Card();
            }
            main->addView(sharing_lines::locked(icon, title, text, sharing_lines::wish(sharing::Wish::REQUIRED),
                                                []() { ui::notify(kit_text::str("terms/locked")); }, this->alive));
            continue;
        }
        if (proposed) text += " " + sharing_lines::wish(sharing::Wish::PROPOSED);
        aurore::BooleanCell* cell = sharing_lines::choice(icon, title, text, service_chosen.has(one), [this, one](bool on) {
            klog::debug("sharing", "service {}: {}", services::name(one), on);
            service_chosen.set(one, on);
        });
        service_cells.push_back(cell);
        card->addView(cell);
    }
    if (card->getChildren().empty()) delete card;
    else main->addView(card);
}

void SharingChoicesActivity::fill_side()
{
    side->clearViews(true);
    note = nullptr;
    const auto add = [this](const char* icon, const std::string& title, std::function<void()> run, bool danger = false) {
        side->addView(server_card::action({ icon, title, "", std::move(run), danger }, this->alive));
    };
    if (this->terms()) {
        // Two answers of the same look: none stands out (L-5.10-8).
        add(nullptr, kit_text::str(service.terms == Service::Asks::BEFORE_CODE ? "terms/accept" : "terms/accept_now"), [this]() { this->validate(); });
        add(nullptr, kit_text::str("terms/refuse"), [this]() { this->refuse(); });
    } else if (working.empty() && loaded) {
        if (!shown.empty()) {
            add("check", kit_text::str("sharing/save"), [this]() { this->validate(); });
            if (state.got == Got::OK && cells.size() > 1) add("list", kit_text::str("sharing/check_all"), [this]() { this->check_all(); });
            if (!this->asking() && state.on.has(Item::TRANSFERS))
                add("eye", kit_text::str("sharing/speeds/see"), [this]() { sharing_lines::show_speeds(state.speeds, service.server.name); });
            if (!this->asking() && !state.on.empty())
                add("stop", kit_text::str("sharing/stop_all"), [this]() { this->save({}); }, true);
        }
        if (state.got == Got::UNREACHABLE || state.got == Got::MAINTENANCE || (state.got == Got::FAILED && shown.empty()))
            add("refresh", kit_text::str("signin/retry"), [this]() { this->load(); });
        const bool again = state.got == Got::SIGNED_OUT || state.got == Got::NOT_ALLOWED || (state.got == Got::OK && state.offer == Offer::OLD_ACCESS);
        if (again && service.sign_in_again)
            add("key", kit_text::str("account/again"),
                [this]() { aurore::Application::popActivity(aurore::TransitionAnimation::FADE, service.sign_in_again); });
    }
    if (side->getChildren().empty())   // the focus needs one
        add(nullptr, kit_text::str("signin/back"), []() { aurore::Application::popActivity(); });
    note = server_card::add_label(side, "", cadran::kit::TEXT_META, "cadran/text2", 4);
    note->setMarginLeft(4);
    this->fill_note();
}

// What the choices would do, as they are now.
void SharingChoicesActivity::fill_note()
{
    if (!note) return;
    std::string text;
    bool        warn = true;
    const sharing::Missing missing = sharing::missing(chosen);
    const Items            idle = chosen - sharing::working(chosen);
    const Items            owed = this->asking() ? Items{} : state.required - chosen;
    if (!loaded || !working.empty() || shown.empty()) text = "";
    else if (this->terms()) {
        warn = false;
        text = kit_text::str(service.terms == Service::Asks::BEFORE_CODE ? "terms/note_before" : "terms/note_now", service.server.name);
    } else if (!owed.empty() && state.got == Got::OK) text = kit_text::str("terms/owed", sharing_lines::titles(owed), service.server.name);
    else if (missing == sharing::Missing::USE) text = kit_text::str("sharing/need_use");
    else if (missing == sharing::Missing::SECTION) text = kit_text::str("sharing/need_section");
    else if (!idle.empty()) text = kit_text::str("sharing/idle", sharing_lines::titles(idle));
    else if (state.got == Got::MAINTENANCE) text = server_card::in_maintenance(service.server.name, state.detail);
    else if (state.got != Got::OK) text = kit_text::str("sharing/offline", service.server.name);
    else if (state.untold) text = kit_text::str("sharing/untold", service.server.name);
    else {
        warn = false;
        if (!this->asking() && !state.on.empty()) text = kit_text::str("sharing/note");   // an answer stops nothing
    }
    note->setText(text);
    note->setThemeColor("textColor", warn ? "cadran/amber" : "cadran/text2");
    ui::set_visible(note, !text.empty());
}

void SharingChoicesActivity::check_all()
{
    chosen = shown;
    for (const auto& [item, cell] : cells) cell->setOn(chosen.has(item));
    this->fill_note();
}

void SharingChoicesActivity::validate()
{
    // Said beside the switches already: here to whom did not read it.
    const sharing::Missing missing = sharing::missing(chosen);
    if (this->terms()) {
        // What is required is part of the yes, whatever the switches.
        const Items yes = (chosen | state.required) & shown;
        if (service.allowed && !service.allowed()) return;
        const services::Set accepted = service_chosen | service.services.required;
        klog::info("sharing", "the server's terms agreed to: [{}], services [{}]", sharing::names(yes), services::names(accepted));
        aurore::Application::popActivity(aurore::TransitionAnimation::FADE, [picked = service.picked, told = service.picked_services, yes, accepted]() {
            if (told) told(accepted);
            picked(yes);
        });
        return;
    }
    if (missing != sharing::Missing::NOTHING)
        return ui::refuse(kit_text::str(missing == sharing::Missing::USE ? "sharing/need_use" : "sharing/need_section"));
    if (!this->asking()) return this->save(chosen);
    const Items yes = sharing::working(chosen | state.on) & chosen;
    if (!yes.empty() && service.allowed && !service.allowed()) return;
    aurore::Application::popActivity(aurore::TransitionAnimation::FADE, [picked = service.picked, yes]() { picked(yes); });
}

void SharingChoicesActivity::save(Items to)
{
    if (!working.empty() || ui::refuse_read_only()) return;
    const Items on = state.on, next = sharing::working(to);
    const Items cut = on - next, start = next - on;
    // A threshold lowered since: left off, it is one more thing stopped.
    if (cut.empty() && start.empty() && (state.ask & shown).empty()) {
        aurore::Application::popActivity();
        return;
    }
    if (!start.empty() && service.allowed && !service.allowed()) return;
    const auto run = ui::guarded(this->alive, [this, to, cut]() {
        klog::info("sharing", "saving the choices");
        this->busy("sharing/saving");
        ui::in_background("Sharing", [this, to, cut, weak = ui::Weak(alive), change = service.change, changed = service.changed, shown_ = state,
                                      server = service.server.name]() {
            const sharing::Reply reply = change(shown_, to);
            aurore::sync([this, weak, cut, reply, changed, server, shown_required = shown_.required]() {
                if (!reply.kept) {
                    ui::haptic(haptics::Event::ERROR);
                    ui::error(kit_text::str("sharing/not_saved"), server_card::reason_of(reply.told, server, reply.detail));
                } else if (reply.told != Got::OK && !cut.empty()) {
                    ui::notice("info", ui::Check::Warn, kit_text::str("sharing/saved"), kit_text::str("sharing/untold", server));
                } else if (reply.told != Got::OK) {
                    ui::error(kit_text::str("sharing/not_saved"), server_card::reason_of(reply.told, server, reply.detail));
                } else if (!(cut & shown_required).empty()) {
                    ui::notice("shield", ui::Check::Warn, kit_text::str("sharing/stopped"), kit_text::str("terms/away", server));
                } else {
                    ui::haptic(haptics::Event::DONE);
                    ui::notify(kit_text::str(cut.empty() ? "sharing/saved" : "sharing/stopped"), ui::Toast::Done);
                }
                if (reply.kept && changed) changed();
                if (weak.expired()) return;
                this->busy("");
                this->load();
            });
        });
    });
    if (cut.empty()) return run();
    std::string body = kit_text::str("sharing/stop_ask") + "\n\n" + sharing_lines::titles(cut) + "\n\n" + kit_text::str("sharing/stop_text", service.server.name);
    // Said once more where it is done: without it, this app does not use the server.
    if (!(cut & state.required).empty()) body += "\n\n" + kit_text::str("terms/stop_disconnects", service.server.name);
    ui::confirm_danger(body, kit_text::str("sharing/stop_yes"), run);
}

void SharingChoicesActivity::refuse()
{
    klog::info("sharing", "the server's terms refused: nothing is sent");
    aurore::Application::popActivity(aurore::TransitionAnimation::FADE, [refused = service.refused]() {
        if (refused) refused();
    });
}

void SharingChoicesActivity::leave()
{
    const auto close = []() { aurore::Application::popActivity(); };
    if (this->asking() || !loaded || !working.empty() || chosen == state.on) return close();
    ui::confirm(kit_text::str("sharing/leave_ask"), kit_text::str("sharing/leave_yes"), close);
}
