// source/lantern_kit/sign_in_attempt.cpp over a scripted server: a code shown,
// asked about and accepted, nothing written before it is kept, both files or
// none; the console's name and an invitation sent, the invitation to the key
// shown and to no other; a server's key that changed; what each failure tells
// the screen; the address that answers (LAN, else Internet).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include <algorithm>
#include <cstdio>
#include <map>
#include <vector>

#include "check.h"
#include "fs.hpp"
#include "lantern_kit/sign_in_attempt.hpp"
#include "temp_dir.hpp"

using namespace lantern_kit;
using sign_in::Outcome;

namespace
{
constexpr const char* LAN = "https://192.168.1.5:8443";
constexpr const char* WAN = "https://shelf.example.org";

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

struct Store final : lantern::CredentialStore
{
    std::map<std::string, lantern::Credentials> kept;
    bool                                        full = false;
    lantern::Result<std::optional<lantern::Credentials>> load(std::string_view uid, lantern::Allocator) override
    {
        const auto it = kept.find(std::string(uid));
        if (it == kept.end()) return std::optional<lantern::Credentials>{};
        return std::optional<lantern::Credentials>{ it->second };
    }
    lantern::Result<void> store(std::string_view uid, const lantern::Credentials& c) override
    {
        if (full) return lantern::fail(lantern::Category::storage, "the card is full");
        kept[std::string(uid)] = c;
        return {};
    }
    lantern::Result<void> erase(std::string_view uid) override
    {
        kept.erase(std::string(uid));
        return {};
    }
};

// The server, whatever the connection.
struct Script
{
    std::map<std::string, std::string> key{ { LAN, "lan key" }, { WAN, "wan key" } };   // by address
    std::vector<std::string>           down;
    bool                               vouched = true;    // an authority knows the Internet address' key
    uint16_t                           refuse_start = 0;  // the status of a pairing request
    std::vector<uint16_t>              polls;             // the status of each question, then 202
    size_t                             asked = 0;
    std::string                        page = "https://shelf.example.org/pair";   // where to approve
    std::vector<std::string>           bodies, hosts;     // the pairing requests that arrived
};

struct Net final : lantern::Transport
{
    Script&               s;
    lantern::ServerTrust& trust;
    Net(Script& script, lantern::ServerTrust& t) : s(script), trust(t) {}

    static lantern::Result<void> say(lantern::ResponseHandler& h, uint16_t status, const std::string& body)
    {
        if (!h.on_status(status) || !h.on_header("Content-Type", status < 400 ? "application/json" : "application/problem+json")) return {};
        if (status == 429) (void)h.on_header("Retry-After", "17");
        (void)h.on_body({ reinterpret_cast<const std::byte*>(body.data()), body.size() });
        return {};
    }

    lantern::Result<void> send(const lantern::Request& r, lantern::ResponseHandler& h) override
    {
        const std::string url(r.url), host = url.starts_with(LAN) ? LAN : WAN;
        if (std::ranges::find(s.down, host) != s.down.end()) return lantern::fail(lantern::Category::transport, "connection refused");
        const std::string& k = s.key[host];
        if (!trust.accept({ reinterpret_cast<const std::uint8_t*>(k.data()), k.size() }, host == WAN && s.vouched))
            return lantern::fail(lantern::Category::refused, "not that key");
        if (url.ends_with("/.well-known/lantern"))
            return say(h, 200, R"({"schema":1,"uid":"u-1","name":"Living room shelf","base":"/api/lantern","versions":[1],"platforms":["switch"],
              "account":{"state":"active","scopes":[]},"features":{"library":0,"pairing":1,"signatures":1}})");
        if (url.ends_with("/v1/pairing")) {
            s.hosts.push_back(host);
            s.bodies.emplace_back(reinterpret_cast<const char*>(r.body.data()), r.body.size());
            if (s.refuse_start) return say(h, s.refuse_start, "{\"status\":" + std::to_string(s.refuse_start) + "}");
            return say(h, 200, R"({"schema":1,"code":"KQ4M-7TXD","verify":")" + s.page + R"(",
              "verify_complete":")" + s.page + R"(?code=KQ4M-7TXD","poll":"/api/lantern/v1/pairing/p_1","interval":5,"expires":600})");
        }
        const uint16_t status = s.asked < s.polls.size() ? s.polls[s.asked] : 202;
        s.asked++;
        if (status == 200) return say(h, 200, R"({"schema":1,"token":"et_fictional_token_0001","scopes":["library"],"bound":true})");
        return say(h, status, status == 202 ? "" : "{\"status\":" + std::to_string(status) + "}");
    }
};

// What a Platform is in the app: one for each attempt, over the same card.
struct World
{
    lantern::ServerTrust trust;
    Random               random;
    FixedClock           clock;
    Net                  net;
    Env                  env;
    explicit World(Script& s) : net(s, trust), env{ net, trust, random, clock, "KitTest/test", "switch", "", { "library", "app_backups" } } {}
};

Server saved(const char* lan, const char* wan, const char* uid = "")
{
    Server s;
    s.id = "a1";
    s.lan_url = lan;
    s.wan_url = wan;
    s.uid = uid;
    std::string why;
    std::remove(servers_file().c_str());
    CHECK(save_servers({ s }, &why));
    return s;
}

struct Case
{
    Script script;
    Store  card;
    SignIn sign_in;
    explicit Case(const Server& s)
        : sign_in(s, [this] {
              auto w = std::make_shared<World>(script);
              return SignInWorld{ w, &w->env, &card, "" };
          })
    {
    }
};

std::string short_of(const char* key)
{
    const std::string k(key);
    const auto        text = lantern::short_form(lantern::Sha256::of(std::as_bytes(std::span(k))));
    return { text.data(), text.size() };
}

void test_code()
{
    Case c(saved(LAN, WAN));
    c.script.polls = { 202, 429, 503, 200 };
    auto s = c.sign_in.start({ "Den console", "" });
    if (!CHECK(s.reply.outcome == Outcome::PENDING && s.ask && s.keep)) return;
    CHECK(s.offer.code == "KQ4M-7TXD" && s.offer.address == "https://shelf.example.org/pair" && s.offer.qr.ends_with("?code=KQ4M-7TXD"));
    CHECK(s.offer.interval == 5 && s.offer.expires_in == 600 && s.offer.fingerprint == short_of("lan key"));
    CHECK(c.script.hosts == std::vector<std::string>{ LAN });
    CHECK(c.script.bodies[0].contains("\"Den console\"") && !c.script.bodies[0].contains("invitation"));
    // The rights the app asks for, and the kit's.
    CHECK(c.script.bodies[0].contains("\"app_backups\"") && !c.script.bodies[0].contains("\"cheats\""));
    // Which app asks, for the server's list of devices.
    CHECK(c.script.bodies[0].contains(R"("app":{"name":"KitTest","version":"test"})"));

    CHECK(s.ask().outcome == Outcome::PENDING);
    const auto slow = s.ask();
    CHECK(slow.outcome == Outcome::SLOW_DOWN && slow.wait == 17);
    CHECK(s.ask().outcome == Outcome::UNREACHABLE);   // a proxy whose server is away
    CHECK(s.ask().outcome == Outcome::APPROVED);
    // Nothing is written before the screen says so.
    CHECK(c.card.kept.empty() && load_servers()[0].uid.empty());
    std::string why;
    CHECK(s.keep(&why));
    const auto kept = c.card.kept.find("u-1");
    if (!CHECK(kept != c.card.kept.end())) return;
    CHECK(kept->second.token == "et_fictional_token_0001" && kept->second.key && kept->second.spki);
    const auto servers = load_servers();
    CHECK(servers[0].uid == "u-1" && servers[0].name == "Living room shelf");
    CHECK((servers[0].asked == std::vector<std::string>{ "library", "app_backups" }) && !c.sign_in.take_replaced());
    CHECK(!fs::read(servers_file()).contains("et_fictional"));
}

void test_keep_fails()
{
    Case c(saved("", WAN));
    c.script.polls = { 200, 200 };
    std::string why;
    auto        s = c.sign_in.start({ "Den", "" });
    CHECK(!s.keep(&why) && !why.empty());   // not approved yet
    CHECK(s.ask().outcome == Outcome::APPROVED);
    c.card.full = true;
    CHECK(!s.keep(&why) && why.contains("the card is full") && load_servers()[0].uid.empty());
    c.card.full = false;
    // servers.json cannot be written (a newer app's): the credentials go too.
    fs::write(servers_file(), R"({"schema":9,"servers":[]})");
    CHECK(!s.keep(&why) && c.card.kept.empty());
    lantern::Credentials old;
    old.token = "et_before";
    c.card.kept["u-1"] = old;
    CHECK(!s.keep(&why) && c.card.kept["u-1"].token == "et_before");
}

void test_invitation()
{
    const char* CODE = "MZ7Q-4KHP-XW2N-8TRD";
    {
        Case c(saved(LAN, ""));
        // Never to a key nobody could compare.
        const auto blind = c.sign_in.start({ "Den", CODE });
        CHECK(blind.reply.outcome == Outcome::INSECURE && c.script.bodies.empty());
        // The code first, with the key; then the invitation, to that key.
        CHECK(c.sign_in.start({ "Den", "" }).reply.outcome == Outcome::PENDING);
        c.script.polls = { 200 };
        auto s = c.sign_in.start({ "Den", CODE });
        CHECK(s.reply.outcome == Outcome::PENDING && c.script.bodies.back().contains(CODE));
        CHECK(s.ask().outcome == Outcome::APPROVED);
        // Another machine answers meanwhile: it does not get it.
        const size_t sent = c.script.bodies.size();
        c.script.key[LAN] = "someone else";
        const auto other = c.sign_in.start({ "Den", CODE });
        CHECK(other.reply.outcome == Outcome::KEY_CHANGED && c.script.bodies.size() == sent);
        CHECK(other.reply.known_key == short_of("lan key") && other.reply.seen_key == short_of("someone else"));
    }
    {
        Case c(saved("", WAN));   // an authority vouches for this one
        c.script.refuse_start = 410;
        CHECK(c.sign_in.start({ "Den", CODE }).reply.outcome == Outcome::GONE && c.script.bodies.size() == 1);
    }
}

void test_known_server()
{
    Case                 c(saved(LAN, WAN, "u-1"));
    const std::string    key = "lan key";
    lantern::Credentials old;
    old.token = "et_closed";
    old.spki  = lantern::Sha256::of(std::as_bytes(std::span(key)));
    c.card.kept["u-1"] = old;
    // Its session was closed: signed in again under the key kept.
    CHECK(c.sign_in.start({ "Den", "" }).reply.outcome == Outcome::PENDING);
    // Another key there, and the Internet address silent: told, nothing asked.
    const size_t sent = c.script.bodies.size();
    c.script.key[LAN] = "new key";
    c.script.down     = { WAN };
    const auto changed = c.sign_in.start({ "Den", "" });
    CHECK(changed.reply.outcome == Outcome::KEY_CHANGED && c.script.bodies.size() == sent);
    CHECK(changed.reply.known_key == short_of("lan key") && changed.reply.seen_key == short_of("new key"));
}

// Signed in again: the access replaced is handed over once, to be withdrawn.
void test_replaced()
{
    Case                 c(saved(LAN, WAN, "u-1"));
    const std::string    key = "lan key";
    lantern::Credentials old;
    old.token = "et_before";
    old.spki  = lantern::Sha256::of(std::as_bytes(std::span(key)));
    c.card.kept["u-1"] = old;
    c.script.polls = { 200 };
    auto        s = c.sign_in.start({ "Den", "" });
    std::string why;
    if (!CHECK(s.ask().outcome == Outcome::APPROVED)) return;
    CHECK(!c.sign_in.take_replaced() && c.card.kept["u-1"].token == "et_before");   // until the new one is kept
    CHECK(s.keep(&why) && c.card.kept["u-1"].token == "et_fictional_token_0001");
    const auto replaced = c.sign_in.take_replaced();
    CHECK(replaced && replaced->uid == "u-1" && replaced->credentials.token == "et_before" && !c.sign_in.take_replaced());
}

void test_failures()
{
    {
        Case c(saved(LAN, WAN));
        c.script.down = { LAN };
        CHECK(c.sign_in.start({ "Den", "" }).reply.outcome == Outcome::PENDING && c.script.hosts.back() == WAN);
        c.script.down = { LAN, WAN };
        const auto silent = c.sign_in.start({ "Den", "" });
        CHECK(silent.reply.outcome == Outcome::UNREACHABLE && !silent.reply.detail.empty());
        c.script.down    = { LAN };
        c.script.vouched = false;   // no authority knows it, and it is not on this network
        CHECK(c.sign_in.start({ "Den", "" }).reply.outcome == Outcome::INSECURE);
    }
    {
        Case c(saved(LAN, WAN));
        c.script.refuse_start = 429;   // there is no code to wait with: a failure, with the wait
        const auto busy = c.sign_in.start({ "Den", "" });
        CHECK(busy.reply.outcome == Outcome::FAILED && busy.reply.wait == 17);
        CHECK(c.script.hosts.size() == 1);   // its other address is not asked as well
        c.script.refuse_start = 0;
        c.script.polls = { 410 };
        CHECK(c.sign_in.start({ "Den", "" }).ask().outcome == Outcome::GONE);
    }
    {
        // A proxy that does not say it speaks https: the server believes it is http.
        Case c(saved("", WAN));
        c.script.page = "http://shelf.example.org/pair";
        const auto plain_page = c.sign_in.start({ "Den", "" });
        CHECK(plain_page.reply.outcome == Outcome::INSECURE_PAGE && plain_page.reply.detail.empty() && !plain_page.ask);
        c.script.page = "https://shelf.example.org/pair";   // put right: tried again
        CHECK(c.sign_in.start({ "Den", "" }).reply.outcome == Outcome::PENDING);
    }
    {
        Server none;
        none.id = "a1";
        none.lan_url = "http://192.168.1.5";
        Case c(none);
        CHECK(c.sign_in.start({ "Den", "" }).reply.outcome == Outcome::INSECURE && c.script.hosts.empty());
    }
    {
        SignIn     broken(saved(LAN, ""), [] { return SignInWorld{ nullptr, nullptr, nullptr, "no transport" }; });
        const auto s = broken.start({ "Den", "" });
        CHECK(s.reply.outcome == Outcome::FAILED && s.reply.detail == "no transport");
    }
}
}   // namespace

int main()
{
    TempDir tmp("lantern_sign_in", TempDir::Enter);
    test_code();
    test_keep_fails();
    test_invitation();
    test_known_server();
    test_replaced();
    test_failures();
    CHECK_DONE("lantern sign-in: code, invitation, key kept or changed, failures, both files or none passed");
}
