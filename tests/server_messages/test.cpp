// Host tests for source/lantern_kit/server_messages.cpp over a scripted Lantern
// server: the messages read with what they hold beyond their text, by pages,
// sent once, read, removed and answered, each way they are refused; what was
// seen said only while the account shares it; and when signing in again would
// give the right to them.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include <map>
#include <string>

#include "check.h"
#include "lantern_kit/memory_store.hpp"
#include "lantern_kit/server_messages.hpp"
#include "util/sha256.hpp"

using namespace server_messages;
using namespace lantern_kit;
using rich_message::Button;
using rich_message::Display;
using rich_message::Level;
using server_space::Got;
using server_space::Sent;

namespace
{
constexpr const char* HOST = "https://shelf.example.org";

struct Script
{
    std::string scopes = R"("account","messages")";           // of the token
    std::string account_scopes = R"("account","messages")";   // of the account
    std::string messages = "1";                               // features.messages
    std::string limits;                                       // more of them
    std::string views;                                        // the account's, "": not said
    bool        down = false;
    std::string suspension;     // what a suspended access is told of it, "": not suspended
    uint16_t    lost = 0;       // the server does not know its cursors of before any more: how it says so
    bool        moved = false;  // and a message came meanwhile
    bool        terms = false;  // its 403 say it waits for an agreement
    std::map<std::string, uint16_t> fails;   // the status of a route
};

struct Net final : lantern::Transport
{
    Script                   s;
    std::vector<std::string> asked;    // "GET /messages?cursor=c_2"
    std::vector<std::string> bodies;   // of each

    static lantern::Result<void> say(lantern::ResponseHandler& h, uint16_t status, const std::string& body)
    {
        if (!h.on_status(status) || !h.on_header("Content-Type", status < 400 ? "application/json" : "application/problem+json")) return {};
        if (!body.empty()) (void)h.on_body({ reinterpret_cast<const std::byte*>(body.data()), body.size() });
        return {};
    }

    lantern::Result<void> send(const lantern::Request& r, lantern::ResponseHandler& h) override
    {
        if (s.down) return lantern::fail(lantern::Category::transport, "connection refused");
        std::string path(r.url.substr(std::string_view(HOST).size()));
        if (path == "/.well-known/lantern")
            return say(h, 200, R"({"schema":1,"uid":"u-1","name":"Living room shelf","base":"/api/lantern","versions":[1],"platforms":["switch"],
              "account":{"name":"alex","state":")" + (s.suspension.empty() ? std::string("active") : std::string("frozen")) + R"(","scopes":[)" + s.scopes + "]"
              + (s.suspension.empty() ? "" : ",\"suspension\":" + s.suspension) + R"(},"limits":{"page_size":200,"message_size":600)" + s.limits
              + R"(},"features":{"library":1,"pairing":1,"account":1,"messages":)" + s.messages + "}}");
        path = path.substr(std::string_view("/api/lantern/v1").size());
        const std::string method = r.method == lantern::Method::delete_ ? "DELETE " : r.method == lantern::Method::post ? "POST "
                                 : r.method == lantern::Method::patch ? "PATCH " : "GET ";
        asked.push_back(method + path);
        bodies.emplace_back(reinterpret_cast<const char*>(r.body.data()), r.body.size());
        const std::string route = path.substr(0, path.find('?'));
        if (const auto it = s.fails.find(route); it != s.fails.end())
            return say(h, it->second, "{\"status\":" + std::to_string(it->second) +
                                          (it->second == 401 ? R"(,"code":"unauthorized"})" : it->second == 403 && s.terms ? R"(,"schema":1,"type":"about:blank","title":"Refused","code":"agreement_required"})" : "}"));
        if (route == "/account") {
            if (method == "PATCH ") s.views = bodies.back().find("true") != std::string::npos ? "true" : "false";
            return say(h, 200, R"({"schema":1,"name":"alex","state":"active","created":"2026-10-30T18:00:00Z","scopes":[)" + s.account_scopes + "],"
                                   + (s.views.empty() ? "" : "\"views\":" + s.views + ",")
                                   + R"("device":{"id":"d_1","device":"Living room","current":true,"scopes":[)" + s.scopes
                                   + R"(],"bound":false,"created":"2026-11-02T09:12:03Z"},"totals":{"devices":1}})");
        }
        if (method == "DELETE " || route == "/messages/read" || route.ends_with("/answer")) return say(h, 204, "");
        if (route != "/messages") return say(h, 404, R"({"status":404})");
        if (method == "POST ")
            return say(h, 200, R"({"schema":1,"id":"m_9","from":"account","device":"Living room","created":"2026-12-22T20:05:00Z","body":"Hello"})");
        if (s.lost && path.find("cursor=c_2") != std::string::npos) return say(h, s.lost, "{\"status\":" + std::to_string(s.lost) + "}");
        const auto page = [&](const std::string& next, std::initializer_list<const char*> ids) {
            std::string items;
            for (const char* id : ids)
                items += std::string(items.empty() ? "" : ",") + R"({"id":")" + id + R"(","from":"server","author":"Camille","created":"2026-12-20T20:00:00Z","body":"Hi","read":true})";
            return say(h, 200, R"({"schema":1,"unread":0,"next":)" + next + R"(,"items":[)" + items + "]}");
        };
        if (path.find("cursor=e_2") != std::string::npos) return page(R"("e_3")", { "m_2", "m_1" });
        if (path.find("cursor=e_3") != std::string::npos) return page("null", { "m_0" });
        if (s.lost && s.moved) return page(R"("e_2")", { "m_4", "m_3" });
        if (s.lost) return page(R"("e_3")", { "m_3", "m_2" });
        if (path.find("cursor=c_2") != std::string::npos)
            return say(h, 200, R"({"schema":1,"unread":1,"next":null,"items":[
              {"id":"m_1","from":"server","announcement":true,"level":"loud","author":"Camille","created":"2026-12-20T20:00:00Z","body":"Welcome","read":true}]})");
        return say(h, 200, R"({"schema":1,"unread":1,"next":"c_2","items":[
          {"id":"m_3","from":"server","level":"important","author":"Camille","created":"2026-12-22T20:03:00Z","read":false,
           "subject":{"kind":"title","platform":"switch","title_id":"0100ABCD00020000","name":"Frostline Tales"},
           "body":"Play again\nIt works now.","display":"banner","expires":"2027-01-15T08:00:00Z",
           "rich":[{"kind":"heading","runs":[{"text":"Play again"}]},{"kind":"paragraph","runs":[{"text":"It works now."}]}],
           "actions":[{"kind":"open_title","platform":"switch","title_id":"0100ABCD00020000","name":"Frostline Tales"},
                      {"kind":"answer","choices":[{"id":"yes","label":"It works"},{"id":"no","label":"Still broken"}]}]},
          {"id":"m_2","from":"account","device":"Living room","created":"2026-12-21T20:00:00Z","body":"It stops"}]})");
    }
};

struct Random final : lantern::RandomSource
{
    lantern::Result<void> fill(std::span<std::uint8_t> out) override
    {
        for (size_t i = 0; i < out.size(); i++) out[i] = (uint8_t)(i * 31 + 7);
        return {};
    }
};

struct FixedClock final : lantern::Clock
{
    std::int64_t unix_seconds() override { return 1'800'000'000; }
};

struct World
{
    Net                  net;
    Random               random;
    FixedClock           clock;
    MemoryStore          store;
    lantern::ServerTrust trust;
    Env                  env{ net, trust, random, clock, "PlayGuard/test", "switch", "" };
    lantern_kit::Server  server;
    Shelf                shelf;

    World()
    {
        server.id = "a1";
        server.wan_url = HOST;
        server.uid = "u-1";
        store.held.emplace();
        store.held->token = "et_fictional";
    }
    With with() { return { server, env, store }; }
};

void test_read()
{
    World w;
    const auto r = read(w.with(), w.shelf);
    REQUIRE(r.got == Got::OK && r.conversation.messages.size() == 2);
    CHECK(r.conversation.more && r.conversation.max_bytes == 600);
    const server_space::Message& m = r.conversation.messages[0];
    CHECK(m.id == "m_3" && !m.mine && m.important && m.unread && m.author == "Camille" && m.about == "Frostline Tales");
    CHECK(m.when == 1'797'969'780);
    CHECK(m.parts.level == Level::IMPORTANT && m.parts.display == Display::BANNER && m.parts.blocks.size() == 2 && m.parts.expires == 1'800'000'000);
    REQUIRE(m.parts.buttons.size() == 2);
    CHECK(m.parts.buttons[0].kind == Button::Kind::OPEN_TITLE && m.parts.buttons[1].choices.size() == 2);
    CHECK(r.conversation.messages[1].mine && !r.conversation.messages[1].unread && r.conversation.messages[1].device == "Living room");

    const auto before = read(w.with(), w.shelf, "m_2");
    REQUIRE(before.got == Got::OK && before.conversation.messages.size() == 1);
    CHECK(before.conversation.messages[0].everyone && !before.conversation.messages[0].important && !before.conversation.more);
    const size_t asked = w.net.asked.size();
    CHECK(read(w.with(), w.shelf, "m_1").got == Got::OK && w.net.asked.size() == asked);   // nothing older: not asked for
}

// A cursor lives an hour, and may not outlive the server's restart: the place of the message is found again.
void test_older_after_the_marks_are_lost()
{
    const auto ids = [](const server_space::ConversationReply& r) {
        std::string all;
        for (const auto& m : r.conversation.messages) all += m.id + " ";
        return all;
    };
    for (const uint16_t how : { 400, 410 }) {
        World w;
        REQUIRE(read(w.with(), w.shelf).got == Got::OK);
        w.net.s.lost = how;
        auto r = read(w.with(), w.shelf, "m_2");
        CHECK(r.got == Got::OK && ids(r) == "m_0 " && !r.conversation.more);
        const size_t asked = w.net.asked.size();
        r = read(w.with(), w.shelf, "m_2");   // the new one is known now
        CHECK(r.got == Got::OK && w.net.asked.size() == asked + 1);

        World moved;   // the message ends no page any more: none after it is left out
        REQUIRE(read(moved.with(), moved.shelf).got == Got::OK);
        moved.net.s.lost  = how;
        moved.net.s.moved = true;
        r = read(moved.with(), moved.shelf, "m_2");
        CHECK(r.got == Got::OK && ids(r) == "m_1 " && r.conversation.more);
        r = read(moved.with(), moved.shelf, "m_1");
        CHECK(r.got == Got::OK && ids(r) == "m_0 " && !r.conversation.more);
    }
    World gone;   // deleted there since: said as it is, and not asked for ever
    REQUIRE(read(gone.with(), gone.shelf).got == Got::OK);
    lantern::Messages page;
    page.next.assign("c_2");
    page.items.emplace_back().id.assign("m_8");
    gone.shelf.note(page);
    gone.net.s.lost = 410;
    const size_t asked = gone.net.asked.size();
    CHECK(read(gone.with(), gone.shelf, "m_8").got == Got::FAILED && gone.net.asked.size() <= asked + 4);
}

void test_refused()
{
    const auto got = [](const std::function<void(World&)>& how) {
        World w;
        how(w);
        return read(w.with(), w.shelf).got;
    };
    CHECK(got([](World& w) { w.net.s.down = true; }) == Got::UNREACHABLE);
    CHECK(got([](World& w) { w.net.s.fails["/messages"] = 401; }) == Got::SIGNED_OUT);
    CHECK(got([](World& w) { w.net.s.fails["/messages"] = 403; }) == Got::NOT_ALLOWED);
    CHECK(got([](World& w) { w.net.s.fails["/messages"] = 500; }) == Got::FAILED);
    CHECK(got([](World& w) { w.net.s.messages = "0"; }) == Got::NOT_OFFERED);
    CHECK(got([](World& w) { w.store.held.reset(); }) == Got::SIGNED_OUT);
}

void test_look()
{
    World w;   // a server that does not ask what was seen: the account is not read for it
    Look  l = look(w.with(), w.shelf);
    CHECK(l.reply.got == Got::OK && !l.views && !l.again && w.net.asked == std::vector<std::string>{ "GET /messages?page_size=50" });
    w.net.s.limits = R"(,"message_views":true)";
    w.net.s.views = "false";
    l = look(w.with(), w.shelf);
    CHECK(l.views == std::optional<bool>(false) && l.reply.conversation.messages.size() == 2);
    w.net.s.views = "true";
    CHECK(look(w.with(), w.shelf).views == std::optional<bool>(true));

    // An access from before: never asked for, then asked and refused, then given to the account since.
    w.net.s.scopes = R"("account")";
    l = look(w.with(), w.shelf);
    CHECK(l.reply.got == Got::NOT_ALLOWED && l.again && l.reply.conversation.messages.empty());
    w.server.asked = { "messages", "account" };
    w.net.s.account_scopes = R"("account")";
    CHECK(!look(w.with(), w.shelf).again);
    w.net.s.account_scopes = R"("account","messages")";
    CHECK(look(w.with(), w.shelf).again);
    w.net.s.messages = "0";
    l = look(w.with(), w.shelf);
    CHECK(l.reply.got == Got::NOT_OFFERED && !l.again);
}

void test_calls()
{
    World w;
    const auto sent = send(w.with(), { "Hello", "00112233445566778899aabbccddeeff" });
    CHECK(sent.sent == Sent::OK && sent.message.id == "m_9" && sent.message.mine);
    CHECK(w.net.bodies.back().find("00112233445566778899aabbccddeeff") != std::string::npos);
    CHECK(send(w.with(), { std::string(601, 'a'), "00112233445566778899aabbccddeeff" }).sent == Sent::TOO_LONG);
    w.net.s.fails["/messages"] = 429;
    CHECK(send(w.with(), { "Hello", "00112233445566778899aabbccddeeff" }).sent == Sent::TOO_MANY);

    std::string why;
    CHECK(mark_read(w.with(), "m_3") && w.net.asked.back() == "POST /messages/read" && w.net.bodies.back().find("seen") == std::string::npos);
    CHECK(remove(w.with(), "m_3", &why) && w.net.asked.back() == "DELETE /messages/m_3");
    w.net.s.fails["/messages/m_3"] = 404;
    CHECK(remove(w.with(), "m_3", &why));   // gone already
    w.net.s.fails["/messages/m_3"] = 500;
    CHECK(!remove(w.with(), "m_3", &why) && !why.empty());

    CHECK(answer(w.with(), "m_3", "yes", &why) && w.net.bodies.back().find("yes") != std::string::npos);
    w.net.s.down = true;
    CHECK(!answer(w.with(), "m_3", "yes", &why) && !why.empty());
}

// A server that waits for an agreement, or whose terms were refused: said as such, not as a missing right.
void test_agreement()
{
    World w;
    w.net.s.terms = true;
    w.net.s.fails["/messages"] = 403;
    CHECK(read(w.with(), w.shelf).got == Got::TERMS_HELD);
    CHECK(look(w.with(), w.shelf).reply.got == Got::TERMS_HELD);
    CHECK(send(w.with(), { "Hello", "00112233445566778899aabbccddeeff" }).sent == Sent::TERMS);
    std::string why;
    w.net.s.fails["/messages/m_3"] = 403;
    CHECK(!remove(w.with(), "m_3", &why) && why == server_space::WHY_TERMS);

    lantern_kit::stay_away("u-1", true);
    const size_t asked = w.net.asked.size();
    CHECK(read(w.with(), w.shelf).got == Got::TERMS_REFUSED);
    CHECK(send(w.with(), { "Hello", "00112233445566778899aabbccddeeff" }).sent == Sent::TERMS);
    why.clear();
    CHECK(!answer(w.with(), "m_3", "yes", &why) && why == server_space::WHY_TERMS);
    CHECK(w.net.asked.size() == asked);   // a refused server is not called
    lantern_kit::stay_away("u-1", false);
}

void test_seen()
{
    World w;
    w.net.s.limits = R"(,"message_views":true)";
    w.net.s.views = "false";
    CHECK(say_seen(w.with(), { "m_3" }) == Told::NOT_SHARED && w.net.asked.back() == "GET /account");   // nothing sent
    std::string why;
    CHECK(share_views(w.with(), true, &why) && w.net.s.views == "true");
    CHECK(say_seen(w.with(), { "m_3", "m_1" }) == Told::YES && w.net.asked.back() == "POST /messages/read");
    CHECK(w.net.bodies.back().find("seen") != std::string::npos && w.net.bodies.back().find("up_to") == std::string::npos);
    w.net.s.fails["/messages/read"] = 503;
    CHECK(say_seen(w.with(), { "m_3" }) == Told::NOT_YET);
    w.net.s.down = true;
    CHECK(say_seen(w.with(), { "m_3" }) == Told::NOT_YET);
    w.net.s.down = false;
    w.net.s.messages = "0";
    CHECK(say_seen(w.with(), { "m_3" }) == Told::NOT_SHARED);
    w.net.s.messages = "1";
    CHECK(share_views(w.with(), false, &why) && w.net.s.views == "false");
}
// Suspended, the conversation stays open when the server says so, and nothing
// is said or unsaid of the account's agreement meanwhile.
void test_suspended()
{
    World w;
    w.net.s.suspension = R"({"of":"account","reason":"Rent the shelf again."})";
    CHECK(read(w.with(), w.shelf).got == Got::OK);
    const Look l = look(w.with(), w.shelf);
    CHECK(l.reply.got == Got::OK && l.suspended && !l.views && l.reply.suspension.reason == "Rent the shelf again.");
    w.net.s.fails["/messages/read"] = 403;
    CHECK(say_seen(w.with(), { "m_3" }) != Told::YES);

    World closed;
    closed.net.s.suspension = R"({"of":"account"})";
    closed.net.s.messages   = "0";
    const auto r = read(closed.with(), closed.shelf);
    CHECK(r.got == Got::SUSPENDED && !r.suspension.messages);
}
}   // namespace

int main()
{
    test_read();
    test_older_after_the_marks_are_lost();
    test_refused();
    test_look();
    test_calls();
    test_agreement();
    test_seen();
    test_suspended();
    return CHECK_DONE("server_messages");
}
