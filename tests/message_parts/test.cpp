// source/lantern_kit/message_parts.cpp: a Lantern message as the screens take
// it, and what the kit decides to show against what the SDK says to
// (lantern::shown_message), over every level, display and moment.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include <array>
#include <string>

#include "check.h"
#include "lantern_kit/message_parts.hpp"
#include "util/message_settings.hpp"

using namespace lantern_kit;
using rich_message::Button;
using rich_message::Display;
using rich_message::Level;

namespace
{
lantern::Message message()
{
    lantern::Message m;
    m.id = "m1";
    m.level = "info";
    m.display = "poster";
    m.expires = "2027-01-15T08:00:00Z";
    m.rich.push_back(lantern::heading_block({ { "Frostline Tales is here" } }));
    m.rich.push_back(lantern::paragraph_block({ { "Update " }, { "the pack", true }, { " first." } }));
    m.rich.push_back(lantern::list_block({ { { "one" } }, { { "two" } } }));
    const auto body = lantern::plain_rich(m.rich);
    REQUIRE(body.has_value());
    m.body = *body;
    m.actions.push_back(lantern::open_screen_action("updates"));
    m.actions.push_back(lantern::answer_action({ { "yes", "Yes" }, { "no", "No" } }));
    m.actions.push_back(lantern::link_action("https://Example.org/news", "Read more"));
    m.targeted = true;
    return m;
}

void test_parts()
{
    lantern::Message m = message();
    m.actions[1].chosen = "no";
    lantern::MessageImage image;
    image.url = "/v1/messages/image/ab";
    image.sha256.fill(0xAB);
    image.width = 1280;
    image.height = 720;
    m.image = image;
    const std::string body(m.body.data(), m.body.size());
    rich_message::Parts p = parts_of(m);
    CHECK(rich_message::plain(p.blocks) == body);   // the kit's plain text is the SDK's
    rich_message::sanitize(&p, body);
    REQUIRE(p.blocks.size() == 3);
    CHECK(p.blocks[1].lines[0][1].bold && p.blocks[2].lines.size() == 2);
    CHECK(p.level == Level::INFO && p.display == Display::POSTER && p.targeted);
    CHECK(p.expires == 1'800'000'000);
    REQUIRE(p.image.has_value());
    CHECK(p.image->id.size() == 64 && p.image->id.starts_with("abab") && p.image->width == 1280);
    REQUIRE(p.buttons.size() == 3);
    CHECK(p.buttons[0].kind == Button::Kind::OPEN_SCREEN && p.buttons[0].screen == Button::Screen::UPDATES);
    CHECK(p.buttons[1].choices.size() == 2 && p.buttons[1].chosen == "no");
    CHECK(p.buttons[2].host == "example.org");
    CHECK(p.buttons[2].host == std::string(*lantern::link_host("https://Example.org/news")));
}

void test_games()
{
    lantern::Message m;
    m.body = "a";
    m.actions.push_back(lantern::open_title_action("switch", "05000A5E00010000"));
    m.actions.push_back(lantern::open_homebrew_action("switch", "pulka"));
    m.actions.push_back(lantern::get_title_action("switch", "05000A5E00010000", "05000A5E00010800"));
    m.actions[0].name = "Frostline Tales";
    rich_message::Parts p = parts_of(m);
    rich_message::sanitize(&p, "a");
    REQUIRE(p.buttons.size() == 3);
    CHECK(p.buttons[0].target == "05000A5E00010000" && p.buttons[0].name == "Frostline Tales");
    CHECK(p.buttons[1].target == "pulka");
    CHECK(p.buttons[2].part == "05000A5E00010800");
    CHECK(p.level == Level::INFO && p.display == Display::BRIEF);   // an older server says neither
}

// What a server to come may send: the text is always there.
void test_unknown()
{
    lantern::Message m = message();
    m.level = "urgent";
    m.display = "hologram";
    m.rich[1].kind = "table";
    m.actions[0].screen = "vault";
    m.actions[2].kind = "run";
    m.expires = "soon";
    const rich_message::Parts p = parts_of(m);
    CHECK(p.level == Level::INFO && p.display == Display::BRIEF && p.expires == 0);
    CHECK(p.blocks.empty());
    CHECK(p.buttons.size() == 1 && p.buttons[0].kind == Button::Kind::ANSWER);
}

// The kit's own rules never show more, nor less, than the protocol's.
void test_against_sdk()
{
    int compared = 0;
    for (const char* level : { "quiet", "info", "important", "urgent" })
        for (const char* display : { "", "list", "brief", "banner", "poster", "hologram" })
            for (const char* expires : { "", "2027-01-15T08:00:00Z" })
                for (Display most : { Display::LIST, Display::BRIEF, Display::BANNER, Display::POSTER })
                    for (int moment = 0; moment < 8; moment++) {
                        lantern::Message m = message();
                        m.level = level;
                        m.display = display;
                        m.expires = expires;
                        m.read = (moment & 4) != 0;
                        const lantern::MessageAbilities can{ .actions = {}, .screens = {}, .most = rich_message::name(most),
                                                             .opening = (moment & 1) != 0, .playing = (moment & 2) != 0 };
                        const lantern::ShownMessage sdk = lantern::shown_message(m, can);

                        rich_message::Parts p = parts_of(m);
                        rich_message::sanitize(&p, std::string(m.body.data(), m.body.size()));
                        message_settings::Settings s;
                        s.servers["shelf"].most = most;
                        const message_settings::Waiting w{ "shelf", "m1", p.level, p.display, 1, p.expires, !*m.read };
                        const message_settings::Now     now{ 1'700'000'000, 1, 600, can.opening, can.playing };
                        CHECK(sdk.display == rich_message::name(message_settings::shown_as(w, s, now)));
                        CHECK(sdk.badge == message_settings::counted(w, s, now));
                        CHECK(sdk.rich == !p.blocks.empty());
                        compared++;
                    }
    CHECK(compared == 4 * 6 * 2 * 4 * 8);
    // The same buttons, for an app that has them all.
    lantern::Message m = message();
    m.actions[2].url = "http://example.org";
    rich_message::Parts p = parts_of(m);
    rich_message::sanitize(&p, std::string(m.body.data(), m.body.size()));
    const lantern::ShownMessage sdk = lantern::shown_message(m, { .actions = lantern::message_action_kinds, .screens = lantern::message_screens });
    CHECK(sdk.actions.size() == p.buttons.size() && p.buttons.size() == 2);
}
}   // namespace

int main()
{
    test_parts();
    test_games();
    test_unknown();
    test_against_sdk();
    return CHECK_DONE("message_parts: OK");
}
