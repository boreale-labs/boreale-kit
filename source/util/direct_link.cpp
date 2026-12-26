// direct_link — see direct_link.hpp.
//
// What the journal never holds: an address, a name (the console's or the
// other's), a network's name. It says the first 8 hex digits of the link's
// random value, so that the journals of both consoles can be read together.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/direct_link.hpp"

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <optional>

#include "core/direct_link_hw.h"
#include "core/platform.h"
#include "util/keep_awake.hpp"
#include "util/klog.hpp"

namespace direct_link
{

namespace
{

constexpr const char* MODULE = "direct_link";

constexpr uint32_t NOBODY_MS  = 120000;   // with nobody: the link closes (L-19.8-5)
constexpr uint32_t SAY_MS     = 10000;    // a line while waiting
constexpr int      JOIN_TRIES = 5;
constexpr uint32_t BACK_MS    = 30000;    // for the network to come back by itself
constexpr uint32_t BACK_ASKED = 50000;    // then once the system was asked for it

constexpr size_t  MAGIC_BYTES        = 4;
constexpr uint8_t MAGIC[MAGIC_BYTES] = { 'B', 'R', 'D', 'L' };
constexpr size_t  TOKEN_AT           = MAGIC_BYTES + 1;                  // after the schema
constexpr size_t  NAME_AT            = TOKEN_AT + advert::TOKEN + 1;     // after the name's length

struct State
{
    std::mutex lock;
    bool       allowed = false;
    Phase      phase   = Phase::Idle;
    Role       role    = Role::None;
    End        end     = End::None;
    Network    network = Network::Untouched;

    bool        was_on = false;       // on a network before the link
    bool        asked  = false;       // the system was asked to connect again
    uint32_t    since  = 0;           // Waiting: when nobody was there first
    uint32_t    said_at = 0;
    uint32_t    began_at = 0;         // the request, for the durations in the journal
    uint32_t    return_at = 0;
    int         tries = 0;
    uint8_t     token[advert::TOKEN] = {};
    std::string name, other_name;
    uint32_t    own = 0, other = 0;
    unsigned    back_ms = 0;
    std::optional<keep_awake::Guard> awake;
};

// Never freed: a static's destructor could run while a worker still steps.
State& s()
{
    static auto* state = new State();
    return *state;
}

std::string hex(const uint8_t* data, size_t size)
{
    static const char digits[] = "0123456789abcdef";
    std::string       out;
    for (size_t i = 0; i < size; i++) {
        out += digits[data[i] >> 4];
        out += digits[data[i] & 0xF];
    }
    return out;
}

bool link_local(uint32_t addr)
{
    return (addr >> 16) == 0xA9FE;   // 169.254/16
}

const char* read_word(int read)
{
    return read < 0 ? "unread" : read ? "free" : "restricted";
}

// The one way out of a link, whatever state it is in: the radio is given
// back, and the network is waited for if the console was on one.
void finish(State& st, End why)
{
    const uint32_t now = direct_link_hw_now_ms();
    const char     level = (why == End::Closed || why == End::AppClosing || why == End::Nobody) ? 'I' : (why == End::Failed || why == End::NoRadio) ? 'E' : 'W';
    direct_link_log(level, "link ended: %s (role=%s, phase=%s, after %u ms)", word(why), st.role == Role::Open ? "open" : "join", word(st.phase),
                    (unsigned)(now - st.began_at));
    direct_link_hw_give_back();
    st.awake.reset();
    st.end   = why;
    st.own   = 0;
    st.other = 0;
    st.tries = 0;
    if (st.was_on) {
        st.phase     = Phase::Returning;
        st.network   = Network::Returning;
        st.return_at = now;
        st.asked     = false;
        klog::info(MODULE, "radio given back: waiting for the network to come back");
    } else {
        st.phase   = Phase::Idle;
        st.network = Network::WasOff;
        direct_link_hw_network_done();
        klog::info(MODULE, "radio given back: the console was on no network before, nothing to wait for");
    }
}

End from_hw(int rc)
{
    return rc == DirectLinkHw_Airplane ? End::Airplane : rc == DirectLinkHw_NoService ? End::NoRadio : End::Failed;
}

End begin(Role role, const std::string& name)
{
    State&                      st = s();
    const std::lock_guard<std::mutex> guard(st.lock);
    const char*                 what = role == Role::Open ? "open" : "join";
    if (!st.allowed) {
        klog::warn(MODULE, "{} refused: the direct link is off", what);
        return End::Off;
    }
    if (st.phase != Phase::Idle) {
        klog::warn(MODULE, "{} refused: busy ({})", what, word(st.phase));
        return End::Busy;
    }

    // The parental controls first: nothing is opened where communication with
    // others is restricted, or where that cannot be told (L-19.8-4).
    int setting = -1, answer = -1;
    direct_link_hw_communication(&setting, &answer);
    klog::info(MODULE, "parental controls: communication setting={} system_answer={}", read_word(setting), read_word(answer));
    if (setting >= 0 && answer >= 0 && setting != answer) klog::warn(MODULE, "the two parental reads disagree: the stricter one decides");
    if (setting == 0 || answer == 0) {
        klog::warn(MODULE, "{} refused: the parental controls restrict communication with others. Nothing was opened.", what);
        return End::Restricted;
    }
    if (setting < 0 && answer < 0) {
        klog::warn(MODULE, "{} refused: the parental controls could not be read. Nothing was opened.", what);
        return End::Unread;
    }

    if (!platform_random(st.token, sizeof(st.token))) {
        klog::error(MODULE, "{} refused: no random value for the link", what);
        return End::Failed;
    }

    const int net = direct_link_hw_network();
    st.was_on     = net == 1;
    if (net < 0) klog::warn(MODULE, "network before: unread, so its return cannot be watched");
    else klog::info(MODULE, "network before: {}", net ? "connected" : "not connected");

    st.role       = role;
    st.phase      = Phase::Waiting;
    st.end        = End::None;
    st.name       = advert::clean(name);
    st.other_name.clear();
    st.back_ms  = 0;
    st.began_at = direct_link_hw_now_ms();
    st.awake.emplace("direct link");

    klog::info(MODULE, "{} asked: taking the radio, the console leaves its network", what);
    int rc = direct_link_hw_take();
    if (rc == DirectLinkHw_Ok) {
        if (role == Role::Open) {
            uint8_t      data[advert::BYTES];
            const size_t size = advert::write(data, st.token, st.name);
            klog::debug(MODULE, "advert: {} bytes, name of {} bytes, value {}…", size, st.name.size(), hex(st.token, 4));
            rc = direct_link_hw_open(data, size);
        } else {
            rc = direct_link_hw_search();
        }
    }
    if (rc != DirectLinkHw_Ok) {
        const End why = from_hw(rc);
        finish(st, why);
        return why;
    }
    st.since   = direct_link_hw_now_ms();
    st.said_at = st.since;
    klog::info(MODULE, "{}: waiting for the other console, up to {} s", role == Role::Open ? "network open" : "looking for a network", NOBODY_MS / 1000);
    return End::None;
}

void linked(State& st, const DirectLinkHwLink& link)
{
    const uint32_t now = direct_link_hw_now_ms();
    st.phase = Phase::Linked;
    st.own   = link.own;
    st.other = link.other;
    const bool local = link_local(link.own) && link_local(link.other);
    klog::info(MODULE, "linked: role={} channel={} consoles={} addresses in 169.254/16={} value {}… after {} ms", st.role == Role::Open ? "open" : "join",
               link.channel, link.consoles, local ? "yes" : "no", hex(st.token, 4), now - st.began_at);
    if (!local) klog::warn(MODULE, "the link's addresses are not in 169.254/16: Lantern § 19.8 expects them there");
}

// Waiting with nobody: a line now and then, and the end after 2 minutes.
bool nobody(State& st, uint32_t now)
{
    if (now - st.since >= NOBODY_MS) {
        finish(st, End::Nobody);
        return true;
    }
    if (now - st.said_at >= SAY_MS) {
        st.said_at = now;
        klog::debug(MODULE, "still waiting: {} s left", (NOBODY_MS - (now - st.since)) / 1000);
    }
    return false;
}

void step_open(State& st, uint32_t now)
{
    DirectLinkHwLink link;
    const int        rc = direct_link_hw_link(&link);
    if (rc != DirectLinkHw_Ok) return finish(st, End::Failed);
    if (!link.up) return finish(st, End::Lost);
    klog::verbose(MODULE, "open: consoles={} channel={}", link.consoles, link.channel);
    if (st.phase == Phase::Waiting) {
        if (link.consoles >= 2 && link.other != 0) return linked(st, link);
        nobody(st, now);
        return;
    }
    if (link.consoles < 2) {   // Linked, and the other console left: 2 minutes for it to come back
        klog::info(MODULE, "the other console left: waiting again, up to {} s", NOBODY_MS / 1000);
        st.phase   = Phase::Waiting;
        st.other   = 0;
        st.since   = now;
        st.said_at = now;
    }
}

void step_join(State& st, uint32_t now)
{
    if (st.phase == Phase::Linked) {
        DirectLinkHwLink link;
        const int        rc = direct_link_hw_link(&link);
        if (rc != DirectLinkHw_Ok) return finish(st, End::Failed);
        if (!link.up) return finish(st, End::Lost);
        return;
    }
    DirectLinkHwFound found[DIRECT_LINK_HW_FOUND_MAX];
    const int         count = direct_link_hw_scan(found, DIRECT_LINK_HW_FOUND_MAX);
    if (count < 0) return finish(st, End::Failed);
    int          ours = -1, valid = 0;
    advert::Said said, first;
    for (int i = 0; i < count; i++) {
        if (!advert::read(found[i].advert, found[i].advert_size, said)) continue;
        if (valid++ == 0) {
            ours  = i;
            first = said;
        }
    }
    klog::verbose(MODULE, "scan: {} seen, {} of ours", count, valid);
    if (ours < 0) {
        nobody(st, now);
        return;
    }
    if (valid > 1) klog::warn(MODULE, "{} consoles are open around: joining the first", valid);
    klog::info(MODULE, "found a console: channel={} level={} consoles={} name of {} bytes, value {}…", found[ours].channel, found[ours].level,
               found[ours].consoles, first.name.size(), hex(first.token, 4));
    st.tries++;
    if (direct_link_hw_join(ours) != DirectLinkHw_Ok) {
        klog::warn(MODULE, "join: attempt {} of {} failed", st.tries, JOIN_TRIES);
        if (st.tries >= JOIN_TRIES) return finish(st, End::Failed);
        nobody(st, now);
        return;
    }
    DirectLinkHwLink link;
    if (direct_link_hw_link(&link) != DirectLinkHw_Ok) return finish(st, End::Failed);
    if (!link.up || link.other == 0) return finish(st, End::Lost);
    std::memcpy(st.token, first.token, sizeof(st.token));   // the opener's: the same value on both screens
    st.other_name = first.name;
    klog::debug(MODULE, "joined at attempt {}", st.tries);
    linked(st, link);
}

void step_return(State& st, uint32_t now)
{
    const uint32_t waited = now - st.return_at;
    if (direct_link_hw_network() == 1) {
        st.network = Network::Back;
        st.back_ms = waited;
        st.phase   = Phase::Idle;
        klog::info(MODULE, "network back after {} ms, {}", waited, st.asked ? "once asked for" : "by itself");
        direct_link_hw_network_done();
        return;
    }
    if (!st.asked && waited >= BACK_MS) {
        st.asked = true;
        klog::warn(MODULE, "network not back by itself after {} ms: asking the system for it", waited);
        if (direct_link_hw_network_ask() != 0) klog::warn(MODULE, "the system could not be asked");
        return;
    }
    if (waited >= BACK_ASKED) {
        st.network = Network::NotBack;
        st.phase   = Phase::Idle;
        klog::error(MODULE, "network not back after {} ms: turn airplane mode on and off, or restart the console", waited);
        direct_link_hw_network_done();
        return;
    }
    klog::verbose(MODULE, "network not back yet, {} ms", waited);
}

}   // namespace

void set_allowed(bool on)
{
    State&                      st = s();
    const std::lock_guard<std::mutex> guard(st.lock);
    if (st.allowed == on) return;
    st.allowed = on;
    klog::info(MODULE, "direct link {}", on ? "allowed" : "off");
}

bool allowed()
{
    State&                      st = s();
    const std::lock_guard<std::mutex> guard(st.lock);
    return st.allowed;
}

End open(const std::string& name)
{
    return begin(Role::Open, name);
}

End join()
{
    return begin(Role::Join, std::string());
}

void step()
{
    State&                      st = s();
    const std::lock_guard<std::mutex> guard(st.lock);
    if (st.phase == Phase::Idle) return;
    const uint32_t now = direct_link_hw_now_ms();
    if (st.phase == Phase::Returning) step_return(st, now);
    else if (st.role == Role::Open) step_open(st, now);
    else step_join(st, now);
}

bool busy()
{
    State&                      st = s();
    const std::lock_guard<std::mutex> guard(st.lock);
    return st.phase != Phase::Idle;
}

void close()
{
    State&                      st = s();
    const std::lock_guard<std::mutex> guard(st.lock);
    if (st.phase != Phase::Waiting && st.phase != Phase::Linked) {
        klog::debug(MODULE, "close: no link ({})", word(st.phase));
        return;
    }
    finish(st, End::Closed);
}

void shutdown()
{
    State&                      st = s();
    const std::lock_guard<std::mutex> guard(st.lock);
    if (st.phase == Phase::Waiting || st.phase == Phase::Linked) finish(st, End::AppClosing);
    if (st.phase == Phase::Returning) {
        // The app is leaving: the system reconnects on its own once the radio is free.
        klog::info(MODULE, "app closing: not waiting for the network");
        direct_link_hw_network_done();
        st.phase = Phase::Idle;
    }
}

Status status()
{
    State&                      st = s();
    const std::lock_guard<std::mutex> guard(st.lock);
    Status out;
    out.phase      = st.phase;
    out.role       = st.role;
    out.end        = st.end;
    out.network    = st.network;
    out.other_name = st.other_name;
    out.back_ms    = st.back_ms;
    if (st.phase == Phase::Waiting || st.phase == Phase::Linked) {
        // Join knows the value once it has found the other console.
        if (st.role == Role::Open || st.phase == Phase::Linked) out.token = hex(st.token, sizeof(st.token));
        out.own        = st.own;
        out.other      = st.other;
        out.link_local = st.phase == Phase::Linked && link_local(st.own) && link_local(st.other);
        if (st.phase == Phase::Waiting) {
            const uint32_t waited = direct_link_hw_now_ms() - st.since;
            out.seconds_left      = waited >= NOBODY_MS ? 0 : (NOBODY_MS - waited + 999) / 1000;
        }
    }
    return out;
}

const char* word(End end)
{
    switch (end) {
    case End::None:       return "none";
    case End::Off:        return "off";
    case End::Busy:       return "busy";
    case End::Restricted: return "restricted";
    case End::Unread:     return "unread";
    case End::Airplane:   return "airplane";
    case End::NoRadio:    return "no radio";
    case End::Failed:     return "failed";
    case End::Nobody:     return "nobody";
    case End::Lost:       return "lost";
    case End::Closed:     return "closed";
    case End::AppClosing: return "app closing";
    }
    return "?";
}

const char* word(Phase phase)
{
    switch (phase) {
    case Phase::Idle:      return "idle";
    case Phase::Waiting:   return "waiting";
    case Phase::Linked:    return "linked";
    case Phase::Returning: return "returning";
    }
    return "?";
}

const char* word(Network network)
{
    switch (network) {
    case Network::Untouched: return "untouched";
    case Network::WasOff:    return "was off";
    case Network::Returning: return "returning";
    case Network::Back:      return "back";
    case Network::NotBack:   return "not back";
    }
    return "?";
}

// ---- what the radio says ----

namespace advert
{

std::string clean(const std::string& name)
{
    std::string out;
    size_t      i = 0;
    while (i < name.size()) {
        const unsigned char c = (unsigned char)name[i];
        // One whole UTF-8 character, or nothing of it.
        const size_t len = c < 0x80 ? 1 : (c >> 5) == 0x6 ? 2 : (c >> 4) == 0xE ? 3 : (c >> 3) == 0x1E ? 4 : 0;
        if (len == 0 || i + len > name.size()) {
            i++;
            continue;
        }
        bool whole = true;
        for (size_t k = 1; k < len; k++) whole = whole && ((unsigned char)name[i + k] >> 6) == 0x2;
        if (!whole) {
            i++;
            continue;
        }
        if (c >= 0x20 && c != 0x7F) {
            if (out.size() + len > NAME_BYTES) break;
            out.append(name, i, len);
        }
        i += len;
    }
    return out;
}

size_t write(uint8_t* out, const uint8_t token[TOKEN], const std::string& name)
{
    const std::string said = clean(name);
    std::memcpy(out, MAGIC, MAGIC_BYTES);
    out[MAGIC_BYTES] = SCHEMA;
    std::memcpy(&out[TOKEN_AT], token, TOKEN);
    out[NAME_AT - 1] = (uint8_t)said.size();
    std::memcpy(&out[NAME_AT], said.data(), said.size());
    return NAME_AT + said.size();
}

bool read(const uint8_t* data, size_t size, Said& out)
{
    if (!data || size < NAME_AT || std::memcmp(data, MAGIC, MAGIC_BYTES) != 0) return false;
    if (data[MAGIC_BYTES] != SCHEMA) return false;   // another schema: no network of ours
    const size_t len = data[NAME_AT - 1];
    if (len > NAME_BYTES || NAME_AT + len > size) return false;
    std::memcpy(out.token, &data[TOKEN_AT], TOKEN);
    out.name = clean(std::string((const char*)&data[NAME_AT], len));
    return true;
}

}   // namespace advert

}   // namespace direct_link

// The radio's side writes into the same journal (core/direct_link_hw.h).
extern "C" void direct_link_log(char level, const char* fmt, ...)
{
    const int at = level == 'E' ? session_log::ERROR : level == 'W' ? session_log::WARN : level == 'I' ? session_log::INFO
                 : level == 'D' ? session_log::DEBUG : session_log::VERBOSE;
    if (!klog::enabled(at)) return;
    char    line[200];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    klog::emit(level, "direct_link", line);
}
