// source/lantern_kit/line.cpp over a scripted server: one place for the clients of
// a server, asked for, passed and given back; a server without a line.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include <ctime>
#include <vector>

#include "check.h"
#include "lantern_kit/line.hpp"
#include "lantern_kit/memory_store.hpp"
#include "lantern_kit/session.hpp"

using namespace lantern_kit;
using waiting_line::Stand;

namespace
{
struct Net final : lantern::Transport
{
    std::string              place = R"({"schema":1,"state":"waiting","position":4,"wait":340,"retry":30,"keep":900,"passes":1})";
    bool                     line = true, pass_left = true, down = false;
    std::vector<std::string> asked;   // of the line
    bool                     told_can_wait = false;

    lantern::Result<void> send(const lantern::Request& r, lantern::ResponseHandler& h) override
    {
        const std::string_view url = r.url;
        std::string            body;
        uint16_t               status = 200;
        for (const auto& hd : r.headers) told_can_wait |= hd.name == "Lantern-Queue";
        if (url.ends_with("/.well-known/lantern")) {
            body = std::string(R"({"schema":1,"uid":"u-line","name":"Shelf","base":"/api/lantern","versions":[1],"platforms":["switch"],
              "account":{"state":"active","scopes":["library"]},"features":{"library":1,"account":1)") + (line ? R"(,"queue":1}})" : "}}");
        } else if (url.contains("/queue")) {
            if (down) return lantern::fail(lantern::Category::transport, "connection refused");
            asked.push_back(std::string(r.method == lantern::Method::get ? "GET" : r.method == lantern::Method::put ? "PUT" : "DELETE") + std::string(url.substr(url.find("/queue"))));
            if (r.method == lantern::Method::delete_) status = 204;
            else if (r.method == lantern::Method::put && !pass_left) {
                status = 409;
                body   = R"({"schema":1,"title":"No pass left","status":409,"code":"conflict"})";
            } else body = r.method == lantern::Method::put ? R"({"schema":1,"state":"waiting","position":1,"wait":50,"retry":15,"keep":900,"priority":true,"passes":0})" : place;
        } else {
            status = 404;
            body   = R"({"schema":1,"title":"Not found","status":404,"code":"not_found"})";
        }
        if (!h.on_status(status)) return {};
        if (!body.empty() && !h.on_header("Content-Type", status == 200 ? "application/json" : "application/problem+json")) return {};
        (void)h.on_body(std::span(reinterpret_cast<const std::byte*>(body.data()), body.size()));
        return {};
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
struct RealClock final : lantern::Clock
{
    std::int64_t unix_seconds() override { return std::time(nullptr); }
};
}   // namespace

int main()
{
    Net                  net;
    Random               random;
    RealClock            clock;
    MemoryStore          store;
    lantern::ServerTrust trust;
    Env                  env{ net, trust, random, clock, "KitTest/test", "switch", "" };
    Server               server;
    lantern::Credentials c;
    c.token        = "et_fictional";
    store.held     = c;
    server.id      = "0123456789abcdef";
    server.uid     = "u-line";
    server.wan_url = "https://shelf.example.org";

    CHECK(!line::shared("") && line::shared("u-line") && line::shared("u-line") == line::shared("u-line") && line::shared("u-line") != line::shared("u-other"));
    CHECK(!line::place("u-line") && !line::place("u-nobody"));

    Connected to = connect(server, env, store);
    CHECK(to.status == Status::Ok);
    line::Place at;
    CHECK(line::look(*to.client, &at) == line::Asked::OK);
    CHECK(at.stand == Stand::WAITING && at.position == 4 && at.minutes == 6u && !at.priority && at.passes == 1u && at.retry == 30);
    CHECK(line::place("u-line") == at && waiting_line::can_pass(at));   // the other clients' too

    Connected other = connect(server, env, store);
    CHECK(line::use_pass(*other.client, &at) == line::Asked::OK && at.position == 1 && at.priority && at.passes == 0u);
    CHECK(line::place("u-line") == at && !waiting_line::can_pass(at));
    net.pass_left = false;
    line::Place kept = at;
    CHECK(line::use_pass(*other.client, &at) == line::Asked::NO_PASS && at == kept);
    net.down = true;
    CHECK(line::look(*other.client, &at) == line::Asked::FAILED && at == kept && line::place("u-line") == kept);
    net.down = false;

    net.place = R"({"schema":1,"state":"turn","passes":0})";
    CHECK(line::look(*to.client, &at) == line::Asked::OK && at.stand == Stand::TURN && at.position == 0 && !at.minutes);
    net.place = R"({"schema":1,"state":"full","position":9,"wait":7200})";
    CHECK(line::look(*to.client, &at) == line::Asked::OK && at.stand == Stand::FULL && at.position == 9 && at.minutes == 120u && !at.passes);
    net.place = R"({"schema":1,"state":"dancing"})";   // of a later version
    CHECK(line::look(*to.client, &at) == line::Asked::FAILED && !line::place("u-line"));

    net.place = R"({"schema":1,"state":"waiting","position":2,"retry":30,"keep":900})";
    CHECK(line::look(*to.client) == line::Asked::OK && line::place("u-line") && !line::place("u-line")->minutes);
    CHECK(line::leave(*to.client) && !line::place("u-line"));
    CHECK(net.asked.front() == "GET/queue" && net.asked.back() == "DELETE/queue" && net.asked[1] == "PUT/queue/pass");

    // A server without a line is not asked; and no client here said that it can wait: none downloads.
    net.line        = false;
    const auto n    = net.asked.size();
    Connected plain = connect(server, env, store);
    CHECK(line::look(*plain.client, &at) == line::Asked::FAILED && !line::leave(*plain.client) && net.asked.size() == n && !net.told_can_wait);
    return CHECK_DONE("lantern line: one place for all, a pass, given back, a server without one passed");
}
