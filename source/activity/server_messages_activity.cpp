// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "activity/server_messages_activity.hpp"

#include <algorithm>
#include <format>
#include <utility>

#include <aurore/cadran/ui/cadran_kit.hpp>
#include <aurore/cadran/ui/cadran_modal.hpp>

#include "activity/message_poster_activity.hpp"
#include "core/platform.h"
#include "kit_text.hpp"
#include "ui/haptics.hpp"
#include "ui/ui.hpp"
#include "util/klog.hpp"
#include "view/server_card.hpp"

using namespace aurore::literals;
using server_space::Got;
using server_space::Message;
using server_space::Sent;

namespace
{
// Built at once, the older ones a press away: each is a handful of views.
constexpr size_t PAGE = 40;
// A bubble never taller than the screen: the focus moves from one to the next.
// Its sizes are those of the preview the server's administrators have.
constexpr int    BUBBLE_LINES = 9;
constexpr int    LINES_UNDER = 5;   // with an image under them
constexpr int    COLUMNS = 62;      // of a line
constexpr float  BUBBLE_WIDTH = 680;
constexpr float  BUBBLE_SIDE = 18;
constexpr float  FROM = 16;
constexpr float  IMAGE_WIDTH = 420, IMAGE_HEIGHT = 210;
constexpr int    SIGHT_MS = 700;
// What the console's keyboard takes comfortably, whatever the server allows.
constexpr size_t KEYBOARD_MAX = 500;

ServerMessagesActivity* s_open = nullptr;   // the last one opened

// A new one for each text: 32 hex digits.
std::string new_key()
{
    unsigned char bytes[16] = {};
    if (!platform_random(bytes, sizeof(bytes))) klog::warn("messages", "no random bytes for a message's key");
    std::string out;
    for (unsigned char b : bytes) out += std::format("{:02x}", b);
    return out;
}

std::string head_of(const Message& m)
{
    const std::string when = server_card::clock(m.when);
    std::string       who;
    if (m.mine) who = m.device.empty() ? kit_text::str("messages/you") : kit_text::str("messages/you_from", m.device);
    else if (m.everyone) who = m.author.empty() ? kit_text::str("messages/everyone") : kit_text::str("messages/everyone") + " · " + m.author;
    else who = m.author.empty() ? kit_text::str("messages/server") : m.author;
    return when.empty() ? who : who + " · " + when;
}
}   // namespace

ServerMessagesActivity::ServerMessagesActivity(Service s) : service(std::move(s)), shown(PAGE)
{
    server_space::sanitize(&service.server);
    s_open = this;
}

ServerMessagesActivity::~ServerMessagesActivity()
{
    if (s_open == this) s_open = nullptr;
}

void ServerMessagesActivity::refresh()
{
    if (!s_open) return;
    klog::debug("messages", "told of a new message");
    s_open->load(true);
}

void ServerMessagesActivity::onContentAvailable()
{
    klog::info("messages", "messages opened: writing {}, older {}, removal {}", (bool)service.send, (bool)service.older, (bool)service.remove);
    server_card::fill_head(head, server_card::logo(service.server.logo, service.server.name, 48), service.server.name, kit_text::str("messages/who_reads"));
    this->registerAction("hints/back"_i18n, aurore::BUTTON_B, [this](aurore::View*) {
        this->leave();
        return true;
    });
    this->registerAction("hints/refresh"_i18n, aurore::BUTTON_Y, [this](aurore::View*) {
        this->load();
        return true;
    });
    if (service.host.settings)
        this->registerAction(kit_text::str("messages/settings"), aurore::BUTTON_START, [this](aurore::View*) {
            service.host.settings();
            return true;
        });
    this->fill(true);
    this->load();
    if (service.host.seen) {
        sight_timer.setCallback([this]() { this->look(); });
        sight_timer.start(SIGHT_MS);
    }
    if (service.every <= 0) return;
    look_timer.setPeriod((aurore::Time)service.every * 1000);
    look_timer.setCallback([this]() {
        if (ui::has_focus(this) && this->loaded && (this->reply.got == Got::OK || this->reply.got == Got::SUSPENDED)) this->load(true);
    });
    look_timer.start();
}

std::string ServerMessagesActivity::focused_message()
{
    if (!ui::has_focus(this)) return "";
    for (aurore::View* v = aurore::Application::getCurrentFocus(); v; v = v->getParent())
        if (v->getId().starts_with("msg:")) return v->getId().substr(4);
    return "";
}

void ServerMessagesActivity::load(bool quiet)
{
    if (this->loading) {
        this->again = true;
        return;
    }
    if (!service.load) return;
    this->loading = true;
    if (this->loaded && this->reply.got != Got::OK) {
        this->loaded = false;
        this->fill(true);
    }
    klog::debug("messages", "asking for the messages");
    ui::in_background("Messages", [this, weak = ui::Weak(alive), load = service.load, quiet]() {
        server_space::ConversationReply answer = load();
        server_space::sanitize(&answer.conversation);
        aurore::sync(ui::guarded(weak, [this, answer = std::move(answer), quiet]() {
            this->loading  = false;
            const bool had = this->loaded && this->reply.got == Got::OK;
            if (answer.got == Got::OK)
                klog::debug("messages", "{} message(s), {} unread, more {}", answer.conversation.messages.size(),
                            server_space::unread(answer.conversation), answer.conversation.more);
            else klog::warn("messages", "messages not read: {}", server_space::name(answer.got));
            if (had && server_space::may_pass(answer.got)) {
                // What is there stays; asked for by hand, the reason is said.
                if (!quiet) ui::refuse(server_card::outcome_of(answer.got, service.server.name, "").title);
            } else {
                const server_space::Conversation before = had ? this->reply.conversation : server_space::Conversation{};
                if (had) server_space::renew(&this->reply.conversation, answer.conversation);
                else this->reply = answer;
                this->reply.got    = answer.got;
                this->reply.detail     = answer.detail;
                this->reply.suspension = answer.suspension;
                this->loaded       = true;
                const auto&       m = this->reply.conversation.messages;
                const std::string newest = before.messages.empty() ? "" : before.messages.back().id;
                if (!had) this->shown = PAGE;
                if (!had || answer.got != Got::OK) {
                    this->fill(true);
                } else if (this->reply.conversation != before) {
                    // A new one is shown, but never taken from under the eyes of
                    // someone who reads an earlier one.
                    const std::string on = this->focused_message();
                    const bool        moved = m.empty() || m.back().id != newest;
                    if (moved && (on.empty() || on == newest)) this->fill(true);
                    else this->fill(false, on);
                }
                if (!m.empty() && m.back().id != this->read_id && server_space::unread(this->reply.conversation) > 0 && service.mark_read) {
                    this->read_id = m.back().id;
                    ui::in_background("Messages read", [id = this->read_id, mark = service.mark_read]() {
                        if (mark(id)) klog::debug("messages", "said read");
                        else klog::warn("messages", "could not be said read");
                    });
                }
            }
            if (std::exchange(this->again, false)) this->load();
            // Never by itself over someone who only reads: a look nobody asked for says it on its card.
            if (!quiet && this->lead.open(server_space::owes(answer.got) && service.agreement)) this->agree([this]() { this->load(); });
        }));
    });
}

void ServerMessagesActivity::load_older()
{
    server_space::Conversation& c = this->reply.conversation;
    if (c.messages.empty()) return;
    const size_t      hidden = c.messages.size() - std::min(this->shown, c.messages.size());
    const std::string first = c.messages[hidden].id;
    if (hidden > 0 || !service.older) {   // here already
        this->shown += PAGE;
        return this->fill(false, first);
    }
    if (this->loading) return;
    this->loading = true;
    klog::debug("messages", "asking for older messages");
    ui::in_background("Older messages", [this, weak = ui::Weak(alive), older = service.older, first]() {
        server_space::ConversationReply answer = older(first);
        aurore::sync(ui::guarded(weak, [this, answer = std::move(answer), first]() {
            this->loading = false;
            if (answer.got == Got::OK) {
                const size_t before = this->reply.conversation.messages.size();
                server_space::prepend(&this->reply.conversation, answer.conversation);
                const size_t now = this->reply.conversation.messages.size();
                if (now == before) this->reply.conversation.more = false;   // else asked for ever
                klog::debug("messages", "{} older message(s)", now - std::min(before, now));
                this->shown += PAGE;
                this->fill(false, first);
            } else {
                klog::warn("messages", "older messages not read: {}", server_space::name(answer.got));
                ui::refuse(server_card::outcome_of(answer.got, service.server.name, "").title);
            }
            if (std::exchange(this->again, false)) this->load();
        }));
    });
}

void ServerMessagesActivity::fill(bool to_bottom, const std::string& focus_id)
{
    const bool mine = ui::has_focus(this) || !aurore::Application::getCurrentFocus();
    this->focus_on  = nullptr;
    ui::batch_layout(list, [this, &focus_id]() {
        list->clearViews(true);
        this->whole.clear();
        const server_space::Conversation& c = this->reply.conversation;
        if (!this->loaded || this->reply.got != Got::OK || c.messages.empty()) return this->add_notice();
        const size_t from = c.messages.size() - std::min(this->shown, c.messages.size());
        if (from > 0 || (c.more && service.older)) {
            aurore::Box* row = server_card::action({ "history", kit_text::str("messages/older"), "", [this]() { this->load_older(); } }, this->alive);
            row->setAlignSelf(aurore::AlignSelf::CENTER);
            row->setWidth(420);
            list->addView(row);
        }
        for (size_t i = from; i < c.messages.size(); i++) this->add_message(c.messages[i], focus_id);
        // Up from the line to write goes to the newest one.
        list->setDefaultFocusedIndex((int)list->getChildren().size() - 1);
    });
    this->fill_foot();
    if (mine) {
        aurore::View* to = this->focus_on ? this->focus_on : foot->getDefaultFocus();
        if (!to) to = list->getDefaultFocus();
        if (to) aurore::Application::giveFocus(to);
    }
    if (to_bottom) this->scroll_to_bottom();
}

void ServerMessagesActivity::scroll_to_bottom()
{
    // Once laid out.
    aurore::sync(ui::guarded(this->alive, [this]() {
        frame->setContentOffsetY(std::max(0.0f, list->getHeight() - frame->getHeight()), false);
    }));
}

// Instead of the messages: loading, none yet, or no answer.
void ServerMessagesActivity::add_notice()
{
    constexpr float HEIGHT = 240;
    if (!this->loaded) {
        list->addView(server_card::outcome({ .title = kit_text::str("messages/loading"), .text = "", .detail = "" }, HEIGHT));
        return;
    }
    if (this->reply.got == Got::OK) {
        const bool writes = service.send && this->reply.conversation.can_write;
        list->addView(server_card::outcome({ "bell", "cadran/teal", "cadran/teal_soft", kit_text::str("messages/empty"),
                                             kit_text::str(writes ? "messages/empty_text" : "messages/empty_read_only"), "" }, HEIGHT));
        return;
    }
    list->addView(server_card::outcome(server_card::outcome_of(this->reply.got, service.server.name, this->reply.detail, this->reply.suspension), HEIGHT));
}

void ServerMessagesActivity::add_message(const Message& m, const std::string& focus_id)
{
    const bool quiet = m.parts.level == rich_message::Level::QUIET;
    aurore::Box* bubble = cadran::kit::card(false, false);
    bubble->setId("msg:" + m.id);
    bubble->setPadding(0);
    bubble->setMarginBottom(14);
    bubble->setMaxWidth(BUBBLE_WIDTH);
    bubble->setAlignSelf(m.mine ? aurore::AlignSelf::FLEX_END : aurore::AlignSelf::FLEX_START);
    bubble->setThemeColor("backgroundColor", m.mine ? "cadran/teal_soft" : m.important ? "cadran/amber_surf" : "cadran/surf");
    if (m.important) bubble->setThemeColor("borderColor", "cadran/amber");

    // What the focus takes: the message, its buttons apart.
    auto* said = new aurore::Box(aurore::Axis::COLUMN);
    said->setAlignItems(aurore::AlignItems::STRETCH);
    said->setPadding(12, BUBBLE_SIDE, 14, BUBBLE_SIDE);
    said->setFocusable(true);
    said->setHideHighlightBackground(true);
    said->setHighlightCornerRadius(cadran::kit::corner(cadran::kit::RADIUS_CARD));
    said->setAccessibilityRole(aurore::AccessibilityRole::CELL);

    auto* line = new aurore::Box(aurore::Axis::ROW);
    line->setAlignItems(aurore::AlignItems::CENTER);
    if (m.everyone || m.important) {
        aurore::View* icon = cadran::kit::icon(m.important ? "alert" : "bell", 16, m.important ? "cadran/amber" : "cadran/teal");
        icon->setMarginRight(8);
        line->addView(icon);
    }
    aurore::Label* who = server_card::add_label(line, head_of(m), FROM, "cadran/text2");
    who->setSingleLine(true);
    who->setShrink(1);
    std::string state;
    if (m.important) state = kit_text::str("messages/important");
    else if (m.unread && !quiet) state = kit_text::str("messages/new");
    if (!state.empty()) {
        aurore::Label* l = server_card::add_label(line, state, FROM, m.important ? "cadran/amber" : "cadran/teal");
        l->setMarginLeft(8);
        l->setFontWeight(700);
        l->setSingleLine(true);
        l->setShrink(0);
    }
    said->addView(line);

    const float               width = BUBBLE_WIDTH - 2 * BUBBLE_SIDE;
    const message_view::Style style = message_view::bubble_style(width);
    const bool                pictured = message_view::has_picture(service.host, m);
    bool                      cut = false;
    aurore::Box* words = message_view::words(rich_message::excerpt(rich_message::blocks_of(m.parts, m.body), pictured ? LINES_UNDER : BUBBLE_LINES, COLUMNS, &cut), style);
    words->setMarginTop(10);
    said->addView(words);
    if (pictured) {
        const rich_message::Image& i = *m.parts.image;
        const float wide = std::min(IMAGE_WIDTH, (float)i.width);
        auto*       held = new aurore::Box(aurore::Axis::ROW);
        held->setMarginTop(10);
        held->addView(message_view::picture(service.host, i, wide, std::min(IMAGE_HEIGHT, wide * (float)i.height / (float)i.width), 12,
                                            ui::guarded(this->alive, [held]() { held->setVisibility(aurore::Visibility::GONE); })));
        said->addView(held);
    }
    if (!m.about.empty()) {
        aurore::Label* about = server_card::add_label(said, kit_text::str("messages/about", m.about), cadran::kit::TEXT_META, "cadran/text2", 8);
        about->setSingleLine(true);
    }
    if (cut) {
        server_card::add_label(said, kit_text::str("messages/read_all"), cadran::kit::TEXT_META, "cadran/teal", 8);
        said->registerAction(kit_text::str("messages/read_all"), aurore::BUTTON_A, [this, m](aurore::View*) {
            this->read_all(m);
            return true;
        });
        said->addGestureRecognizer(new aurore::TapGestureRecognizer(said));
    } else if (!m.mine) {
        this->whole.emplace_back(m.id, words);
    }
    if (service.remove)
        bubble->registerAction(kit_text::str("messages/remove"), aurore::BUTTON_X, [this, id = m.id](aurore::View*) {
            this->ask_remove(id);
            return true;
        });
    bubble->addView(said);
    const auto put = [bubble, said](aurore::Box* row) {
        if (!row) return;
        said->setPaddingBottom(4);
        row->setMargins(6, BUBBLE_SIDE, 16, BUBBLE_SIDE);
        bubble->addView(row);
    };
    put(message_view::why_me(service.host, m, this->alive));
    put(message_view::buttons(service.host, service.server.name, m, style, this->alive, [this, id = m.id](const std::string& choice) { this->answered(id, choice); }));
    list->addView(bubble);
    if (m.id == focus_id) this->focus_on = said;
}

void ServerMessagesActivity::answered(const std::string& id, const std::string& choice)
{
    for (Message& m : this->reply.conversation.messages)
        if (m.id == id)
            for (rich_message::Button& b : m.parts.buttons)
                if (b.kind == rich_message::Button::Kind::ANSWER) b.chosen = choice;
    this->fill(false, id);
}

// Whole, and on the screen for two looks in a row: seen. Not one that goes by
// as its user scrolls, nor the start of a long one.
void ServerMessagesActivity::look()
{
    std::set<std::string> now;
    if (ui::has_focus(this))
        for (const auto& [id, view] : this->whole)
            if (!this->seen.contains(id) && view->getHeight() > 0 && view->getFrame().inscribed(frame->getFrame())) now.insert(id);
    for (const std::string& id : now)
        if (this->in_sight.contains(id)) {
            klog::verbose("messages", "a message was read here, whole");
            this->seen.insert(id);
            service.host.seen(id);
        }
    this->in_sight = std::move(now);
}

// The whole of a long message, on a screen of its own.
void ServerMessagesActivity::read_all(const Message& m)
{
    message_view::Host host = service.host;
    host.seen = [this, weak = ui::Weak(alive), say = service.host.seen](const std::string& id) {
        if (weak.expired() || !say || !this->seen.insert(id).second) return;
        say(id);
    };
    aurore::Application::pushActivity(new MessagePosterActivity(
        { service.server, host, m, nullptr, ui::guarded(this->alive, [this, id = m.id](const std::string& choice) { this->answered(id, choice); }) }));
}

// Under the messages: the line to write one, how the last one went, or what to
// do when there is no conversation.
void ServerMessagesActivity::fill_foot()
{
    foot->clearViews(true);
    const auto add = [this](const server_card::Action& a) {
        aurore::Box* row = server_card::action(a, this->alive);
        row->setMarginBottom(0);
        foot->addView(row);
    };
    const auto back = [&add]() { add({ nullptr, kit_text::str("signin/back"), "", []() { aurore::Application::popActivity(); } }); };
    if (!this->loaded) return back();
    if (this->reply.got != Got::OK) {
        const bool access = this->reply.got == Got::SIGNED_OUT || this->reply.got == Got::NOT_ALLOWED;
        if (this->reply.got == Got::NOT_OFFERED) return back();
        if (server_space::owes(this->reply.got)) {
            if (!service.agreement) return back();
            return add({ "shield", kit_text::str("terms/see"), "", [this]() { this->agree([this]() { this->load(); }); } });
        }
        if (!access) return add({ "refresh", kit_text::str("signin/retry"), "", [this]() { this->load(); } });
        if (service.sign_in_again) return add({ "key", kit_text::str("account/again"), "", [this]() { this->sign_in_again(); } });
        return back();
    }
    if (!service.send || !this->reply.conversation.can_write) {
        if (this->reply.conversation.messages.empty()) back();
        else server_card::add_label(foot, kit_text::str("messages/read_only"), cadran::kit::TEXT_META, "cadran/text3")->setMarginBottom(8);
        return;
    }
    bool cut = false;
    switch (this->writing) {
        case Writing::SENDING:
            add({ "upload", kit_text::str("messages/sending"), server_space::preview(this->draft.text, 1, 80, &cut), []() {} });
            break;
        case Writing::NOT_SENT:
            add({ "alert", this->not_sent, server_space::preview(this->draft.text, 1, 80, &cut), [this]() { this->not_sent_menu(); }, true });
            break;
        case Writing::IDLE:
            add({ "pencil", kit_text::str("messages/write"), "", [this]() { this->write(""); } });
            break;
    }
}

void ServerMessagesActivity::write(const std::string& initial)
{
    const size_t max = this->reply.conversation.max_bytes;
    ui::prompt_text(kit_text::str("messages/write_to", service.server.name), initial, (int)std::min(max, KEYBOARD_MAX),
                    ui::guarded(this->alive, [this](const std::string& typed) {
                        const std::string text = server_space::outgoing(typed);
                        if (text.empty() || this->writing == Writing::SENDING) return;
                        // Another text is another message: never the key of the one before.
                        this->draft = { text, new_key() };
                        this->send();
                    }));
}

void ServerMessagesActivity::send()
{
    if (this->draft.text.size() > this->reply.conversation.max_bytes) {   // letters of several bytes
        server_space::SendReply no;
        no.sent = Sent::TOO_LONG;
        return this->sent(no);
    }
    this->writing = Writing::SENDING;
    klog::info("messages", "sending a message ({} bytes)", this->draft.text.size());
    this->fill_foot();
    if (ui::has_focus(this)) aurore::Application::giveFocus(foot->getDefaultFocus());
    ui::in_background("Send a message", [this, weak = ui::Weak(alive), send = service.send, what = this->draft]() {
        const server_space::SendReply answer = send(what);
        aurore::sync(ui::guarded(weak, [this, answer]() { this->sent(answer); }));
    });
}

void ServerMessagesActivity::sent(const server_space::SendReply& answer)
{
    if (answer.sent == Sent::OK) {
        klog::info("messages", "message sent");
        this->writing = Writing::IDLE;
        this->draft   = {};
        Message kept  = answer.message;
        kept.mine     = true;
        const std::string id = kept.id;
        server_space::add(&this->reply.conversation, std::move(kept));
        const auto& m = this->reply.conversation.messages;
        // Asked before the server had it: that answer would take it away again.
        if (this->loading) this->again = true;
        this->fill(true);
        // An answer without the message as it is kept: read again.
        if (std::none_of(m.begin(), m.end(), [&id](const Message& x) { return x.id == id; })) this->load();
        return;
    }
    klog::warn("messages", "message not sent: {}{}{}", server_space::name(answer.sent), answer.detail.empty() ? "" : ": ", answer.detail);
    ui::haptic(haptics::Event::ERROR);
    this->writing = Writing::NOT_SENT;
    switch (answer.sent) {
        case Sent::TOO_LONG:    this->not_sent = kit_text::str("messages/too_long"); break;
        case Sent::TOO_MANY:
            this->not_sent = answer.wait > 0 ? kit_text::str("messages/too_many_wait", (std::min(answer.wait, 86400) + 59) / 60)
                                             : kit_text::str("messages/too_many");
            break;
        case Sent::UNREACHABLE: this->not_sent = kit_text::str("messages/not_sent_offline"); break;
        case Sent::MAINTENANCE: this->not_sent = kit_text::str("maintenance/not_sent"); break;
        case Sent::SIGNED_OUT:  this->not_sent = kit_text::str("messages/not_sent_closed"); break;
        case Sent::NOT_ALLOWED: this->not_sent = kit_text::str("messages/not_sent_right"); break;
        case Sent::NOT_OFFERED: this->not_sent = kit_text::str("messages/not_sent_off"); break;
        case Sent::TERMS:       this->not_sent = kit_text::str("terms/held"); break;
        case Sent::SUSPENDED:   this->not_sent = kit_text::str("account/suspended"); break;
        default:                this->not_sent = kit_text::str("messages/not_sent"); break;
    }
    this->fill_foot();
    if (ui::has_focus(this)) aurore::Application::giveFocus(foot->getDefaultFocus());
}

void ServerMessagesActivity::not_sent_menu()
{
    ui::pick_actions(this->not_sent,
                     { ui::Choice(kit_text::str("messages/try_again"), ui::guarded(this->alive, [this]() { this->send(); }), "refresh"),
                       ui::Choice(kit_text::str("messages/edit"), ui::guarded(this->alive, [this]() { this->write(this->draft.text); }), "pencil"),
                       ui::Choice(kit_text::str("messages/discard"), ui::guarded(this->alive, [this]() {
                           this->draft   = {};
                           this->writing = Writing::IDLE;
                           this->fill_foot();
                           aurore::Application::giveFocus(foot->getDefaultFocus());
                       }), "trash", "", "", ui::Choice::Tone::DANGER) });
}

void ServerMessagesActivity::agree(std::function<void()> then)
{
    if (!service.agreement) return;
    klog::info("messages", "the server waits for an agreement: what it requires is shown");
    service.agreement(ui::guarded(this->alive, std::move(then)));
}

void ServerMessagesActivity::ask_remove(const std::string& id)
{
    ui::confirm_danger(
        kit_text::str("messages/remove_ask") + "\n\n" + kit_text::str("messages/remove_text"), kit_text::str("messages/remove"),
        ui::guarded(this->alive, [this, id]() {
            ui::in_background("Remove a message", [this, weak = ui::Weak(alive), remove = service.remove, id]() {
                std::string why;
                const bool  ok = remove(id, &why);
                aurore::sync(ui::guarded(weak, [this, ok, why, id]() {
                    if (!ok) {
                        klog::warn("messages", "message not removed: {}", why);
                        if (why == server_space::WHY_TERMS) {
                            if (!service.agreement) return ui::error(kit_text::str("messages/remove_failed"), kit_text::str("terms/held"));
                            return this->agree([this, id]() { this->ask_remove(id); });
                        }
                        return ui::error(kit_text::str("messages/remove_failed"), why);
                    }
                    klog::debug("messages", "message removed");
                    auto& m = this->reply.conversation.messages;
                    // The focus on the one that takes its place.
                    std::string next;
                    for (size_t i = 0; i < m.size(); i++)
                        if (m[i].id == id && m.size() > 1) next = m[i + 1 < m.size() ? i + 1 : i - 1].id;
                    std::erase_if(m, [&id](const Message& x) { return x.id == id; });
                    this->fill(false, next);
                }));
            });
        }));
}

// A text not sent is not lost without a word.
void ServerMessagesActivity::leave()
{
    if (this->writing != Writing::NOT_SENT) {
        aurore::Application::popActivity();
        return;
    }
    ui::confirm_danger(kit_text::str("messages/leave_ask"), kit_text::str("messages/discard"),
                       ui::guarded(this->alive, []() { aurore::Application::popActivity(); }));
}

void ServerMessagesActivity::sign_in_again()
{
    aurore::Application::popActivity(aurore::TransitionAnimation::FADE, service.sign_in_again);
}
