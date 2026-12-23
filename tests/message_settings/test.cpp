// Host tests for source/util/message_settings.cpp: the file both apps share
// (absent, damaged, of a newer version, with keys not known), and what is
// shown of the messages that wait.
#include "check.h"

#include <cstdlib>
#include <string>
#include <vector>

#include "util/json_util.hpp"
#include "util/message_settings.hpp"
#include "util/paths.hpp"

using namespace message_settings;

namespace
{
constexpr int64_t T = 1'800'000'000;

std::string s_dir;

std::string path() { return s_dir + "/config/boreale/messages.json"; }

void put(const std::string& text)
{
    REQUIRE(paths::ensure_dir(s_dir + "/config/boreale"));
    REQUIRE(paths::atomic_write(path(), text));
}
nlohmann::json now_there()
{
    std::string    text;
    nlohmann::json j;
    REQUIRE(paths::read_file(path(), text) && json_util::parse(text, &j));
    return j;
}

void test_file()
{
    std::string why;
    bool        newer = true;
    CHECK(read(path(), &newer) == Settings{});
    CHECK(!newer);
    CHECK(Settings{}.of("shelf") == Server{});
    CHECK(Server{}.most == Display::BANNER && !Server{}.sound);

    REQUIRE(update(path(), [](Settings& s) {
        s.servers["shelf"].most = Display::POSTER;
        s.servers["shelf"].badge = false;
        s.summary = 18 * 60;
        s.quiet_until = FOR_EVER;
        tell(s, "shelf", "m1");
    }, &why));
    const Settings s = read(path());
    CHECK(s.of("shelf").most == Display::POSTER && !s.of("shelf").badge && s.of("shelf").allowed);
    CHECK(was_told(s.of("shelf"), "m1") && !was_told(s.of("other"), "m1"));
    CHECK(s.summary == 1080 && s.quiet_until == FOR_EVER);
    CHECK(now_there()["schema"] == 1);

    // The keys not known stay, at both levels.
    put(R"({"schema":1,"later":{"a":1},"servers":{"shelf":{"most":"hologram","later":[2],"allowed":false},"odd":3},"summary":99999,"quiet_until":-7})");
    const Settings odd = read(path());
    CHECK(odd.of("shelf").most == Display::BANNER && !odd.of("shelf").allowed);
    CHECK(odd.summary == 1439 && odd.quiet_until == FOR_EVER);
    REQUIRE(update(path(), [](Settings& x) { x.servers["shelf"].sound = true; }, &why));
    CHECK(now_there()["later"]["a"] == 1);
    CHECK(now_there()["servers"]["shelf"]["later"][0] == 2);
    CHECK(now_there()["servers"]["shelf"]["sound"] == true);

    // A newer version's: read as absent, never written over.
    put(R"({"schema":2,"servers":{"shelf":{"allowed":false}}})");
    CHECK(read(path(), &newer) == Settings{});
    CHECK(newer);
    CHECK(!update(path(), [](Settings& x) { x.summary = 1; }, &why));
    CHECK(!why.empty());
    CHECK(now_there()["schema"] == 2 && !now_there().contains("summary"));

    // Not readable: the defaults, and a good file at the first change.
    put("{");
    CHECK(read(path()) == Settings{});
    REQUIRE(update(path(), [](Settings& x) { x.summary = 60; }, &why));
    CHECK(read(path()).summary == 60);
}

void test_told()
{
    Settings s;
    for (size_t i = 0; i <= MAX_TOLD; i++) tell(s, "shelf", "m" + std::to_string(i));
    CHECK(s.of("shelf").told.size() == MAX_TOLD);
    CHECK(!was_told(s.of("shelf"), "m0") && was_told(s.of("shelf"), "m1"));
    tell(s, "shelf", "m1");   // the newest again
    CHECK(s.of("shelf").told.back() == "m1" && s.of("shelf").told.size() == MAX_TOLD);
}

Waiting message(const std::string& id, Display display, Level level = Level::INFO, int64_t when = T - 60)
{
    return { "shelf", id, level, display, when, T + 1000, true };
}

void test_shown()
{
    Settings s;
    Now      now{ T, 100, 600, true, false };
    const Waiting poster = message("a", Display::POSTER);
    CHECK(shown_as(poster, s, now) == Display::BANNER);   // until it is allowed
    s.servers["shelf"].most = Display::POSTER;
    CHECK(shown_as(poster, s, now) == Display::POSTER);
    now.opening = false;
    CHECK(shown_as(poster, s, now) == Display::BANNER);
    now = { T, 100, 600, true, true };   // a game
    CHECK(shown_as(poster, s, now) == Display::LIST);
    now.playing = false;
    for (int64_t until : { T + 1, FOR_EVER }) {
        s.quiet_until = until;
        CHECK(shown_as(poster, s, now) == Display::LIST);
        CHECK(counted(poster, s, now));   // the bell still counts it
    }
    s.quiet_until = T;   // over
    CHECK(shown_as(poster, s, now) == Display::POSTER);
    Waiting m = poster;
    m.expires = T;
    CHECK(shown_as(m, s, now) == Display::LIST);
    m.expires = 0;
    CHECK(shown_as(m, s, now) == Display::BRIEF);
    m = poster;
    m.unread = false;
    CHECK(shown_as(m, s, now) == Display::LIST && !counted(m, s, now));
    m = poster;
    m.level = Level::QUIET;
    CHECK(shown_as(m, s, now) == Display::LIST && !counted(m, s, now));
    s.servers["shelf"].badge = false;
    CHECK(shown_as(poster, s, now) == Display::POSTER && !counted(poster, s, now));
    s.servers["shelf"] = {};
    s.servers["shelf"].allowed = false;
    CHECK(shown_as(poster, s, now) == Display::LIST && !counted(poster, s, now));
}

void test_plan()
{
    Settings s;
    s.servers["shelf"].most = Display::POSTER;
    Now        now{ T, 100, 600, true, false };
    const std::vector<Waiting> all = { message("old", Display::POSTER, Level::INFO, T - 500), message("new", Display::POSTER, Level::INFO, T - 50),
                                       message("first", Display::POSTER, Level::IMPORTANT, T - 900), message("b1", Display::BRIEF),
                                       message("b2", Display::BRIEF), message("quiet", Display::LIST, Level::QUIET) };
    Plan p = plan(all, s, now);
    CHECK(p.poster == 2u);   // one, the important one; the newest of the others as a banner
    CHECK(p.banner == 1u);
    CHECK((p.brief == std::vector<size_t>{ 3, 4 }));
    CHECK(p.summary == 0);
    // Important ones not allowed: as the others.
    s.servers["shelf"].important = false;
    CHECK(plan(all, s, now).poster == 1u);
    s.servers["shelf"].important = true;

    tell(s, "shelf", "first");
    CHECK(plan(all, s, now).poster == 1u);
    now.opening = false;
    p = plan(all, s, now);
    CHECK(!p.poster && p.banner == 1u);

    // The summary: nothing before its hour but the important ones, then once.
    s.servers["shelf"].told.clear();
    s.summary = 700;
    now.opening = true;
    p = plan(all, s, now);
    CHECK(p.poster == 2u && !p.banner && p.brief.empty() && p.summary == 0);
    CHECK(!counted(all[3], s, now) && counted(all[2], s, now));
    now.minute = 700;
    CHECK(plan(all, s, now).summary == 4);
    CHECK(counted(all[3], s, now));
    now.opening = false;
    CHECK(plan(all, s, now).summary == 0);
    now.opening = true;
    s.summary_day = 100;
    CHECK(plan(all, s, now).summary == 0);
    // One of the day before counts, even before today's hour.
    now.minute = 10;
    CHECK(counted(message("y", Display::BRIEF, Level::INFO, T - 700), s, now));
    CHECK(!counted(message("y", Display::BRIEF, Level::INFO, T - 500), s, now));
    CHECK(plan({}, s, now).brief.empty());
}
}   // namespace

int main()
{
    char dir[] = "/tmp/message_settings.XXXXXX";
    REQUIRE(mkdtemp(dir));
    s_dir = dir;
    test_file();
    test_told();
    test_shown();
    test_plan();
    REQUIRE(std::system(("rm -rf '" + s_dir + "'").c_str()) == 0);
    return CHECK_DONE("message_settings: OK");
}
