// Host tests for source/util/rich_message.cpp: a server's rich message made
// safe to show, its text never lost, its links and buttons held to what is
// known, and what of it fits in a list or on a line.
#include "check.h"

#include <string>
#include <vector>

#include "util/rich_message.hpp"

using namespace rich_message;

namespace
{
using Kind = Block::Kind;

Block paragraph(Runs runs) { return { Kind::PARAGRAPH, { std::move(runs) } }; }
Block heading(const std::string& text) { return { Kind::HEADING, { { { text, false } } } }; }

const std::string BODY = "Frostline Tales is here\n\nBefore you start it:\n\n- update the pack\n- then the app.";
std::vector<Block> blocks()
{
    return { heading("Frostline Tales is here"), paragraph({ { "Before you start it:", false } }),
             { Kind::LIST, { { { "update ", false }, { "the pack", true } }, { { "then the app.", false } } } } };
}

Button answer(std::vector<Choice> choices, const std::string& chosen = "")
{
    Button b;
    b.kind = Button::Kind::ANSWER;
    b.choices = std::move(choices);
    b.chosen = chosen;
    return b;
}
Button link(const std::string& url, const std::string& label = "")
{
    Button b;
    b.kind = Button::Kind::LINK;
    b.url = url;
    b.label = label;
    return b;
}
Button title(Button::Kind kind, const std::string& id)
{
    Button b;
    b.kind = kind;
    b.platform = "switch";
    b.target = id;
    return b;
}

void test_blocks()
{
    Parts p;
    p.blocks = blocks();
    sanitize(&p, BODY);
    CHECK(p.blocks == blocks());
    CHECK(plain(p.blocks) == BODY);
    CHECK(title_of(p.blocks) == "Frostline Tales is here");
    CHECK(first_line(p.blocks) == "Frostline Tales is here");
    CHECK(rest_of(p.blocks) == "Before you start it: update the pack then the app.");

    // Another text than the one an older app shows: that one is shown.
    sanitize(&p, "Something else");
    CHECK(p.blocks.empty());
    const auto whole = blocks_of(p, "Something else");
    REQUIRE(whole.size() == 1);
    CHECK(whole[0] == paragraph({ { "Something else", false } }));
    CHECK(title_of(whole).empty());
    CHECK(rest_of(whole).empty());

    // An empty item, two lines in a paragraph's place, too many blocks.
    p.blocks = { { Kind::LIST, { { { " ", false } } } } };
    sanitize(&p, "");
    CHECK(p.blocks.empty());
    p.blocks = { { Kind::HEADING, { { { "a", false } }, { { "b", false } } } } };
    sanitize(&p, "ab");
    CHECK(p.blocks.empty());
    p.blocks.assign(MAX_BLOCKS + 1, heading("a"));
    sanitize(&p, std::string(MAX_BLOCKS + 1, 'a'));
    CHECK(p.blocks.empty());

    // Letters that turn or hide a text are gone, the runs of one weight joined.
    p.blocks = { paragraph({ { "one \xE2\x80\xAEtwo", true }, { " three", true }, { "", false } }) };
    sanitize(&p, "one two three");
    REQUIRE(p.blocks.size() == 1);
    CHECK(p.blocks[0].lines[0] == (Runs{ { "one two three", true } }));

    // A heading of a whole paragraph stays among the words.
    CHECK(title_of({ heading(std::string(80, 'a')) }).empty());
    CHECK(title_of({ heading("短い見出し") }) == "短い見出し");
}

void test_display()
{
    for (Display d : { Display::LIST, Display::BRIEF, Display::BANNER, Display::POSTER }) CHECK(display_of(name(d)) == d);
    CHECK(!display_of("hologram"));

    Parts p;
    p.display = Display::POSTER;
    sanitize(&p, "a");   // no end
    CHECK(p.display == Display::BRIEF);
    p.display = Display::POSTER;
    p.expires = 1000;
    sanitize(&p, "a");
    CHECK(p.display == Display::POSTER);
    p.level = Level::QUIET;
    sanitize(&p, "a");
    CHECK(p.display == Display::LIST);
}

void test_image()
{
    const auto kept = [](Image i) {
        Parts p;
        p.image = std::move(i);
        sanitize(&p, "a");
        return p.image.has_value();
    };
    CHECK(kept({ "ab12", 1280, 720 }));
    CHECK(kept({ "ab12", 64, 64 }));
    CHECK(!kept({ "ab12", 1281, 720 }));
    CHECK(!kept({ "ab12", 1280, 721 }));
    CHECK(!kept({ "ab12", 63, 64 }));
    CHECK(!kept({ "", 100, 100 }));
    CHECK(!kept({ "../ab", 100, 100 }));
}

void test_buttons()
{
    Parts p;
    p.buttons = { title(Button::Kind::OPEN_TITLE, "05000A5E00010000"), title(Button::Kind::GET_TITLE, "/switch/a.nro"),
                  answer({ { "yes", "Yes" }, { "no", "No" } }, "no"), answer({ { "a", "A" }, { "b", "B" } }),
                  link("https://Example.org/a", "  Read\nmore "), title(Button::Kind::OPEN_TITLE, "05000A5E00020000") };
    sanitize(&p, "a");
    REQUIRE(p.buttons.size() == 3);   // the bad id and the second question are out, then the fourth
    CHECK(p.buttons[0].target == "05000A5E00010000");
    CHECK(p.buttons[1].chosen == "no");
    CHECK(p.buttons[2].host == "example.org");
    CHECK(p.buttons[2].label == "Read more");

    const auto kept = [](Button b) {
        Parts one;
        one.buttons = { std::move(b) };
        sanitize(&one, "a");
        return one.buttons.size() == 1;
    };
    CHECK(!kept(answer({ { "yes", "Yes" } })));
    CHECK(!kept(answer({ { "yes", "Yes" }, { "yes", "No" } })));
    CHECK(!kept(answer({ { "yes", "Yes" }, { "no", " " } })));
    CHECK(!kept(answer({ { "Yes!", "Yes" }, { "no", "No" } })));
    CHECK(!kept(answer({ { "a", "A" }, { "b", "B" }, { "c", "C" }, { "d", "D" }, { "e", "E" } })));
    CHECK(!kept(link("http://example.org")));
    Button homebrew = title(Button::Kind::OPEN_HOMEBREW, "pulka");
    CHECK(kept(homebrew));
    homebrew.target = "a/../b";
    CHECK(!kept(homebrew));
    Button get = title(Button::Kind::GET_TITLE, "05000A5E00010000");
    get.part = "05000A5E00010800";
    CHECK(kept(get));
    get.part = "all";
    CHECK(!kept(get));
    // The host is read from the address, whatever the app gave.
    Button lie = link("https://evil.example.org/");
    lie.host = "good.example.org";
    p.buttons = { lie };
    sanitize(&p, "a");
    REQUIRE(p.buttons.size() == 1);
    CHECK(p.buttons[0].host == "evil.example.org");
}

void test_hosts()
{
    CHECK(host_of("https://Shelf.Example.org/a?b#c") == "shelf.example.org");
    CHECK(host_of("https://example.org:8443") == "example.org:8443");
    CHECK(host_of("https://xn--bcher-kva.example/") == "xn--bcher-kva.example");
    CHECK(host_of("https://[fd00::1]:8443/a") == "[fd00::1]:8443");
    CHECK(host_of("https://[fd00::1]/") == "[fd00::1]");
    for (const char* bad : { "http://example.org", "https://", "https:///a", "https://user@example.org/", "https://a:b@example.org/",
                             "https://example.org:/", "https://example.org:80a/", "https://example.org\\@evil.example/", "https://.example.org",
                             "https://a..b/", "https://example.org./", "https://[fd00::1", "https://[]/", "https://[fd00::1]a/",
                             "https://b\xC3\xBC" "cher.example/", "javascript:alert(1)", "https://exa%6Dple.org/" })
        CHECK(host_of(bad).empty());
    CHECK(host_of("https://example.org/" + std::string(600, 'a')).empty());
}

void test_excerpt()
{
    bool cut = true;
    CHECK(excerpt(blocks(), 8, 60, &cut) == blocks());
    CHECK(!cut);
    const auto two = excerpt(blocks(), 2, 60, &cut);
    CHECK(cut);
    CHECK(two.size() == 2);
    const auto three = excerpt(blocks(), 3, 60, &cut);
    CHECK(cut);
    REQUIRE(three.size() == 3);
    CHECK(three[2].lines.size() == 1);

    const std::string text = "abcdefghij klmnopqrst uvwxyz";
    const auto        part = excerpt({ paragraph({ { text, false } }) }, 1, 12, &cut);
    CHECK(cut);
    CHECK(plain(part) == "abcdefghij…");
    // Two columns for a letter of Chinese, Japanese or Korean, and none is cut in two.
    CHECK(columns("日本a") == 5);
    const auto wide = excerpt({ paragraph({ { "日本日本日本日本", false } }) }, 1, 8, &cut);
    CHECK(cut);
    CHECK(plain(wide) == "日本日…");
    // The weights are kept.
    const auto bold = excerpt({ paragraph({ { "ab ", false }, { "cdefghijkl", true } }) }, 1, 8, &cut);
    REQUIRE(bold.size() == 1);
    CHECK(bold[0].lines[0] == (Runs{ { "ab ", false }, { "cdef…", true } }));
    // Line feeds count.
    CHECK(plain(excerpt({ paragraph({ { "a\nb\nc\nd", false } }) }, 2, 20, &cut)).starts_with("a\nb"));
    CHECK(cut);
}

std::vector<std::string> laid(const Runs& runs, float width, int* lines)
{
    std::vector<std::string> out;
    const auto pieces = lay_out(runs, width, [](const std::string& t, bool bold) { return (float)columns(t) * (bold ? 2 : 1); }, lines);
    out.resize((size_t)*lines);
    for (const Piece& p : pieces) out[(size_t)p.line] += p.bold ? "[" + p.text + "]" : p.text;
    return out;
}

void test_lines()
{
    int  n = 0;
    using Lines = std::vector<std::string>;
    CHECK(laid({ { "put ", false }, { "this", true }, { " here now", false } }, 12, &n) == (Lines{ "put [this]", "here now" }));
    CHECK(n == 2);
    // A word of two weights stays whole.
    CHECK(laid({ { "aaa b", false }, { "cc", true }, { "d", false } }, 8, &n) == (Lines{ "aaa", "b[cc]d" }));
    // One wider than a line is cut.
    CHECK(laid({ { "abcdefgh", false } }, 3, &n) == (Lines{ "abc", "def", "gh" }));
    // Between two letters of Japanese, but never before a mark that closes.
    CHECK(laid({ { "日本語。日本", false } }, 6, &n) == (Lines{ "日本", "語。日", "本" }));
    CHECK(laid({ { "a\n\nb", false } }, 6, &n) == (Lines{ "a", "", "b" }));
    CHECK(laid({}, 6, &n) == (Lines{ "" }));
    // Where each piece starts.
    const auto pieces = lay_out({ { "ab ", false }, { "cd", true }, { " ef", false } }, 100, [](const std::string& t, bool b) { return (float)t.size() * (b ? 2 : 1); }, &n);
    REQUIRE(pieces.size() == 3);
    CHECK(pieces[1].x == 3 && pieces[2].x == 7);
}
}   // namespace

int main()
{
    test_blocks();
    test_display();
    test_image();
    test_buttons();
    test_hosts();
    test_excerpt();
    test_lines();
    return CHECK_DONE("rich_message: OK");
}
