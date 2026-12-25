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
    server_card::fill_head(head, server_card::logo(service.server.logo, service.server.name, 52), service.server.name,
                           kit_text::str(!this->asking()               ? "sharing/settings_line"
                                         : service.asked.on.empty() ? "sharing/choices_line"
                                                                    : "sharing/again_line"));
    this->registerAction("hints/back"_i18n, aurore::BUTTON_B, [this](aurore::View*) {
        this->leave();
        return true;
    });
    if (this->asking()) {
        state  = service.asked;
        shown  = state.ask;   // and none is on: a choice is theirs to make (L-5.10-7)
        loaded = true;
    }
    this->fill();
    if (!this->asking()) this->load();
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
    ui::batch_layout(main, [this]() {
        main->clearViews(true);
        this->fill_main();
    });
    this->fill_side();
    if (!ui::has_focus(this) && aurore::Application::getCurrentFocus()) return;
    aurore::Application::giveFocus(cells.empty() ? side->getChildren()[0] : cells.front().second);
}

void SharingChoicesActivity::fill_main()
{
    const std::string& name = service.server.name;
    if (!working.empty() || !loaded)
        return main->addView(server_card::outcome({ .title = working.empty() ? kit_text::str("sharing/loading") : working, .text = "", .detail = "" }));
    if (shown.empty()) {
        if (state.got != Got::OK) return main->addView(server_card::outcome(server_card::outcome_of(state.got, name, state.detail)));
        if (state.offer == Offer::OLD_ACCESS)
            return main->addView(server_card::outcome(
                { "key", "cadran/amber", "cadran/amber_surf", kit_text::str("backup/old"), kit_text::str("sharing/old_text", name), "" }));
        return main->addView(server_card::outcome(
            { "info", "cadran/text2", "cadran/surf2", kit_text::str("sharing/none"), kit_text::str("sharing/none_text"), "" }));
    }
    this->add_section(kit_text::str("sharing/sends"), shown & sharing::SECTIONS);
    this->add_section(kit_text::str("sharing/does"), shown & sharing::USES);
    this->add_section(kit_text::str("sharing/your_messages"), shown & MESSAGES_SEEN);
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
        aurore::BooleanCell* cell = sharing_lines::choice(sharing_lines::icon(i), sharing_lines::title(i), text, chosen.has(i), [this, i](bool on) {
            klog::debug("sharing", "{}: {}", sharing::name(i), on);
            chosen.set(i, on);
            this->fill_note();
        });
        cells.emplace_back(i, cell);
        card->addView(cell);
    }
    main->addView(card);
}

void SharingChoicesActivity::fill_side()
{
    side->clearViews(true);
    note = nullptr;
    const auto add = [this](const char* icon, const std::string& title, std::function<void()> run, bool danger = false) {
        side->addView(server_card::action({ icon, title, "", std::move(run), danger }, this->alive));
    };
    if (working.empty() && loaded) {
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
    if (!loaded || !working.empty() || shown.empty()) text = "";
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
            aurore::sync([this, weak, cut, reply, changed, server]() {
                if (!reply.kept) {
                    ui::haptic(haptics::Event::ERROR);
                    ui::error(kit_text::str("sharing/not_saved"), server_card::reason_of(reply.told, server, reply.detail));
                } else if (reply.told != Got::OK && !cut.empty()) {
                    ui::notice("info", ui::Check::Warn, kit_text::str("sharing/saved"), kit_text::str("sharing/untold", server));
                } else if (reply.told != Got::OK) {
                    ui::error(kit_text::str("sharing/not_saved"), server_card::reason_of(reply.told, server, reply.detail));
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
    ui::confirm_danger(kit_text::str("sharing/stop_ask") + "\n\n" + sharing_lines::titles(cut) + "\n\n" + kit_text::str("sharing/stop_text", service.server.name),
                       kit_text::str("sharing/stop_yes"), run);
}

void SharingChoicesActivity::leave()
{
    const auto close = []() { aurore::Application::popActivity(); };
    if (this->asking() || !loaded || !working.empty() || chosen == state.on) return close();
    ui::confirm(kit_text::str("sharing/leave_ask"), kit_text::str("sharing/leave_yes"), close);
}
