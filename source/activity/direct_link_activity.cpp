// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "activity/direct_link_activity.hpp"

#include <chrono>
#include <memory>
#include <thread>
#include <utility>

#include <aurore/cadran/ui/cadran_kit.hpp>

#include "kit_text.hpp"
#include "ui/haptics.hpp"
#include "ui/ui.hpp"
#include "util/klog.hpp"
#include "view/server_card.hpp"

using direct_link::End;
using direct_link::Role;
using direct_link_page::Page;

namespace
{
constexpr std::chrono::milliseconds STEP{ 300 };

// One link asked for, kept apart from its screen: the console is followed until it is back on its network,
// whether the screen is still there or not. Its members are the UI thread's.
struct Session
{
    DirectLinkActivity::Service service;
    Role                        role    = Role::None;
    End                         refused = End::None;
    direct_link::Status         status;
    bool                        linked = false;
    bool                        over   = false;
};
std::shared_ptr<Session> s_session;
DirectLinkActivity*      s_screen = nullptr;   // the screen open now, if any

void settle(const std::shared_ptr<Session>& s)
{
    if (s->over) return;
    s->over = true;
    if (s->service.ended) s->service.ended();
}

void moved(const std::shared_ptr<Session>& s, const direct_link::Status& now)
{
    s->status = now;
    if (now.phase == direct_link::Phase::Linked && !s->linked) {
        s->linked = true;
        ui::haptic(haptics::Event::DONE);
        if (s->service.linked) s->service.linked(s->role, now);
    } else if (now.phase != direct_link::Phase::Linked && s->linked) {
        s->linked = false;
        if (s->service.dropped) s->service.dropped();
    }
    if (now.phase == direct_link::Phase::Idle) settle(s);
    if (s_screen && s == s_session) s_screen->refresh();
}

void follow(std::shared_ptr<Session> s)
{
    ui::in_background("direct link", [s]() {
        const End refused = s->role == Role::Open ? direct_link::open(s->service.name) : direct_link::join();
        if (refused != End::None) {
            aurore::sync([s, refused]() {
                s->refused = refused;
                settle(s);
                ui::haptic(haptics::Event::ERROR);
                if (s_screen && s == s_session) s_screen->refresh();
            });
            return;
        }
        for (;;) {
            direct_link::step();
            const bool                busy = direct_link::busy();
            const direct_link::Status now  = direct_link::status();
            aurore::sync([s, now]() { moved(s, now); });
            if (!busy || ui::quitting()) break;
            std::this_thread::sleep_for(STEP);
        }
    });
}

void close_link()
{
    ui::in_background("direct link close", []() { direct_link::close(); });
}
}   // namespace

void DirectLinkActivity::show(Service service)
{
    if (s_screen) return;
    if (!s_session || (s_session->over && !direct_link::busy())) {
        s_session          = std::make_shared<Session>();
        s_session->service = std::move(service);
    }
    aurore::Application::pushActivity(new DirectLinkActivity());
}

DirectLinkActivity::~DirectLinkActivity()
{
    if (s_screen == this) s_screen = nullptr;
    // Closed from elsewhere (the app unwinding its screens): no link stays up with nobody looking.
    if (s_session && !s_session->over && !ui::quitting()) close_link();
}

void DirectLinkActivity::onContentAvailable()
{
    s_screen = this;
    klog::info("direct_link", "screen opened");
    this->registerAction(kit_text::str("direct/back"), aurore::BUTTON_B, [this](aurore::View*) {
        this->leave();
        return true;
    });
    this->refresh();
}

void DirectLinkActivity::leave()
{
    const Page at = this->shown;
    if (at == Page::Starting || at == Page::Waiting) close_link();
    if (at == Page::Linked) return this->ask_close();
    aurore::Application::popActivity();
}

void DirectLinkActivity::ask_close()
{
    ui::confirm(kit_text::str("direct/close_confirm"), kit_text::str("direct/finish"), []() {
        klog::info("direct_link", "closed from its screen");
        close_link();
    });
}

void DirectLinkActivity::start(Role role)
{
    const std::shared_ptr<Session> s = s_session;
    if (!s || s->role != Role::None) return;
    const Side& way = role == Role::Open ? s->service.give : s->service.take;
    if (way.ready && !way.ready()) return;
    klog::info("direct_link", "asked from the screen: {}", role == Role::Open ? "open" : "join");
    s->role = role;
    if (s->service.opening) s->service.opening(role);
    this->refresh();
    follow(s);
}

void DirectLinkActivity::refresh()
{
    const std::shared_ptr<Session> s = s_session;
    if (!s) return;
    const Page next = direct_link_page::page(s->role != Role::None, s->refused, s->status);
    if (!this->built || next != this->shown) {
        this->built = true;
        this->shown = next;
        ui::batch_layout(this->main, [this, next]() { this->build(next); });
        return;
    }
    if (!this->changes) return;
    if (next == Page::Waiting) this->changes->setText(kit_text::str("direct/seconds_left", s->status.seconds_left));
    else if (next == Page::Linked && s->service.doing) this->changes->setText(s->service.doing(s->role));
}

void DirectLinkActivity::build(Page next)
{
    const std::shared_ptr<Session> s = s_session;
    this->changes = nullptr;
    main->clearViews(true);
    side->clearViews(true);

    const auto action = [this](const char* icon, const std::string& title, const std::string& text, std::function<void()> run) {
        side->addView(server_card::action({ icon, title, text, std::move(run) }, this->alive));
    };
    const auto card = [this](const char* icon, const std::string& title, const std::string& text) {
        aurore::Box* box = server_card::outcome({ .icon = icon, .title = title, .text = text, .detail = "" });
        main->addView(box);
        return box;
    };
    const auto live = [](aurore::Box* box, const std::string& text) {
        aurore::Label* l = server_card::add_label(box, text, cadran::kit::TEXT_NOTE, "cadran/text2", 14);
        l->setHorizontalAlign(aurore::HorizontalAlign::CENTER);
        l->setAlignSelf(aurore::AlignSelf::STRETCH);
        return l;
    };

    switch (next) {
        case Page::Choose: {
            for (const auto& [way, role] : { std::pair{ &s->service.give, Role::Open }, std::pair{ &s->service.take, Role::Join } })
                main->addView(server_card::action({ way->icon, way->title, way->text, [this, role]() { this->start(role); } }, this->alive));
            server_card::add_label(side, kit_text::str("direct/how"), cadran::kit::TEXT_NOTE, "cadran/text2")->setMarginLeft(4);
            break;
        }
        case Page::Starting:
            card("refresh", kit_text::str("direct/starting"), "");
            action(nullptr, kit_text::str("direct/stop"), "", [this]() { this->leave(); });
            break;
        case Page::Waiting: {
            const bool   opens = s->role == Role::Open;
            aurore::Box* box   = card("refresh", kit_text::str(opens ? "direct/waiting_open" : "direct/waiting_join"),
                                      kit_text::str(opens ? "direct/waiting_open_text" : "direct/waiting_join_text"));
            this->changes = live(box, kit_text::str("direct/seconds_left", s->status.seconds_left));
            action(nullptr, kit_text::str("direct/stop"), "", [this]() { this->leave(); });
            break;
        }
        case Page::Linked: {
            const std::string name = s->status.other_name;
            aurore::Box*      box  = card("check", name.empty() ? kit_text::str("direct/linked") : kit_text::str("direct/linked_with", name), "");
            aurore::Label*    code = cadran::kit::display(direct_link_page::code(s->status.token), 40, "cadran/teal");
            code->setMarginTop(16);
            box->addView(code);
            live(box, kit_text::str("direct/code_same"));
            this->changes = live(box, s->service.doing ? s->service.doing(s->role) : "");
            action("check", kit_text::str("direct/finish"), kit_text::str("direct/finish_text"), [this]() { this->ask_close(); });
            break;
        }
        case Page::Returning:
            card("refresh", kit_text::str("direct/returning"), kit_text::str("direct/returning_text"));
            action(nullptr, kit_text::str("direct/back"), "", [this]() { this->leave(); });
            break;
        case Page::Over: {
            const End         why     = s->refused != End::None ? s->refused : s->status.end;
            const std::string reason  = direct_link_page::end_key(why);
            const std::string network = s->refused != End::None ? "" : direct_link_page::network_key(s->status.network);
            aurore::Box*      box     = card(why == End::Closed ? "check" : "gamepad",
                                             kit_text::str(why == End::Closed ? "direct/done" : "direct/over"),
                                             reason.empty() ? "" : kit_text::str(reason));
            if (!network.empty()) live(box, kit_text::str(network));
            action("refresh", kit_text::str("direct/again"), "", [this]() {
                const Service service = s_session->service;
                s_session             = std::make_shared<Session>();
                s_session->service    = service;
                this->refresh();
            });
            action(nullptr, kit_text::str("direct/back"), "", [this]() { this->leave(); });
            break;
        }
    }
    aurore::View* first = next == Page::Choose ? static_cast<aurore::View*>(main->getChildren().front())
                          : side->getChildren().empty() ? nullptr : static_cast<aurore::View*>(side->getChildren().front());
    if (first) aurore::Application::giveFocus(first);
}
