// Host tests for util/compat: boreale-link's compat document (absent, damaged,
// of a newer schema, unknown keys, malformed entries), what it says to this app
// of each release of the agent, and the newest one this app can take.
#include "check.h"

#include <string>

#include "util/compat.hpp"

using compat::Matrix;
using compat::Word;

// 0.10.0 raises both protocols and no app can take it yet; 0.6.0 raises the
// second one; the others are alike. Not in order, on purpose.
static const char* const DOC = R"({"schema": 1, "later": {"a": 1}, "agents": [
    {"version": "0.3.0", "protocols": {"relay": 1, "ipc": 3, "documents": 1}, "apps": {"kittest": "1.4.0", "other": null}},
    {"version": "0.10.0", "protocols": {"relay": 2, "ipc": 5, "documents": 1}, "apps": {"kittest": null}, "later": 1},
    {"version": "0.6.0", "protocols": {"relay": 1, "ipc": 4, "documents": 1}, "apps": {"kittest": "1.6.0"}},
    {"version": "0.5.0", "protocols": {"relay": 1, "ipc": 3, "documents": 1}, "apps": {"kittest": "1.4.0"}},
    {"version": "0.4.0", "protocols": {"relay": 1, "ipc": 3, "documents": 1}, "apps": {"kittest": "1.4.0"}}],
  "apps": {"kittest": []}, "integration": [],
  "tried": [
    {"app": "kittest", "version": "1.5.0", "agent": "0.4.0", "result": "fails", "date": "2026-12-01", "source": "https://example.org"},
    {"app": "kittest", "version": "1.5.0", "agent": "0.4.0", "result": "works", "date": "2026-12-20", "source": "https://example.org"},
    {"app": "other", "version": "1.5.0", "agent": "0.5.0", "result": "works", "date": "2026-12-20", "source": "https://example.org"},
    {"app": "kittest", "version": "1.4.0", "agent": "0.5.0", "result": "fails", "date": "2026-12-20", "source": "https://example.org"}]})";

static Matrix matrix()
{
    Matrix m;
    CHECK(compat::parse(DOC, "kittest", &m));
    return m;
}

static void test_parse()
{
    const Matrix m = matrix();
    CHECK(m.read && m.agents.size() == 5 && m.tried.size() == 3);
    // By version, whatever the order: 0.10.0 is after 0.6.0.
    CHECK(m.agents[0].version == "0.10.0" && m.agents[1].version == "0.6.0" && m.agents[4].version == "0.3.0");
    CHECK(m.agents[0].none && m.agents[0].app.empty() && !m.agents[1].none && m.agents[1].app == "1.6.0" && m.agents[1].ipc == 4);
    // An app the document does not name: neither a version nor "none".
    Matrix stranger;
    CHECK(compat::parse(DOC, "stranger", &stranger) && !stranger.agents[0].none && stranger.agents[0].app.empty() && stranger.tried.empty());

    // What is kept from one run to the next says the same.
    Matrix back;
    CHECK(compat::parse(compat::encode(m, "kittest"), "kittest", &back));
    CHECK(back.agents.size() == 5 && back.agents[0].none && back.agents[1].app == "1.6.0" && back.agents[1].relay == 1 && back.agents[1].ipc == 4);
    CHECK(back.tried.size() == 3 && back.tried[1].works && back.tried[1].date == "2026-12-20" && !back.tried[2].works);

    // Not a document, or a later version's: untouched.
    for (const char* bad : { "", "[]", "not json", "404: Not Found", "{}", R"({"schema": 1, "agents": {}})", R"({"schema": 2, "agents": []})" }) {
        Matrix none;
        if (!CHECK(!compat::parse(bad, "kittest", &none) && !none.read)) fprintf(stderr, "  %s\n", bad);
    }
    // An entry that cannot be believed is left out, the others stay.
    Matrix some;
    CHECK(compat::parse(R"({"agents": [1, {"version": "0.4.0"}, {"version": "../0.4.0", "protocols": {"relay": 1, "ipc": 3}},
        {"version": "0.4.0", "protocols": {"relay": "1", "ipc": 3}}, {"version": "0.2.0", "protocols": {"relay": 1, "ipc": 3}, "apps": {"kittest": "soon"}}],
        "tried": [1, {"app": "kittest", "version": "1.4.0", "agent": "0.2.0", "result": "maybe"}]})", "kittest", &some));
    CHECK(some.agents.size() == 1 && some.agents[0].version == "0.2.0" && some.agents[0].app.empty() && some.tried.empty());
}

static void test_say()
{
    const Matrix               m = matrix(), none;
    const component::Component both = component::agent(1, 3), one = component::agent(1);
    const auto                 word = [&](const component::Component& c, const Matrix& x, const char* version, const char* running = "1.5.0") {
        const compat::Agent* a = compat::find(m, version);
        return compat::say(c, x, a->relay, a->ipc, a->version, running).word;
    };
    CHECK(word(both, m, "0.5.0") == Word::Untried);
    // The last word on a pair counts, and it is about that version of the app only.
    CHECK(word(both, m, "0.4.0") == Word::Works && word(both, m, "0.4.0", "1.5.1") == Word::Untried);
    CHECK(word(both, m, "0.5.0", "1.4.0") == Word::Fails);
    // Each protocol that goes up, for the app that speaks it.
    const compat::Answer first = compat::say(both, m, 1, 4, "0.6.0", "1.5.0");
    CHECK(first.word == Word::AppVersion && first.app == "1.6.0");
    CHECK(word(one, m, "0.6.0") == Word::Untried);
    CHECK(word(one, m, "0.10.0") == Word::AppNotOut && word(both, m, "0.10.0") == Word::AppNotOut);
    // The version named is already there (a build of main with that number): no number to give.
    CHECK(word(both, m, "0.6.0", "1.6.0") == Word::AppNewer);
    CHECK(word(both, m, "0.6.0", "1.6.0-dev") == Word::AppVersion);
    CHECK(word(component::agent(2, 5), m, "0.6.0") == Word::TooOld);
    // Without the document, the protocols alone: no version, nothing said of a try.
    CHECK(word(both, none, "0.6.0") == Word::AppNewer && word(both, none, "0.10.0") == Word::AppNewer && word(both, none, "0.4.0") == Word::Same);
    // A build of main, and a release the document does not know yet.
    CHECK(compat::say(both, m, 1, 3, "", "1.5.0").word == Word::Same && compat::say(both, m, 1, 4, "", "1.5.0").word == Word::AppNewer);
    CHECK(compat::say(both, m, 1, 3, "0.11.0", "1.5.0").word == Word::Same && compat::say(both, m, 9, 3, "0.11.0", "1.5.0").word == Word::AppNewer);

    for (const Word w : { Word::Same, Word::Untried, Word::Works }) CHECK(compat::usable(w) && !compat::ahead(w) && !compat::app_first(w));
    for (const Word w : { Word::Fails, Word::TooOld }) CHECK(!compat::usable(w) && !compat::ahead(w) && !compat::app_first(w));
    CHECK(compat::ahead(Word::AppNotOut) && !compat::app_first(Word::AppNotOut) && compat::app_first(Word::AppVersion) && compat::app_first(Word::AppNewer));
}

static void test_newest()
{
    const Matrix m = matrix();
    const auto   version = [&m](const component::Component& c, const char* running) {
        const compat::Agent* a = compat::newest(c, m, running);
        return a ? a->version : std::string("none");
    };
    CHECK(version(component::agent(1, 3), "1.5.0") == "0.5.0");
    CHECK(version(component::agent(1, 3), "1.4.0") == "0.4.0");   // 0.5.0 was tried with it and does not work
    CHECK(version(component::agent(1, 4), "1.6.0") == "0.6.0");
    CHECK(version(component::agent(1), "1.0.0") == "0.6.0");      // the second protocol is not its own
    CHECK(version(component::agent(2, 5), "2.0.0") == "0.10.0");
    CHECK(version(component::agent(3, 5), "3.0.0") == "none");
    CHECK(!compat::newest(component::agent(1, 3), {}, "1.5.0"));
}

int main()
{
    test_parse();
    test_say();
    test_newest();
    return CHECK_DONE("compat: the document read, what it says of each release, the newest usable one");
}
