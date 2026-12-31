// source/lantern_kit/app_backups.cpp over a scripted server that keeps what it
// is sent: what is offered to this console, a backup sent, listed, opened and
// erased, what is refused before anything leaves, and what a failure becomes.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include <algorithm>
#include <functional>
#include <map>
#include <memory>

#include <lantern/encrypted_save.hpp>

#include "app_id.h"
#include "check.h"
#include "fs.hpp"
#include "lantern_kit/app_backups.hpp"
#include "lantern_kit/backup_choice.hpp"
#include "util/backup_pack.hpp"
#include "temp_dir.hpp"
#include "util/paths.hpp"
#include "util/sha256.hpp"

using namespace lantern_kit;
using app_backup::Key;
using app_backup::Offer;
using app_backup::Opened;
using app_backup::Sent;
using recovery_phrase::Answer;
using server_space::Got;

namespace
{
constexpr const char* HOMEBREW = "org.example.frostline";
constexpr const char* CONTENT = "Lea's play history, limits and settings";

std::string sha_of(const std::string& bytes)
{
    Sha256 sum;
    sum.update(bytes);
    return sum.hex();
}

struct Kept
{
    std::string id, bytes, key_id, device = "Living room Switch", device_id = "d_here", homebrew = HOMEBREW;
};

// The server: its handshake, the account, and the backups.
struct Shelf final : lantern::Transport
{
    bool              family = true, account = true, open = true;
    std::string       token_scopes = R"("library","account","app_backups")";
    std::string       account_scopes = R"("library","account","app_backups")";
    std::string       uid = "u-1";
    bool              down = false;
    uint64_t          size = 8388608;
    std::vector<Kept> kept;
    int               made = 0;
    bool              paged = false;
    std::string       asks;          // limits.app_backup_parts, "": not given
    std::string       parts_sent;    // Lantern-App-Backup-Parts and Lantern-App-Version of the last POST
    std::string       version_sent;
    uint64_t          served = 0;    // bytes of backups given out
    bool              flipped = false;   // one byte of a range given out is changed
    // Answers a request of the backups' in the server's place: a status, 0 for
    // the server's own, 1 for one it took but whose answer was lost.
    std::function<int(const std::string& method, const std::string& url)> instead;
    std::string              sent;       // the last body received
    std::vector<std::string> requests;   // "POST /v1/app-backups/..."

    std::string entry(const Kept& k) const
    {
        return R"({"platform":"switch","homebrew":")" + k.homebrew + R"(","backup_id":")" + k.id + R"(","created":"2026-12-2)" +
               std::to_string(k.id.back() % 10) + R"(T19:30:00Z","size":)" + std::to_string(k.bytes.size()) + R"(,"sha256":")" +
               sha_of(k.bytes) + R"(","device":")" + k.device + R"(","device_id":")" + k.device_id +
               R"(","encryption":{"scheme":"lantern-app-e2e-1","key_id":")" + k.key_id + R"("}})";
    }

    std::pair<int, std::string> answer(const std::string& method, const std::string& url, const std::string& encryption)
    {
        const auto has = [&](const char* s) { return url.find(s) != std::string::npos; };
        if (has("/.well-known/lantern"))
            return { 200, R"({"schema":1,"uid":")" + uid + R"(","name":"Living room shelf","base":"/api/lantern","versions":[1],"platforms":["switch"],
                "account":{"state":"active","scopes":[)" + token_scopes + R"(],"bound":false},"features":{"library":1,"account":)" + (account ? "1" : "0") +
                R"(,"app_backups":)" + (family ? "1" : "0") + R"(},"limits":{"page_size":500,"app_backup_size":)" + std::to_string(size) +
                R"(,"app_backups_kept":10)" + (open ? "" : R"(,"app_backups_new":false)") +
                (asks.empty() ? "" : R"(,"app_backup_parts":")" + asks + "\"") + "}}" };
        if (has("/v1/account"))
            return { 200, R"({"schema":1,"name":"lea","state":"active","created":"2026-10-01T08:00:00Z","scopes":[)" + account_scopes +
                R"(],"device":{"id":"d_here","device":"Living room Switch","created":"2026-10-01T08:00:00Z","bound":false,"scopes":[)" + token_scopes +
                R"(],"current":true},"totals":{"devices":1}})" };
        if (!has("/v1/app-backups")) return { 404, problem(404) };
        requests.push_back(method + url.substr(url.find("/v1/")));
        const int how = instead ? instead(method, url) : 0;
        if (how > 1) return { how, problem(how) };
        const size_t      slash = url.find(HOMEBREW + std::string("/"));
        const std::string id = slash == std::string::npos ? "" : url.substr(slash + std::string(HOMEBREW).size() + 1, 3);
        const auto        it = std::ranges::find_if(kept, [&](const Kept& k) { return k.id == id; });
        if (method == "POST") {
            auto same = std::ranges::find_if(kept, [&](const Kept& k) { return k.bytes == sent; });
            if (same == kept.end()) {
                Kept k;
                k.id = "b_" + std::to_string(++made);
                k.bytes = sent;
                k.key_id = encryption.substr(encryption.find("key_id=") + 7);
                same = kept.insert(kept.end(), k);
            }
            if (how == 1) return { 0, "" };
            const std::string one = this->entry(*same);
            return { 201, R"({"schema":1,)" + one.substr(1) };
        }
        if (method == "DELETE") {
            if (id.empty()) kept.clear();
            else if (it == kept.end()) return { 404, problem(404) };
            else kept.erase(it);
            return { 204, "" };
        }
        if (!id.empty()) return it == kept.end() ? std::pair{ 404, problem(404) } : std::pair{ 200, it->bytes };
        std::string items;
        size_t      from = has("cursor=") ? (size_t)std::stoul(url.substr(url.find("cursor=c") + 8)) : 0, i = from;
        for (; i < kept.size() && (!paged || i == from); i++) items += (items.empty() ? "" : ",") + this->entry(kept[i]);
        return { 200, R"({"schema":1,"items":[)" + items + R"(],"total":)" + std::to_string(kept.size()) +
                          R"(,"next":)" + (i < kept.size() ? "\"c" + std::to_string(i) + "\"" : "null") + "}" };
    }

    bool closed = false;   // its 503 are those of a maintenance
    bool terms  = false;   // its 403 say it waits for an agreement

    std::string problem(int status) const
    {
        return R"({"schema":1,"type":"about:blank","title":"Refused","status":)" + std::to_string(status) + R"(,"code":")" +
               (status == 401 ? "unauthorized" : status == 403 ? (terms ? "agreement_required" : "forbidden") : closed ? "maintenance" : "refused") + "\"}";
    }

    [[nodiscard]] bool streams_bodies() const noexcept override { return true; }   // as the console's and the desktop's

    lantern::Result<void> send(const lantern::Request& r, lantern::ResponseHandler& h) override
    {
        if (down) return lantern::fail(lantern::Category::transport, "connection refused");
        const std::string method = r.method == lantern::Method::get ? "GET " : r.method == lantern::Method::post ? "POST " : "DELETE ";
        std::string       encryption, range;
        if (r.method == lantern::Method::post) parts_sent.clear(), version_sent.clear();
        for (const auto& hd : r.headers) {
            if (hd.name == "Range") range = std::string(hd.value);
            if (hd.name == "Lantern-Save-Encryption") encryption = std::string(hd.value);
            if (hd.name == "Lantern-App-Backup-Parts") parts_sent = std::string(hd.value);
            if (hd.name == "Lantern-App-Version") version_sent = std::string(hd.value);
        }
        if (r.source) {
            sent.assign((size_t)r.source_size, '\0');
            if (auto read = r.source->read(0, std::as_writable_bytes(std::span(sent))); !read) return read;
        }
        const std::string url(r.url);
        auto [status, body] = this->answer(method.substr(0, method.size() - 1), url, encryption);
        if (!status) return lantern::fail(lantern::Category::transport, "connection reset");
        const bool file = status == 200 && url.find(HOMEBREW + std::string("/")) != std::string::npos;
        std::string content_range;
        if (file && !range.empty()) {   // "bytes=a-b"
            const size_t first = std::stoul(range.substr(6)), last = std::stoul(range.substr(range.find('-') + 1));
            content_range = "bytes " + std::to_string(first) + "-" + std::to_string(last) + "/" + std::to_string(body.size());
            body          = body.substr(first, last - first + 1);
            status        = 206;
            if (flipped && first > 0) body[body.size() / 2] ^= 1;
        }
        if (file) served += body.size();
        if (!h.on_status((uint16_t)status)) return {};
        if (!content_range.empty() && !h.on_header("Content-Range", content_range)) return {};
        if (!h.on_header("Content-Type", file ? "application/octet-stream" : status < 400 ? "application/json" : "application/problem+json")) return {};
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
    std::int64_t unix_seconds() override { return 1'800'000'000; }
};

struct Store final : lantern::CredentialStore
{
    bool signed_in = true;
    bool pinned = false;
    lantern::Result<std::optional<lantern::Credentials>> load(std::string_view, lantern::Allocator) override
    {
        if (!signed_in) return std::optional<lantern::Credentials>{};
        lantern::Credentials c;
        c.token = "et_fictional";
        if (pinned) c.spki = lantern::Digest{};
        return std::optional<lantern::Credentials>{ c };
    }
    lantern::Result<void> store(std::string_view, const lantern::Credentials&) override { return {}; }
    lantern::Result<void> erase(std::string_view) override { return {}; }
};

std::string phrase_of(const lantern::SaveKey& key)
{
    const auto text = key.phrase();
    return { text.data(), text.size() };
}

// A console: its own folder (files kept from one test to the next would lie).
struct World
{
    TempDir              tmp{ "app_backups", TempDir::Enter };
    Shelf                shelf;
    Random               random;
    FixedClock           clock;
    Store                store;
    lantern::ServerTrust trust;
    Env                  env{ shelf, trust, random, clock, "KitTest/test", "switch", "" };
    KeyVault             vault{ tmp.path() + "/config/boreale/backup_key.json" };
    std::string          why;
    Held                 agent = Held::NO_AGENT;   // NO_AGENT: as a console without one
    int                  holds = 0, releases = 0;
    AppBackups           backups{ server(), HOMEBREW, [this] { return SignInWorld{ nullptr, &env, &store, "" }; }, vault,
                                  { [this](const std::string&) { holds += agent == Held::YES; return agent; },
                                    [this] { releases++; } } };

    static Server server()
    {
        Server s;
        s.id = "0123456789abcdef";
        s.name = "Shelf";
        s.wan_url = "https://shelf.example.org";
        s.uid = "u-1";
        return s;
    }
    // Agreed, a key made and its phrase checked.
    void ready()
    {
        REQUIRE(backups.load().got == Got::OK && backups.agree(&why));
        REQUIRE(backups.make_key(&why) && backups.checked(&why));
    }
    Parcel parcel(const std::string& content = CONTENT) const
    {
        Parcel p;
        p.content = content;
        p.print = "print of " + content;
        return p;
    }
};

void test_offer()
{
    const auto offer = [](const std::function<void(Shelf&)>& set) {
        World w;
        set(w.shelf);
        const auto s = w.backups.load();
        if (!CHECK(s.got == Got::OK && s.entries.empty())) std::fprintf(stderr, "  %s\n", s.detail.c_str());
        return s.offer;
    };
    CHECK(offer([](Shelf&) {}) == Offer::OPEN);
    CHECK(offer([](Shelf& s) { s.open = false; }) == Offer::CLOSED);
    // Not on this server, or turned off by its owner: whatever the token says.
    CHECK(offer([](Shelf& s) { s.family = s.account = false; }) == Offer::NONE);
    CHECK(offer([](Shelf& s) { s.family = false; }) == Offer::NONE);
    CHECK(offer([](Shelf& s) { s.family = false; s.token_scopes = s.account_scopes = R"("library","account")"; }) == Offer::NONE);
    // The account has the right, the console signed in without asking for it.
    CHECK(offer([](Shelf& s) { s.family = false; s.token_scopes = R"("library","account")"; }) == Offer::PAIR_AGAIN);
    // Too old an access to read the account's rights.
    CHECK(offer([](Shelf& s) { s.family = false; s.token_scopes = R"("library")"; }) == Offer::OLD_ACCESS);
}

void test_round_trip()
{
    World w;
    w.ready();
    auto p = w.parcel();
    std::vector<app_backup::Progress> seen;
    CHECK(w.backups.send(p, [&](const app_backup::Progress& at) { seen.push_back(at); }).how == Sent::OK && w.shelf.kept.size() == 1);
    // Read for its digest, then sent: all of it, and the screen is told.
    REQUIRE(!seen.empty());
    CHECK(seen.front().step == app_backup::Step::ENCRYPT && seen.back().step == app_backup::Step::CONFIRM);
    CHECK(seen.back().done == w.shelf.sent.size() && seen.back().total == w.shelf.sent.size());
    const app_backup::State listed = w.backups.load();
    CHECK(listed.max_size == w.shelf.size && listed.kept == 10);
    // Neither the content, the phrase nor the token is in what the server keeps.
    CHECK(w.shelf.sent.size() > p.content.size() && w.shelf.sent.find("play history") == std::string::npos);
    CHECK(w.shelf.sent.find(w.backups.phrase()) == std::string::npos);
    CHECK(load_choice().sent == 1'800'000'000 && load_choice().print == p.print);

    auto s = w.backups.load();
    REQUIRE(s.entries.size() == 1);
    CHECK(s.agreed && s.key == Key::READY && s.last == 1'800'000'000 && !s.more);
    CHECK(s.entries[0].here && s.entries[0].readable && s.entries[0].created > 0 && s.entries[0].device == "Living room Switch");
    const auto got = w.backups.open(s.entries[0].id);
    CHECK(got.how == Opened::OK && got.content == CONTENT);

    // Read page by page, whatever the server's page.
    for (const char* more : { "two", "three" }) {
        auto next = w.parcel(more);
        CHECK(w.backups.send(next).how == Sent::OK);
    }
    w.shelf.paged = true;
    w.shelf.kept[1].device_id = "d_other";
    w.shelf.kept[2].homebrew = "org.example.other";   // asked for one app's: not listed
    s = w.backups.load();
    CHECK(s.entries.size() == 2 && s.entries[0].here && !s.entries[1].here);

    CHECK(w.backups.erase(s.entries[0].id).got == Got::OK && w.shelf.kept.size() == 2);
    CHECK(w.backups.erase(s.entries[0].id).got == Got::OK);   // gone already: what was wanted
    CHECK(w.backups.open(s.entries[0].id).how == Opened::GONE && w.backups.open("never listed").how == Opened::GONE);
}

// Part of a backup put back: only its pieces are downloaded, and what comes is
// a backup of those files alone.
void test_in_part()
{
    World w;
    w.ready();
    std::tm when{};
    when.tm_year = 126, when.tm_mon = 11, when.tm_mday = 31;
    std::string pictures(1'000'000, 'p');
    backup_pack::Pack pack;
    pack.app = "Frostline";
    pack.version = "1.0.0";
    pack.created = "2026-12-31 10:00";
    pack.files = { { "covers/01.jpg", pictures }, { "history.json", "{\"days\":3}\n" }, { "settings.json", "{}\n" } };
    auto p = w.parcel(backup_pack::write(when, pack));
    REQUIRE(w.backups.send(p).how == Sent::OK);
    const auto listed = w.backups.load();
    REQUIRE(listed.entries.size() == 1);
    const std::string id = listed.entries[0].id;

    w.shelf.served = 0;
    const auto looked = w.backups.look(id);
    REQUIRE(looked.how == Opened::OK && looked.files.size() == 3);
    CHECK(looked.files[0].name == "covers/01.jpg" && looked.files[0].size == pictures.size());

    const auto got = w.backups.open(id, { "history.json", "settings.json" });
    REQUIRE(got.how == Opened::OK);
    backup_pack::Pack back;
    REQUIRE(backup_pack::read(got.content, "Frostline", &back) == backup_pack::Status::Ok);
    CHECK(back.version == "1.0.0" && back.created == pack.created && back.files.size() == 2);
    CHECK(back.files["history.json"] == pack.files["history.json"] && back.files["settings.json"] == "{}\n");
    // The pictures, sixteen chunks of them, stayed on the server.
    CHECK(w.shelf.served < pictures.size() / 2);

    CHECK(w.backups.look("never listed").how == Opened::GONE);
    w.shelf.flipped = true;
    CHECK(w.backups.open(id, { "history.json" }).how == Opened::DAMAGED);
    w.shelf.flipped = false;
    w.shelf.down = true;
    CHECK(w.backups.look(id).how == Opened::UNREACHABLE);
}

// An answer lost after the server took the backup: sent again, the same bytes,
// so that it keeps one copy.
void test_sent_again()
{
    World w;
    w.ready();
    auto p = w.parcel();
    w.shelf.instead = [](const std::string&, const std::string&) { return 1; };
    CHECK(w.backups.send(p).how == Sent::UNREACHABLE && load_choice().sent == 0);
    const std::string first = w.shelf.sent;
    w.shelf.instead = nullptr;
    CHECK(w.backups.send(p).how == Sent::OK && w.shelf.sent == first && w.shelf.kept.size() == 1);
    // Another key meanwhile: sealed anew.
    CHECK(w.backups.make_key(&w.why) && w.backups.checked(&w.why));
    CHECK(w.backups.send(p).how == Sent::OK && w.shelf.sent != first);
}

// Nothing leaves without the person's yes to this server, a phrase they
// checked, and a server that takes new ones.
void test_refused_here()
{
    World w;
    auto  p = w.parcel();
    CHECK(!w.backups.agree(&w.why));   // no server known yet
    CHECK(w.backups.send(p).how == Sent::FAILED);
    CHECK(w.backups.load().got == Got::OK && w.backups.agree(&w.why));
    CHECK(w.backups.make_key(&w.why) && w.backups.send(p).how == Sent::FAILED);   // its phrase not checked
    CHECK(w.backups.checked(&w.why));
    w.shelf.open = false;
    CHECK(w.backups.send(p).how == Sent::CLOSED);
    w.shelf.open = true;
    w.shelf.family = false;
    CHECK(w.backups.send(p).how == Sent::NOT_ALLOWED);
    w.shelf.family = true;
    w.shelf.size = 1048576;   // the least a server takes
    auto large = w.parcel(std::string(1048576, 'x'));
    CHECK(w.backups.send(large).how == Sent::TOO_LARGE);
    w.shelf.size = 8388608;
    CHECK(save_choice({ "u-another", 0, "" }, &w.why) && w.backups.send(p).how == Sent::FAILED);
    CHECK(w.shelf.kept.empty() && std::ranges::none_of(w.shelf.requests, [](const std::string& r) { return r.starts_with("POST"); }));
}

void test_failures()
{
    World w;
    w.ready();
    auto p = w.parcel();
    REQUIRE(w.backups.send(p).how == Sent::OK);
    const std::string id = w.backups.load().entries.at(0).id;
    int               status = 0;
    w.shelf.instead = [&](const std::string&, const std::string&) { return status; };
    struct
    {
        int    status;
        Sent   sent;
        Opened opened;
        Got    got;
    } const cases[] = {
        { 401, Sent::SIGNED_OUT, Opened::SIGNED_OUT, Got::SIGNED_OUT },
        { 403, Sent::NOT_ALLOWED, Opened::FAILED, Got::NOT_ALLOWED },
        { 503, Sent::UNREACHABLE, Opened::UNREACHABLE, Got::UNREACHABLE },
        { 413, Sent::FULL, Opened::FAILED, Got::FAILED },
        { 409, Sent::FAILED, Opened::FAILED, Got::FAILED },
    };
    for (const auto& c : cases) {
        status = c.status;
        const Sent   sent = w.backups.send(p).how;
        const Opened opened = w.backups.open(id).how;
        const Got    erased = w.backups.erase(id).got, listed = w.backups.load().got;
        if (!CHECK(sent == c.sent && opened == c.opened && erased == c.got && listed == c.got))
            std::fprintf(stderr, "  %d: %s, %s, %s, %s\n", c.status, name(sent), name(opened), server_space::name(erased), server_space::name(listed));
    }
    // Held until an agreement: not a missing right.
    status         = 403;
    w.shelf.terms  = true;
    CHECK(w.backups.send(p).how == Sent::TERMS && w.backups.open(id).how == Opened::TERMS);
    CHECK(w.backups.erase(id).got == Got::TERMS_HELD && w.backups.load().got == Got::TERMS_HELD);
    w.shelf.terms = false;
    // In maintenance: what was to be sent stays to be, and nothing is said to have failed.
    status         = 503;
    w.shelf.closed = true;
    CHECK(w.backups.send(p).how == Sent::MAINTENANCE && w.backups.open(id).how == Opened::MAINTENANCE);
    CHECK(w.backups.erase(id).got == Got::MAINTENANCE && w.backups.load().got == Got::MAINTENANCE);
    w.shelf.closed  = false;
    w.shelf.instead = nullptr;
    CHECK(w.backups.load().got == Got::OK);   // over: silent from here on is broken down again
    w.shelf.down = true;
    CHECK(w.backups.send(p).how == Sent::UNREACHABLE && w.backups.load().got == Got::UNREACHABLE && w.backups.open(id).how == Opened::UNREACHABLE);
    w.shelf.down = false;
    w.store.signed_in = false;
    CHECK(w.backups.send(p).how == Sent::SIGNED_OUT && w.backups.load().got == Got::SIGNED_OUT);
    w.store.signed_in = true;
    w.shelf.uid = "u-2";   // another server at that address
    CHECK(w.backups.send(p).how == Sent::FAILED && w.backups.load().got == Got::FAILED);
}

// Changed on the way or on the server, even with a sum that fits: nothing of
// it is given to the app.
void test_damaged()
{
    World w;
    w.ready();
    auto p = w.parcel();
    REQUIRE(w.backups.send(p).how == Sent::OK);
    std::string& bytes = w.shelf.kept[0].bytes;
    bytes.back() = (char)(bytes.back() ^ 1);
    const std::string id = w.backups.load().entries.at(0).id;
    auto              got = w.backups.open(id);
    CHECK(got.how == Opened::DAMAGED && got.content.empty());
    bytes.pop_back();   // and shorter than its entry says
    got = w.backups.open(id);
    CHECK(got.how == Opened::DAMAGED && got.content.empty());
}

// A console with nothing: the phrase gives the key back, the backup opens.
void test_phrase()
{
    std::string phrase;
    Kept        old;
    {
        World w;
        w.ready();
        auto p = w.parcel();
        REQUIRE(w.backups.send(p).how == Sent::OK);
        phrase = w.backups.phrase();
        old = w.shelf.kept[0];
    }
    CHECK(recovery_phrase::groups(phrase).size() == recovery_phrase::GROUPS);
    World w;
    old.device_id = "d_old";
    w.shelf.kept = { old };
    auto s = w.backups.load();
    REQUIRE(s.entries.size() == 1);
    CHECK(s.key == Key::NONE && !s.agreed && !s.entries[0].readable && app_backup::first_step(s) == app_backup::First::PHRASE);
    CHECK(w.backups.open(old.id).how == Opened::OTHER_KEY && w.backups.phrase().empty());

    std::string mistyped = phrase;
    mistyped[0] = mistyped[0] == '2' ? '3' : '2';
    CHECK(w.backups.take_phrase(mistyped, "", &w.why) == Answer::WRONG && w.backups.take_phrase("", "", &w.why) == Answer::WRONG);
    lantern::SaveKeyBytes bytes{};
    const std::string     another = phrase_of(lantern::SaveKey::from_bytes(bytes));
    CHECK(w.backups.take_phrase(another, old.key_id, &w.why) == Answer::OTHER_KEY && w.vault.state() == Key::NONE);

    CHECK(w.backups.take_phrase(phrase, old.key_id, &w.why) == Answer::OK);
    CHECK(w.vault.state() == Key::READY && w.backups.phrase() == phrase);   // there was none: this is the current one
    CHECK(w.backups.load().entries[0].readable && w.backups.open(old.id).content == CONTENT);
}

void test_stop()
{
    World w;
    w.ready();
    auto p = w.parcel();
    REQUIRE(w.backups.send(p).how == Sent::OK);
    CHECK(w.backups.stop(false).got == Got::OK && w.shelf.kept.size() == 1);
    CHECK(!w.backups.load().agreed && w.backups.send(p).how == Sent::FAILED);
    CHECK(w.vault.state() == Key::READY);   // to open those left there
    CHECK(w.backups.agree(&w.why));
    w.shelf.down = true;   // stopped all the same
    CHECK(w.backups.stop(true).got == Got::UNREACHABLE && load_choice().server.empty() && w.shelf.kept.size() == 1);
    w.shelf.down = false;
    CHECK(w.backups.stop(true).got == Got::OK && w.shelf.kept.empty());
}

// What is on the card for the agent.
struct Box
{
    outbox_box::Read read = outbox_box::read(HOMEBREW);
    bool             there = outbox_box::there(HOMEBREW);

    static std::string payload()
    {
        outbox_box::Payload file(HOMEBREW);
        const auto          box = outbox_box::read(HOMEBREW).box;
        std::string         bytes((size_t)box.size, '\0');
        return file.read(0, std::as_writable_bytes(std::span(bytes))) ? bytes : "";
    }
    // As the agent writes it once it is done.
    static void done(OutboxState state, OutboxReason reason, int64_t at)
    {
        Outbox box = outbox_box::read(HOMEBREW).box;
        box.state = state;
        box.reason = reason;
        box.done = at;
        char         text[OUTBOX_TEXT_MAX];
        const size_t n = outbox_write(&box, nullptr, 0, text, sizeof(text));
        fs::write(paths::sd_root() + "/config/boreale/outbox/" + HOMEBREW + "/send.json", std::string(text, n));
        std::remove((paths::sd_root() + "/config/boreale/outbox/" + HOMEBREW + "/send.bin").c_str());
    }
};

using How = app_backup::Waiting::How;

// An answer that never comes: the backup is left, with what the agent needs.
void test_left_for_the_agent()
{
    World w;
    w.ready();
    w.agent = Held::YES;
    auto p = w.parcel();
    std::vector<app_backup::Progress> seen;
    w.shelf.instead = [](const std::string&, const std::string&) { return 1; };
    CHECK(w.backups.send(p, [&](const app_backup::Progress& at) { seen.push_back(at); }).how == Sent::UNREACHABLE);
    REQUIRE(!seen.empty());
    // Encrypted onto the card, then sent from it: said only once it is true.
    CHECK(seen.front().step == app_backup::Step::ENCRYPT && !seen.front().handed);
    CHECK(seen.back().step == app_backup::Step::CONFIRM && seen.back().handed);
    CHECK(w.holds == 1 && w.releases == 1);
    const Box left;
    REQUIRE(left.read.how == OUTBOX_READ && left.read.payload);
    const Outbox& box = left.read.box;
    CHECK(box.state == OUTBOX_PENDING && std::string(box.uid) == "u-1" && std::string(box.homebrew) == HOMEBREW);
    CHECK(std::string(box.wan_url) == "https://shelf.example.org" && !box.lan_url[0] && std::string(box.platform) == "switch");
    CHECK(box.created == 1'800'000'000 && box.expires == box.created + 3 * 24 * 3600 && box.print == p.print);
    CHECK(Box::payload() == w.shelf.sent && sha_of(w.shelf.sent) == box.sha256);
    // No key and no token on the card.
    CHECK(Box::payload().find("play history") == std::string::npos);

    const auto found = w.backups.collect();
    CHECK(found.how == How::WAITING && found.server == "u-1" && found.at == box.created && found.print == p.print);
    // Sent now: the same bytes, one copy on the server, and nothing left.
    w.shelf.instead = nullptr;
    CHECK(w.backups.send_waiting().how == Sent::OK && w.shelf.kept.size() == 1);
    CHECK(!Box().there && load_choice().print == p.print && load_choice().sent == 1'800'000'000);
    CHECK(w.backups.send_waiting().how == Sent::FAILED);
}

void test_sent_at_once()
{
    World w;
    w.ready();
    w.agent = Held::YES;
    auto p = w.parcel();
    CHECK(w.backups.send(p).how == Sent::OK && w.shelf.kept.size() == 1 && !Box().there);
    // A refusal that will not change is not left to be tried again.
    w.shelf.instead = [](const std::string&, const std::string&) { return 413; };
    auto next = w.parcel("more");
    CHECK(w.backups.send(next).how == Sent::FULL && !Box().there);
    w.shelf.instead = [](const std::string&, const std::string&) { return 500; };
    CHECK(w.backups.send(next).how == Sent::FAILED && Box().there);
}

void test_the_agent_is_done()
{
    World w;
    w.ready();
    w.agent = Held::YES;
    w.shelf.instead = [](const std::string&, const std::string&) { return 1; };
    auto p = w.parcel();
    REQUIRE(w.backups.send(p).how == Sent::UNREACHABLE);
    Box::done(OUTBOX_SENT, OUTBOX_NO_REASON, 1'800'000'500);
    auto found = w.backups.collect();
    CHECK(found.how == How::SENT && found.at == 1'800'000'500 && !Box().there);
    CHECK(load_choice().sent == 1'800'000'500 && load_choice().print == p.print);
    CHECK(w.backups.collect().how == How::NONE);

    REQUIRE(w.backups.send(p).how == Sent::UNREACHABLE);
    Box::done(OUTBOX_FAILED, OUTBOX_TERMS, 1'800'000'600);
    found = w.backups.collect();
    CHECK(found.how == How::FAILED && found.reason == app_backup::Waiting::Reason::TERMS && !Box().there);
    CHECK(load_choice().sent == 1'800'000'500);
}

// Where nothing is left on the card, or what was is dropped.
void test_not_left()
{
    const auto lose = [](const std::string&, const std::string&) { return 1; };
    {
        World w;   // no agent that sends backups
        w.ready();
        w.shelf.instead = lose;
        auto p = w.parcel();
        CHECK(w.backups.send(p).how == Sent::UNREACHABLE && !Box().there && w.releases == 0);
    }
    {
        World w;   // a pinned server key: the agent cannot check it
        w.ready();
        w.agent = Held::YES;
        w.store.pinned = true;
        w.shelf.instead = lose;
        auto p = w.parcel();
        CHECK(w.backups.send(p).how == Sent::UNREACHABLE && !Box().there);
    }
    World w;
    w.ready();
    w.agent = Held::YES;
    w.shelf.instead = lose;
    auto p = w.parcel();
    REQUIRE(w.backups.send(p).how == Sent::UNREACHABLE);
    w.agent = Held::BUSY;   // not to be touched
    CHECK(w.backups.collect().how == How::NONE && Box().there);
    CHECK(w.backups.send_waiting().how == Sent::FAILED && Box().there);
    w.agent = Held::NO_AGENT;   // nobody will send it
    CHECK(w.backups.collect().how == How::NONE && !Box().there);
    w.agent = Held::YES;
    REQUIRE(w.backups.send(p).how == Sent::UNREACHABLE);
    CHECK(w.backups.make_key(&w.why) && w.backups.checked(&w.why));   // another key
    CHECK(w.backups.collect().how == How::NONE && !Box().there);
    REQUIRE(w.backups.send(p).how == Sent::UNREACHABLE);
    CHECK(w.backups.stop(false).got == Got::OK && !Box().there);
}

// A newer version's box is left as it is, and the backup goes all the same.
void test_newer_box()
{
    World w;
    w.ready();
    w.agent = Held::YES;
    const std::string dir = paths::sd_root() + "/config/boreale/outbox/" + HOMEBREW;
    REQUIRE(paths::ensure_dir(dir));
    fs::write(dir + "/send.json", R"({"schema":99})");
    CHECK(w.backups.collect().how == How::NONE);
    auto p = w.parcel();
    CHECK(w.backups.send(p).how == Sent::OK);
    CHECK(Box().read.how == OUTBOX_NEWER);
}

void test_no_transport()
{
    TempDir     tmp("app_backups", TempDir::Enter);
    std::string why;
    AppBackups  b(World::server(), HOMEBREW, [] { return SignInWorld{ nullptr, nullptr, nullptr, "no CA bundle" }; }, KeyVault(tmp.path() + "/k/backup_key.json"));
    const auto  s = b.load();
    CHECK(s.got == Got::FAILED && s.detail == "no CA bundle" && !b.make_key(&why) && why == "no CA bundle");
}
}   // namespace

// What a backup holds, told only once said yes to, and asked again once the server asks more.
void test_parts()
{
    World      w;
    const auto held = [&](const std::string& content) {
        Parcel p  = w.parcel(content);
        p.parts   = { "activity", "settings" };
        p.version = "1.5.0";
        return p;
    };
    // A server that takes none of it: nothing to answer, nothing told.
    w.ready();
    CHECK(w.backups.load().asks == app_backup::Asks::NONE);
    CHECK(!w.backups.choose({}, true, &w.why));
    auto a = held("a");
    CHECK(w.backups.send(a).how == Sent::OK && w.shelf.parts_sent.empty());

    // Offered: not told until the person says so.
    w.shelf.asks = "optional";
    CHECK(w.backups.load().asks == app_backup::Asks::OPTIONAL);
    auto b = held("b");
    CHECK(w.backups.send(b).how == Sent::OK && w.shelf.parts_sent.empty());
    CHECK(w.backups.choose({ "settings" }, true, &w.why));
    auto c = held("c");
    CHECK(w.backups.send(c).how == Sent::OK && w.shelf.parts_sent == "activity, settings" && w.shelf.version_sent == "1.5.0");
    auto state = w.backups.load();
    CHECK(state.tell && state.answered == app_backup::Asks::OPTIONAL && state.left_out == std::vector<std::string>{ "settings" });

    // It asks more: nothing goes until answered again; a no at `required` sends nothing.
    w.shelf.asks = "required";
    auto d = held("d");
    w.shelf.sent.clear();
    CHECK(w.backups.send(d).how == Sent::PARTS_ASK && w.shelf.sent.empty());
    CHECK(w.backups.load().asks == app_backup::Asks::REQUIRED);
    CHECK(w.backups.choose({}, false, &w.why));
    CHECK(w.backups.send(d).how == Sent::PARTS_REQUIRED && w.shelf.sent.empty());
    // An app that declares no parts cannot say: the same.
    auto bare = w.parcel("e");
    CHECK(w.backups.send(bare).how == Sent::PARTS_REQUIRED);
    CHECK(w.backups.choose({}, true, &w.why));
    // Required: the agent, which cannot say, is left nothing.
    w.agent = Held::YES;
    w.shelf.instead = [](const std::string&, const std::string&) { return 1; };
    CHECK(w.backups.send(d).how == Sent::UNREACHABLE && !Box().there);

    // Stopped: the answer goes, what is left out stays.
    CHECK(w.backups.choose({ "settings" }, std::nullopt, &w.why));
    CHECK(w.backups.stop(false).got == Got::OK);
    CHECK(load_choice().answered.empty() && load_choice().left_out == std::vector<std::string>{ "settings" });
}

// A backup left on the card is sent with what it held then.
void test_parts_of_the_waiting_one()
{
    World w;
    w.shelf.asks = "proposed";
    w.ready();
    w.agent = Held::YES;
    w.backups.load();
    CHECK(w.backups.choose({}, true, &w.why));
    w.shelf.instead = [](const std::string&, const std::string&) { return 1; };
    auto p    = w.parcel();
    p.parts   = { "activity" };
    p.version = "1.5.0";
    REQUIRE(w.backups.send(p).how == Sent::UNREACHABLE && Box().there);
    w.shelf.instead = nullptr;
    CHECK(w.backups.send_waiting().how == Sent::OK);
    CHECK(w.shelf.parts_sent == "activity" && w.shelf.version_sent == "1.5.0");
}

int main()
{
    test_parts();
    test_parts_of_the_waiting_one();
    test_offer();
    test_round_trip();
    test_in_part();
    test_sent_again();
    test_refused_here();
    test_failures();
    test_damaged();
    test_phrase();
    test_stop();
    test_left_for_the_agent();
    test_sent_at_once();
    test_the_agent_is_done();
    test_not_left();
    test_newer_box();
    test_no_transport();
    return CHECK_DONE("app backups: what is offered, sent, listed, opened, erased, the same bytes again, refusals, damaged, the phrase on a new console, stopped passed");
}
