// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "activity/sign_in_activity.hpp"

#include <chrono>
#include <thread>
#include <utility>

#include <aurore/cadran/ui/cadran_kit.hpp>
#include <aurore/cadran/util/safe_text.hpp>
#include <aurore/cadran/util/text.hpp>

#include "activity/sharing_choices_activity.hpp"
#include "kit_text.hpp"
#include "ui/haptics.hpp"
#include "ui/ui.hpp"
#include "util/klog.hpp"
#include "view/server_card.hpp"

using server_card::add_label;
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
        case Phase::MAINTENANCE: return { "tools", "cadran/teal", "cadran/teal_soft" };
        case Phase::INSECURE_PAGE:
        case Phase::INSECURE:    return { "unlock", "cadran/coral", "cadran/coral_soft" };
        case Phase::KEY_CHANGED: return { "key", "cadran/coral", "cadran/coral_soft" };
        case Phase::AGREEMENT:   return { "shield", "cadran/teal", "cadran/teal_soft" };
        case Phase::NOT_AGREED:  return { "shield", "cadran/amber", "cadran/amber_surf" };
        case Phase::OUTDATED:    return { "download", "cadran/amber", "cadran/amber_surf" };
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

// A new attempt; the one under way, if any, is given up. A new code keeps what
// was agreed to for the one before: the person is not asked twice.
void SignInActivity::begin(const std::string& code, std::optional<sharing::Items> yes, std::optional<services::Set> accepted)
{
    if (given_up) *given_up = true;
    given_up = std::make_shared<std::atomic<bool>>(false);
    this->invitation = code;
    this->agreed     = yes;
    this->services   = accepted;

    sign_in::State first;
    first.phase = code.empty() ? Phase::CONNECTING : Phase::CHECKING_INVITATION;
    this->update(first);

    ui::in_background("Sign-in", [this, weak = ui::Weak(alive), stop = given_up, start = service.start,
                                  request = sign_in::Request{ service.device, code, yes, accepted }]() {
        const sign_in::Clock ticks{ now, [stop](int seconds) {
                                       for (int i = 0; i < seconds * 10 && !*stop && !ui::quitting(); i++)
                                           std::this_thread::sleep_for(std::chrono::milliseconds(100));
                                       return !*stop && !ui::quitting();
                                   } };
        sign_in::run(start, request, ticks, [this, weak, stop](const sign_in::State& s) {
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
    const bool seen = next.seen && !this->state.seen;
    this->state     = std::move(next);
    if (seen) ui::haptic(haptics::Event::DONE);   // something happened on the other side: look at the server's page
    if (same) return this->tick_text();
    const Phase at = this->state.phase;
    if (sign_in::settled(at) && at != Phase::APPROVED && at != Phase::AGREEMENT) ui::haptic(haptics::Event::ERROR);

    this->progress = nullptr;
    this->left     = nullptr;
    this->clock    = nullptr;
    body->clearViews(true);
    if (this->state.phase == Phase::WAITING) this->build_offer();
    else this->build_outcome();
    this->build_side();
}

void SignInActivity::build_head()
{
    const server_space::Server server{ .name = service.server, .address = service.address, .provider = service.provider };
    aurore::View* mark = service.icon.empty()
                             ? server_card::logo(service.logo, service.server, 60)
                             : server_card::badge(cadran::kit::icon(service.icon.c_str(), 30, "cadran/teal"), 60, cadran::kit::RADIUS_ROW, "cadran/teal_soft");
    server_card::fill_head(head, mark, service.server, server_card::provided_by(server));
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
        add_label(steps, kit_text::str(offer.plain ? "clear/own_key" : "signin/key"), cadran::kit::TEXT_BODY, "cadran/text2", 20);
        add_label(steps, offer.fingerprint, cadran::kit::TEXT_LEAD, "cadran/text", 6);
    }
    if (offer.plain) add_label(steps, kit_text::str("clear/server_sentence"), cadran::kit::TEXT_BODY, "cadran/amber", 12);
    // The larger texts stop where the steps still fit beside the QR code: the
    // focus is on the other side, nothing here could be scrolled to.
    for (aurore::View* v : steps->getChildren())
        if (auto* l = dynamic_cast<aurore::Label*>(v)) l->setFontScaleMax(MAX_SCALE);
    card->addView(steps);
    body->addView(card);
    this->build_status(body);
    this->tick_text();
}

// Where the pairing stands, under the code: the ring, the words, the time left.
void SignInActivity::build_status(aurore::Box* into)
{
    aurore::Box* strip = cadran::kit::top_card(false);
    strip->setAxis(aurore::Axis::ROW);
    strip->setAlignItems(aurore::AlignItems::CENTER);
    strip->setMarginTop(14);
    this->clock = new PairingClock(52);
    strip->addView(this->clock);
    auto* words = new aurore::Box(aurore::Axis::COLUMN);
    words->setAlignItems(aurore::AlignItems::STRETCH);
    words->setWidth(0);
    words->setGrow(1);
    words->setMarginLeft(18);
    words->setMarginRight(18);
    this->progress = add_label(words, "", cadran::kit::TEXT_BODY, "cadran/text");
    add_label(words, kit_text::str("signin/left_note"), cadran::kit::TEXT_META, "cadran/text3", 4);
    strip->addView(words);
    this->left = cadran::kit::display("", 30, "cadran/teal");
    this->left->setSingleLine(true);
    this->left->setShrink(0);
    strip->addView(this->left);
    into->addView(strip);
}

// What the server requires before a code, on the sharing screen: every line
// named, the required ones locked. Nothing was sent, and a refusal sends nothing.
void SignInActivity::show_terms()
{
    if (!this->state.terms) return;
    klog::info("sign-in", "the server's terms shown");
    SharingChoicesActivity::Service s;
    s.server.name    = service.server;
    s.server.address = service.address;
    s.server.logo    = service.logo;
    s.asked          = *this->state.terms;
    s.services       = this->state.services;
    s.terms          = SharingChoicesActivity::Service::Asks::BEFORE_CODE;
    s.allowed        = service.allowed;
    // Told just before picked(), by the same answer.
    auto accepted      = std::make_shared<services::Set>();
    s.picked_services  = [accepted](services::Set yes) { *accepted = yes; };
    s.backups_elsewhere = service.backups_elsewhere;
    s.picked            = ui::guarded(this->alive, [this, accepted](sharing::Items yes) {
        klog::info("sign-in", "terms agreed to: [{}], services [{}], a code is asked for", sharing::names(yes), services::names(*accepted));
        this->begin(this->invitation, yes, *accepted);
    });
    s.refused = ui::guarded(this->alive, [this]() {
        klog::info("sign-in", "terms refused: no code asked for, nothing sent");
        sign_in::State next = this->state;
        next.phase          = Phase::NOT_AGREED;
        this->update(std::move(next));
    });
    aurore::Application::pushActivity(new SharingChoicesActivity(std::move(s)));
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
        case Phase::MAINTENANCE:
            title = kit_text::str("maintenance/title", service.server);
            text  = kit_text::str("maintenance/sign_in");
            break;
        case Phase::INSECURE:
            title = kit_text::str("signin/insecure");
            text  = kit_text::str("signin/insecure_text");
            break;
        case Phase::INSECURE_PAGE:
            title = kit_text::str("signin/insecure_page");
            text  = kit_text::str("signin/insecure_page_text", service.server);
            break;
        case Phase::KEY_CHANGED:
            title = kit_text::str("signin/key_changed");
            text  = kit_text::str("signin/key_changed_text");
            break;
        case Phase::AGREEMENT:
            title = kit_text::str("terms/first", service.server);
            text  = kit_text::str("terms/first_text");
            break;
        case Phase::NOT_AGREED:
            title = kit_text::str("terms/refused");
            text  = kit_text::str("terms/refused_text", service.server);
            break;
        case Phase::OUTDATED:
            title = kit_text::str("terms/older");
            text  = kit_text::str("terms/older_text", service.server);
            break;
        default: title = kit_text::str("signin/failed"); break;
    }

    const Look look = look_of(s.phase);
    // The card with the QR code's height: the screen does not jump.
    aurore::Box* card = server_card::outcome({ look.icon, look.ink, look.ground, title, text, "" });
    if (s.phase == Phase::KEY_CHANGED) {
        if (!s.known_key.empty()) server_card::add_centred(card, kit_text::str("signin/key_known", s.known_key), cadran::kit::TEXT_BODY, "cadran/text", 14);
        if (!s.seen_key.empty()) server_card::add_centred(card, kit_text::str("signin/key_seen", s.seen_key), cadran::kit::TEXT_BODY, "cadran/coral", 4);
    }
    if (!s.detail.empty()) server_card::add_centred(card, s.detail, cadran::kit::TEXT_META, "cadran/text3", 12);
    body->addView(card);
}

// What can be done now: always one line at least, for the focus.
void SignInActivity::build_side()
{
    side->clearViews(true);
    const Phase phase = this->state.phase;
    const bool  over = sign_in::settled(phase);
    // A code on screen is kept: leaving gives nothing up.
    const bool back = over || phase == Phase::WAITING;
    this->getContentView()->updateActionHint(
        aurore::BUTTON_B, kit_text::str(phase == Phase::APPROVED ? "signin/continue" : back ? "signin/back" : "signin/cancel"));

    if (phase == Phase::APPROVED) {
        this->add_row("check", kit_text::str("signin/continue"), "", [this]() { this->close(true); });
    } else if (phase == Phase::AGREEMENT || phase == Phase::NOT_AGREED) {
        this->add_row("list", kit_text::str(phase == Phase::AGREEMENT ? "terms/see" : "terms/see_again"), "", [this]() { this->show_terms(); });
        this->add_row(nullptr, kit_text::str("signin/back"), "", [this]() { this->close(false); });
    } else if (phase == Phase::OUTDATED) {
        this->add_row(nullptr, kit_text::str("signin/back"), "", [this]() { this->close(false); });
    } else {
        if (phase == Phase::INVITATION_REFUSED) {
            this->add_row("key", kit_text::str("signin/invitation_again"), "", [this]() { this->ask_invitation(); });
            this->add_row("phone", kit_text::str("signin/use_code"), "", [this]() { this->begin({}, this->agreed, this->services); });
        } else if (over && phase != Phase::INSECURE) {
            const bool fresh = phase == Phase::DENIED || phase == Phase::EXPIRED;
            this->add_row("refresh", kit_text::str(fresh ? "signin/new_code" : "signin/retry"), "", [this]() { this->begin({}, this->agreed, this->services); });
        }
        const bool reachable = phase == Phase::WAITING || phase == Phase::DENIED || phase == Phase::EXPIRED;
        if (service.invitation && reachable)
            this->add_row("key", kit_text::str("signin/invitation"), kit_text::str("signin/invitation_note"),
                          [this]() { this->ask_invitation(); });
        if (service.rename && phase == Phase::WAITING)
            this->add_row("pencil", kit_text::str("signin/device"), service.device, [this]() { this->ask_device(); });
        // B does it everywhere; a line of its own when there is no other.
        if (side->getChildren().empty())
            this->add_row(nullptr, kit_text::str(back ? "signin/back" : "signin/cancel"), "", [this]() { this->close(false); });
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
    // The line may go with what it does (a new state): run once the press is over.
    side->addView(server_card::action({ icon, title, text, std::move(act) }, this->alive));
}

void SignInActivity::ask_invitation()
{
    ui::prompt_text(kit_text::str("signin/invitation_prompt"), "", sign_in::INVITATION_MAX_TYPED,
                    ui::guarded(this->alive, [this](const std::string& typed) {
                        if (this->state.phase == Phase::APPROVED) return;   // accepted on the phone meanwhile
                        const std::string code = sign_in::invitation_code(typed);
                        klog::debug("sign-in", "invitation typed: {} character(s), {}", typed.size(), code.empty() ? "no code" : "a code");
                        if (code.empty()) return ui::error(kit_text::str("signin/invitation_bad"));
                        this->begin(code, this->agreed, this->services);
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
                        this->begin({}, this->agreed, this->services);   // the server was told the old one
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
    const sign_in::State& s = this->state;
    const int64_t         at = now();
    const float           share = sign_in::share_left(s.deadline, at, s.offer.expires_in);
    const bool            low = s.retrying || share <= 0.1f;
    if (this->clock)
        this->clock->set(share, s.retrying ? PairingClock::Mood::TROUBLE : s.seen ? PairingClock::Mood::SEEN : PairingClock::Mood::WAITING);
    if (this->left) {
        const std::string time = sign_in::clock_left(s.deadline, at);
        if (time != this->left->getFullText()) this->left->setText(time);
        this->left->setThemeColor("textColor", low ? "cadran/amber" : "cadran/teal");
    }
    const std::string text = kit_text::str(s.retrying ? "signin/retrying" : s.seen ? "signin/seen" : "signin/waiting_code");
    if (text == this->progress->getFullText()) return;
    this->progress->setText(text);
    this->progress->setThemeColor("textColor", s.retrying ? "cadran/amber" : "cadran/text");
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
