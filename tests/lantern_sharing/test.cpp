// source/lantern_kit/sharing.cpp over a scripted server that keeps the
// documents it is sent: what is asked, what leaves and what never does, a
// choice stopped here, offline or elsewhere, a changed server, a sign-out.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include <algorithm>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <vector>

#include "check.h"
#include "lantern_kit/sharing.hpp"
#include "temp_dir.hpp"
#include "util/json_util.hpp"
#include "util/paths.hpp"

using namespace lantern_kit;
using server_space::Got;
using sharing::Item;
using sharing::Items;
using sharing::Offer;

namespace
{
constexpr const char* HOMEBREW = "org.example.frostline";
constexpr const char* EVERYTHING = R"("view","statistics","messages","rankings","downloads","history")";

struct Shelf final : lantern::Transport
{
    bool        telemetry = true, down = false, views_known = true, views = false;
    std::string uid = "u-1", user = "lea";
    std::string scopes = R"("library","account","messages")";
    std::string sections = R"("system","apps","homebrew","play","transfers")", uses = EVERYTHING;
    std::string days = R"(,"telemetry_history_days":365)", accounts = R"(,"rankings_accounts":5)";
    int         refuse = 0;   // the status a document gets, 0: taken
    std::string asks;         // the handshake's `asks`, as JSON; "" for none

    nlohmann::json        document;   // the one kept, null without one
    std::string           at;         // "<console>/<homebrew>" of it
    std::set<std::string> stopped;
    std::string           stopped_consent;   // all was stopped under this one
    std::vector<std::string> requests;       // "PUT", "DELETE messages", "DELETE *", "PATCH true"

    std::string entry() const
    {
        std::string words;
        for (const auto& s : stopped) words += (words.empty() ? "\"" : ",\"") + s + "\"";
        return R"({"schema":1,"platform":"switch","console":")" + at.substr(0, at.find('/')) + R"(","homebrew":")" + HOMEBREW +
               R"(","received":"2026-12-22T19:30:00Z","size":100,"device":"Living room Switch","device_id":"d_here","uses":["view"],"sections":["system"],"refused":[],"stopped":[)" +
               words + "]}";
    }
    static std::string problem(int status, const char* code)
    {
        return R"({"schema":1,"type":"about:blank","title":"Refused","status":)" + std::to_string(status) + R"(,"code":")" + code + "\"}";
    }

    std::pair<int, std::string> answer(lantern::Method method, const std::string& url, const std::string& body)
    {
        const auto has = [&](const char* s) { return url.find(s) != std::string::npos; };
        if (has("/.well-known/lantern"))
            return { 200, R"({"schema":1,"uid":")" + uid + R"(","name":"Living room shelf","base":"/api/lantern","versions":[1],"platforms":["switch"],
                "account":{"state":"active","scopes":[)" + scopes + R"(],"bound":false},"features":{"library":1,"account":1,"messages":1,"telemetry":)" + (telemetry ? "1" : "0") + "}" +
                (telemetry ? R"(,"telemetry":{"sections":[)" + sections + R"(],"uses":[)" + uses + "]}" : "") +
                R"(,"limits":{"page_size":500,"message_size":2048,"telemetry_size":1048576,"telemetry_days":180)" + days + accounts + (views_known ? R"(,"message_views":true)" : "") + "}" +
                (asks.empty() ? "" : ",\"asks\":" + asks) + "}" };
        if (has("/v1/account")) {
            if (method != lantern::Method::get) {
                views = body.find("true") != std::string::npos;
                requests.push_back(views ? "views true" : "views false");
            }
            return { 200, R"({"schema":1,"name":")" + user + R"(","state":"active","created":"2026-10-01T08:00:00Z","scopes":[)" + scopes +
                R"(],"device":{"id":"d_here","device":"Living room Switch","created":"2026-10-01T08:00:00Z","bound":false,"scopes":[)" + scopes +
                R"(],"current":true})" + (views_known ? std::string(R"(,"views":)") + (views ? "true" : "false") : "") + R"(,"totals":{"devices":1}})" };
        }
        const size_t route = url.find("/v1/telemetry/");
        if (route == std::string::npos) return { 404, problem(404, "not_found") };
        std::string path = url.substr(route + 14);
        path = path.substr(0, path.find('?'));
        if (method == lantern::Method::put) {
            requests.push_back("PUT");
            if (refuse) return { refuse, problem(refuse, "refused") };
            nlohmann::json fresh = nlohmann::json::parse(body);
            const std::string consent = fresh.at("consent");
            if (consent == stopped_consent) return { 410, problem(410, "gone") };
            if (document.is_null() || document.at("consent") != consent) stopped.clear();
            const bool first = document.is_null();
            document = fresh;
            at = path;
            return { first ? 201 : 200, this->entry() };
        }
        const bool mine = !document.is_null() && path.starts_with(at);
        if (method == lantern::Method::get) return mine ? std::pair{ 200, this->entry() } : std::pair{ 404, problem(404, "not_found") };
        const std::string choice = std::ranges::count(path, '/') == 2 ? path.substr(path.rfind('/') + 1) : "*";
        requests.push_back("DELETE " + choice);
        if (choice == "*") {
            if (mine) this->stop_all();
            return { 204, "" };
        }
        if (!mine) return { 404, problem(404, "not_found") };
        stopped.insert(choice);
        return { 204, "" };
    }
    void stop_all()
    {
        stopped_consent = document.at("consent");
        document = nullptr;
    }

    [[nodiscard]] bool streams_bodies() const noexcept override { return true; }
    lantern::Result<void> send(const lantern::Request& r, lantern::ResponseHandler& h) override
    {
        if (down) return lantern::fail(lantern::Category::transport, "connection refused");
        const auto [status, body] = this->answer(r.method, std::string(r.url), std::string(reinterpret_cast<const char*>(r.body.data()), r.body.size()));
        if (!h.on_status((uint16_t)status)) return {};
        if (!h.on_header("Content-Type", status < 400 ? "application/json" : "application/problem+json")) return {};
        if (!h.on_header("Content-Length", std::to_string(body.size()))) return {};
        if (!body.empty()) (void)h.on_body(std::as_bytes(std::span(body)));
        return {};
    }
};

struct Random final : lantern::RandomSource
{
    uint8_t               seed = 1;
    lantern::Result<void> fill(std::span<std::uint8_t> out) override
    {
        for (size_t i = 0; i < out.size(); i++) out[i] = (uint8_t)(i * 31 + seed);
        seed++;
        return {};
    }
};
struct FixedClock final : lantern::Clock
{
    std::int64_t now = 1'800'000'000;
    std::int64_t unix_seconds() override { return now; }
};
struct Store final : lantern::CredentialStore
{
    lantern::Result<std::optional<lantern::Credentials>> load(std::string_view, lantern::Allocator) override
    {
        lantern::Credentials c;
        c.token = "et_fictional";
        return std::optional<lantern::Credentials>{ c };
    }
    lantern::Result<void> store(std::string_view, const lantern::Credentials&) override { return {}; }
    lantern::Result<void> erase(std::string_view) override { return {}; }
};

constexpr Items READS = sharing::SECTIONS | Items{ Item::SEEN };

struct World
{
    TempDir              tmp{ "lantern_sharing", TempDir::Enter };
    Shelf                shelf;
    Random               random;
    FixedClock           clock;
    Store                store;
    lantern::ServerTrust trust;
    Env                  env{ shelf, trust, random, clock, "KitTest/test", "switch", "" };
    std::chrono::sys_days today = std::chrono::year(2026) / 12 / 24;   // a Thursday of 2026-W52
    Sharing              sharing = this->app(HOMEBREW);

    World() { shelf.views_known = false; }
    Sharing app(const char* id, Items reads = READS)
    {
        Server s;
        s.id = "0123456789abcdef";
        s.name = "Shelf";
        s.wan_url = "https://shelf.example.org";
        s.uid = "u-1";
        return Sharing(s, id, reads, [this] { return SignInWorld{ nullptr, &env, &store, "" }; },
                       [this] { return std::chrono::year_month_day(today); });
    }
    SharingSent send(Sharing& from)
    {
        return from.send("Frostline", "1.4.0", [](lantern::Telemetry* d) {
            d->system.emplace().version = "23.0.1";
            d->apps.emplace();
            d->homebrew.emplace();
            d->play.emplace();
            d->play->first_week = d->play->last_week = "2026-W51";
        });
    }
    SharingSent send() { return this->send(sharing); }
    sharing::State accept(Items yes)
    {
        const auto s = sharing.load();
        CHECK(sharing.answer(s, yes).kept);
        return sharing.load();
    }
    sharing::State accept_all() { return this->accept(sharing::SECTIONS | sharing::USES); }
    bool asked(const std::string& what) const { return std::ranges::find(shelf.requests, what) != shelf.requests.end(); }
};

void test_nothing_before_a_yes()
{
    World w;
    auto  s = w.sharing.load();
    REQUIRE(s.got == Got::OK);
    CHECK(s.offer == Offer::ASKS && s.on.empty() && s.ask == (sharing::SECTIONS | sharing::USES) && s.offered == s.ask);
    CHECK(s.accounts == 5 && s.days == 365 && s.accounts_before == 0 && s.days_before == 0);
    CHECK(w.send() == SharingSent::NOTHING && !w.sharing.due(1'800'000'000));

    // Refused: kept here, said to nobody, not asked again; still offered in the settings.
    const auto reply = w.sharing.answer(s, {});
    CHECK(reply.kept && reply.told == Got::OK);
    s = w.sharing.load();
    CHECK(s.ask.empty() && s.on.empty() && !s.offered.empty());
    CHECK(w.send() == SharingSent::NOTHING && w.shelf.requests.empty());
    CHECK(!paths::file_exists(console_ids_file()));
}

void test_round_trip()
{
    World w;
    auto  s = w.accept_all();
    CHECK(s.ask.empty() && s.on == (sharing::SECTIONS | sharing::USES) && s.days_on == 365);
    CHECK(w.shelf.requests.empty() && w.sharing.due(1'800'000'000));   // a yes alone sends nothing yet
    REQUIRE(w.send() == SharingSent::OK);
    auto& d = w.shelf.document;
    CHECK(d["uses"].size() == 6 && d["history_days"] == 365 && d["rankings_accounts"] == 5 && !d.contains("refused"));
    CHECK(d["app"]["name"] == "Frostline" && d["app"]["version"] == "1.4.0" && d.contains("system") && d.contains("play"));
    CHECK(w.shelf.at.ends_with(std::string("/") + HOMEBREW) && w.shelf.at.find("lea") == std::string::npos);
    // Once a day.
    CHECK(w.send() == SharingSent::NOTHING && !w.sharing.due(1'800'000'000 + 86399) && w.sharing.due(1'800'000'000 + 86400));
    CHECK(w.sharing.due(1));   // a clock set back
    w.clock.now += 86400;
    CHECK(w.send() == SharingSent::OK && w.shelf.requests.size() == 2);
}

void test_some_only()
{
    World w;
    auto  s = w.accept({ Item::PLAY, Item::SYSTEM, Item::RANKINGS, Item::HISTORY });
    // The rankings alone take nothing but the games and the time played.
    CHECK(s.on == Items({ Item::PLAY, Item::RANKINGS, Item::HISTORY }) && s.ask.empty());
    REQUIRE(w.send() == SharingSent::OK);
    CHECK(!w.shelf.document.contains("system") && w.shelf.document.contains("play"));
    CHECK(w.shelf.document["refused"].size() == 4);

    // What this app does not read is never asked for.
    World other;
    auto  few = other.app(HOMEBREW, { Item::SYSTEM });
    s = few.load();
    CHECK(s.ask == Items({ Item::SYSTEM, Item::VIEW, Item::STATISTICS, Item::MESSAGES, Item::DOWNLOADS, Item::HISTORY }));
    auto none = other.app(HOMEBREW, {});
    s = none.load();
    CHECK(s.offer == Offer::NONE && s.ask.empty());
}

void test_stop()
{
    World w;
    auto  s = w.accept_all();
    REQUIRE(w.send() == SharingSent::OK);
    Items keep = s.on;
    keep.remove(Item::MESSAGES);
    auto reply = w.sharing.change(s, keep);
    CHECK(reply.kept && reply.told == Got::OK && w.asked("DELETE messages"));
    CHECK(Sharing::stopped("u-1") == Items{ Item::MESSAGES });
    s = w.sharing.load();
    CHECK(!s.on.has(Item::MESSAGES) && s.on.has(Item::VIEW) && s.ask.empty());
    REQUIRE(w.send() == SharingSent::OK);   // at once after a change
    CHECK(w.shelf.document["uses"].size() == 5);

    // Taken up again: the server's memory of the stop does not undo it.
    keep.add(Item::MESSAGES);
    CHECK(w.sharing.change(w.sharing.load(), keep).kept);
    CHECK(w.sharing.load().on.has(Item::MESSAGES) && Sharing::stopped("u-1").empty());
    REQUIRE(w.send() == SharingSent::OK);
    CHECK(w.sharing.load().on.has(Item::MESSAGES) && w.shelf.document["uses"].size() == 6);

    // The last use gone, nothing of it is left on either side.
    s = w.sharing.load();
    CHECK(w.sharing.change(s, sharing::SECTIONS).kept);
    s = w.sharing.load();
    CHECK(s.on.empty() && s.ask.empty() && w.shelf.document.is_null() && w.shelf.requests.back() == "DELETE *");
    CHECK(w.send() == SharingSent::NOTHING);
    // And agreed again later, under another word.
    CHECK(w.sharing.change(s, { Item::PLAY, Item::VIEW }).kept && w.send() == SharingSent::OK && !w.shelf.document.is_null());
}

// Stopping needs no server: told as soon as it answers, before any document.
void test_stop_offline()
{
    World w;
    w.accept_all();
    REQUIRE(w.send() == SharingSent::OK);
    w.shelf.down = true;
    auto s = w.sharing.load();
    CHECK(s.got == Got::UNREACHABLE && s.on == (sharing::SECTIONS | sharing::USES) && s.offered.empty() && !s.untold && s.days_on == 365 && s.accounts == 5);
    Items keep = s.on;
    keep.remove(Item::PLAY);
    auto reply = w.sharing.change(s, keep);
    CHECK(reply.kept && reply.told == Got::UNREACHABLE);
    s = w.sharing.load();
    CHECK(!s.on.has(Item::PLAY) && s.untold);
    CHECK(w.send() == SharingSent::FAILED && w.sharing.due(1'800'000'000));
    // Nothing starts without the server.
    keep.add(Item::PLAY);
    s.offered = keep;
    CHECK(!w.sharing.change(s, keep).kept && !w.sharing.load().on.has(Item::PLAY));

    w.shelf.down = false;
    w.shelf.requests.clear();
    CHECK(w.send() == SharingSent::OK);
    REQUIRE(w.shelf.requests.size() == 2);
    CHECK(w.shelf.requests[0] == "DELETE play" && w.shelf.requests[1] == "PUT" && !w.shelf.document.contains("play"));
    CHECK(!w.sharing.load().untold);

    // Never sent: nothing to tell.
    World fresh;
    s = fresh.accept_all();
    CHECK(fresh.sharing.change(s, {}).kept && fresh.shelf.requests.empty() && !fresh.sharing.load().untold);
}

void test_stopped_elsewhere()
{
    World w;
    w.accept_all();
    REQUIRE(w.send() == SharingSent::OK);
    w.shelf.stopped = { "messages", "homebrew" };
    auto s = w.sharing.load();
    CHECK(!s.on.has(Item::MESSAGES) && !s.on.has(Item::HOMEBREW) && s.on.has(Item::VIEW) && s.ask.empty());
    // All of it: the 410 says so, and nothing is sent nor asked again.
    w.shelf.stop_all();
    w.clock.now += 86400;
    CHECK(w.send() == SharingSent::STOPPED);
    s = w.sharing.load();
    CHECK(s.on.empty() && s.ask.empty() && !s.offered.empty());
    w.clock.now += 86400;
    CHECK(w.send() == SharingSent::NOTHING);
}

// What the server's owner requires and proposes (SPEC.md § 5.10): read, owed
// until agreed to, and this app calls the server no more once it is refused.
void test_required()
{
    World w;
    w.shelf.asks = R"({"telemetry":{"sections":["system","apps","homebrew","play","transfers"],"uses":["view","statistics","history"],
        "required":["system","view"],"proposed":["play","statistics"],"held_from":"2027-02-01T00:00:00Z"}})";
    auto s = w.sharing.load();
    REQUIRE(s.got == Got::OK);
    CHECK(s.required == Items({ Item::SYSTEM, Item::VIEW }) && s.proposed == Items({ Item::PLAY, Item::STATISTICS }) && s.unread.empty());
    CHECK(sharing::owed(s) == s.required && s.ask.has(Item::SYSTEM) && s.ask.has(Item::VIEW));
    // Not held before the day the server gives (the test's clock is in January 2027).
    CHECK(s.held_from == 1'801'440'000);   // in seconds, as the clock
    CHECK(s.held_from > w.clock.now && !s.held && !s.away && !stays_away("u-1"));
    w.clock.now = s.held_from;
    CHECK(w.sharing.load().held);

    // Agreed to: nothing is owed, the server is used as before.
    CHECK(w.sharing.answer(s, { Item::SYSTEM, Item::VIEW, Item::PLAY }).kept);
    s = w.sharing.load();
    CHECK(sharing::owed(s).empty() && !s.held && !s.away && s.on.has(Item::PLAY) && !stays_away("u-1"));
    CHECK(w.send() == SharingSent::OK);

    // A required choice turned off in the setting: stopped and erased as always, then the server is called no more.
    CHECK(w.sharing.change(s, { Item::SYSTEM, Item::PLAY, Item::STATISTICS }).kept);
    CHECK(stays_away("u-1") && w.asked("DELETE view"));
    // Nothing goes to a server no longer called, what stayed on included.
    CHECK(Sharing::stopped("u-1").has(Item::VIEW) && Sharing::stopped("u-1").has(Item::PLAY));
    Server shelf;
    shelf.id      = "0123456789abcdef";
    shelf.wan_url = "https://shelf.example.org";
    shelf.uid     = "u-1";
    Connected c = connect(shelf, w.env, w.store);
    CHECK(c.status == Status::Failed && c.away && !c.client);
    // The setting still reaches it, to agree again; refused again, it is not asked by itself.
    s = w.sharing.load();
    CHECK(s.got == Got::OK && s.away && s.held && sharing::owed(s) == Items{ Item::VIEW } && s.ask.has(Item::VIEW));
    // Kept in the file: read again at the next start.
    stay_away("u-1", false);
    CHECK(Sharing::restore_away() == 1 && stays_away("u-1"));

    // Agreed to again: called again.
    CHECK(w.sharing.answer(s, { Item::VIEW }).kept);
    s = w.sharing.load();
    CHECK(!stays_away("u-1") && !s.away && sharing::owed(s).empty() && Sharing::restore_away() == 0);
    CHECK(!Sharing::stopped("u-1").has(Item::VIEW));

    // A required section this app does not read is no refusal.
    Sharing other = w.app("dev.boreale.other", { Item::GAMES });
    const auto o = other.load();
    CHECK(o.unread == Items{ Item::SYSTEM } && o.required == Items{ Item::VIEW });

    // Stopped from elsewhere: their choice here too, not asked by itself, said once.
    w.clock.now += 86400;
    REQUIRE(w.send() == SharingSent::OK);
    w.shelf.stopped = { "view" };
    s = w.sharing.load();
    CHECK(s.stopped_elsewhere && s.away && stays_away("u-1"));
    CHECK(!w.sharing.load().stopped_elsewhere);
    // Signing out forgets it all.
    Sharing::forget("u-1");
    CHECK(!stays_away("u-1"));
}

void test_changed_server()
{
    World w;
    w.shelf.uses = R"("view","rankings","history")";
    w.shelf.days = R"(,"telemetry_history_days":90)";
    w.accept_all();
    REQUIRE(w.send() == SharingSent::OK);

    // Fewer accounts in a list: asked again, alone, and left out until then.
    w.shelf.accounts = R"(,"rankings_accounts":2)";
    auto s = w.sharing.load();
    CHECK(s.ask == Items{ Item::RANKINGS } && s.accounts == 2 && s.accounts_before == 5 && !s.on.has(Item::RANKINGS) && s.on.has(Item::VIEW));
    w.clock.now += 86400;
    CHECK(w.send() == SharingSent::OK && w.shelf.document["uses"].size() == 2);
    CHECK(w.sharing.answer(s, {}).kept);
    s = w.sharing.load();
    CHECK(s.ask.empty() && !s.on.has(Item::RANKINGS) && s.on.has(Item::VIEW) && s.on.has(Item::HISTORY));
    // Turned on in the settings: under the number they show.
    CHECK(w.sharing.change(s, s.on | Items{ Item::RANKINGS }).kept && w.sharing.load().on.has(Item::RANKINGS));
    CHECK(w.send() == SharingSent::OK && w.shelf.document["rankings_accounts"] == 2);
    w.shelf.accounts = "";   // no number is the least safe one
    s = w.sharing.load();
    CHECK(s.accounts == 1 && s.accounts_before == 2 && w.sharing.answer(s, { Item::RANKINGS }).kept && w.sharing.load().on.has(Item::RANKINGS));

    // A longer history: refused, the one agreed to goes on as it was.
    w.shelf.days = "";
    s = w.sharing.load();
    CHECK(s.ask == Items{ Item::HISTORY } && s.days == sharing::NO_LIMIT && s.days_before == 90 && s.on.has(Item::HISTORY));
    CHECK(w.sharing.answer(s, {}).kept);
    s = w.sharing.load();
    CHECK(s.ask.empty() && s.on.has(Item::HISTORY) && s.days_on == 90);
    CHECK(w.send() == SharingSent::OK && w.shelf.document["history_days"] == 90);
    // Shorter: nothing to ask.
    w.shelf.days = R"(,"telemetry_history_days":30)";
    CHECK(w.sharing.load().ask.empty());

    // A use the server adds, and one it no longer makes.
    w.shelf.uses = R"("view","history","statistics","later-one")";
    s = w.sharing.load();
    CHECK(s.ask == Items{ Item::STATISTICS } && !s.offered.has(Item::RANKINGS));

    // Accepted, the longer one replaces the other.
    World longer;
    longer.shelf.days = R"(,"telemetry_history_days":90)";
    longer.accept_all();
    longer.shelf.days = "";
    s = longer.accept({ Item::HISTORY });
    CHECK(s.days_on == sharing::NO_LIMIT && s.on == (sharing::SECTIONS | sharing::USES));
    CHECK(longer.send() == SharingSent::OK && longer.shelf.document["history_days"].is_null());
}

void test_old_server()
{
    World w;
    w.shelf.telemetry = false;
    auto s = w.sharing.load();
    CHECK(s.got == Got::OK && s.offer == Offer::NONE && s.ask.empty() && s.offered.empty());
    w.shelf.scopes = R"("library")";
    s = w.sharing.load();
    CHECK(s.offer == Offer::OLD_ACCESS && s.ask.empty());
    // Turned off by its owner while it still keeps some: nothing to ask.
    World off;
    off.accept_all();
    REQUIRE(off.send() == SharingSent::OK);
    off.shelf.uses = "";
    s = off.sharing.load();
    CHECK(s.offered.empty() && s.ask.empty() && !s.on.empty());
    off.clock.now += 86400;
    CHECK(off.send() == SharingSent::NOTHING);
    CHECK(off.sharing.change(s, {}).kept && off.shelf.document.is_null());
}

void test_seen()
{
    World w;
    w.shelf.telemetry = false;
    w.shelf.views_known = true;
    auto s = w.sharing.load();
    CHECK(s.offer == Offer::ASKS && s.ask == Items{ Item::SEEN } && s.on.empty());
    CHECK(w.sharing.answer(s, { Item::SEEN }).told == Got::OK && w.shelf.views && w.asked("views true"));
    s = w.sharing.load();
    CHECK(s.on == Items{ Item::SEEN } && s.ask.empty());
    // Taken back while the server is away: said as soon as it answers.
    w.shelf.down = true;
    CHECK(w.sharing.change(s, {}).told == Got::UNREACHABLE && w.shelf.views);
    w.shelf.down = false;
    CHECK(w.sharing.due(1'800'000'000) && w.send() == SharingSent::NOTHING && !w.shelf.views);
    CHECK(w.sharing.load().ask.empty());

    // Not kept as asked when it could not be done.
    World lost;
    lost.shelf.telemetry = false;
    lost.shelf.views_known = true;
    s = lost.sharing.load();
    lost.shelf.down = true;
    CHECK(lost.sharing.answer(s, { Item::SEEN }).told == Got::UNREACHABLE);
    lost.shelf.down = false;
    CHECK(lost.sharing.load().ask == Items{ Item::SEEN });

    // An app without messages, or an access that cannot read them: not asked.
    CHECK(lost.app(HOMEBREW, sharing::SECTIONS).load().ask.empty());
    lost.shelf.scopes = R"("library","account")";
    CHECK(lost.sharing.load().ask.empty());
}

void test_forget()
{
    World w;
    w.accept_all();
    REQUIRE(w.send() == SharingSent::OK);
    const std::string console = w.shelf.at.substr(0, w.shelf.at.find('/'));
    // Another app of this console: the same id, its own agreement (in its own folder).
    REQUIRE(std::remove(sharing_file().c_str()) == 0);
    auto second = w.app("org.example.shelf");
    CHECK(!second.load().ask.empty() && second.answer(second.load(), sharing::SECTIONS | sharing::USES).kept);
    std::string ids;
    CHECK(paths::read_file(console_ids_file(), ids) && ids.find(console) != std::string::npos && ids.find("org.example.shelf") != std::string::npos);

    World gone;
    gone.accept_all();
    REQUIRE(gone.send() == SharingSent::OK);
    const std::string first = gone.shelf.at;
    CHECK(!Sharing::forget("u-other"));
    Sharing::erased("u-1");   // a yes that stands is left alone
    CHECK(!gone.sharing.load().on.empty());
    CHECK(Sharing::forget("u-1"));
    auto s = gone.sharing.load();   // tells the server what the sign-out may not have
    CHECK(s.on.empty() && s.ask == (sharing::SECTIONS | sharing::USES) && gone.shelf.requests.back() == "DELETE *" && gone.shelf.document.is_null());
    CHECK(gone.sharing.answer(s, s.ask).kept && gone.send() == SharingSent::OK && gone.shelf.at != first);   // another id

    // The server heard of the sign-out: nothing is kept to tell it, nor of it.
    CHECK(Sharing::forget("u-1"));
    Sharing::erased("u-1");
    std::string left;
    CHECK(paths::read_file(sharing_file(), left) && left.find("u-1") == std::string::npos);
    const size_t before = gone.shelf.requests.size();
    CHECK(!gone.sharing.load().ask.empty() && std::find(gone.shelf.requests.begin() + (long)before, gone.shelf.requests.end(), "DELETE *") == gone.shelf.requests.end());
    CHECK(!Sharing::forget("u-1"));
}

void test_shown_twice()
{
    World w;
    CHECK(w.sharing.may_show("a"));
    w.sharing.shown("a");
    CHECK(w.sharing.may_show("a"));
    w.sharing.shown("a");
    CHECK(!w.sharing.may_show("a") && w.sharing.may_show("b"));
    w.sharing.shown("b");
    CHECK(w.sharing.may_show("b"));
}

void test_file()
{
    World w;
    w.accept_all();
    REQUIRE(w.send() == SharingSent::OK);
    std::string text;
    REQUIRE(paths::read_file(sharing_file(), text));
    CHECK(text.find("\"lea\"") == std::string::npos && text.find("et_fictional") == std::string::npos);
    // What another version added stays.
    auto root = nlohmann::json::parse(text);
    CHECK(root["schema"] == 1);
    root["later"] = 1;
    root["servers"]["u-1"]["later"] = 2;
    REQUIRE(paths::atomic_write(sharing_file(), root.dump()));
    w.sharing.shown("a");
    REQUIRE(paths::read_file(sharing_file(), text));
    root = nlohmann::json::parse(text);
    CHECK(root["later"] == 1 && root["servers"]["u-1"]["later"] == 2);

    // A newer file, or a newer agreement in it: nothing asked nor sent, not written over.
    const auto untouched = [&](nlohmann::json newer) {
        const std::string was = newer.dump();
        REQUIRE(paths::atomic_write(sharing_file(), was));
        const auto s = w.sharing.load();
        CHECK(s.got == Got::FAILED && s.ask.empty() && s.on.empty() && !w.sharing.may_show("a") && !w.sharing.due(2'000'000'000));
        CHECK(!w.sharing.change(s, {}).kept && w.send() == SharingSent::NOTHING);
        Sharing::forget("u-1");
        std::string now;
        CHECK(paths::read_file(sharing_file(), now) && now == was);
    };
    auto newer = root;
    newer["schema"] = 2;
    untouched(newer);
    newer = root;
    newer["servers"]["u-1"]["agreement"]["schema"] = 99;
    untouched(newer);

    // A damaged one holds no yes.
    REQUIRE(paths::atomic_write(sharing_file(), "{\"servers\":["));
    CHECK(w.sharing.load().on.empty() && w.send() == SharingSent::NOTHING);
}

lantern::MeasuredDownload download(uint64_t megabytes, int seconds, lantern::SlowCause cause)
{
    lantern::MeasuredDownload d;
    d.bytes           = megabytes * 1'000'000;
    d.lasted          = std::chrono::seconds(seconds);
    d.spent_on(cause) = std::chrono::seconds(seconds * 9 / 10);
    d.link            = lantern::TransferLink::wifi;
    d.bars            = (uint8_t)1;
    d.storage         = lantern::TransferStorage::card;
    return d;
}

void test_speeds()
{
    using lantern::SlowCause;
    using sharing::Speeds;
    const auto kept_text = []() {
        std::string text;
        return paths::read_file(sharing_file(), text) ? text : "";
    };
    World w;
    // Nothing is written before a yes, nor after a yes to the rest.
    CHECK(!w.sharing.measured(download(1000, 100, SlowCause::network)) && !paths::file_exists(sharing_file()));
    auto s = w.accept({ Item::SYSTEM, Item::VIEW, Item::HISTORY });
    CHECK(!w.sharing.measured(download(1000, 100, SlowCause::network)) && kept_text().find("\"transfers\": [") == std::string::npos);
    REQUIRE(w.send() == SharingSent::OK);
    CHECK(!w.shelf.document.contains("transfers"));

    // Agreed to: none yet is an empty section, said as such.
    CHECK(w.sharing.change(w.sharing.load(), { Item::SYSTEM, Item::TRANSFERS, Item::VIEW, Item::HISTORY }).kept);
    CHECK(w.sharing.load().speeds.empty());
    REQUIRE(w.send() == SharingSent::OK);
    CHECK(w.shelf.document["transfers"]["groups"].empty() && w.shelf.document["transfers"]["last_week"] == "2026-W52");

    CHECK(w.sharing.measured(download(1000, 100, SlowCause::network)));
    CHECK(w.sharing.measured(download(943, 100, SlowCause::limited)));
    CHECK(!w.sharing.measured(download(199, 100, SlowCause::network)) && !w.sharing.measured(download(1000, 59, SlowCause::network)));   // too short
    auto wired = download(3000, 100, SlowCause::storage);
    wired.link    = lantern::TransferLink::wired;
    wired.bars    = std::nullopt;
    wired.storage = lantern::TransferStorage::unknown;
    CHECK(w.sharing.measured(wired));

    // What the person sees is what leaves.
    s = w.sharing.load();
    REQUIRE(s.speeds.size() == 2);
    CHECK(s.speeds[0].link == Speeds::Link::WIFI && s.speeds[0].bars == 1 && s.speeds[0].storage == Speeds::Storage::CARD);
    CHECK(s.speeds[0].downloads == 2 && s.speeds[0].rate == 9'400'000 && s.speeds[0].slowed_by[Speeds::NETWORK] == 1 && s.speeds[0].slowed_by[Speeds::LIMITED] == 1);
    CHECK(s.speeds[1].link == Speeds::Link::WIRED && s.speeds[1].bars == -1 && s.speeds[1].storage == Speeds::Storage::UNKNOWN && s.speeds[1].slowed_by[Speeds::WRITING] == 1);
    w.clock.now += 86400;
    REQUIRE(w.send() == SharingSent::OK);
    auto groups = w.shelf.document["transfers"]["groups"];
    REQUIRE(groups.size() == 2);
    CHECK(groups[0] == nlohmann::json::parse(R"({"link":"wifi","bars":1,"storage":"card","downloads":2,"rate":9400000,"slowed_by":{"network":1,"limited":1}})"));
    CHECK(groups[1] == nlohmann::json::parse(R"({"link":"wired","downloads":1,"rate":30000000,"slowed_by":{"storage":1}})"));

    // A damaged one is left out, the others stay.
    auto root = nlohmann::json::parse(kept_text());
    root["servers"]["u-1"]["transfers"].push_back({ { "week", "soon" }, { "bytes", -5 } });
    root["servers"]["u-1"]["transfers"].push_back({ { "week", "2026-W52" }, { "bytes", 300'000'000 }, { "ms", INT64_MAX }, { "spent", { { "network", INT64_MIN } } }, { "bars", 9 } });
    root["servers"]["u-1"]["transfers"].push_back(7);
    REQUIRE(paths::atomic_write(sharing_file(), root.dump()));
    s = w.sharing.load();
    REQUIRE(s.speeds.size() == 3);
    CHECK(s.speeds[0].downloads == 2 && s.speeds[2].link == Speeds::Link::UNKNOWN && s.speeds[2].bars == -1);

    // Four weeks, then forgotten here too.
    w.today += std::chrono::weeks(3);
    CHECK(w.sharing.load().speeds.size() == 3);
    w.today += std::chrono::weeks(1);
    CHECK(w.sharing.load().speeds.empty() && w.sharing.measured(download(1000, 100, SlowCause::busy)));
    CHECK(nlohmann::json::parse(kept_text())["servers"]["u-1"]["transfers"].size() == 1);

    // Seen offline; stopped, gone from the card and told to the server.
    w.shelf.down = true;
    s = w.sharing.load();
    CHECK(s.speeds.size() == 1 && w.sharing.change(s, { Item::SYSTEM, Item::VIEW, Item::HISTORY }).kept);
    CHECK(!nlohmann::json::parse(kept_text())["servers"]["u-1"].contains("transfers") && w.sharing.load().speeds.empty());
    CHECK(!w.sharing.measured(download(1000, 100, SlowCause::network)));
    w.shelf.down = false;
    CHECK(w.send() == SharingSent::OK && w.asked("DELETE transfers") && !w.shelf.document.contains("transfers"));
    // Agreed to again: only from then on.
    CHECK(w.sharing.change(w.sharing.load(), { Item::SYSTEM, Item::TRANSFERS, Item::VIEW }).kept && w.sharing.load().speeds.empty());

    // Stopped on the server's page, and signed out: gone too.
    CHECK(w.sharing.measured(download(1000, 100, SlowCause::cold)));
    REQUIRE(w.send() == SharingSent::OK);
    w.shelf.stopped = { "transfers" };
    CHECK(!w.sharing.load().on.has(Item::TRANSFERS) && !nlohmann::json::parse(kept_text())["servers"]["u-1"].contains("transfers"));
    World out;
    out.accept_all();
    CHECK(out.sharing.measured(download(1000, 100, SlowCause::processing)));
    REQUIRE(out.send() == SharingSent::OK);
    CHECK(Sharing::forget("u-1") && kept_text().find("processing") == std::string::npos);

    // An app that does not measure is never asked, and says nothing of it.
    World other;
    auto  few = other.app(HOMEBREW, { Item::SYSTEM });
    s = few.load();
    CHECK(!s.offered.has(Item::TRANSFERS) && !s.ask.has(Item::TRANSFERS));
    CHECK(few.answer(s, s.ask).kept && !few.measured(download(1000, 100, SlowCause::network)));
    REQUIRE(other.send(few) == SharingSent::OK);
    CHECK(!other.shelf.document.contains("transfers"));
}

// A server that starts to ask for it: that alone is asked, the rest goes on.
void test_speeds_asked_later()
{
    World w;
    w.shelf.sections = R"("system","apps","homebrew","play")";
    w.accept_all();
    REQUIRE(w.send() == SharingSent::OK);
    w.shelf.sections = R"("system","apps","homebrew","play","transfers")";
    auto s = w.sharing.load();
    CHECK(s.ask == Items{ Item::TRANSFERS } && !s.on.has(Item::TRANSFERS) && s.on.has(Item::VIEW));
    w.clock.now += 86400;
    CHECK(w.send() == SharingSent::OK && !w.shelf.document.contains("transfers") && w.shelf.document.contains("play"));   // nothing before the answer
    CHECK(w.sharing.answer(s, {}).kept);
    s = w.sharing.load();
    CHECK(s.ask.empty() && s.offered.has(Item::TRANSFERS) && s.on.has(Item::PLAY));
    CHECK(w.sharing.change(s, s.on | Items{ Item::TRANSFERS }).kept && w.send() == SharingSent::OK && w.shelf.document.contains("transfers"));
}

void test_failures()
{
    World w;
    auto  s = w.accept_all();
    w.shelf.refuse = 413;
    CHECK(w.send() == SharingSent::FAILED && !w.sharing.load().on.empty() && w.sharing.due(1'800'000'000));
    w.shelf.refuse = 0;
    CHECK(w.send() == SharingSent::OK);
}
}   // namespace

int main()
{
    test_nothing_before_a_yes();
    test_round_trip();
    test_some_only();
    test_stop();
    test_stop_offline();
    test_stopped_elsewhere();
    test_required();
    test_changed_server();
    test_old_server();
    test_seen();
    test_forget();
    test_shown_twice();
    test_file();
    test_speeds();
    test_speeds_asked_later();
    test_failures();
    return CHECK_DONE("lantern_sharing: ok");
}
