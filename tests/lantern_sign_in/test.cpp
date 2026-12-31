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
    std::string                        asks;              // the handshake's `asks`, as JSON; "" for none
    std::vector<std::string>           standing;          // the body of each question; "" past the end
    bool                               wants_agreed = false;   // 403 `agreement_required` to a request without `agreed`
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
              "account":{"state":"active","scopes":[]},"features":{"library":0,"pairing":1,"signatures":1,"telemetry":1})"
                                   + (s.asks.empty() ? "" : ",\"asks\":" + s.asks) + "}");
        if (url.ends_with("/v1/pairing")) {
            s.hosts.push_back(host);
            s.bodies.emplace_back(reinterpret_cast<const char*>(r.body.data()), r.body.size());
            if (s.refuse_start) return say(h, s.refuse_start, "{\"status\":" + std::to_string(s.refuse_start) + "}");
            if (s.wants_agreed && !s.bodies.back().contains("\"agreed\""))
                return say(h, 403, R"({"schema":1,"status":403,"code":"agreement_required","asks":)" + s.asks + "}");
            return say(h, 200, R"({"schema":1,"code":"KQ4M-7TXD","verify":")" + s.page + R"(",
              "verify_complete":")" + s.page + R"(?code=KQ4M-7TXD","poll":"/api/lantern/v1/pairing/p_1","interval":5,"expires":600})");
        }
        const uint16_t    status = s.asked < s.polls.size() ? s.polls[s.asked] : 202;
        const std::string standing = s.asked < s.standing.size() ? s.standing[s.asked] : "";
        s.asked++;
        if (!standing.empty()) return say(h, status, standing);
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

// Pairing again sends the device key kept for this server, so that a
// suspension is not lifted by it (§ 5.11).
void test_same_key()
{
    const auto request = [](uint8_t first) {
        Case c(saved(LAN, WAN, "u-1"));
        lantern::Credentials held;
        held.token  = "et_fictional";
        held.origin = LAN;
        held.key    = lantern::KeySeed{ first };
        c.card.kept["u-1"] = held;
        (void)c.sign_in.start({ "Den console", "" });
        return c.script.bodies.empty() ? std::string() : c.script.bodies[0];
    };
    const std::string one = request(1);
    CHECK(!one.empty() && one == request(1) && one != request(2));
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
// A server that requires choices (SPEC.md § 5.10): asked before any code, and
// nothing is sent, not even a refusal; the answer goes with the request.
constexpr const char* ASKS = R"({"telemetry":{"sections":["system","apps","play"],"uses":["view","statistics","history"],
    "required":["system","view"],"proposed":["play","statistics"],"history_days":365}})";

SignIn asking(Case& c, const Server& server, sharing::Items reads)
{
    return SignIn(server, [&c] {
        auto w = std::make_shared<World>(c.script);
        return SignInWorld{ w, &w->env, &c.card, "" };
    }, std::nullopt, reads);
}

void test_terms()
{
    using sharing::Item;
    using sharing::Items;
    const Server server = saved("", WAN);
    Case         c(server);
    c.script.asks = ASKS;
    SignIn sign_in = asking(c, server, { Item::SYSTEM, Item::GAMES, Item::PLAY });

    // Before any answer: the terms, no code, and no pairing request at all.
    auto s = sign_in.start({ "Den", "" });
    if (!CHECK(s.reply.outcome == Outcome::AGREEMENT && s.terms && !s.ask)) return;
    CHECK(c.script.bodies.empty());
    CHECK(s.terms->required == Items({ Item::SYSTEM, Item::VIEW }) && s.terms->proposed == Items({ Item::PLAY, Item::STATISTICS }));
    CHECK(s.terms->ask == Items({ Item::SYSTEM, Item::VIEW, Item::PLAY, Item::STATISTICS, Item::GAMES, Item::HISTORY }));
    CHECK(s.terms->unread.empty() && s.terms->days == 365 && s.terms->on.empty());

    // Refused (a required choice left out): the same terms again, and still nothing sent.
    s = sign_in.start({ "Den", "", Items{ Item::SYSTEM, Item::PLAY } });
    CHECK(s.reply.outcome == Outcome::AGREEMENT && c.script.bodies.empty());
    s = sign_in.start({ "Den", "", Items{} });
    CHECK(s.reply.outcome == Outcome::AGREEMENT && c.script.bodies.empty());

    // Agreed: a code, and `agreed` holds what is required alone, not what was only proposed.
    const Items yes{ Item::SYSTEM, Item::VIEW, Item::PLAY };
    c.script.polls = { 200 };
    s = sign_in.start({ "Den", "", yes });
    if (!CHECK(s.reply.outcome == Outcome::PENDING && c.script.bodies.size() == 1)) return;
    const std::string& sent = c.script.bodies[0];
    CHECK(sent.contains("\"agreed\"") && sent.contains("\"system\"") && sent.contains("\"view\""));
    CHECK(!sent.contains("\"play\"") && !sent.contains("\"statistics\""));
    // What they accepted is handed over once the access is kept, and only then.
    CHECK(!sign_in.take_agreed());
    CHECK(s.ask().outcome == Outcome::APPROVED);
    std::string why;
    CHECK(s.keep(&why));
    const auto agreed = sign_in.take_agreed();
    CHECK(agreed && agreed->yes == yes && agreed->shown.required == Items({ Item::SYSTEM, Item::VIEW }) && !sign_in.take_agreed());

    // A required section this app does not read is no refusal: said, and not sent as agreed.
    {
        Case   d(server);
        d.script.asks = ASKS;
        SignIn other = asking(d, server, { Item::GAMES });
        auto   t = other.start({ "Den", "" });
        if (!CHECK(t.reply.outcome == Outcome::AGREEMENT && t.terms)) return;
        CHECK(t.terms->unread == Items{ Item::SYSTEM } && t.terms->required == Items{ Item::VIEW });
        t = other.start({ "Den", "", Items{ Item::VIEW } });
        CHECK(t.reply.outcome == Outcome::PENDING && d.script.bodies.size() == 1 && !d.script.bodies[0].contains("\"system\""));
    }
    // A requirement this app does not know: it is to be updated, nothing is sent.
    {
        Case e(server);
        e.script.asks = R"({"telemetry":{"sections":["system"],"uses":["view"],"required":[],"proposed":[]},"sync":{"required":["wishes"],"proposed":[]}})";
        SignIn other = asking(e, server, { Item::SYSTEM });
        CHECK(other.start({ "Den", "" }).reply.outcome == Outcome::OUTDATED && e.script.bodies.empty());
    }
    // It proposes without requiring: a code at once, asked after signing in as before.
    {
        Case f(server);
        f.script.asks = R"({"telemetry":{"sections":["system","play"],"uses":["view"],"required":[],"proposed":["play"]}})";
        SignIn other = asking(f, server, { Item::SYSTEM, Item::PLAY });
        const auto t = other.start({ "Den", "" });
        CHECK(t.reply.outcome == Outcome::PENDING && !t.terms && !f.script.bodies[0].contains("\"agreed\""));
    }
    // What it requires changed between its handshake and the request: asked again.
    {
        Case g(server);
        g.script.wants_agreed = true;
        g.script.asks         = R"({"telemetry":{"sections":["system"],"uses":["view"],"required":[],"proposed":[]}})";
        SignIn other = asking(g, server, { Item::SYSTEM });
        // The handshake says nothing is required, the answer to the request that something is.
        const auto first = other.start({ "Den", "" });
        CHECK(first.reply.outcome != Outcome::PENDING && g.script.bodies.size() == 1);
    }
}

// Services (SPEC.md § 5.12): a required one the app offers is asked before a
// code and told in `agreed_services`; one it does not offer is not asked and
// its right is left out.
void test_services()
{
    using services::Service;
    const Server server = saved("", WAN);
    const auto   offering = [](Case& c, const Server& at, services::Set offers) {
        return SignIn(at, [&c, offers] {
            auto w        = std::make_shared<World>(c.script);
            w->env.offers = offers;
            w->env.scopes = { "library", "app_backups", "saves" };
            return SignInWorld{ w, &w->env, &c.card, "" };
        });
    };
    const char* ask = R"({"services":{"required":["app_backups"],"proposed":["saves"]}})";

    Case c(server);
    c.script.asks  = ask;
    c.script.polls = { 200 };
    SignIn sign_in = offering(c, server, { Service::BACKUPS, Service::SAVES });
    auto   s = sign_in.start({ "Den", "" });
    if (!CHECK(s.reply.outcome == Outcome::AGREEMENT && c.script.bodies.empty())) return;
    CHECK(s.services.required == services::Set{ Service::BACKUPS } && s.services.proposed == services::Set{ Service::SAVES });
    // Refused: asked again, nothing sent.
    s = sign_in.start({ "Den", "", sharing::Items{}, services::Set{ Service::SAVES } });
    CHECK(s.reply.outcome == Outcome::AGREEMENT && c.script.bodies.empty());
    s = sign_in.start({ "Den", "", sharing::Items{}, services::Set{ Service::BACKUPS, Service::SAVES } });
    if (!CHECK(s.reply.outcome == Outcome::PENDING && c.script.bodies.size() == 1)) return;
    CHECK(c.script.bodies[0].contains(R"("agreed_services":["app_backups"])") && c.script.bodies[0].contains("\"saves\""));
    CHECK(!sign_in.take_pledge());
    CHECK(s.ask().outcome == Outcome::APPROVED);
    std::string why;
    CHECK(s.keep(&why));
    const auto pledge = sign_in.take_pledge();
    CHECK(pledge && pledge->accepted == services::Set({ Service::BACKUPS, Service::SAVES }) && pledge->required == services::Set{ Service::BACKUPS });
    CHECK(!sign_in.take_pledge());

    // An app without backups: not asked, no refusal, and their right is not asked for.
    Case d(server);
    d.script.asks = ask;
    SignIn other = offering(d, server, { Service::SAVES });
    CHECK(other.start({ "Den", "" }).reply.outcome == Outcome::PENDING);
    CHECK(d.script.bodies.size() == 1 && !d.script.bodies[0].contains("app_backups") && !d.script.bodies[0].contains("agreed_services"));

    // A required service of a later version: the app is to be updated.
    Case e(server);
    e.script.asks = R"({"services":{"required":["wishes"],"proposed":[]}})";
    SignIn old = offering(e, server, { Service::BACKUPS });
    CHECK(old.start({ "Den", "" }).reply.outcome == Outcome::OUTDATED && e.script.bodies.empty());
}

// Where a pairing stands, read from each answer (SPEC.md § 5.2).
void test_standing()
{
    Case c(saved("", WAN));
    c.script.polls    = { 202, 202, 202, 410 };
    c.script.standing = { R"({"schema":1,"state":"waiting","expires":412})", R"({"schema":1,"state":"seen","expires":300})", "",
                          R"({"schema":1,"status":410,"code":"gone","pairing":"refused"})" };
    auto s = c.sign_in.start({ "Den", "" });
    if (!CHECK(s.reply.outcome == Outcome::PENDING)) return;
    auto r = s.ask();
    CHECK(r.outcome == Outcome::PENDING && !r.seen && r.left > 400 && r.left <= 412);
    r = s.ask();
    CHECK(r.outcome == Outcome::PENDING && r.seen && r.left > 290 && r.left <= 300);
    r = s.ask();   // a 202 without a body: still open
    CHECK(r.outcome == Outcome::PENDING);
    CHECK(s.ask().outcome == Outcome::DENIED);   // refused on the server's side, said so

    Case d(saved("", WAN));
    d.script.polls    = { 410 };
    d.script.standing = { R"({"schema":1,"status":410,"code":"gone","pairing":"expired"})" };
    s = d.sign_in.start({ "Den", "" });
    CHECK(s.ask().outcome == Outcome::EXPIRED);

    // An older server: gone without a word.
    Case e(saved("", WAN));
    e.script.polls = { 410 };
    s = e.sign_in.start({ "Den", "" });
    CHECK(s.ask().outcome == Outcome::GONE);
}
}   // namespace

int main()
{
    TempDir tmp("lantern_sign_in", TempDir::Enter);
    test_code();
    test_same_key();
    test_keep_fails();
    test_invitation();
    test_known_server();
    test_replaced();
    test_failures();
    test_terms();
    test_services();
    test_standing();
    return CHECK_DONE("lantern sign-in: code, invitation, key kept or changed, failures, both files or none passed");
}
