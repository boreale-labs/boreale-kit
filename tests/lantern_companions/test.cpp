// source/lantern_kit/companions.cpp over two scripted servers: what a server
// names, once a day; whom to offer, never a companion's own, nor one refused or
// already there; one added with an invitation that only the server named gets;
// a server that moved, found again under its key; companions.json absent,
// damaged, newer, with keys of another version.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include <algorithm>
#include <cstdio>
#include <map>
#include <vector>

#include "check.h"
#include "fs.hpp"
#include "lantern_kit/companions.hpp"
#include "temp_dir.hpp"

using namespace lantern_kit;
using namespace lantern_kit::companions;

namespace
{
constexpr const char* MAIN    = "https://shelf.example.org";
constexpr const char* HOLIDAY = "https://holidays.example.org";
constexpr const char* MOVED   = "https://holidays-new.example.org";
constexpr const char* NEAR    = "https://192.168.8.20:8443";
constexpr const char* MAIN_UID = "0b8e4c12-7a3d-4f65-9e21-5c7d8a9b0e01";
constexpr const char* HOLIDAY_UID = "0b8e4c12-7a3d-4f65-9e21-5c7d8a9b0e02";
constexpr const char* SECOND_UID = "0b8e4c12-7a3d-4f65-9e21-5c7d8a9b0e03";
constexpr const char* OTHER_UID = "0b8e4c12-7a3d-4f65-9e21-5c7d8a9b0e04";
constexpr const char* CODE    = "R7WK-3NXD-V9QH-5TMB";
constexpr int64_t     NOW     = 1'800'000'000;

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
    std::int64_t unix_seconds() override { return NOW; }
};

struct Card final : lantern::CredentialStore
{
    std::map<std::string, lantern::Credentials>* kept;
    lantern::Result<std::optional<lantern::Credentials>> load(std::string_view uid, lantern::Allocator) override
    {
        const auto it = kept->find(std::string(uid));
        if (it == kept->end()) return std::optional<lantern::Credentials>{};
        return std::optional<lantern::Credentials>{ it->second };
    }
    lantern::Result<void> store(std::string_view uid, const lantern::Credentials& c) override
    {
        (*kept)[std::string(uid)] = c;
        return {};
    }
    lantern::Result<void> erase(std::string_view uid) override
    {
        kept->erase(std::string(uid));
        return {};
    }
};

struct Script
{
    struct Machine
    {
        std::string uid, name, key;
        bool        vouched = true;
    };
    std::map<std::string, Machine>              machines{ { MAIN, { MAIN_UID, "Living room shelf", "main key" } },
                                                          { HOLIDAY, { HOLIDAY_UID, "Holiday house", "holiday key" } } };
    std::string                                 list;
    uint16_t                                    list_status = 200, invitation_status = 201;
    bool                                        feature = true;
    std::vector<uint16_t>                       polls{ 200 };
    size_t                                      asked = 0;
    std::vector<std::string>                    calls;    // "host path"
    std::vector<std::string>                    bodies;   // of the pairings
    std::map<std::string, lantern::Credentials> card;

    size_t to(const std::string& what) const
    {
        return (size_t)std::ranges::count_if(calls, [&](const std::string& c) { return c.contains(what); });
    }
};

struct Net final : lantern::Transport
{
    Script&               s;
    lantern::ServerTrust& trust;
    Net(Script& script, lantern::ServerTrust& t) : s(script), trust(t) {}

    static lantern::Result<void> say(lantern::ResponseHandler& h, uint16_t status, const std::string& body)
    {
        if (!h.on_status(status) || !h.on_header("Content-Type", status < 400 ? "application/json" : "application/problem+json")) return {};
        if (status == 503) (void)h.on_header("Retry-After", "60");
        (void)h.on_body({ reinterpret_cast<const std::byte*>(body.data()), body.size() });
        return {};
    }
    static std::string problem(uint16_t status, const char* code) { return "{\"status\":" + std::to_string(status) + ",\"code\":\"" + code + "\"}"; }

    lantern::Result<void> send(const lantern::Request& r, lantern::ResponseHandler& h) override
    {
        const std::string url(r.url), host = url.substr(0, url.find('/', 8)), path = url.substr(host.size());
        s.calls.push_back(host + " " + path);
        const auto at = s.machines.find(host);
        if (at == s.machines.end()) return lantern::fail(lantern::Category::transport, "connection refused");
        const Script::Machine& m = at->second;
        if (!trust.accept({ reinterpret_cast<const std::uint8_t*>(m.key.data()), m.key.size() }, m.vouched))
            return lantern::fail(lantern::Category::refused, "not that key");
        if (path == "/.well-known/lantern")
            return say(h, 200, R"({"schema":1,"uid":")" + m.uid + R"(","name":")" + m.name + R"(","base":"/api/lantern","versions":[1],"platforms":["switch"],
              "account":{"state":"active","scopes":["library"]},"features":{"library":1,"pairing":1,"signatures":1)" + (s.feature ? R"(,"companions":1)" : "") + "}}");
        if (path.ends_with("/v1/companions")) return say(h, s.list_status, s.list_status == 200 ? s.list : problem(s.list_status, s.list_status == 404 ? "not_found" : "internal"));
        if (path.ends_with("/invitation")) {
            if (s.invitation_status != 201) return say(h, s.invitation_status, problem(s.invitation_status, "unavailable"));
            return say(h, 201, std::string(R"({"schema":1,"uid":"0b8e4c12-7a3d-4f65-9e21-5c7d8a9b0e02","code":")") + CODE + R"(","scopes":["library"],"expires":"2027-01-15T09:00:00Z"})");
        }
        if (path.ends_with("/v1/pairing")) {
            s.bodies.emplace_back(reinterpret_cast<const char*>(r.body.data()), r.body.size());
            return say(h, 200, R"({"schema":1,"code":"KQ4M-7TXD","verify":")" + host + R"(/pair","verify_complete":")" + host
                                   + R"(/pair?code=KQ4M-7TXD","poll":"/api/lantern/v1/pairing/p_1","interval":5,"expires":600})");
        }
        const uint16_t status = s.asked < s.polls.size() ? s.polls[s.asked] : 202;
        s.asked++;
        if (status == 200) return say(h, 200, R"({"schema":1,"token":"et_fictional_token_0002","scopes":["library"],"bound":true})");
        return say(h, status, status == 202 ? "" : problem(status, "gone"));
    }
};

struct World
{
    lantern::ServerTrust trust;
    Random               random;
    FixedClock           clock;
    Card                 card;
    Net                  net;
    Env                  env;
    explicit World(Script& s) : net(s, trust), env{ net, trust, random, clock, "KitTest/test", "switch", "", { "library" } } { card.kept = &s.card; }
};

std::function<SignInWorld()> maker(Script& s)
{
    return [&s] {
        auto w = std::make_shared<World>(s);
        return SignInWorld{ w, &w->env, &w->card, "" };
    };
}

lantern::Digest key_of(const std::string& key) { return lantern::Sha256::of(std::as_bytes(std::span(key))); }

std::string hex_of(const std::string& key)
{
    const auto hex = lantern::to_hex(key_of(key));
    return { hex.data(), hex.size() };
}

std::string named(const std::string& url, const std::string& spki = "", const std::string& uid = HOLIDAY_UID)
{
    return R"({"schema":1,"items":[{"uid":")" + uid + R"(","name":"Holiday house","urls":[")" + url + R"("])" + (spki.empty() ? "" : R"(,"spki":")" + spki + "\"") + "}]}";
}

Server paired(const char* id, const char* uid, const char* name, const char* url)
{
    Server s;
    s.id      = id;
    s.uid     = uid;
    s.name    = name;
    s.wan_url = url;
    return s;
}

// The main server, signed in to.
Server home(Script& script)
{
    std::remove(servers_file().c_str());
    std::remove(file().c_str());
    lantern::Credentials c;
    c.token = "et_fictional_token_0001";
    script.card[MAIN_UID] = c;
    const Server s = paired("a1", MAIN_UID, "Living room shelf", MAIN);
    std::string  why;
    CHECK(save_servers({ s }, &why));
    return s;
}

std::optional<List> read_now(Script& script, const Server& by, std::string* why = nullptr)
{
    World       w(script);
    std::string unused;
    return read(by, w.env, w.card, NOW, why ? why : &unused);
}

void test_read()
{
    Script       s;
    const Server by = home(s);
    s.list = named(HOLIDAY);
    const auto list = read_now(s, by);
    if (!CHECK(list && list->by == MAIN_UID && list->at == NOW && list->items.size() == 1)) return;
    CHECK((list->items[0] == Named{ HOLIDAY_UID, "Holiday house", { HOLIDAY }, "" }) && host(list->items[0]) == "holidays.example.org");
    s.list = named(NEAR, hex_of("holiday key"));
    CHECK(read_now(s, by)->items[0].spki == hex_of("holiday key"));
    // No companion: a server says so with an empty list or a 404, or knows nothing of them.
    s.list_status = 404;
    CHECK(read_now(s, by) && read_now(s, by)->items.empty());
    s.feature = false;
    const size_t before = s.to("/v1/companions");
    CHECK(read_now(s, by)->items.empty() && s.to("/v1/companions") == before);
    s.feature = true;
    // Not read: what was kept stays.
    std::string why;
    s.list_status = 500;
    CHECK(!read_now(s, by, &why) && !why.empty());
    s.machines.erase(MAIN);
    CHECK(!read_now(s, by, &why));
}

void test_offers()
{
    const Server main = paired("a1", MAIN_UID, "Living room shelf", MAIN);
    Server       second = paired("a2", SECOND_UID, "Workshop", "https://workshop.example.org");
    const Named  holiday{ HOLIDAY_UID, "Holiday house", { HOLIDAY }, "" };
    Book         book;
    CHECK(due(book, main, NOW) && !due(book, paired("a3", "", "New", MAIN), NOW));
    keep(book, { MAIN_UID, NOW, { holiday, { SECOND_UID, "Workshop", { "https://workshop.example.org" }, "" } } }, { main });
    CHECK(!due(book, main, NOW + EVERY - 1) && due(book, main, NOW + EVERY) && due(book, main, NOW - 60));   // a clock set back
    CHECK(offers(book, { main }).size() == 2);
    // The one already there is not offered; two servers that name the same one offer it once.
    keep(book, { SECOND_UID, NOW, { holiday } }, { main, second });
    const auto one = offers(book, { main, second });
    CHECK(one.size() == 1 && one[0].there == holiday && one[0].by.uid == MAIN_UID);
    CHECK(offers(book, { second, main })[0].by.uid == SECOND_UID);   // the user's order
    // A companion's own companions are nobody's choice, nor read.
    second.named_by = MAIN_UID;
    CHECK(!due(book, second, NOW + 9 * EVERY) && offers(book, { second }).empty());
    // A no is kept, shown while a server still names it, and taken back.
    refuse(book, HOLIDAY_UID, "Holiday house");
    refuse(book, HOLIDAY_UID, "Holiday house");
    refuse(book, "u-gone", "Old one");
    CHECK(book.refused.size() == 2 && offers(book, { main, second }).empty());
    const auto no = said_no(book, { main, second });
    CHECK(no.size() == 1 && no[0].there.uid == HOLIDAY_UID);
    allow(book, HOLIDAY_UID);
    CHECK(offers(book, { main, second }).size() == 1);
    // The list of a server that is gone goes at the next read.
    keep(book, { MAIN_UID, NOW, {} }, { main });
    CHECK(book.lists.size() == 1 && book.lists[0].items.empty());
    CHECK(offers(book, std::vector<Server>(MAX_SERVERS, main)).empty());   // no room for one more
    for (size_t i = 0; i < MAX_REFUSED + 3; i++) refuse(book, "u-" + std::to_string(i), "");
    CHECK(book.refused.size() == MAX_REFUSED && book.refused.back().uid == "u-" + std::to_string(MAX_REFUSED + 2));
}

void test_file()
{
    std::remove(file().c_str());
    CHECK(load().lists.empty() && load().refused.empty());
    std::string why;
    Book        book;
    book.lists   = { { MAIN_UID, NOW, { { HOLIDAY_UID, "Holiday house", { HOLIDAY, NEAR }, hex_of("k") } } } };
    book.refused = { { "u-no", "Workshop" } };
    CHECK(save(book, &why));
    Book back = load();
    CHECK(back.lists.size() == 1 && back.lists[0].at == NOW && back.lists[0].items == book.lists[0].items && back.refused[0].uid == "u-no" && back.refused[0].name == "Workshop");
    // The keys of another version stay; what is no companion is left out, the others read.
    fs::write(file(), R"({"schema":1,"later":true,"lists":[7,{"by":"0b8e4c12-7a3d-4f65-9e21-5c7d8a9b0e01","at":5,"items":[{"uid":"a","name":"A","urls":["http://a.example.org"]},
      {"uid":"b","name":"B","urls":["https://b.example.org"],"spki":"zz"},{"uid":"c","name":"C","urls":["https://c.example.org/x","https://c.example.org"]}]}],"refused":[{"name":"x"}]})");
    back = load();
    CHECK(back.lists.size() == 1 && back.lists[0].items.size() == 1 && back.lists[0].items[0].urls == std::vector<std::string>{ "https://c.example.org" } && back.refused.empty());
    CHECK(save(back, &why) && fs::read(file()).contains("\"later\": true"));
    for (const char* damaged : { "", "[1]", "{" }) {
        fs::write(file(), damaged);
        CHECK(load().lists.empty() && save(book, &why));
    }
    const std::string newer = R"({"schema":2,"refused":[{"uid":"u-no"}]})";
    fs::write(file(), newer);
    CHECK(load().refused.empty() && !save(book, &why) && !why.empty() && fs::read(file()) == newer);
    std::remove(file().c_str());
    // Who named a server is in servers.json, only then.
    Server s = paired("a1", HOLIDAY_UID, "Holiday house", HOLIDAY);
    CHECK(!servers_to_json({ s }).contains("named_by"));
    s.named_by = MAIN_UID;
    CHECK(servers_from_json(servers_to_json({ s }))[0].named_by == MAIN_UID && servers_from_json(servers_to_json({ s }))[0].kept.empty());
}

Joined join_now(Script& s, const Server& by, const std::string& list, std::vector<int>* waits = nullptr)
{
    s.list = list;
    const auto read = read_now(s, by);
    return join({ read->items.at(0), by }, "Den console", maker(s), [&](int seconds) {
        if (waits) waits->push_back(seconds);
        return true;
    });
}

void test_join()
{
    std::string why;
    {
        Script       s;
        const Server by = home(s);
        s.polls = { 202, 200 };
        std::vector<int> waits;
        const Joined     j = join_now(s, by, named(HOLIDAY), &waits);
        CHECK(j.how == How::ADDED && j.keep && waits == std::vector<int>{ 5 });
        CHECK(s.bodies.size() == 1 && s.bodies[0].contains(CODE) && s.bodies[0].contains("Den console"));
        // Nothing is written before the app says so; then both files.
        CHECK(load_servers().size() == 1 && !s.card.contains(HOLIDAY_UID));
        CHECK(j.keep(&why) && s.card[HOLIDAY_UID].token == "et_fictional_token_0002" && s.card[MAIN_UID].token == "et_fictional_token_0001");
        const auto all = load_servers();
        if (!CHECK(all.size() == 2)) return;
        CHECK(all[1].uid == HOLIDAY_UID && all[1].name == "Holiday house" && all[1].wan_url == HOLIDAY && all[1].lan_url.empty() && all[1].named_by == MAIN_UID);
        CHECK(!all[1].id.empty() && all[1].asked == std::vector<std::string>{ "library" } && may_help(all[0], all[1]));
        CHECK(j.keep(&why) && load_servers().size() == 2);   // not listed twice
    }
    {
        // A server of its own network, known by its key alone: that key is pinned.
        Script       s;
        const Server by = home(s);
        s.machines[NEAR] = { HOLIDAY_UID, "Holiday house", "holiday key", false };
        const Joined j = join_now(s, by, named(NEAR, hex_of("holiday key")));
        CHECK(j.how == How::ADDED && j.keep(&why) && s.card[HOLIDAY_UID].spki == key_of("holiday key") && load_servers()[1].lan_url == NEAR);
    }
    const auto stops = [&](const std::string& list, const std::function<void(Script&)>& change, How how) {
        Script       s;
        const Server by = home(s);
        change(s);
        const Joined j = join_now(s, by, list);
        CHECK(j.how == how && !j.keep && s.bodies.empty() && load_servers().size() == 1);
        return s;
    };
    // Another server, another key, or no authority for it: the code never leaves.
    stops(named(HOLIDAY), [](Script& s) { s.machines[HOLIDAY].uid = OTHER_UID; }, How::OTHER_SERVER);
    stops(named(HOLIDAY, hex_of("another key")), [](Script&) {}, How::OTHER_SERVER);
    stops(named(HOLIDAY), [](Script& s) { s.machines[HOLIDAY].vouched = false; }, How::OTHER_SERVER);
    // It stops there: the next address is not tried.
    const std::string two = R"({"schema":1,"items":[{"uid":"0b8e4c12-7a3d-4f65-9e21-5c7d8a9b0e02","name":"Holiday house","urls":["https://holidays.example.org","https://192.168.8.20:8443"]}]})";
    CHECK(stops(two, [](Script& s) { s.machines[HOLIDAY].uid = OTHER_UID; }, How::OTHER_SERVER).to(NEAR) == 0);
    stops(named(HOLIDAY), [](Script& s) { s.machines.erase(HOLIDAY); }, How::AWAY);
    stops(named(HOLIDAY), [](Script& s) { s.invitation_status = 503; }, How::AWAY);
    {
        Script       s;
        const Server by = home(s);
        s.polls = { 410 };
        CHECK(join_now(s, by, named(HOLIDAY)).how == How::FAILED);
        s.asked = 0;
        s.polls = {};   // it never says yes: given up
        CHECK(join_now(s, by, named(HOLIDAY)).how == How::FAILED && s.asked <= 12);
    }
}

void test_moved()
{
    Script       s;
    const Server by = home(s);
    Server       holiday = paired("a2", HOLIDAY_UID, "Holiday house", HOLIDAY);
    holiday.lan_url = NEAR;
    lantern::Credentials c;
    c.token = "et_fictional_token_0002";
    s.card[HOLIDAY_UID] = c;
    const auto look = [&](const std::string& url) {
        s.list = named(url);
        const auto list = read_now(s, by);
        World      w(s);
        return moved(*list, { by, holiday }, w.env, w.card);
    };
    // It answers where it is, or the address is the one known: nothing to change.
    CHECK(look(MOVED).empty() && s.to(MOVED) == 0);
    s.machines.erase(HOLIDAY);
    CHECK(look(HOLIDAY).empty() && look(MOVED).empty());
    // There, no key pinned: its user says first. The other address known stays.
    s.machines[MOVED] = { HOLIDAY_UID, "Holiday house", "holiday key" };
    auto found = look(MOVED);
    if (!CHECK(found.size() == 1)) return;
    CHECK(found[0].ask && found[0].by == "Living room shelf" && found[0].server.wan_url == MOVED && found[0].server.lan_url == NEAR && found[0].server.id == "a2");
    // The key pinned: used at once. Another key, or another server: never.
    s.card[HOLIDAY_UID].spki = key_of("holiday key");
    found = look(MOVED);
    CHECK(found.size() == 1 && !found[0].ask);
    s.machines[MOVED].key = "someone else";
    CHECK(look(MOVED).empty());
    s.machines[MOVED] = { OTHER_UID, "Holiday house", "holiday key" };
    CHECK(look(MOVED).empty());
}
}   // namespace

int main()
{
    TempDir tmp("lantern_companions", TempDir::Enter);
    test_read();
    test_offers();
    test_file();
    test_join();
    test_moved();
    return CHECK_DONE("lantern companions: read, offered, added, moved, the file passed");
}
