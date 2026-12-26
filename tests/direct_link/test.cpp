// Host tests for source/util/direct_link.cpp, over a fake radio: off by
// default, only on request, never where the parental controls restrict
// communication or cannot be read, one link at a time, closed after 2 minutes
// with nobody, and whatever way it ends the radio is given back and the
// network waited for. Also what the radio says (the advert), and a journal
// that uses every level and holds no address and no name.
#include "check.h"

#include <cstring>
#include <ctime>
#include <string>
#include <vector>

#include "core/direct_link_hw.h"
#include "core/platform.h"
#include "util/direct_link.hpp"
#include "util/direct_link_page.hpp"
#include "util/klog.hpp"

using namespace direct_link;

// ---- the fake radio ----

namespace
{

struct Radio
{
    uint32_t now = 1000;
    int      setting = 1, answer = 1;
    int      network = 1;          // what direct_link_hw_network() says while the radio is free
    int      take = DirectLinkHw_Ok, open = DirectLinkHw_Ok, search = DirectLinkHw_Ok, join = DirectLinkHw_Ok;
    int      scan = 0;             // networks seen, or a negative result
    int      link = DirectLinkHw_Ok;
    bool     up = true;
    int      consoles = 1;
    uint32_t own = 0xA9FE0101, other = 0;
    bool     random = true;
    int      back_after_ask = -1;  // ms after the ask before the network is back; -1 never
    DirectLinkHwFound found[DIRECT_LINK_HW_FOUND_MAX] = {};

    // What the logic did.
    bool     taken = false;
    int      takes = 0, opens = 0, searches = 0, joins = 0, gives = 0, asks = 0, dones = 0, awake_calls = 0;
    bool     awake = false;
    uint32_t asked_at = 0;
    bool     asked = false;
    std::vector<uint8_t> advert;
    int      joined_index = -1;
};

Radio r;
std::string g_lines;

void capture(char level, const char* module, const std::string& text, std::time_t, int)
{
    g_lines += std::string(1, level) + " " + module + " " + text + "\n";
}

bool said(const char* part)
{
    return g_lines.find(part) != std::string::npos;
}

void fresh()
{
    shutdown();
    while (busy()) {   // lets a return of the test before finish
        r.network = 1;
        step();
    }
    set_allowed(false);
    r = Radio();
    g_lines.clear();
}

void advance(uint32_t ms)
{
    r.now += ms;
    step();
}

// A network of ours in the scan, at `index`.
void put_found(int index, const char* name, uint8_t fill, uint8_t schema = advert::SCHEMA)
{
    uint8_t token[advert::TOKEN];
    std::memset(token, fill, sizeof(token));
    DirectLinkHwFound& f = r.found[index];
    f                    = DirectLinkHwFound();
    f.advert_size        = (uint16_t)advert::write(f.advert, token, name);
    f.advert[4]          = schema;
    f.channel            = 6;
    f.level              = 3;
    f.consoles           = 1;
}

}   // namespace

extern "C" {

void direct_link_hw_communication(int* setting, int* answer)
{
    *setting = r.setting;
    *answer  = r.answer;
}

int direct_link_hw_network(void)
{
    if (r.taken) return 0;
    if (r.asked && r.back_after_ask >= 0 && r.now - r.asked_at >= (uint32_t)r.back_after_ask) return 1;
    return r.network;
}

int direct_link_hw_network_ask(void)
{
    r.asks++;
    r.asked    = true;
    r.asked_at = r.now;
    return 0;
}

void direct_link_hw_network_done(void)
{
    r.dones++;
    r.asked = false;
}

int direct_link_hw_take(void)
{
    r.takes++;
    if (r.take == DirectLinkHw_Ok) r.taken = true;
    return r.take;
}

int direct_link_hw_open(const uint8_t* advert, size_t size)
{
    r.opens++;
    r.advert.assign(advert, advert + size);
    return r.open;
}

int direct_link_hw_search(void)
{
    r.searches++;
    return r.search;
}

int direct_link_hw_scan(DirectLinkHwFound* found, int max)
{
    if (r.scan < 0) return r.scan;
    for (int i = 0; i < r.scan && i < max; i++) found[i] = r.found[i];
    return r.scan;
}

int direct_link_hw_join(int index)
{
    r.joins++;
    r.joined_index = index;
    return r.join;
}

int direct_link_hw_link(DirectLinkHwLink* out)
{
    *out = DirectLinkHwLink();
    if (r.link != DirectLinkHw_Ok) return r.link;
    out->up       = r.up ? 1 : 0;
    out->consoles = r.consoles;
    out->own      = r.own;
    out->other    = r.other;
    out->channel  = 6;
    return DirectLinkHw_Ok;
}

void direct_link_hw_give_back(void)
{
    r.gives++;
    r.taken = false;
}

uint32_t direct_link_hw_now_ms(void)
{
    return r.now;
}

bool platform_random(void* buf, size_t size)
{
    if (!r.random) return false;
    for (size_t i = 0; i < size; i++) ((uint8_t*)buf)[i] = (uint8_t)(0xA0 + i);
    return true;
}

bool platform_set_auto_sleep_disabled(bool disabled)
{
    r.awake_calls++;
    r.awake = disabled;
    return true;
}

}   // extern "C"

// ---- the advert ----

static void test_advert()
{
    uint8_t token[advert::TOKEN];
    for (size_t i = 0; i < sizeof(token); i++) token[i] = (uint8_t)i;
    uint8_t      data[advert::BYTES];
    const size_t size = advert::write(data, token, "Salon");
    CHECK(size == 4 + 1 + 16 + 1 + 5);
    CHECK(std::memcmp(data, "BRDL", 4) == 0 && data[4] == 1);

    advert::Said got;
    CHECK(advert::read(data, size, got));
    CHECK(got.name == "Salon" && std::memcmp(got.token, token, sizeof(token)) == 0);

    // Not ours, cut short, a name longer than what is there.
    CHECK(!advert::read(nullptr, 0, got));
    CHECK(!advert::read(data, size - 1, got));
    CHECK(!advert::read(data, 10, got));
    uint8_t other[advert::BYTES];
    std::memcpy(other, data, size);
    other[0] = 'X';
    CHECK(!advert::read(other, size, got));
    // A schema this reader does not know: no network of ours, and no error.
    std::memcpy(other, data, size);
    other[4] = advert::SCHEMA + 1;
    CHECK(!advert::read(other, size, got));
    std::memcpy(other, data, size);
    other[21] = advert::NAME_BYTES + 1;
    CHECK(!advert::read(other, sizeof(other), got));
    // Bytes after the name are skipped.
    std::memset(other, 0x7E, sizeof(other));
    std::memcpy(other, data, size);
    CHECK(advert::read(other, sizeof(other), got) && got.name == "Salon");

    // The name: no control character, 32 bytes at most, cut on a whole character.
    CHECK(advert::clean("a\nb\tc\x7F") == "abc");
    CHECK(advert::clean(std::string(40, 'x')).size() == advert::NAME_BYTES);
    const std::string accents = std::string(31, 'x') + "\xC3\xA9";   // 31 + a 2-byte character
    CHECK(advert::clean(accents) == std::string(31, 'x'));
    CHECK(advert::clean("\xC3") == "" && advert::clean("\xE2\x82") == "" && advert::clean("ok\xFF") == "ok");
    CHECK(advert::clean("Chambre d'\xC3\x89lo") == "Chambre d'\xC3\x89lo");
    // An empty name is said as it is.
    CHECK(advert::write(data, token, "") == 22 && advert::read(data, 22, got) && got.name.empty());
}

// ---- the rules ----

static void test_off_by_default()
{
    fresh();
    CHECK(!allowed());
    CHECK(open("Salon") == End::Off && join() == End::Off);
    CHECK(r.takes == 0 && !busy());
    CHECK(status().network == Network::Untouched || status().phase == Phase::Idle);
    CHECK(said("W direct_link open refused: the direct link is off"));
    step();   // nothing by itself, allowed or not
    set_allowed(true);
    step();
    CHECK(r.takes == 0 && !busy());
}

static void test_parental()
{
    struct Case { int setting, answer; End want; };
    const Case cases[] = {
        { 0, 1, End::Restricted }, { 1, 0, End::Restricted }, { 0, 0, End::Restricted },   // the stricter read decides
        { 0, -1, End::Restricted }, { -1, 0, End::Restricted },
        { -1, -1, End::Unread },
    };
    for (const Case& c : cases) {
        fresh();
        set_allowed(true);
        r.setting = c.setting;
        r.answer  = c.answer;
        CHECK(open("Salon") == c.want);
        CHECK(join() == c.want);
        CHECK(r.takes == 0 && r.gives == 0 && !busy());   // nothing opened, nothing to undo
        CHECK(said("Nothing was opened"));
    }
    // One read is enough when it says free.
    for (const Case& c : { Case{ 1, -1, End::None }, Case{ -1, 1, End::None }, Case{ 1, 1, End::None } }) {
        fresh();
        set_allowed(true);
        r.setting = c.setting;
        r.answer  = c.answer;
        CHECK(open("Salon") == End::None && r.takes == 1);
    }
    fresh();
    set_allowed(true);
    r.answer = 0;
    open("Salon");
    CHECK(said("the two parental reads disagree"));
}

static void test_open_and_nobody()
{
    fresh();
    set_allowed(true);
    CHECK(open("Console du salon") == End::None);
    CHECK(busy() && r.takes == 1 && r.opens == 1 && r.searches == 0);
    CHECK(r.awake);   // no automatic sleep while the link is up

    // What the radio says: a name and a random value, nothing else.
    advert::Said got;
    CHECK(advert::read(r.advert.data(), r.advert.size(), got));
    CHECK(got.name == "Console du salon" && got.token[0] == 0xA0 && got.token[15] == 0xAF);
    CHECK(r.advert.size() == 22 + got.name.size());

    Status st = status();
    CHECK(st.phase == Phase::Waiting && st.role == Role::Open && st.seconds_left == 120);
    CHECK(st.token == "a0a1a2a3a4a5a6a7a8a9aaabacadaeaf" && st.other == 0 && !st.link_local);

    // A second request while one link is up.
    CHECK(open("Salon") == End::Busy && join() == End::Busy && r.takes == 1);

    advance(60000);
    CHECK(status().phase == Phase::Waiting && status().seconds_left == 60);
    advance(59999);
    CHECK(status().phase == Phase::Waiting && r.gives == 0);
    advance(1);   // 2 minutes with nobody
    st = status();
    CHECK(st.phase == Phase::Returning && st.end == End::Nobody && st.network == Network::Returning);
    CHECK(r.gives == 1 && !r.taken && !r.awake);
    CHECK(open("Salon") == End::Busy);   // not while the console goes back to its network

    advance(1500);   // the network is back by itself
    st = status();
    CHECK(st.phase == Phase::Idle && st.network == Network::Back && st.back_ms == 1500 && !busy());
    CHECK(r.asks == 0 && r.dones == 1);
    CHECK(said("I direct_link link ended: nobody") && said("network back after 1500 ms, by itself"));

    // And the next request is taken.
    CHECK(open("Salon") == End::None && r.takes == 2);
}

static void test_open_linked_left_closed()
{
    fresh();
    set_allowed(true);
    CHECK(open("Salon") == End::None);
    advance(5000);
    CHECK(status().phase == Phase::Waiting);
    r.consoles = 2;
    r.other    = 0xA9FE0102;
    advance(300);
    Status st = status();
    CHECK(st.phase == Phase::Linked && st.own == 0xA9FE0101 && st.other == 0xA9FE0102 && st.link_local);
    CHECK(st.seconds_left == 0);
    advance(600000);   // linked: no 2 minutes
    CHECK(status().phase == Phase::Linked);

    // The other console leaves: 2 minutes again, counted from now.
    r.consoles = 1;
    r.other    = 0;
    advance(300);
    st = status();
    CHECK(st.phase == Phase::Waiting && st.other == 0 && st.seconds_left == 120);
    advance(119000);
    CHECK(status().phase == Phase::Waiting);
    r.consoles = 2;
    r.other    = 0xA9FE0102;
    advance(300);
    CHECK(status().phase == Phase::Linked);

    close();
    st = status();
    CHECK(st.phase == Phase::Returning && st.end == End::Closed && r.gives == 1 && !r.awake);
    close();   // twice: nothing more
    CHECK(r.gives == 1);
    advance(300);
    CHECK(status().network == Network::Back);
}

static void test_join()
{
    fresh();
    set_allowed(true);
    CHECK(join() == End::None);
    CHECK(r.searches == 1 && r.opens == 0);
    Status st = status();
    CHECK(st.phase == Phase::Waiting && st.role == Role::Join && st.token.empty());

    advance(300);   // nothing seen
    CHECK(status().phase == Phase::Waiting && r.joins == 0);

    // A network of another schema and one that is not ours are passed over; the first of ours is joined.
    r.scan = 3;
    put_found(0, "Futur", 0x11, advert::SCHEMA + 1);
    r.found[1] = DirectLinkHwFound();
    std::memcpy(r.found[1].advert, "nope", 4);
    r.found[1].advert_size = 4;
    put_found(2, "Chambre\n", 0x22);
    r.own   = 0xA9FE0102;
    r.other = 0xA9FE0101;
    r.consoles = 2;
    advance(300);
    st = status();
    CHECK(r.joins == 1 && r.joined_index == 2);
    CHECK(st.phase == Phase::Linked && st.other_name == "Chambre" && st.other == 0xA9FE0101 && st.link_local);
    CHECK(st.token == std::string(32, '2'));   // the opener's value: the same on both screens

    // The opener closes: the link is gone, the radio is given back.
    r.up = false;
    advance(300);
    st = status();
    CHECK(st.phase == Phase::Returning && st.end == End::Lost && r.gives == 1);
    CHECK(said("W direct_link link ended: lost"));
}

static void test_join_refused_and_nobody()
{
    fresh();
    set_allowed(true);
    CHECK(join() == End::None);
    r.scan = 1;
    put_found(0, "Salon", 0x33);
    r.join = DirectLinkHw_Failed;
    for (int i = 0; i < 4; i++) advance(300);
    CHECK(r.joins == 4 && status().phase == Phase::Waiting);
    advance(300);   // the fifth refusal ends it
    CHECK(r.joins == 5 && status().end == End::Failed && status().phase == Phase::Returning && r.gives == 1);

    fresh();
    set_allowed(true);
    CHECK(join() == End::None);
    advance(120000);
    CHECK(status().end == End::Nobody && r.gives == 1);

    fresh();
    set_allowed(true);
    CHECK(join() == End::None);
    r.scan = DirectLinkHw_Failed;
    advance(300);
    CHECK(status().end == End::Failed && r.gives == 1);
}

// Every error on the way gives the radio back and waits for the network.
static void test_errors_give_back()
{
    struct Case { int Radio::*field; int value; bool joining; End want; };
    const Case cases[] = {
        { &Radio::take, DirectLinkHw_Airplane, false, End::Airplane },
        { &Radio::take, DirectLinkHw_NoService, false, End::NoRadio },
        { &Radio::take, DirectLinkHw_Failed, true, End::Failed },
        { &Radio::open, DirectLinkHw_Failed, false, End::Failed },
        { &Radio::search, DirectLinkHw_Failed, true, End::Failed },
    };
    for (const Case& c : cases) {
        fresh();
        set_allowed(true);
        r.*(c.field) = c.value;
        CHECK((c.joining ? join() : open("Salon")) == c.want);
        Status st = status();
        CHECK(st.end == c.want && st.phase == Phase::Returning && r.gives == 1 && !r.awake);
        advance(300);
        CHECK(status().network == Network::Back && !busy());
    }

    // The link read fails, or the link goes away, while waiting.
    fresh();
    set_allowed(true);
    open("Salon");
    r.link = DirectLinkHw_Failed;
    advance(300);
    CHECK(status().end == End::Failed && r.gives == 1);

    fresh();
    set_allowed(true);
    open("Salon");
    r.up = false;   // a sleep, the radio taken back
    advance(300);
    CHECK(status().end == End::Lost && r.gives == 1 && status().phase == Phase::Returning);

    // No random value: no link.
    fresh();
    set_allowed(true);
    r.random = false;
    CHECK(open("Salon") == End::Failed && r.takes == 0 && !busy());
}

static void test_network_return()
{
    // Not back by itself: the system is asked once after 30 s, and it comes.
    fresh();
    set_allowed(true);
    open("Salon");
    r.network        = 0;
    r.back_after_ask = 4000;
    close();
    advance(29999);
    CHECK(r.asks == 0 && status().network == Network::Returning);
    advance(1);
    CHECK(r.asks == 1);
    advance(3000);
    CHECK(r.asks == 1 && status().network == Network::Returning);
    advance(1000);
    Status st = status();
    CHECK(st.network == Network::Back && st.back_ms == 34000 && st.phase == Phase::Idle && r.dones == 1);
    CHECK(said("W direct_link network not back by itself after 30000 ms") && said("once asked for"));

    // Never back: said after 50 s, and the next request is still possible.
    fresh();
    set_allowed(true);
    open("Salon");
    r.network = 0;
    close();
    advance(30000);
    advance(19999);
    CHECK(status().network == Network::Returning && busy());
    advance(1);
    st = status();
    CHECK(st.network == Network::NotBack && st.phase == Phase::Idle && !busy() && r.asks == 1 && r.dones == 1);
    CHECK(said("E direct_link network not back after 50000 ms"));

    // On no network before: nothing to wait for.
    fresh();
    set_allowed(true);
    r.network = 0;
    open("Salon");
    close();
    st = status();
    CHECK(st.phase == Phase::Idle && st.network == Network::WasOff && r.gives == 1 && r.dones == 1 && !busy());

    // The network could not be read before: the same, and said.
    fresh();
    set_allowed(true);
    r.network = -1;
    open("Salon");
    close();
    CHECK(status().network == Network::WasOff && said("network before: unread"));
}

static void test_shutdown()
{
    fresh();
    set_allowed(true);
    open("Salon");
    r.consoles = 2;
    r.other    = 0xA9FE0102;
    advance(300);
    CHECK(status().phase == Phase::Linked);
    shutdown();
    Status st = status();
    CHECK(st.end == End::AppClosing && st.phase == Phase::Idle && r.gives == 1 && !r.taken && !r.awake && r.dones == 1);
    shutdown();   // twice, and with nothing open
    CHECK(r.gives == 1);

    // While the network is waited for: the wait is dropped.
    fresh();
    set_allowed(true);
    open("Salon");
    r.network = 0;
    close();
    shutdown();
    CHECK(!busy() && r.gives == 1 && r.dones == 1);

    // Turning the setting off closes nothing by itself, and refuses the next.
    fresh();
    set_allowed(true);
    open("Salon");
    set_allowed(false);
    CHECK(status().phase == Phase::Waiting);
    close();
    advance(300);
    CHECK(open("Salon") == End::Off);
}

// Addresses outside 169.254/16 are told, not refused: the SDK decides.
static void test_other_addresses()
{
    fresh();
    set_allowed(true);
    open("Salon");
    r.own      = 0xC0A80001;
    r.other    = 0xC0A80002;
    r.consoles = 2;
    advance(300);
    CHECK(status().phase == Phase::Linked && !status().link_local);
    CHECK(said("addresses in 169.254/16=no") && said("W direct_link the link's addresses are not in 169.254/16"));
}

static void test_journal()
{
    fresh();
    set_allowed(true);
    open("Nom-Secret");
    CHECK(join() == End::Busy);
    advance(10000);
    r.consoles = 2;
    r.other    = 0xA9FE0102;
    advance(300);
    close();
    r.network = 0;
    advance(300);
    r.network = 1;
    advance(300);
    direct_link_log('E', "radio %s rc=0x%x", "call", 0x2ecbu);
    for (const char* level : { "E direct_link", "W direct_link", "I direct_link", "D direct_link", "V direct_link" }) CHECK(said(level));
    CHECK(said("I direct_link parental controls: communication setting=free system_answer=free"));
    CHECK(said("I direct_link network before: connected"));
    CHECK(said("I direct_link linked: role=open channel=6 consoles=2 addresses in 169.254/16=yes value a0a1a2a3"));
    CHECK(said("D direct_link still waiting: 110 s left"));
    CHECK(said("E direct_link radio call rc=0x2ecb"));
    // No name, no address, and no more of the value than its first 8 digits.
    CHECK(!said("Nom-Secret") && !said("169.254.1") && !said("a9fe") && !said("a0a1a2a3a4"));

    CHECK(std::string(word(End::Restricted)) == "restricted" && std::string(word(Phase::Returning)) == "returning"
          && std::string(word(Network::NotBack)) == "not back");
}

// What the screen shows of a status (util/direct_link_page).
static void test_page()
{
    using direct_link_page::Page;
    Status st;
    CHECK(direct_link_page::page(false, End::None, st) == Page::Choose);
    CHECK(direct_link_page::page(true, End::None, st) == Page::Starting);
    CHECK(direct_link_page::page(true, End::Restricted, st) == Page::Over);
    st.phase = Phase::Waiting;
    CHECK(direct_link_page::page(true, End::None, st) == Page::Waiting);
    st.phase = Phase::Linked;
    CHECK(direct_link_page::page(true, End::None, st) == Page::Linked);
    st.phase = Phase::Returning;
    st.end = End::Lost;
    CHECK(direct_link_page::page(true, End::None, st) == Page::Returning);
    st.phase = Phase::Idle;
    CHECK(direct_link_page::page(true, End::None, st) == Page::Over);

    CHECK(direct_link_page::code("3fa91c07aabb") == "3FA9 1C07");
    CHECK(direct_link_page::code("3fa9").empty());
    CHECK(direct_link_page::end_key(End::NoRadio) == "direct/end_noradio");
    CHECK(direct_link_page::end_key(End::None).empty());
    CHECK(direct_link_page::end_key(End::AppClosing).empty());
    CHECK(direct_link_page::network_key(Network::Back) == "direct/network_back");
    CHECK(direct_link_page::network_key(Network::NotBack) == "direct/network_lost");
    CHECK(direct_link_page::network_key(Network::WasOff).empty());
}

int main()
{
    klog::install(capture, session_log::VERBOSE);
    test_advert();
    test_page();
    test_off_by_default();
    test_parental();
    test_open_and_nobody();
    test_open_linked_left_closed();
    test_join();
    test_join_refused_and_nobody();
    test_errors_give_back();
    test_network_return();
    test_shutdown();
    test_other_addresses();
    test_journal();
    fresh();
    klog::install(nullptr, session_log::VERBOSE);
    return CHECK_DONE("direct_link assertions passed");
}
