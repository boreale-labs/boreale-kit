// source/util/server_list.cpp: the state said of a server, when it is read
// again, and how it is named.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include <string>

#include "check.h"
#include "util/server_list.hpp"

using namespace server_list;

namespace
{
Seen read(Reach reach)
{
    Seen s;
    s.reach = reach;
    return s;
}

void test_states()
{
    // Never signed in: nothing that was read counts.
    CHECK(state_of(false, read(Reach::ONLINE)) == State::NOT_SIGNED_IN);
    CHECK(state_of(true, Seen{}) == State::CHECKING);
    CHECK(state_of(true, read(Reach::ONLINE)) == State::ONLINE);
    CHECK(state_of(true, read(Reach::SILENT)) == State::UNREACHABLE);
    CHECK(state_of(true, read(Reach::MAINTENANCE)) == State::MAINTENANCE);
    CHECK(state_of(true, read(Reach::SIGNED_OUT)) == State::SIGNED_OUT);
    CHECK(state_of(true, read(Reach::AWAY)) == State::AWAY);
    CHECK(state_of(true, read(Reach::ONLINE), false, true) == State::CLEAR && wants_action(State::CLEAR));
    CHECK(state_of(false, read(Reach::ONLINE), false, true) == State::NOT_SIGNED_IN);
    CHECK(state_of(true, read(Reach::FAILED)) == State::FAILED);
    CHECK(state_of(true, read(Reach::SUSPENDED)) == State::SUSPENDED && !wants_action(State::SUSPENDED));

    Seen owes = read(Reach::ONLINE);
    owes.owes = true;
    CHECK(state_of(true, owes) == State::WAITING);
    // Refused since: said as such, whatever it still asks.
    owes.reach = Reach::AWAY;
    CHECK(state_of(true, owes) == State::AWAY);

    // A maintenance learned by another call since the last read: said at once,
    // over an answer that was good then.
    CHECK(state_of(true, read(Reach::ONLINE), true) == State::MAINTENANCE);
    CHECK(state_of(false, read(Reach::ONLINE), true) == State::NOT_SIGNED_IN);
    CHECK(state_of(true, read(Reach::SIGNED_OUT), true) == State::SIGNED_OUT);
}

void test_marks()
{
    CHECK(wants_action(State::WAITING));
    CHECK(wants_action(State::SIGNED_OUT));
    CHECK(!wants_action(State::UNREACHABLE));
    CHECK(!wants_action(State::AWAY));
    CHECK(std::string(color_key(State::ONLINE)) == "cadran/teal");
    CHECK(std::string(color_key(State::WAITING)) == "cadran/amber");
    CHECK(std::string(color_key(State::AWAY)) == "cadran/text2");
    for (const State s : { State::NOT_SIGNED_IN, State::CHECKING, State::ONLINE, State::UNREACHABLE, State::MAINTENANCE, State::SIGNED_OUT,
                           State::WAITING, State::AWAY, State::SUSPENDED, State::FAILED }) {
        CHECK(std::string(text_key(s)).starts_with("servers/state_"));
        CHECK(*icon(s) != '\0');
        CHECK(*name(s) != '?');
    }
}

void test_stale()
{
    CHECK(!stale(Seen{}, 100000));   // one is being asked
    CHECK(!stale(read(Reach::SILENT), RETRY_SECONDS - 1));
    CHECK(stale(read(Reach::SILENT), RETRY_SECONDS));
    CHECK(stale(read(Reach::MAINTENANCE), RETRY_SECONDS));
    CHECK(!stale(read(Reach::ONLINE), RETRY_SECONDS));
    CHECK(stale(read(Reach::ONLINE), KEEP_SECONDS));
    Seen held = read(Reach::ONLINE);
    held.held = true;
    CHECK(stale(held, RETRY_SECONDS));
    CHECK(!stale(read(Reach::AWAY), RETRY_SECONDS));
    CHECK(stale(read(Reach::SUSPENDED), RETRY_SECONDS));   // lifted on the server: seen without asking
}

void test_names()
{
    CHECK(host_of("https://shelf.example.org:8443/lantern?x=1") == "shelf.example.org:8443");
    CHECK(host_of("shelf") == "shelf");
    CHECK(name_of("Shelf", "https://a.example.org", "") == "Shelf");
    CHECK(name_of("", "https://192.168.1.5:8443", "https://b.example.org") == "192.168.1.5:8443");
    CHECK(name_of("", "", "https://b.example.org/") == "b.example.org");
    CHECK(addresses("https://a.example.org", "https://b.example.org") == "a.example.org · b.example.org");
    CHECK(addresses("https://a.example.org", "") == "a.example.org");
    CHECK(addresses("", "https://b.example.org") == "b.example.org");
    CHECK(addresses("https://a.example.org", "https://a.example.org") == "a.example.org");
    CHECK(addresses("", "").empty());
}
}   // namespace

int main()
{
    test_states();
    test_marks();
    test_stale();
    test_names();
    return CHECK_DONE("server list: the state said of each, its marks, when it is read again and its name passed");
}
