// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "activity/sign_in_activity.hpp"

#include <chrono>
#include <thread>
#include <utility>

#include <aurore/cadran/ui/cadran_kit.hpp>
#include <aurore/cadran/ui/cadran_list.hpp>
#include <aurore/cadran/util/safe_text.hpp>
#include <aurore/cadran/util/text.hpp>

#include "kit_text.hpp"
#include "ui/haptics.hpp"
#include "ui/ui.hpp"
#include "util/klog.hpp"

using sign_in::Phase;

namespace
{
constexpr long TICK_MS = 1000;
constexpr float MAX_SCALE = 1.15f;
constexpr long APPROVED_MS = 2500;   // read, then on with it, as a web site does

std::weak_ptr<bool> s_open;   // the screen on, one at a time

int64_t now()
{
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

aurore::Label* add_label(aurore::Box* box, const std::string& text, float size, const char* color, float top = 0)
{
    aurore::Label* l = cadran::kit::label(text, size, color);
    l->setMarginTop(top);
    box->addView(l);
    return l;
}

// `inside` centred in a square of `side` px.
aurore::Box* badge(aurore::View* inside, float side, float radius, const char* background)
{
    auto* box = new aurore::Box(aurore::Axis::ROW);
    box->setWidth(side);
    box->setHeight(side);
    box->setShrink(0);
    box->setCornerRadius(radius);
    box->setThemeColor("backgroundColor", background);
    box->setAlignItems(aurore::AlignItems::CENTER);
    box->setJustifyContent(aurore::JustifyContent::CENTER);
    box->addView(inside);
    return box;
}

// How an attempt that is settled (or not at its code yet) looks.
struct Look
{
    const char* icon;
    const char* ink;
    const char* ground;
};
Look look_of(Phase phase)
{
    switch (phase) {
        case Phase::APPROVED:    return { "check", "cadran/teal", "cadran/teal_soft" };
        case Phase::EXPIRED:     return { "timer", "cadran/amber", "cadran/amber_surf" };
        case Phase::UNREACHABLE: return { "server", "cadran/amber", "cadran/amber_surf" };
        case Phase::INSECURE:    return { "unlock", "cadran/coral", "cadran/coral_soft" };
        case Phase::KEY_CHANGED: return { "key", "cadran/coral", "cadran/coral_soft" };
        case Phase::DENIED:
        case Phase::INVITATION_REFUSED:
        case Phase::FAILED:      return { "alert", "cadran/coral", "cadran/coral_soft" };
        default:                 return { "refresh", "cadran/teal", "cadran/teal_soft" };
    }
}
}   // namespace

bool SignInActivity::show(Service service)
{
    if (!s_open.expired()) {
        klog::debug("sign-in", "a sign-in screen is open already");
        return false;
    }
    aurore::Application::pushActivity(new SignInActivity(std::move(service)));
    return true;
}

SignInActivity::SignInActivity(Service s) : service(std::move(s))
{
    s_open = this->alive;
    // The names come from the server.
    service.server   = safe_text::clean(service.server, 128, false);
    service.address  = safe_text::clean(service.address, 128, false);
    service.provider = safe_text::clean(service.provider, 64, false);
    service.device   = sign_in::device_name(service.device);
    if (service.server.empty()) service.server = service.address;
}

SignInActivity::~SignInActivity()
{
    if (given_up) *given_up = true;
}

void SignInActivity::onContentAvailable()
{
    klog::info("sign-in", "screen opened: invitation {}, console's name {}", service.invitation, service.rename ? "editable" : "fixed");
    this->registerAction(kit_text::str("signin/cancel"), aurore::BUTTON_B, [this](aurore::View*) {
        this->close(this->state.phase == Phase::APPROVED);
        return true;
    });
    this->build_head();
    this->begin();
    this->tick();
}

// A new attempt; the one under way, if any, is given up.
void SignInActivity::begin(const std::string& invitation)
{
    if (given_up) *given_up = true;
    given_up = std::make_shared<std::atomic<bool>>(false);

    sign_in::State first;
    first.phase = invitation.empty() ? Phase::CONNECTING : Phase::CHECKING_INVITATION;
    this->update(first);

    ui::in_background("Sign-in", [this, weak = ui::Weak(alive), stop = given_up, start = service.start,
                                  request = sign_in::Request{ service.device, invitation }]() {
        const sign_in::Clock clock{ now, [stop](int seconds) {
                                       for (int i = 0; i < seconds * 10 && !*stop && !ui::quitting(); i++)
                                           std::this_thread::sleep_for(std::chrono::milliseconds(100));
                                       return !*stop && !ui::quitting();
                                   } };
        sign_in::run(start, request, clock, [this, weak, stop](const sign_in::State& s) {
            aurore::sync(ui::guarded(weak, [this, stop, s]() {
                if (!*stop) this->update(s);   // else of an attempt given up
            }));
        });
    });
}

void SignInActivity::update(sign_in::State next)
{
    if (this->closing) return;
    // Kept here, on the UI thread: an access approved for a screen that closed
    // meanwhile is not.
    if (next.phase == Phase::APPROVED && this->state.phase != Phase::APPROVED) {
        std::string why;
        if (next.keep(&why)) {
            klog::info("sign-in", "access kept");
            ui::haptic(haptics::Event::DONE);
            this->close_later();
        } else {
            klog::error("sign-in", "access not kept: {}", why);
            next.phase  = Phase::FAILED;
            next.detail = why;
        }
    }
    const bool same = this->progress && next.phase == Phase::WAITING && this->state.phase == Phase::WAITING;
    this->state     = std::move(next);
    if (same) return this->tick_text();
    if (sign_in::settled(this->state.phase) && this->state.phase != Phase::APPROVED) ui::haptic(haptics::Event::ERROR);

    this->progress = nullptr;
    body->clearViews(true);
    if (this->state.phase == Phase::WAITING) this->build_offer();
    else this->build_outcome();
    this->build_side();
}

void SignInActivity::build_head()
{
    aurore::View* mark = service.icon.empty()
                             ? (aurore::View*)cadran::kit::display(cadran::upper(sign_in::initial(service.server)), 28, "cadran/teal")
                             : cadran::kit::icon(service.icon.c_str(), 30, "cadran/teal");
    head->addView(badge(mark, 60, cadran::kit::RADIUS_ROW, "cadran/teal_soft"));

    auto* names = new aurore::Box(aurore::Axis::COLUMN);
    names->setWidth(0);
    names->setGrow(1);
    names->setMarginLeft(18);
    aurore::Label* name = cadran::kit::display(service.server, 28);
    name->setSingleLine(true);
    names->addView(name);
    const std::string line = service.provider.empty()  ? service.address == service.server ? "" : service.address
                             : service.address.empty() ? kit_text::str("signin/provided_by", service.provider)
                                                       : service.address + " · " + kit_text::str("signin/provided_by", service.provider);
    if (!line.empty()) add_label(names, line, cadran::kit::TEXT_BODY, "cadran/text2", 4)->setSingleLine(true);
    head->addView(names);
}

// The QR code, the address, the code and the server's key: what to do on the
// phone, in its order.
void SignInActivity::build_offer()
{
    const sign_in::Offer& offer = this->state.offer;
    aurore::Box*          card = cadran::kit::top_card(false);
    card->setAxis(aurore::Axis::ROW);
    card->setAlignItems(aurore::AlignItems::CENTER);

    aurore::Box* qr = cadran::kit::qr(offer.qr, 272, "", "");
    qr->setShrink(0);
    card->addView(qr);

    auto* steps = new aurore::Box(aurore::Axis::COLUMN);
    steps->setAlignItems(aurore::AlignItems::STRETCH);
    steps->setWidth(0);
    steps->setGrow(1);
    steps->setMarginLeft(28);
    add_label(steps, kit_text::str("signin/step_open"), cadran::kit::TEXT_BODY, "cadran/text2");
    add_label(steps, text::short_url(offer.address), cadran::kit::TEXT_LEAD, "cadran/text", 6);
    add_label(steps, kit_text::str(service.code_typed ? "signin/step_type" : "signin/step_check"), cadran::kit::TEXT_BODY,
              "cadran/text2", 20);
    aurore::Label* code = cadran::kit::display(offer.code, offer.code.size() > 9 ? 26 : 40, "cadran/teal");
    code->setSingleLine(true);
    code->setShrinkToFit(true);   // never cut nor on two lines
    code->setMarginTop(8);
    steps->addView(code);
    if (!offer.fingerprint.empty()) {
        add_label(steps, kit_text::str("signin/key"), cadran::kit::TEXT_BODY, "cadran/text2", 20);
        add_label(steps, offer.fingerprint, cadran::kit::TEXT_LEAD, "cadran/text", 6);
    }
    this->progress = add_label(steps, "", cadran::kit::TEXT_NOTE, "cadran/text3", 22);
    // The larger texts stop where the steps still fit beside the QR code: the
    // focus is on the other side, nothing here could be scrolled to.
    for (aurore::View* v : steps->getChildren())
        if (auto* l = dynamic_cast<aurore::Label*>(v)) l->setFontScaleMax(MAX_SCALE);
    card->addView(steps);
    body->addView(card);
    this->tick_text();
}

void SignInActivity::build_outcome()
{
    const sign_in::State& s = this->state;
    std::string           title, text;
    switch (s.phase) {
        case Phase::CONNECTING: title = kit_text::str("signin/connecting", service.server); break;
        case Phase::CHECKING_INVITATION: title = kit_text::str("signin/checking"); break;
        case Phase::APPROVED:
            title = kit_text::str("signin/approved", service.server);
            if (!service.device.empty()) text = kit_text::str("signin/approved_text", service.device);
            break;
        case Phase::DENIED:
            title = kit_text::str("signin/denied");
            text  = kit_text::str("signin/denied_text");
            break;
        case Phase::EXPIRED:
            title = kit_text::str("signin/expired");
            text  = kit_text::str("signin/expired_text");
            break;
        case Phase::INVITATION_REFUSED:
            title = kit_text::str("signin/invitation_refused");
            text  = kit_text::str("signin/invitation_refused_text");
            break;
        case Phase::UNREACHABLE:
            title = kit_text::str("signin/unreachable", service.server);
            text  = kit_text::str("signin/unreachable_text");
            break;
        case Phase::INSECURE:
            title = kit_text::str("signin/insecure");
            text  = kit_text::str("signin/insecure_text");
            break;
        case Phase::KEY_CHANGED:
            title = kit_text::str("signin/key_changed");
            text  = kit_text::str("signin/key_changed_text");
            break;
        default: title = kit_text::str("signin/failed"); break;
    }

    const Look   look = look_of(s.phase);
    aurore::Box* card = cadran::kit::top_card(false);
    card->setAlignItems(aurore::AlignItems::CENTER);
    card->setJustifyContent(aurore::JustifyContent::CENTER);
    card->setMinHeight(316);   // the card with the QR code's: the screen does not jump
    card->addView(badge(cadran::kit::icon(look.icon, 30, look.ink), 68, 34, look.ground));
    const auto centred = [card](const std::string& words, float size, const char* color, float top) {
        aurore::Label* l = add_label(card, words, size, color, top);
        l->setHorizontalAlign(aurore::HorizontalAlign::CENTER);
        l->setAlignSelf(aurore::AlignSelf::STRETCH);
    };
    centred(title, cadran::kit::TEXT_TITLE, "cadran/text", 18);
    if (!text.empty()) centred(text, cadran::kit::TEXT_BODY, "cadran/text2", 12);
    if (s.phase == Phase::KEY_CHANGED) {
        if (!s.known_key.empty()) centred(kit_text::str("signin/key_known", s.known_key), cadran::kit::TEXT_BODY, "cadran/text", 14);
        if (!s.seen_key.empty()) centred(kit_text::str("signin/key_seen", s.seen_key), cadran::kit::TEXT_BODY, "cadran/coral", 4);
    }
    if (!s.detail.empty()) centred(s.detail, cadran::kit::TEXT_META, "cadran/text3", 12);
    body->addView(card);
}

// What can be done now: always one line at least, for the focus.
void SignInActivity::build_side()
{
    side->clearViews(true);
    const Phase phase = this->state.phase;
    const bool  over = sign_in::settled(phase);
    this->getContentView()->updateActionHint(
        aurore::BUTTON_B, kit_text::str(phase == Phase::APPROVED ? "signin/continue" : over ? "signin/back" : "signin/cancel"));

    if (phase == Phase::APPROVED) {
        this->add_row("check", kit_text::str("signin/continue"), "", [this]() { this->close(true); });
    } else {
        if (phase == Phase::INVITATION_REFUSED) {
            this->add_row("key", kit_text::str("signin/invitation_again"), "", [this]() { this->ask_invitation(); });
            this->add_row("phone", kit_text::str("signin/use_code"), "", [this]() { this->begin(); });
        } else if (over && phase != Phase::INSECURE) {
            const bool fresh = phase == Phase::DENIED || phase == Phase::EXPIRED;
            this->add_row("refresh", kit_text::str(fresh ? "signin/new_code" : "signin/retry"), "", [this]() { this->begin(); });
        }
        const bool reachable = phase == Phase::WAITING || phase == Phase::DENIED || phase == Phase::EXPIRED;
        if (service.invitation && reachable)
            this->add_row("key", kit_text::str("signin/invitation"), kit_text::str("signin/invitation_note"),
                          [this]() { this->ask_invitation(); });
        if (service.rename && phase == Phase::WAITING)
            this->add_row("pencil", kit_text::str("signin/device"), service.device, [this]() { this->ask_device(); });
        // B does it everywhere; a line of its own when there is no other.
        if (side->getChildren().empty())
            this->add_row(nullptr, kit_text::str(over ? "signin/back" : "signin/cancel"), "", [this]() { this->close(false); });
        if (!over) {
            aurore::Label* note = add_label(side, service.note.empty() ? kit_text::str("signin/note") : service.note,
                                            cadran::kit::TEXT_META, "cadran/text3", 6);
            note->setMarginLeft(4);
        }
    }
    aurore::Application::giveFocus(side->getChildren()[0]);
}

void SignInActivity::add_row(const char* icon, const std::string& title, const std::string& text, std::function<void()> act)
{
    aurore::Box* row = cadran::kit::card(true, false);
    row->setAxis(aurore::Axis::ROW);
    row->setAlignItems(aurore::AlignItems::CENTER);
    row->setPadding(14, 18, 14, 18);
    row->setMarginBottom(12);
    if (icon) row->addView(cadran::kit::icon(icon, 22, "cadran/teal"));
    auto* words = new aurore::Box(aurore::Axis::COLUMN);
    words->setAlignItems(aurore::AlignItems::STRETCH);
    words->setWidth(0);
    words->setGrow(1);
    words->setMarginLeft(icon ? 14 : 0);
    add_label(words, title, cadran::kit::TEXT_LEAD, "cadran/text");
    if (!text.empty()) add_label(words, text, cadran::kit::TEXT_META, "cadran/text2", 2);
    row->addView(words);
    // The line may go with what it does (a new state): run once the press is over.
    row->registerClickAction([this, act = std::move(act)](aurore::View*) {
        aurore::sync(ui::guarded(this->alive, act));
        return true;
    });
    row->addGestureRecognizer(new aurore::TapGestureRecognizer(row));
    side->addView(row);
}

void SignInActivity::ask_invitation()
{
    ui::prompt_text(kit_text::str("signin/invitation_prompt"), "", sign_in::INVITATION_MAX_TYPED,
                    ui::guarded(this->alive, [this](const std::string& typed) {
                        if (this->state.phase == Phase::APPROVED) return;   // accepted on the phone meanwhile
                        const std::string code = sign_in::invitation_code(typed);
                        klog::debug("sign-in", "invitation typed: {} character(s), {}", typed.size(), code.empty() ? "no code" : "a code");
                        if (code.empty()) return ui::error(kit_text::str("signin/invitation_bad"));
                        this->begin(code);
                    }));
}

void SignInActivity::ask_device()
{
    ui::prompt_text(kit_text::str("signin/device"), service.device, sign_in::DEVICE_MAX,
                    ui::guarded(this->alive, [this](const std::string& typed) {
                        const std::string name = sign_in::device_name(typed);
                        if (this->state.phase == Phase::APPROVED || name.empty() || name == service.device) return;
                        klog::info("sign-in", "console renamed, asking for a new code");
                        service.device = name;
                        service.rename(name);
                        this->begin();   // the server was told the old one
                    }));
}

void SignInActivity::tick()
{
    this->tick_text();
    aurore::delay(TICK_MS, ui::guarded(this->alive, [this]() { this->tick(); }));
}

void SignInActivity::tick_text()
{
    if (!this->progress) return;
    const int   minutes = sign_in::minutes_left(this->state.deadline, now());
    std::string text = kit_text::str(this->state.retrying ? "signin/retrying" : "signin/waiting_last");
    if (!this->state.retrying && minutes > 0) text = kit_text::str("signin/waiting", minutes);
    if (text == this->progress->getFullText()) return;
    this->progress->setText(text);
    this->progress->setThemeColor("textColor", this->state.retrying ? "cadran/amber" : "cadran/text3");
}

// Signed in: on with it after a moment, unless something is over this screen.
void SignInActivity::close_later()
{
    aurore::delay(APPROVED_MS, ui::guarded(this->alive, [this]() {
        const auto stack = aurore::Application::getActivitiesStack();
        if (!stack.empty() && stack.back() == this) this->close(true);
        else this->close_later();
    }));
}

void SignInActivity::close(bool signed_in)
{
    if (this->closing) return;
    this->closing = true;
    s_open.reset();   // `done` may open another
    if (given_up) *given_up = true;
    klog::info("sign-in", "screen closed: {}", signed_in ? "signed in" : "not signed in");
    auto done = service.done;
    aurore::Application::popActivity(aurore::TransitionAnimation::FADE, [done, signed_in]() {
        if (done) done(signed_in);
    });
}
