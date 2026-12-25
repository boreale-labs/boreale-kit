// source/lantern_kit/maintenance.cpp and leaving.cpp over a scripted server:
// a maintenance shared by the clients of one server, kept when an address is
// asked without the token (which hears neither why nor what is planned), a
// server that went silent in it, a sign-out it refused told again later.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include <ctime>
#include <functional>

#include "check.h"
#include "fake_device_key.hpp"
#include "fs.hpp"
#include "lantern_kit/leaving.hpp"
#include "lantern_kit/maintenance.hpp"
#include "lantern_kit/memory_store.hpp"
#include "lantern_kit/session.hpp"
#include "temp_dir.hpp"
#include "util/paths.hpp"

using namespace lantern_kit;
namespace mt = lantern_kit::maintenance;

namespace
{
std::string iso(int64_t t)
{
    char              buf[32];
    const std::time_t at = (std::time_t)t;
    std::strftime(buf, sizeof buf, "%Y-%m-%dT%H:%M:%SZ", std::gmtime(&at));
    return buf;
}

struct Net final : lantern::Transport
{
    std::string uid;
    std::string full;        // the `maintenance` told to who is signed in, "" for none
    std::string bare;        // and to who is not
    bool        down = false;
    bool        lost = false;   // it cannot tell who asks: 503 on the handshake too
    int         handshakes = 0, others = 0;

    lantern::Result<void> send(const lantern::Request& r, lantern::ResponseHandler& h) override
    {
        if (down) return lantern::fail(lantern::Category::transport, "connection refused");
        bool signed_in = false;
        for (const auto& hd : r.headers) signed_in |= hd.name == "Authorization";
        const std::string& said = signed_in ? full : bare;
        std::string        body;
        uint16_t           status = 200;
        if (std::string_view(r.url).ends_with("/.well-known/lantern") && !lost) {
            handshakes++;
            body = R"({"schema":1,"uid":")" + uid + R"(","name":"Shelf","base":"/api/lantern","versions":[1],"platforms":["switch"],
              "account":{"state":"active","scopes":["library"]},"features":{"library":1,"account":1,"pairing":1})" +
                   (said.empty() ? "" : ",\"maintenance\":" + said) + "}";
        } else {
            others++;
            status = full.empty() && !lost ? 204 : 503;
            if (status == 503) body = R"({"schema":1,"title":"In maintenance","status":503,"code":"maintenance","detail":"A larger disk"})";
        }
        if (!h.on_status(status) || !h.on_header("Content-Type", status == 200 ? "application/json" : "application/problem+json")) return {};
        if (status == 503 && !h.on_header("Retry-After", "300")) return {};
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

struct World
{
    explicit World(const char* uid)
    {
        net.uid = uid;
        lantern::Credentials c;
        c.token    = "et_fictional";
        store.held = c;
        server.id = "0123456789abcdef";
        server.uid = uid;
        server.wan_url = "https://shelf.example.org";
    }
    Net                  net;
    Random               random;
    RealClock            clock;
    MemoryStore          store;
    lantern::ServerTrust trust;
    Env                  env{ net, trust, random, clock, "KitTest/test", "switch", "" };
    Server               server;
};

void test_shared_and_kept()
{
    const int64_t now = std::time(nullptr);
    World         w("u-kept");
    CHECK(!mt::said("u-kept") && !mt::closed("u-kept") && !mt::shared("") &&
          mt::shared("u-kept") == mt::shared("u-kept"));
    // Planned: told once signed in only.
    w.net.full = R"({"active":false,"start":")" + iso(now + 3600) + R"(","end":")" + iso(now + 7200) + R"(","text":"A larger disk"})";
    CHECK(connect(w.server, w.env, w.store).status == Status::Ok);
    auto said = mt::said("u-kept");
    CHECK(said && !said->active && said->start == now + 3600 && said->end == now + 7200 && said->text == "A larger disk" && !mt::closed("u-kept"));
    CHECK(reach(w.server, w.env, w.store).status == Status::Ok);
    CHECK(mt::said("u-kept") == said);   // an answer without the token takes nothing away

    // Under way.
    w.net.full = R"({"active":true,"start":")" + iso(now - 60) + R"(","end":")" + iso(now + 7200) + R"(","text":"A larger disk","retry":300})";
    w.net.bare = R"({"active":true,"retry":300})";
    Connected c = connect(w.server, w.env, w.store);
    CHECK(c.status == Status::Ok && mt::closed("u-kept") && mt::due("u-kept") && mt::due("u-kept")->count() > 0);
    CHECK(reach(w.server, w.env, w.store).status == Status::Ok);
    said = mt::said("u-kept");
    CHECK(said && said->active && said->end == now + 7200 && said->text == "A larger disk" && mt::closed("u-kept"));
    // What needs it is not asked: the clients of this server wait together.
    w.net.others = 0;
    const auto refused = c.client->account();
    CHECK(!refused && mt::in_maintenance(refused.error()) && w.net.others == 0);
    CHECK(!no_answer(refused.error()) && !session_closed(refused.error()) && describe(refused.error()).starts_with("maintenance: "));
    CHECK(mt::reason(*c.client, refused.error()) == "A larger disk");
    mt::set_words([](const mt::Said& s) { return "back, " + s.text; });
    CHECK(mt::words("u-kept") == "back, A larger disk");
    mt::set_words(nullptr);

    // Gone silent in the middle of it: still in it, not broken down.
    w.net.down = true;
    const Connected gone = connect(w.server, w.env, w.store);
    CHECK(gone.status == Status::Failed && gone.closed && !gone.silent && mt::closed("u-kept"));
    // Over.
    w.net.down = false;
    w.net.full.clear();
    w.net.bare.clear();
    CHECK(connect(w.server, w.env, w.store).status == Status::Ok && !mt::closed("u-kept") && !mt::said("u-kept"));
    w.net.down = true;
    const Connected broken = connect(w.server, w.env, w.store);
    CHECK(broken.silent && !broken.closed);
}

// A planned one called off is, once the server says so signed in.
void test_called_off()
{
    const int64_t now = std::time(nullptr);
    World         w("u-off");
    w.net.full = R"({"active":false,"start":")" + iso(now + 3600) + R"("})";
    CHECK(connect(w.server, w.env, w.store).status == Status::Ok && mt::said("u-off"));
    w.net.full.clear();
    CHECK(connect(w.server, w.env, w.store).status == Status::Ok && !mt::said("u-off"));
}

// An administrator's library goes on during one.
void test_open()
{
    World w("u-admin");
    w.net.full = R"({"active":true,"open":["library","account"],"retry":300})";
    CHECK(connect(w.server, w.env, w.store).status == Status::Ok && mt::said("u-admin") && !mt::closed("u-admin"));
}

// A server that cannot even tell who asks (its accounts are being restored).
void test_lost()
{
    World w("u-lost");
    w.net.lost = true;
    const Connected c = connect(w.server, w.env, w.store);
    CHECK(c.status == Status::Failed && c.closed && !c.silent && w.store.held);
}

void test_leaving()
{
    TempDir       tmp("lantern_maintenance", TempDir::Enter);
    const int64_t now = std::time(nullptr);
    World         w("u-leave");
    w.net.full = w.net.bare = R"({"active":true,"retry":300})";
    const lantern::Credentials held = *w.store.held;
    std::string                why;
    CHECK(sign_out(w.server, w.env, w.store, &why) == SignedOut::Later && !w.store.held);
    w.store.held = held;
    w.net.down   = true;
    CHECK(sign_out(w.server, w.env, w.store, &why) == SignedOut::Later && !w.store.held);

    CHECK(load_leaving(now).empty());
    w.net.down   = false;
    w.store.held = held;
    CHECK(leave(w.server, w.env, w.store, &why) == SignedOut::Later && !w.store.held);   // as an app does
    const auto kept = load_leaving(now + 86400);
    REQUIRE(kept.size() == 1);
    CHECK(kept[0].server.uid == "u-leave" && kept[0].server.wan_url == w.server.wan_url && kept[0].credentials.token == held.token);
    std::string text;
    CHECK(paths::read_file(leaving_file(), text) && text.find("et_fictional") == std::string::npos);   // sealed

    // Told once it is over.
    w.net.down = false;
    w.net.full.clear();
    w.net.bare.clear();
    w.store.held = kept[0].credentials;
    CHECK(sign_out(kept[0].server, w.env, w.store, &why) == SignedOut::Everywhere);
    drop_leaving("u-leave");
    CHECK(load_leaving(now).empty() && !paths::read_file(leaving_file(), text));

    // Not for ever; and a newer build's file is left as it is.
    CHECK(keep_leaving(w.server, held, now, &why) && load_leaving(now + LEAVING_KEPT + 1).empty() && load_leaving(now).empty());
    CHECK(paths::atomic_write(leaving_file(), R"({"schema":2,"servers":{"u-leave":{}}})"));
    CHECK(load_leaving(now).empty() && !keep_leaving(w.server, held, now, &why) && !why.empty());
    CHECK(paths::read_file(leaving_file(), text) && text == R"({"schema":2,"servers":{"u-leave":{}}})");
}
}   // namespace

int main()
{
    test_shared_and_kept();
    test_called_off();
    test_open();
    test_lost();
    test_leaving();
    return CHECK_DONE("lantern maintenance: shared, kept without the token, silent in the middle, called off, a sign-out told later passed");
}
