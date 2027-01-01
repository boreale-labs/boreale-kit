// source/lantern_kit/session.cpp over a scripted network: the address chosen
// (LAN, else WAN), a server not paired yet, a paired one, a session closed,
// another server answering at a known address, signing out told to the server,
// and what the shared screen of the servers reads of one (server_probe).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include <functional>
#include <map>

#include "check.h"
#include "lantern_kit/server_probe.hpp"
#include "lantern_kit/session.hpp"

using namespace lantern_kit;

namespace
{
struct Reply
{
    uint16_t    status = 200;
    std::string body;
    bool        down = false;   // no connection at all
    bool        untrusted = false;   // a certificate no authority vouches for
};

struct Net final : lantern::Transport
{
    std::function<Reply(const std::string& url)> respond;
    std::vector<std::string>                     asked;
    std::vector<std::string>                     bearer;
    std::string                                  language;   // Accept-Language, of the last one
    bool                                         erased = false;   // the access was asked to be withdrawn
    bool                                         with_token = false;   // the request being answered carries one

    lantern::Result<void> send(const lantern::Request& r, lantern::ResponseHandler& h) override
    {
        const std::string url(r.url);
        asked.push_back(url);
        with_token = false;
        language.clear();
        for (const auto& hd : r.headers) {
            if (hd.name == "Accept-Language") language = std::string(hd.value);
            if (hd.name == "Authorization") {
                bearer.push_back(std::string(hd.value));
                with_token = true;
            }
        }
        if (r.method == lantern::Method::delete_) erased = url.ends_with("/account/devices/current");
        const Reply a = respond(url);
        if (a.down) return lantern::fail(lantern::Category::transport, "connection refused");
        if (a.untrusted) return lantern::fail(lantern::Category::refused, "no CA the client trusts vouches for it");
        if (!h.on_status(a.status)) return {};
        if (!h.on_header("Content-Type", a.status < 400 ? "application/json" : "application/problem+json")) return {};
        const std::span<const std::byte> bytes(reinterpret_cast<const std::byte*>(a.body.data()), a.body.size());
        if (!h.on_body(bytes)) return {};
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

struct FixedClock final : lantern::Clock
{
    std::int64_t unix_seconds() override { return 1'800'000'000; }
};

struct Store final : lantern::CredentialStore
{
    std::map<std::string, lantern::Credentials> kept;
    lantern::Result<std::optional<lantern::Credentials>> load(std::string_view uid, lantern::Allocator) override
    {
        const auto it = kept.find(std::string(uid));
        if (it == kept.end()) return std::optional<lantern::Credentials>{};
        return std::optional<lantern::Credentials>{it->second};
    }
    lantern::Result<void> store(std::string_view uid, const lantern::Credentials& c) override { kept[std::string(uid)] = c; return {}; }
    lantern::Result<void> erase(std::string_view uid) override { kept.erase(std::string(uid)); return {}; }
};

std::string shake(const char* uid)
{
    return std::string(R"({"schema":1,"uid":")") + uid + R"(","name":"Living room shelf","base":"/api/lantern","versions":[1],
      "platforms":["switch"],"motd":"Welcome","account":{"state":"active","scopes":["library"]},
      "features":{"library":1,"titles":1,"changes":1,"sections":1,"homebrew":0,"saves":0,"cheats":0,"requests":0,"pairing":1}})";
}

Reply lantern_server(const std::string& url, const char* uid, const std::string& host)
{
    if (url.find(host) == std::string::npos) return {404, "", true};
    if (url.ends_with("/.well-known/lantern")) return {200, shake(uid)};
    return {404, R"({"status":404})"};
}

struct World
{
    Net         net;
    Random      random;
    FixedClock  clock;
    Store       store;
    lantern::ServerTrust trust;
    Env env{ net, trust, random, clock, "KitTest/test", "switch", "" };
};

Server server(const char* lan, const char* wan, const char* uid)
{
    Server s;
    s.id = "0123456789abcdef";
    s.name = "Shelf";
    s.lan_url = lan;
    s.wan_url = wan;
    s.uid = uid;
    return s;
}

void test_choose()
{
    World w;
    w.net.respond = [](const std::string& url) { return lantern_server(url, "u-1", "wan.example.org"); };
    // The LAN address does not answer: the WAN one.
    CHECK(choose(server("https://192.168.1.5:8443", "https://wan.example.org", "u-1"), w.env, w.store) == "https://wan.example.org");
    w.net.respond = [](const std::string& url) { return lantern_server(url, "u-1", "192.168.1.5"); };
    CHECK(choose(server("https://192.168.1.5:8443/", "https://wan.example.org", "u-1"), w.env, w.store) == "https://192.168.1.5:8443");
}

void test_not_paired()
{
    World w;
    w.net.respond = [](const std::string& url) { return lantern_server(url, "u-1", "wan.example.org"); };
    const Connected f = connect(server("", "https://wan.example.org", ""), w.env, w.store);
    CHECK(f.status == Status::NotPaired && f.name == "Living room shelf" && f.uid == "u-1");
}

// A server with a certificate of its own, never signed in to: asked to sign
// in on the local network, where the screen shows its key; an error elsewhere,
// and for a server already signed in to (another key than the one kept).
void test_untrusted()
{
    World w;
    w.net.respond = [](const std::string&) { return Reply{ 200, "", false, true }; };
    CHECK(connect(server("https://192.168.1.5:8443", "", ""), w.env, w.store).status == Status::NotPaired);
    CHECK(connect(server("", "https://wan.example.org", ""), w.env, w.store).status == Status::Failed);
    CHECK(connect(server("https://192.168.1.5:8443", "", "u-1"), w.env, w.store).status == Status::Failed);
    w.net.respond = [](const std::string&) { return Reply{ 404, "", true }; };
    CHECK(connect(server("https://192.168.1.5:8443", "", ""), w.env, w.store).status == Status::Failed);
}

void test_paired()
{
    World w;
    w.net.respond = [](const std::string& url) { return lantern_server(url, "u-1", "wan.example.org"); };
    lantern::Credentials c;
    c.token = "et_fictional";
    w.store.kept["u-1"] = c;
    const Connected f = connect(server("", "https://wan.example.org", "u-1"), w.env, w.store);
    CHECK(f.status == Status::Ok && !f.on_lan && f.endpoint == "https://wan.example.org");
    CHECK(!w.net.bearer.empty() && w.net.bearer.back() == "Bearer et_fictional");
}

// A token the server no longer takes (revoked there): the session is closed,
// not a mere failure; a clock it disagrees with is one.
void test_closed()
{
    for (const char* code : { "unauthorized", "signature_required", "signature_expired" }) {
        World w;
        w.net.respond = [&w, code](const std::string& url) -> Reply {
            if (w.net.with_token) return {401, std::string(R"({"schema":1,"type":"about:blank","title":"Unauthorized","status":401,"code":")") + code + "\"}"};
            return lantern_server(url, "u-1", "wan.example.org");
        };
        lantern::Credentials c;
        c.token = "et_fictional";
        w.store.kept["u-1"] = c;
        const Connected f = connect(server("", "https://wan.example.org", "u-1"), w.env, w.store);
        const bool    clock = std::string(code) == "signature_expired";
        CHECK(f.status == (clock ? Status::Failed : Status::Closed));
        CHECK((f.why.find("sign in again") == std::string::npos) == clock);
    }
}

// A private server offers nothing to who is not signed in (SPEC.md § 4.2): its
// handshake is read again with the token; revoked there, the token gets a 401
// from the handshake; a frozen account is said so.
void test_private_server()
{
    const std::string open = R"("account":{"state":"active","scopes":["library"]})";
    for (const std::string how : { "taken", "revoked", "frozen" }) {
        World w;
        w.net.respond = [&](const std::string& url) -> Reply {
            if (!url.ends_with("/.well-known/lantern")) return lantern_server(url, "u-1", "wan.example.org");
            if (w.net.with_token && how == "revoked")
                return {401, R"({"schema":1,"type":"about:blank","title":"Unauthorized","status":401,"code":"unauthorized"})"};
            std::string doc = shake("u-1");
            if (!w.net.with_token || how == "frozen") {
                doc.replace(doc.find(open), open.size(), R"("account":{"state":")" + std::string(w.net.with_token ? "frozen" : "anonymous") + R"(","scopes":[]})");
                for (const char* family : { "library", "titles", "changes", "sections" }) {
                    const std::string on = std::string("\"") + family + "\":1";
                    doc.replace(doc.find(on), on.size(), std::string("\"") + family + "\":0");
                }
            }
            return {200, doc};
        };
        lantern::Credentials c;
        c.token = "et_fictional";
        w.store.kept["u-1"] = c;
        const Connected f = connect(server("", "https://wan.example.org", "u-1"), w.env, w.store);
        CHECK(f.status == (how == "taken" ? Status::Ok : how == "revoked" ? Status::Closed : Status::Failed));
        CHECK(how != "frozen" || f.why.find("suspended") != std::string::npos);
        CHECK(f.suspended == (how == "frozen"));
        CHECK(probe(server("", "https://wan.example.org", "u-1"), w.env, w.store).reach
              == (how == "taken" ? server_list::Reach::ONLINE : how == "revoked" ? server_list::Reach::SIGNED_OUT : server_list::Reach::SUSPENDED));
    }
}

// A suspended access: why, until when, and whether its messages stay open, from
// the handshake. A server of before says nothing of it.
void test_suspension()
{
    const std::string open = R"("account":{"state":"active","scopes":["library"]})";
    struct Case { const char* said; int messages; const char* reason; int64_t until; bool kept; };
    for (const Case& t : { Case{ "", 0, "", 0, false },
                           Case{ R"(,"suspension":{"of":"account","reason":"Rent the shelf again.","until":"2027-01-05T13:00:00Z"})", 1, "Rent the shelf again.", 1'799'154'000, true },
                           Case{ R"(,"suspension":{"of":"account"})", 0, "", 0, false } }) {
        World w;
        w.net.respond = [&](const std::string& url) -> Reply {
            if (!url.ends_with("/.well-known/lantern")) return lantern_server(url, "u-1", "wan.example.org");
            std::string doc = shake("u-1");
            if (w.net.with_token) doc.replace(doc.find(open), open.size(), R"("account":{"state":"frozen","scopes":[])" + std::string(t.said) + "}");
            if (w.net.with_token && t.messages) doc.replace(doc.find(R"("pairing":1)"), 11, R"("pairing":1,"messages":1)");
            return {200, doc};
        };
        lantern::Credentials c;
        c.token = "et_fictional";
        c.key   = lantern::KeySeed{ 1, 2, 3 };
        w.store.kept["u-1"] = c;
        const Connected f = connect(server("", "https://wan.example.org", "u-1"), w.env, w.store);
        CHECK(f.status == Status::Failed && f.suspended);
        CHECK(f.suspension.reason == t.reason && f.suspension.until == t.until && f.suspension.messages == t.kept);
        CHECK(f.client.has_value() == t.kept);
        // A record of before the origin was kept: added, so that the key can be sent there again.
        CHECK(w.store.kept["u-1"].origin == "https://wan.example.org");
        CHECK(probe(server("", "https://wan.example.org", "u-1"), w.env, w.store).suspension.reason == t.reason);
    }
}

void test_other_server()
{
    World w;
    w.net.respond = [](const std::string& url) { return lantern_server(url, "someone-else", "wan.example.org"); };
    lantern::Credentials c;
    c.token = "et_fictional";
    w.store.kept["u-1"] = c;
    const Connected f = connect(server("", "https://wan.example.org", "u-1"), w.env, w.store);
    CHECK(f.status == Status::Failed && f.why.find("another server") != std::string::npos);
    CHECK(w.net.bearer.empty());   // the token was never sent to it
}

void test_down_and_no_address()
{
    World w;
    w.net.respond = [](const std::string&) { return Reply{0, "", true}; };
    const Connected f = connect(server("", "https://wan.example.org", "u-1"), w.env, w.store);
    CHECK(f.status == Status::Failed && f.silent);
    w.net.respond = [](const std::string&) { return Reply{502, R"({"status":502})"}; };   // a proxy whose server is away
    CHECK(connect(server("", "https://wan.example.org", "u-1"), w.env, w.store).silent);
    w.net.respond = [](const std::string&) { return Reply{404, R"({"status":404})"}; };
    CHECK(!connect(server("", "https://wan.example.org", "u-1"), w.env, w.store).silent);
    Server s = server("", "", "u-1");
    CHECK(connect(s, w.env, w.store).why == "the server has no https:// address");
}

// A saved LAN address that no longer answers: the server of the same uid asked for on the network,
// its new address used (and told as the LAN one); not asked when the saved one answers, nor for a
// server without a uid; one found with another uid is refused as ever.
void test_relocated()
{
    lantern::Credentials c;
    c.token = "et_fictional";
    {
        World w;
        w.store.kept["u-1"] = c;
        w.net.respond = [](const std::string& url) { return lantern_server(url, "u-1", "192.168.1.9"); };
        int asked = 0;
        w.env.relocate = [&](const std::string& uid) { asked++; return uid == "u-1" ? std::string("https://192.168.1.9:8443/") : std::string(); };
        const Connected f = connect(server("https://192.168.1.5:8443", "", "u-1"), w.env, w.store);
        CHECK(f.status == Status::Ok && f.on_lan && f.endpoint == "https://192.168.1.9:8443" && asked == 1);
    }
    {
        World w;   // the saved address answers: nobody is asked
        w.store.kept["u-1"] = c;
        w.net.respond = [](const std::string& url) { return lantern_server(url, "u-1", "192.168.1.5"); };
        int asked = 0;
        w.env.relocate = [&](const std::string&) { asked++; return std::string("https://192.168.1.9:8443"); };
        CHECK(connect(server("https://192.168.1.5:8443", "", "u-1"), w.env, w.store).status == Status::Ok && asked == 0);
    }
    {
        World w;   // no uid to look for, or nothing found: the failure stays
        w.net.respond = [](const std::string& url) { return lantern_server(url, "u-1", "192.168.1.9"); };
        int asked = 0;
        w.env.relocate = [&](const std::string&) { asked++; return std::string(); };
        CHECK(connect(server("https://192.168.1.5:8443", "", "u-1"), w.env, w.store).status == Status::Failed && asked == 1);
        w.env.relocate = [&](const std::string&) { asked++; return std::string("https://192.168.1.9:8443"); };
        CHECK(connect(server("https://192.168.1.5:8443", "", ""), w.env, w.store).status == Status::Failed && asked == 1);
    }
    {
        World w;   // the address found is another server's: refused, the token never sent
        w.store.kept["u-1"] = c;
        w.net.respond = [](const std::string& url) { return lantern_server(url, "someone-else", "192.168.1.9"); };
        w.env.relocate = [&](const std::string&) { return std::string("https://192.168.1.9:8443"); };
        const Connected f = connect(server("https://192.168.1.5:8443", "", "u-1"), w.env, w.store);
        CHECK(f.status == Status::Failed && w.net.bearer.empty());
    }
}
// The server is told first, a suspended account's too; the access is gone from
// here whatever it answers.
void test_sign_out()
{
    struct Case { const char* state; uint16_t status; SignedOut end; };
    for (const Case& t : { Case{ "active", 204, SignedOut::Everywhere }, Case{ "frozen", 204, SignedOut::Everywhere },
                           Case{ "active", 401, SignedOut::Everywhere },   // withdrawn there already
                           Case{ "active", 404, SignedOut::HereOnly }, Case{ "active", 500, SignedOut::HereOnly } }) {
        World w;
        w.store.kept["u-1"].token = "et_fictional";
        w.net.respond = [&](const std::string& url) {
            if (!url.ends_with("/account/devices/current")) return lantern_server(url, "u-1", "wan.example.org");
            return Reply{ t.status, t.status == 204 ? "" : R"({"status":)" + std::to_string(t.status) + (t.status == 401 ? R"(,"code":"unauthorized"})" : "}") };
        };
        std::string why;
        CHECK(sign_out(server("", "https://wan.example.org", "u-1"), w.env, w.store, &why) == t.end);
        CHECK(w.store.kept.empty() && w.net.erased && w.net.bearer.back() == "Bearer et_fictional" && why.empty() == (t.end == SignedOut::Everywhere));
    }
    // No answer, or another server at the address, which is never given the token.
    for (const char* who : { "", "u-2" }) {
        World w;
        w.store.kept["u-1"].token = "et_fictional";
        w.net.respond = [&](const std::string& url) { return *who ? lantern_server(url, who, "wan.example.org") : Reply{ 0, "", true }; };
        std::string why;
        CHECK(sign_out(server("", "https://wan.example.org", "u-1"), w.env, w.store, &why) == SignedOut::HereOnly);
        CHECK(w.store.kept.empty() && !w.net.erased && w.net.bearer.empty() && !why.empty());
    }
}

// What a server is told of the app's language, and that it is told.
void test_language()
{
    CHECK(accept_language("fr") == "fr, en;q=0.5");
    CHECK(accept_language("fr-CA") == "fr-CA, fr;q=0.9, en;q=0.5");
    CHECK(accept_language("zh-Hans") == "zh-Hans, zh;q=0.9, en;q=0.5");
    CHECK(accept_language("en-US") == "en-US, en;q=0.9");
    for (const char* none : { "", "f", "system\r\nX: y", "fr_CA", "-fr", "a-very-long-code-that-no-language-ever-had" }) CHECK(accept_language(none).empty());
    World w;
    w.env.language = accept_language("fr-CA");
    w.net.respond  = [](const std::string& url) { return lantern_server(url, "u-1", "wan.example.org"); };
    CHECK(reach(server("", "https://wan.example.org", "u-1"), w.env, w.store).status == Status::Ok);
    CHECK(w.net.language == "fr-CA, fr;q=0.9, en;q=0.5");
}
// What the shared screen of the servers reads of one.
void test_probe()
{
    using server_list::Reach;
    const Server paired = server("", "https://wan.example.org", "u-1");
    {
        World w;
        w.net.respond = [](const std::string&) { return Reply{ 0, "", true }; };
        CHECK(probe(server("", "https://wan.example.org", ""), w.env, w.store).reach == Reach::SIGNED_OUT && w.net.asked.empty());
        const server_list::Seen seen = probe(paired, w.env, w.store);
        CHECK(seen.reach == Reach::SILENT && !seen.detail.empty());
    }
    {
        World w;
        w.net.respond = [](const std::string& url) { return lantern_server(url, "u-1", "wan.example.org"); };
        // No access kept for it here: to be signed in to again.
        CHECK(probe(paired, w.env, w.store).reach == Reach::SIGNED_OUT);
        w.store.kept["u-1"].token = "et_fictional";
        CHECK(probe(paired, w.env, w.store).reach == Reach::ONLINE);
        // Refused what it requires: not called at all.
        stay_away("u-1", true);
        const size_t asked = w.net.asked.size();
        CHECK(probe(paired, w.env, w.store).reach == Reach::AWAY && w.net.asked.size() == asked);
        stay_away("u-1", false);
    }
}

// A console signed in before its account had the right to app backups is still
// offered them: their screen is where it signs in again.
void test_probe_backups_to_sign_in_again()
{
    const Server paired = server("", "https://wan.example.org", "u-1");
    for (const bool account_has_it : { true, false }) {
        World w;
        w.net.respond = [account_has_it](const std::string& url) {
            if (url.ends_with("/v1/account"))
                return Reply{ 200, std::string(R"({"schema":1,"name":"lea","state":"active","created":"2026-10-01T08:00:00Z","scopes":["library","account")") +
                                       (account_has_it ? R"(,"app_backups")" : "") +
                                       R"(],"device":{"id":"d_here","device":"Living room Switch","created":"2026-10-01T08:00:00Z","bound":false,
                                       "scopes":["library","account"],"current":true},"totals":{"devices":1}})" };
            if (!url.ends_with("/.well-known/lantern")) return lantern_server(url, "u-1", "wan.example.org");
            return Reply{ 200, R"({"schema":1,"uid":"u-1","name":"Living room shelf","base":"/api/lantern","versions":[1],"platforms":["switch"],
                "account":{"state":"active","scopes":["library","account"],"bound":false},"features":{"library":1,"account":1,"app_backups":0}})" };
        };
        w.store.kept["u-1"].token = "et_fictional";
        const server_list::Seen seen = probe(paired, w.env, w.store);
        CHECK(seen.reach == server_list::Reach::ONLINE);
        CHECK(seen.offered.has(services::Service::BACKUPS) == account_has_it);
    }
}
// A server with no library (§ 6) is no error and no limit, and the switches the
// server's page offers are the families it gives this console (§ 5.12).
void test_probe_families()
{
    const Server paired = server("", "https://wan.example.org", "u-1");
    struct Case { const char* scopes; int library; bool none; };
    for (const Case c : { Case{ R"(["library"])", 1, false }, Case{ R"(["library"])", 0, true }, Case{ R"(["account"])", 0, false } }) {
        World w;
        w.net.respond = [c](const std::string& url) {
            if (!url.ends_with("/.well-known/lantern")) return lantern_server(url, "u-1", "wan.example.org");
            return Reply{ 200, std::string(R"({"schema":1,"uid":"u-1","name":"Living room shelf","base":"/api/lantern","versions":[1],"platforms":["switch"],
                "account":{"state":"active","scopes":)") + c.scopes + R"(},"features":{"library":)" + std::to_string(c.library) +
                                   R"(,"homebrew":1,"cheats":0}})" };
        };
        w.store.kept["u-1"].token = "et_fictional";
        const server_list::Seen seen = probe(paired, w.env, w.store);
        CHECK(seen.reach == server_list::Reach::ONLINE);
        CHECK(seen.no_library == c.none);
        CHECK(seen.families.has(services::Extra::GAMES) == (c.library > 0));
        CHECK(seen.families.has(services::Extra::HOMEBREW) && !seen.families.has(services::Extra::CHEATS));
    }
}
}   // namespace

int main()
{
    test_probe();
    test_probe_backups_to_sign_in_again();
    test_probe_families();
    test_language();
    test_choose();
    test_not_paired();
    test_untrusted();
    test_private_server();
    test_paired();
    test_closed();
    test_suspension();
    test_other_server();
    test_down_and_no_address();
    test_relocated();
    test_sign_out();
    return CHECK_DONE("lantern session: the language told, address choice, not paired, a session closed, another server refused, a server found again by uid, signing out passed");
}
