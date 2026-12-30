// Host tests for source/util/server_space.cpp: what a server says made safe to
// show (texts, addresses, lists), the logos taken and refused, the messages
// put together, and how a time is said.
#include "check.h"

#include <string>
#include <vector>

#include <zlib.h>

#include "util/https_url.hpp"
#include "util/server_space.hpp"

using namespace server_space;

namespace
{
using Bytes = std::vector<uint8_t>;

void put32(Bytes& out, uint32_t v)
{
    for (int shift = 24; shift >= 0; shift -= 8) out.push_back((uint8_t)(v >> shift));
}

void chunk(Bytes& out, const char* type, const Bytes& data)
{
    put32(out, (uint32_t)data.size());
    out.insert(out.end(), type, type + 4);
    out.insert(out.end(), data.begin(), data.end());
    put32(out, 0);   // the CRC is the decoder's business
}

Bytes deflated(size_t zeros)
{
    const Bytes plain(zeros, 0);
    uLongf      size = compressBound((uLong)zeros);
    Bytes       out(size);
    REQUIRE(compress2(out.data(), &size, plain.data(), (uLong)zeros, 9) == Z_OK);
    out.resize(size);
    return out;
}

Bytes png(uint32_t w, uint32_t h, size_t unpacked, bool animated = false)
{
    Bytes out = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A };
    Bytes header;
    put32(header, w);
    put32(header, h);
    header.insert(header.end(), { 8, 6, 0, 0, 0 });
    chunk(out, "IHDR", header);
    if (animated) chunk(out, "acTL", Bytes(8));
    const Bytes pixels = deflated(unpacked);   // in two pieces, as encoders cut them
    chunk(out, "IDAT", Bytes(pixels.begin(), pixels.begin() + 5));
    chunk(out, "IDAT", Bytes(pixels.begin() + 5, pixels.end()));
    chunk(out, "IEND", {});
    return out;
}

Bytes jpeg(int w, int h, int scans, uint8_t sof = 0xC0)
{
    Bytes out = { 0xFF, 0xD8, 0xFF, 0xE0, 0, 4, 0, 0 };
    out.insert(out.end(), { 0xFF, sof, 0, 11, 8, (uint8_t)(h >> 8), (uint8_t)h, (uint8_t)(w >> 8), (uint8_t)w, 1, 1, 0x11, 0 });
    for (int i = 0; i < scans; i++)   // data with a stuffed byte and a restart mark
        out.insert(out.end(), { 0xFF, 0xDA, 0, 8, 1, 1, 0, 0, 63, 0, 0x12, 0xFF, 0x00, 0x34, 0xFF, 0xD0, 0x56 });
    out.insert(out.end(), { 0xFF, 0xD9 });
    return out;
}

std::string fault(const Bytes& file)
{
    std::string why;
    const bool  ok = logo_ok(file, &why);
    CHECK(ok == why.empty());
    return why;
}

Message message(const std::string& id, int64_t when, const std::string& body = "Hello", bool is_unread = false)
{
    Message m;
    m.id     = id;
    m.when   = when;
    m.body   = body;
    m.unread = is_unread;
    return m;
}
}   // namespace

static void test_logos()
{
    const size_t whole = (256 * 4 + 1) * 256;
    CHECK(fault(png(256, 256, whole)).empty());
    CHECK(fault(png(64, 64, 100)).empty() && fault(png(512, 512, 100)).empty());
    CHECK(fault(png(63, 63, 100)).contains("square") && fault(png(513, 513, 100)).contains("square"));
    CHECK(fault(png(256, 128, 100)).contains("square") && fault(png(0, 0, 100)).contains("square"));
    CHECK(fault(png(256, 256, whole, true)) == "animated");
    // A few KB that unpack to 60 MB, whatever the size it announces.
    const Bytes bomb = png(64, 64, 60 * 1000 * 1000);
    CHECK(bomb.size() < LOGO_BYTES && fault(bomb).contains("unpack"));
    CHECK(fault(Bytes(LOGO_BYTES + 1)).contains("256"));

    CHECK(fault(jpeg(128, 128, 1)).empty() && fault(jpeg(128, 128, 10, 0xC2)).empty());
    CHECK(fault(jpeg(128, 64, 1)).contains("square") && fault(jpeg(4096, 4096, 1)).contains("square"));
    CHECK(fault(jpeg(128, 128, 200, 0xC2)).contains("scans"));
    CHECK(fault(jpeg(128, 128, 0)).contains("without") && fault(jpeg(128, 128, 1, 0xC9)).contains("kind"));

    CHECK(!fault({}).empty() && !fault({ 'G', 'I', 'F', '8', '9', 'a' }).empty() && !fault({ 0xFF, 0xD8, 0xFF }).empty());
    const std::string svg = "<svg xmlns=\"http://www.w3.org/2000/svg\"/>";
    CHECK(!fault(Bytes(svg.begin(), svg.end())).empty());
    // Cut anywhere, or a byte changed anywhere: an answer, never a read outside.
    for (const Bytes& good : { png(64, 64, 100), jpeg(128, 128, 2, 0xC2) })
        for (size_t i = 0; i < good.size(); i++) {
            const Bytes cut(good.begin(), good.begin() + (std::ptrdiff_t)i);
            if (good[0] == 0x89) CHECK(!logo_ok(cut));
            else logo_ok(cut);
            for (uint8_t v : { 0x00, 0x7F, 0xFF }) {
                Bytes changed = good;
                changed[i]    = v;
                logo_ok(changed);
            }
        }
}

static void test_server()
{
    Server s;
    s.name        = " Living\nroom \u202Eshelf ";
    s.address     = "shelf.example.org";
    s.provider    = std::string(200, 'x');
    s.website     = "javascript:alert(1)";
    s.account_url = "https://shelf.example.org/account";
    s.key_checked = true;   // of no key
    s.logo        = { 1, 2, 3 };
    sanitize(&s);
    CHECK(s.name == "Living room shelf" && s.provider.size() == 64);
    CHECK(s.website.empty() && s.account_url == "https://shelf.example.org/account");
    CHECK(!s.key_checked && s.logo.empty());
    Server unnamed;
    unnamed.name    = "\t \x01";
    unnamed.address = "shelf.example.org";
    unnamed.logo    = png(64, 64, 100);
    sanitize(&unnamed);
    CHECK(unnamed.name == "shelf.example.org" && !unnamed.logo.empty());

    CHECK(https_url::is("https://a.example") && !https_url::is("http://a.example") && !https_url::is("https://"));
    CHECK(!https_url::is("https://a.example/a b") && !https_url::is("https://é.example"));
    CHECK(!https_url::is("https://" + std::string(https_url::MAX, 'a')));

    CHECK(initial("shelf") == "S" && initial("étagère") == "é" && initial("  ") == "?");
}

static void test_account()
{
    Account a;
    a.name     = "Léa\n";
    a.max_age  = 1200;
    a.unread   = -4;
    a.devices  = { { "Bedroom", "PlayShelf", 50, false }, { "Phone", "An app", 90, false }, { "Living room", "PlayShelf", 10, true } };
    a.activity = std::vector<Activity>(200, { Activity::Kind::DOWNLOAD, "Glacier Run", 5 });
    a.activity->push_back({ Activity::Kind::SAVE, "Fennec Fables", 9 });
    sanitize(&a);
    CHECK(a.name == "Léa" && a.max_age == 0 && a.unread == 0);
    CHECK((*a.devices)[0].name == "Living room" && (*a.devices)[1].name == "Phone" && (*a.devices)[2].name == "Bedroom");
    CHECK(a.activity->size() == MAX_ACTIVITY && a.activity->front().subject == "Fennec Fables");
    Account none;   // not said is not none
    sanitize(&none);
    CHECK(!none.devices && !none.activity);
}

static void test_messages()
{
    Conversation c;
    c.messages = { message("b", 20, "two\n\n\n\n\nlines\u202E", true), message("a", 10), message("b", 30, "a double"),
                   message("", 5), message("c", 40, " \n "), message(std::string(200, 'i'), 6) };
    c.messages.push_back(message("d", 50, "mine", true));
    c.messages.back().mine = c.messages.back().important = true;
    sanitize(&c);
    CHECK(c.messages.size() == 3 && c.messages[0].id == "a" && c.messages[1].id == "b" && c.messages[2].id == "d");
    CHECK(c.messages[1].body == "two\n\nlines");
    CHECK(unread(c) == 1 && !c.messages[2].important);   // one's own is never new

    Conversation older;
    older.messages = { message("z", 1), message("a", 10, "another") };
    older.more     = true;
    prepend(&c, older);
    CHECK(c.messages.size() == 4 && c.messages[0].id == "z" && c.messages[1].body == "Hello" && c.more);

    add(&c, message("e", 60, "sent"));
    add(&c, message("e", 61, "sent"));   // tried again: one message
    CHECK(c.messages.size() == 5 && c.messages.back().when == 61);

    Conversation many;
    for (int i = 0; i < 700; i++) many.messages.push_back(message(std::to_string(i), i));
    many.more = true;
    sanitize(&many);
    CHECK(many.messages.size() == MAX_MESSAGES && many.messages.back().id == "699" && !many.more);

    CHECK(outgoing("  Bonjour\r\n\n\n\nà tous \t") == "Bonjour\n\nà tous" && outgoing(" \n\t").empty());
    CHECK(outgoing("<b>[x](https://example.org)</b>") == "<b>[x](https://example.org)</b>");   // text, as it is

    bool cut = true;
    CHECK(preview("one\ntwo", 2, 100, &cut) == "one\ntwo" && !cut);
    CHECK(preview("one\ntwo\nthree", 2, 100, &cut) == "one\ntwo…" && cut);
    CHECK(preview("éééé", 2, 5, &cut) == "éé…" && cut);
    CHECK(preview("", 2, 5, &cut).empty() && !cut);
}

// The newest read again while older ones are shown.
static void test_renew()
{
    const auto ids = [](const Conversation& c) {
        std::string out;
        for (const Message& m : c.messages) out += m.id;
        return out;
    };
    Conversation now;
    now.messages = { message("a", 10), message("b", 20), message("c", 30), message("d", 40) };
    now.more     = false;
    Conversation fresh;   // "d" removed from another device, "e" new, "c" read there
    fresh.messages = { message("c", 30, "read"), message("e", 50) };
    fresh.more     = true;
    renew(&now, fresh);
    CHECK(ids(now) == "abce" && !now.more && now.messages[2].body == "read");
    CHECK(now == now && !(now == fresh));

    // They do not meet: no hole is left, the older ones are asked for again.
    fresh.messages = { message("x", 90), message("y", 95) };
    renew(&now, fresh);
    CHECK(ids(now) == "xy" && now.more);
    // All there is: what is not in it was removed.
    fresh.messages = { message("y", 95) };
    fresh.more     = false;
    renew(&now, fresh);
    CHECK(ids(now) == "y" && !now.more);
}

static void test_when()
{
    using K = When::Kind;
    constexpr int64_t DAY = 86400, TODAY = 20000 * DAY, NOW = TODAY + 10 * 3600;
    const auto of = [&](int64_t t) { return when(t, NOW, TODAY, TODAY - DAY); };
    CHECK(of(0).kind == K::UNKNOWN && of(-5).kind == K::UNKNOWN);
    CHECK(of(NOW).kind == K::NOW && of(NOW + 200).kind == K::NOW && of(NOW + 4000).kind == K::DATE);
    CHECK(of(NOW - 60).kind == K::MINUTES && of(NOW - 3599).n == 59);
    CHECK(of(NOW - 3600).kind == K::HOURS && of(TODAY).n == 10);
    CHECK(of(TODAY - 1).kind == K::YESTERDAY && of(TODAY - DAY).kind == K::YESTERDAY && of(TODAY - DAY - 1).kind == K::DATE);
}

void test_images()
{
    std::string why;
    CHECK(image_ok(png(1280, 720, 1280 * 720 * 4 + 720)));
    CHECK(image_ok(jpeg(640, 360, 3)));
    CHECK(!image_ok(png(1281, 720, 100), &why) && why == "not of 64x64 to 1280x720 px");
    CHECK(!image_ok(jpeg(63, 360, 1)));
    CHECK(!image_ok(png(640, 360, 1000, true), &why) && why == "animated");
    CHECK(!image_ok(png(64, 64, 9000000), &why) && why == "pixels that do not unpack to its size");
    CHECK(!image_ok(Bytes(rich_message::IMAGE_BYTES + 1), &why) && why == "over 512 KB");
}

void test_parts()
{
    Conversation c;
    Message      m;
    m.id = "a";
    m.body = "Hello";
    m.when = 1;
    m.important = true;   // an app that knows nothing of the levels
    m.parts.blocks = { { rich_message::Block::Kind::PARAGRAPH, { { { "Hello", true } } } } };
    c.messages.push_back(m);
    m.id = "b";
    m.important = false;
    m.parts.level = rich_message::Level::IMPORTANT;
    c.messages.push_back(m);
    m.id = "c";
    m.mine = true;
    c.messages.push_back(m);
    m.id = "d";
    m.mine = false;
    m.important = true;
    m.parts.level = rich_message::Level::QUIET;
    c.messages.push_back(m);
    sanitize(&c);
    REQUIRE(c.messages.size() == 4);
    CHECK(c.messages[0].important && c.messages[0].parts.level == rich_message::Level::IMPORTANT && c.messages[0].parts.blocks.size() == 1);
    CHECK(c.messages[1].important);
    CHECK(!c.messages[2].important && c.messages[2].parts == rich_message::Parts{});   // one of one's own has no part
    CHECK(!c.messages[3].important);
}

// What waits for an agreement leads to it by itself once, until an answer that waits for none.
void test_agreement()
{
    using server_space::Got;
    CHECK(server_space::owes(Got::TERMS_HELD) && server_space::owes(Got::TERMS_REFUSED));
    CHECK(!server_space::owes(Got::NOT_ALLOWED) && !server_space::owes(Got::OK));
    CHECK(!server_space::may_pass(Got::TERMS_HELD) && !server_space::may_pass(Got::TERMS_REFUSED));
    server_space::Lead lead;
    CHECK(!lead.open(false) && lead.open(true) && !lead.open(true));
    CHECK(!lead.open(false) && lead.open(true));
}

int main()
{
    test_agreement();
    test_logos();
    test_images();
    test_parts();
    test_server();
    test_account();
    test_messages();
    test_renew();
    test_when();
    for (Got g : { Got::OK, Got::UNREACHABLE, Got::MAINTENANCE, Got::SIGNED_OUT, Got::NOT_ALLOWED, Got::NOT_OFFERED, Got::FAILED }) CHECK(*name(g));
    for (Sent s : { Sent::OK, Sent::TOO_LONG, Sent::TOO_MANY, Sent::UNREACHABLE, Sent::MAINTENANCE, Sent::SIGNED_OUT, Sent::NOT_ALLOWED, Sent::NOT_OFFERED, Sent::FAILED }) CHECK(*name(s));
    return CHECK_DONE("server_space: OK");
}
