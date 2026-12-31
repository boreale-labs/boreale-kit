// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#if __has_include(<lantern/rich_messages.hpp>)   // an app without it compiles this file to nothing
#include "lantern_kit/server_messages.hpp"

#include <algorithm>
#include <string_view>
#include <utility>

#include "util/date.hpp"
#include "lantern_kit/maintenance.hpp"
#include "util/klog.hpp"

namespace server_messages
{
using namespace lantern_kit;

namespace
{
using server_space::Got;
using server_space::Sent;

constexpr uint32_t         PER_PAGE = 50;
constexpr int              MAX_PAGES = 40;     // read again to find a message's place: as many as a screen holds, and more
constexpr int              MAX_WAIT = 86400;   // of a server that asks to wait
constexpr std::string_view RIGHT = "messages";

std::string text(const lantern::String& s) { return std::string(std::string_view(s)); }

Got got_of(const Connected& c)
{
    if (c.suspended) return Got::SUSPENDED;
    switch (c.status) {
        case Status::Ok: return Got::OK;
        case Status::NotPaired:
        case Status::Closed: return Got::SIGNED_OUT;
        default: if (c.away) return Got::TERMS_REFUSED;
            return c.closed ? Got::MAINTENANCE : c.silent ? Got::UNREACHABLE : Got::FAILED;
    }
}

Got got_of(const lantern::Error& e)
{
    if (suspended(e)) return Got::SUSPENDED;
    if (session_closed(e)) return Got::SIGNED_OUT;
    if (lantern_kit::maintenance::in_maintenance(e)) return Got::MAINTENANCE;
    if (no_answer(e)) return Got::UNREACHABLE;
    if (lantern_kit::agreement_required(e)) return Got::TERMS_HELD;
    if (e.status() == 403) return Got::NOT_ALLOWED;
    return e.status() == 404 ? Got::NOT_OFFERED : Got::FAILED;
}

Sent sent_of(Got got)
{
    switch (got) {
        case Got::UNREACHABLE: return Sent::UNREACHABLE;
        case Got::MAINTENANCE: return Sent::MAINTENANCE;
        case Got::SIGNED_OUT: return Sent::SIGNED_OUT;
        case Got::NOT_ALLOWED: return Sent::NOT_ALLOWED;
        case Got::NOT_OFFERED: return Sent::NOT_OFFERED;
        case Got::TERMS_HELD:
        case Got::TERMS_REFUSED: return Sent::TERMS;
        case Got::SUSPENDED: return Sent::SUSPENDED;
        default: return Sent::FAILED;
    }
}

server_space::Message message_of(const lantern::Message& m)
{
    server_space::Message out;
    out.id        = text(m.id);
    out.mine      = m.from == "account";
    out.everyone  = m.announcement.value_or(false);
    out.important = m.level == "important";   // an unknown level is an ordinary one
    out.unread    = !out.mine && m.read && !*m.read;
    out.author    = text(m.author);
    out.device    = text(m.device);
    if (m.subject) out.about = text(!m.subject->name.empty() ? m.subject->name : m.subject->title_id.empty() ? m.subject->homebrew : m.subject->title_id);
    out.body      = text(m.body);
    if (!date::iso_seconds(text(m.created), &out.when)) out.when = 0;
    if (!out.mine) out.parts = parts_of(m);
    return out;
}

size_t max_bytes(const lantern::Client& client)
{
    const auto& limits = client.server()->limits;
    return limits && limits->message_size ? (size_t)*limits->message_size : server_space::Conversation{}.max_bytes;
}

template <class Scopes>
bool has_right(const Scopes& scopes)
{
    return std::ranges::any_of(scopes, [](const auto& s) { return std::string_view(s) == RIGHT; });
}

// Signed in to a server that has messages; else `got` and `why` say why not.
Connected open(const With& with, Got* got, std::string* why)
{
    Connected c = connect(with.server, with.env, with.store);
    *got = got_of(c);
    *why = server_space::owes(*got) ? server_space::WHY_TERMS : c.closed ? lantern_kit::maintenance::words(with.server.uid) : c.why;
    // A suspended access keeps its conversation open, when the server says so (§ 5.11).
    if (c.suspended && c.suspension.messages && c.client) *got = Got::OK;
    if (*got == Got::OK && c.client->offers(lantern::Family::messages) == 0) {
        *got = Got::NOT_OFFERED;
        *why = "this server has no messages";
        klog::debug("messages", "{}", *why);
    } else if (*got == Got::MAINTENANCE) klog::debug("messages", "the server is in maintenance: asked again later");
    else if (*got != Got::OK) klog::warn("messages", "no connection: {}", *why);
    return c;
}

// The page after `cursor`; false when the server does not know that cursor (any more).
bool fetch(lantern::Client& client, Shelf& shelf, const std::string& cursor, server_space::ConversationReply& r)
{
    lantern::PageQuery query;
    query.page_size = PER_PAGE;
    query.cursor    = cursor;
    const auto answer = client.messages(query);
    if (!answer) {
        if (const auto status = answer.error().status(); !cursor.empty() && (status == 400 || status == 410)) {
            klog::debug("messages", "the server does not know this place in the list any more: {}", plain(answer.error()));
            r.got    = Got::FAILED;
            r.detail = lantern_kit::maintenance::reason(client, answer.error());
            return false;
        }
        r.got    = got_of(answer.error());
        r.detail = lantern_kit::maintenance::reason(client, answer.error());
        if (lantern_kit::maintenance::in_maintenance(answer.error())) klog::info("messages", "not read, the server is in maintenance: {}", r.detail);
        else klog::warn("messages", "not read: {}", r.detail);
        return true;
    }
    if (!*answer) {
        r.got    = Got::FAILED;
        r.detail = "the messages are in a newer version than this one reads";
        klog::warn("messages", "{}", r.detail);
        return true;
    }
    const lantern::Messages& page = **answer;
    shelf.note(page);
    for (const lantern::Message& m : page.items) {
        r.conversation.messages.push_back(message_of(m));
        const rich_message::Parts& p = r.conversation.messages.back().parts;
        klog::verbose("messages", "one: level {}, display {}, {} block(s), {} button(s), image {}, unread {}", (int)p.level, (int)p.display,
                      p.blocks.size(), p.buttons.size(), p.image.has_value(), r.conversation.messages.back().unread);
    }
    r.conversation.more      = !page.next.empty();
    r.conversation.max_bytes = max_bytes(client);
    klog::debug("messages", "{} read, {} unread, older ones {}", page.items.size(), page.unread, r.conversation.more);
    return true;
}

// The messages older than `before`, whose place the server forgot (a cursor lives an hour, and may not outlive a restart):
// the list is read from its start to where it stands now.
void find_older(lantern::Client& client, Shelf& shelf, const std::string& before, server_space::ConversationReply& r)
{
    const server_space::ConversationReply refused = r;
    std::string                           cursor;
    for (int page = 0; page < MAX_PAGES; page++) {
        server_space::ConversationReply one{ .got = Got::OK, .detail = "", .conversation = {} };
        if (!fetch(client, shelf, cursor, one) || one.got != Got::OK) {
            r = std::move(one);
            return;
        }
        auto&      messages = one.conversation.messages;
        const auto at       = std::ranges::find(messages, before, &server_space::Message::id);
        if (at != messages.end()) {
            klog::debug("messages", "found again on page {}", page);
            messages.erase(messages.begin(), at + 1);
            r = std::move(one);
            // It ends its page: those older are on the next
            if (r.conversation.messages.empty() && r.conversation.more) {
                r.conversation = {};
                (void)fetch(client, shelf, shelf.before(before), r);
            }
            return;
        }
        if (!one.conversation.more) break;
        cursor = shelf.before(messages.empty() ? "" : messages.back().id);
        if (cursor.empty()) break;
    }
    klog::warn("messages", "the message to go on from is not in the list any more");
    r = refused;
}

// One call on an open connection, its failure said in `why` for a person.
template <class Call>
bool done(const With& with, const char* what, std::string* why, Call call)
{
    Got       got = Got::FAILED;
    Connected c = open(with, &got, why);
    if (got != Got::OK) return false;
    if (const auto answer = call(*c.client); !answer) {
        *why = lantern_kit::agreement_required(answer.error())               ? server_space::WHY_TERMS
               : lantern_kit::maintenance::in_maintenance(answer.error()) ? lantern_kit::maintenance::words(with.server.uid)
                                                                          : describe(answer.error());
        klog::warn("messages", "{}: refused: {}", what, plain(answer.error()));
        return false;
    }
    klog::debug("messages", "{}: done", what);
    return true;
}
}   // namespace

void Shelf::note(const lantern::Messages& page)
{
    for (const lantern::Message& m : page.items) pictures.keep(m);
    const std::lock_guard hold(lock);
    for (const lantern::Message& m : page.items) next.insert_or_assign(text(m.id), text(page.next));
}

std::string Shelf::before(const std::string& id) const
{
    const std::lock_guard hold(lock);
    const auto            it = next.find(id);
    return it == next.end() ? "" : it->second;
}

server_space::ConversationReply read(const With& with, Shelf& shelf, const std::string& before)
{
    server_space::ConversationReply r;
    const std::string cursor = before.empty() ? "" : shelf.before(before);
    if (!before.empty() && cursor.empty()) {
        klog::debug("messages", "nothing older");
        r.got = Got::OK;
        return r;
    }
    Connected c = open(with, &r.got, &r.detail);
    r.suspension = c.suspension;
    if (r.got == Got::OK && !fetch(*c.client, shelf, cursor, r)) find_older(*c.client, shelf, before, r);
    return r;
}

Look look(const With& with, Shelf& shelf)
{
    Look      l;
    Connected c = open(with, &l.reply.got, &l.reply.detail);
    l.reply.suspension = c.suspension;
    l.suspended        = c.suspended;
    if (l.reply.got != Got::OK) return l;
    const auto& limits  = c.client->server()->limits;
    const bool  allowed = has_right(c.client->server()->account.scopes);
    const bool  asks    = limits && limits->message_views.value_or(false);
    // A right asked for and refused is worth asking again only once the account has it.
    const bool  refused = !allowed && std::ranges::find(with.server.asked, RIGHT) != with.server.asked.end();
    l.again = !allowed && !refused;
    if (!c.suspended && c.client->offers(lantern::Family::account) > 0 && (refused || (allowed && asks))) {
        const auto account = c.client->account();
        if (!account || !*account) klog::debug("messages", "account not read: {}", account ? "a newer version" : plain(account.error()));
        else if (allowed) l.views = views_of(**account);
        else l.again = has_right((**account).scopes);
    }
    if (allowed) {
        (void)fetch(*c.client, shelf, "", l.reply);
        return l;
    }
    l.reply.got = Got::NOT_ALLOWED;
    klog::info("messages", "this console has no right to them, signing in again {}", l.again ? "asks for it" : "would not give it");
    return l;
}

server_space::SendReply send(const With& with, const server_space::Draft& draft)
{
    server_space::SendReply r;
    Got                     got = Got::FAILED;
    Connected               c = open(with, &got, &r.detail);
    if (got != Got::OK) {
        r.sent = sent_of(got);
        return r;
    }
    if (draft.text.size() > max_bytes(*c.client)) {   // lowered since the screen read it
        r.sent = Sent::TOO_LONG;
        return r;
    }
    lantern::MessageCreate message;
    message.client_id = draft.key;
    message.body      = draft.text;
    const auto answer = c.client->send_message(message);
    if (!answer) {
        const lantern::Error& e = answer.error();
        r.sent   = e.status() == 429 ? Sent::TOO_MANY : e.status() == 413 ? Sent::TOO_LONG : sent_of(got_of(e));
        r.detail = lantern_kit::maintenance::reason(*c.client, e);
        r.wait   = (int)std::min<uint32_t>(e.retry_after(), MAX_WAIT);
        klog::warn("messages", "not sent: {}", r.detail);
        return r;
    }
    r.sent = Sent::OK;
    if (*answer) r.message = message_of(**answer);   // else in a newer version: the screen reads them again
    klog::info("messages", "one sent ({} byte(s))", draft.text.size());
    return r;
}

bool mark_read(const With& with, const std::string& id)
{
    std::string why;
    return done(with, "marked as read", &why, [&](lantern::Client& c) { return c.mark_messages_read(id); });
}

bool remove(const With& with, const std::string& id, std::string* why)
{
    return done(with, "one removed from the account's view", why, [&](lantern::Client& c) {
        auto answer = c.remove_message(id);
        // Gone already (from another device): what was asked for.
        if (!answer && answer.error().status() == 404) answer = {};
        return answer;
    });
}

bool answer(const With& with, const std::string& id, const std::string& choice, std::string* why)
{
    return done(with, "an answer", why, [&](lantern::Client& c) { return c.answer_message(id, choice); });
}

std::optional<std::vector<uint8_t>> image(const With& with, const Shelf& shelf, const rich_message::Image& which)
{
    Got         got = Got::FAILED;
    std::string why;
    Connected   c = open(with, &got, &why);
    if (got != Got::OK) return std::nullopt;
    auto bytes = shelf.images().read(*c.client, which);
    klog::debug("messages", "an image {}: {} byte(s)", bytes ? "read" : "not to be had", bytes ? bytes->size() : 0);
    return bytes;
}

bool share_views(const With& with, bool on, std::string* why)
{
    return done(with, on ? "the agreement to say what was seen" : "the end of that agreement", why, [&](lantern::Client& c) { return c.share_views(on); });
}

Told say_seen(const With& with, const std::vector<std::string>& ids)
{
    Got         got = Got::FAILED;
    std::string why;
    Connected   c = open(with, &got, &why);
    // A server without messages any more, or that closed the session, has no use for them.
    if (got == Got::NOT_OFFERED || got == Got::SIGNED_OUT) return Told::NOT_SHARED;
    if (got != Got::OK) return Told::NOT_YET;
    const std::vector<std::string_view> said(ids.begin(), ids.end());
    const auto answer = c.client->say_seen(said);
    if (!answer) {
        klog::warn("messages", "what was seen not said: {}", plain(answer.error()));
        const Got why_not = got_of(answer.error());
        // A suspended access says nothing about the agreement: said once it is lifted.
        return server_space::may_pass(why_not) || why_not == Got::SUSPENDED ? Told::NOT_YET : Told::NOT_SHARED;
    }
    klog::info("messages", "{} message(s) {}", ids.size(), *answer ? "said seen" : "not said seen: the account no longer shares it");
    return *answer ? Told::YES : Told::NOT_SHARED;
}

}   // namespace server_messages

#endif   // the Lantern SDK's rich messages
