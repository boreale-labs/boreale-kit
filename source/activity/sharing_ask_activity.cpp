// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "activity/sharing_ask_activity.hpp"

#include <utility>

#include <aurore/cadran/ui/cadran_kit.hpp>

#include "activity/sharing_choices_activity.hpp"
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

SharingAskActivity::SharingAskActivity(Service s) : service(std::move(s)) { server_space::sanitize(&service.server); }

void SharingAskActivity::onContentAvailable()
{
    const sharing::State& state = service.state;
    klog::info("sharing", "asked: [{}]", sharing::names(state.ask));
    server_card::fill_head(head, server_card::logo(service.server.logo, service.server.name, 52), kit_text::str("sharing/ask_title", service.server.name),
                           kit_text::str(service.follows ? "terms/one_more" : state.on.empty() ? "sharing/ask_line" : "sharing/again_line"));
    this->registerAction("hints/back"_i18n, aurore::BUTTON_B, [this](aurore::View*) {
        klog::info("sharing", "left for later");
        this->close(false);
        return true;
    });
    this->fill_main();
    this->fill_side();
}

void SharingAskActivity::fill_main()
{
    const sharing::State& state = service.state;
    const auto            add = [this](const char* icon, const std::string& title, const std::string& text, const std::string& before = "") {
        main->addView(sharing_lines::told(icon, title, text, before, [this]() { this->choose(); }, this->alive));
    };
    // What leaves, on one line; one alone says it all.
    const Items sections = state.ask & sharing::SECTIONS;
    std::string list;
    int         count = 0;
    for (const Item i : sharing::ITEMS)
        if (sections.has(i)) {
            list += (list.empty() ? "" : " · ") + sharing_lines::title(i);
            count++;
        }
    if (count == 1) {
        for (const Item i : sharing::ITEMS)
            if (sections.has(i)) add(sharing_lines::icon(i), kit_text::str("sharing/sends") + " · " + sharing_lines::title(i), sharing_lines::text(i, state, false));
    } else if (count > 1) {
        if (sections.has(Item::PLAY)) list += "\n" + kit_text::str("sharing/play_short");
        if (sections.has(Item::TRANSFERS)) list += "\n" + kit_text::str("sharing/transfers_short");
        add("upload", kit_text::str("sharing/sends"), list);
    }
    // To whom, when that was agreed to before and is not asked again.
    if (const Items by = sharing::reading(sections, state.on); !by.empty() && (state.ask & sharing::USES).empty())
        add("eye", kit_text::str("sharing/does"), kit_text::str("sharing/agreed", sharing_lines::titles(by)));
    Items rest = state.ask - sections;
    if (rest.has(Item::VIEW) && rest.has(Item::STATISTICS)) {
        add(sharing_lines::icon(Item::VIEW), sharing_lines::title(Item::VIEW) + " · " + sharing_lines::title(Item::STATISTICS),
            sharing_lines::text(Item::VIEW, state, false) + " " + sharing_lines::text(Item::STATISTICS, state, false));
        rest = rest - Items{ Item::VIEW, Item::STATISTICS };
    }
    for (const Item i : sharing::ITEMS)
        if (rest.has(i)) add(sharing_lines::icon(i), sharing_lines::title(i), sharing_lines::text(i, state, false), sharing_lines::before(i, state));
}

void SharingAskActivity::fill_side()
{
    side->clearViews(true);
    if (working) {
        side->addView(server_card::outcome({ .title = kit_text::str("sharing/saving"), .text = "", .detail = "" }, 200));
        return;
    }
    int count = 0;
    for (const Item i : sharing::ITEMS) count += service.state.ask.has(i);
    // No icon nor colour: none of the three stands out (L-5.10-8).
    const auto add = [this](const char* title, std::function<void()> run) {
        aurore::Box* one = server_card::action({ nullptr, kit_text::str(title), "", std::move(run) }, this->alive);
        side->addView(one);
        return one;
    };
    add(count > 1 ? "sharing/all" : "sharing/one", [this]() { this->accept_all(); });
    aurore::View* neutral = count > 1 ? add("sharing/choose", [this]() { this->choose(); }) : main->getChildren()[0];
    add("sharing/refuse", [this]() { this->answer({}); });
    server_card::add_label(side, kit_text::str("sharing/ask_note"), cadran::kit::TEXT_META, "cadran/text2", 6)->setMarginLeft(4);
    aurore::Application::giveFocus(neutral);
}

void SharingAskActivity::accept_all()
{
    if (service.allowed && !service.allowed()) return;
    this->answer(service.state.ask);
}

void SharingAskActivity::choose()
{
    if (working) return;
    SharingChoicesActivity::Service s;
    s.server  = service.server;
    s.asked   = service.state;
    s.follows = service.follows;
    s.allowed = service.allowed;
    s.picked  = ui::guarded(this->alive, [this](Items yes) { this->answer(yes); });
    aurore::Application::pushActivity(new SharingChoicesActivity(std::move(s)));
}

void SharingAskActivity::answer(Items yes)
{
    if (working || ui::refuse_read_only()) return;
    klog::info("sharing", "answered: [{}]", sharing::names(yes));
    working = true;
    this->fill_side();
    ui::in_background("Sharing", [this, yes, weak = ui::Weak(alive), answer = service.answer, state = service.state, server = service.server.name]() {
        const sharing::Reply reply = answer(state, yes);
        aurore::sync([this, weak, yes, reply, server]() {
            const bool ok = reply.kept && (reply.told == Got::OK || !yes.has(Item::SEEN));
            if (!ok) {
                ui::haptic(haptics::Event::ERROR);
                ui::error(kit_text::str("sharing/not_saved"), server_card::reason_of(reply.told, server, reply.detail));
            } else {
                ui::haptic(haptics::Event::DONE);
                ui::notify(kit_text::str(yes.empty() && service.state.on.empty() ? "sharing/refused" : "sharing/saved"), ui::Toast::Done);
            }
            if (weak.expired()) return;
            working = false;
            if (reply.kept) return this->close(true);
            this->fill_side();
        });
    });
}

void SharingAskActivity::close(bool answered)
{
    if (working) return;
    aurore::Application::popActivity(aurore::TransitionAnimation::FADE, [done = service.done, answered]() {
        if (done) done(answered);
    });
}
