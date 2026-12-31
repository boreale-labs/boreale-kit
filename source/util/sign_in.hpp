// sign_in — signing this console in to a server as on a web site, without a
// password typed on it: the server gives a code, the person approves it on a
// phone (a QR code) or gives an invitation's code, and the app asks until it
// is settled. This is the part without a screen: what a server answers, the
// states the shared screen shows (activity/sign_in_activity) and the wait
// between two questions. It knows no protocol: the app gives what starts an
// attempt and what asks about it (a Lantern pairing, GitHub's device flow…).
//
// Plain C++ for the host tests (tests/sign_in).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>

#include "util/services.hpp"
#include "util/sharing.hpp"

namespace sign_in
{

// What starting an attempt, or asking about it, gave.
enum class Outcome
{
    PENDING,       // not settled yet: the code is to be shown, or asked about again
    SLOW_DOWN,     // asked too often: Reply::wait seconds, or 5 s more than before
    APPROVED,      // accepted: the app holds the access, not kept yet (Started::keep)
    DENIED,        // the person said no
    EXPIRED,       // the code is too old
    GONE,          // the server knows the code no longer, without saying why (Lantern's 410):
                   // a refusal before the code's end, else its expiry
    UNREACHABLE,   // no answer: tried again a few times while a code is waiting
    MAINTENANCE,   // the server is in one: waited for while a code is
    INSECURE,      // no TLS (http://), or a connection that cannot be trusted at all
    INSECURE_PAGE, // the server answers over https, but the page it gives to approve on is not https
    KEY_CHANGED,   // the server's key is not the one kept for it
    AGREEMENT,     // the server requires choices before any code: Started::terms, nothing was sent
    OUTDATED,      // it requires one this app does not know: no code, the app is to be updated
    FAILED,        // anything else (Reply::detail says what)
};

struct Reply
{
    Outcome     outcome = Outcome::FAILED;
    std::string detail{};         // the reason, for UNREACHABLE and FAILED: shown small, never a secret
    int         wait = 0;       // seconds before the next question, 0: as before
    std::string known_key{};      // KEY_CHANGED: the short fingerprint kept…
    std::string seen_key{};       // …and the one seen now
    // PENDING: someone gave the code on the server's side, it is to be approved there.
    bool        seen = false;
    // PENDING: the seconds the server leaves the code; -1 when it does not say.
    int         left = -1;
};

// What to show while the person approves elsewhere.
// The detail of a server that takes no plain HTTP from here (403 https_required).
constexpr const char* HTTPS_REQUIRED = "https_required";

struct Offer
{
    std::string code{};          // "KQ4M-7TXD"
    std::string address{};       // "https://shelf.example.org/pair", to type
    std::string qr{};            // the same with the code in it; empty: `address`
    std::string fingerprint{};   // "3F9A 1C07 B2E4 55D0", to compare; empty: nothing to compare
    int         interval = 5;  // seconds between two questions
    int         expires_in = 600;
    int         left = 0;      // of a code resumed: the seconds it still has; 0: all of expires_in
    // Plain HTTP (§ 2.6): the addresses may be http://, and `fingerprint` is this console's own key, to
    // compare with the one the server shows.
    bool        plain = false;
};

// Writes the access an attempt was given to the SD card; false, with why.
using Keep = std::function<bool(std::string* why)>;

// An attempt just started. `ask` and `keep` belong to this attempt alone (they
// capture what it needs): one given up may still be asking while the next one
// starts, on another thread.
struct Started
{
    Reply                  reply;   // PENDING: the rest is set
    Offer                  offer;
    std::function<Reply()> ask;     // blocking
    Keep                   keep;    // once approved, on the UI thread, and only if the
                                    // screen is still there: `ask` itself keeps nothing
    // AGREEMENT: what the server asks for, to be shown before a code. Its `ask`
    // holds the lines, `required`, `proposed` and `unread` how each starts.
    std::optional<sharing::State> terms{};
    // AGREEMENT: the services it requires, or those beside (§ 5.12); empty when
    // none is required.
    services::Ask services{};
};

struct Request
{
    std::string device{};       // what the server's list calls this console
    std::string invitation{};   // "MZ7Q-4KHP-XW2N-8TRD", or empty. A secret: never logged
    // What the person accepted on the screen of Started::terms; nothing before
    // they answered. Only what the server requires is sent with the request.
    std::optional<sharing::Items> agreed{};
    // With it, the services accepted on that screen.
    std::optional<services::Set> services{};
};

enum class Phase
{
    CONNECTING,
    CHECKING_INVITATION,
    WAITING,
    APPROVED,
    DENIED,
    EXPIRED,
    INVITATION_REFUSED,
    UNREACHABLE,
    MAINTENANCE,
    INSECURE,
    INSECURE_PAGE,
    KEY_CHANGED,
    AGREEMENT,    // the server's terms are to be answered first (State::terms)
    NOT_AGREED,   // the person refused them: nothing was sent (set by the screen)
    OUTDATED,
    FAILED,
};
const char* name(Phase phase);   // for the journal
// Nothing more will happen without the person.
bool settled(Phase phase);

struct State
{
    Phase       phase = Phase::CONNECTING;
    Offer       offer;             // from WAITING on
    int64_t     deadline = 0;      // WAITING: when the code ends, by Clock::now
    bool        retrying = false;  // WAITING: the last question got no answer
    bool        seen = false;      // WAITING: the code was given on the server's side
    bool        counted = false;   // WAITING: the server itself says the time left
    std::optional<sharing::State> terms{};   // AGREEMENT
    services::Ask                 services{};   // AGREEMENT
    std::string detail{}, known_key{}, seen_key{};
    Keep        keep{};            // APPROVED: the attempt's
};

struct Clock
{
    std::function<int64_t()>        now;     // seconds, never going back
    std::function<bool(int seconds)> sleep;  // false: given up (the screen closed)
};

// One attempt from start to end, on the thread that calls it. `publish` gets
// each new state. Returns the last one; when it was given up, the one it was
// at.
State run(const std::function<Started(const Request&)>& start, const Request& request, const Clock& clock,
          const std::function<void(const State&)>& publish);

// The attempt under way of each server is kept while its code lives: a screen
// closed and opened again shows the same code, and no other request waits on the
// server's side (the protocol has no way to withdraw one). `start` is called
// when there is nothing to take up: no code kept under `key`, one that ran out or
// was settled, another `mark` (the server's addresses, its identity) or another
// console's name. An invitation always goes through `start`, and leaves the code
// kept as it was. Thread safe; `now` as Clock::now.
std::function<Started(const Request&)> resumable(std::string key, std::string mark, std::function<Started(const Request&)> start,
                                                 std::function<int64_t()> now);
// Whether a code is kept under `key` that resumable() may still take up.
bool keeps_code(const std::string& key, const std::string& mark, int64_t now);
void forget_code(const std::string& key);

// Seconds between two questions while the server is in maintenance.
constexpr int MAINTENANCE_EVERY = 30;
// Questions without an answer, one after the other, before giving up.
constexpr int MAX_SILENT = 3;

// A server's offer made safe to show: clean texts of a sane length, times in
// bounds. False when it cannot be shown (no code, no https:// address).
bool sanitize(Offer* offer);

// An invitation's code as typed ("mz7q 4khp-xw2n 8trd") to its written form
// ("MZ7Q-4KHP-XW2N-8TRD"): case, spaces and dashes do not count. Empty when it
// is none: 16 to 32 symbols of 23456789ABCDEFGHJKLMNPQRSTUVWXYZ.
std::string invitation_code(const std::string& typed);
// The longest one typed with its dashes.
constexpr int INVITATION_MAX_TYPED = 39;

// A console's name as typed, on one line, without the spaces around it; empty
// when nothing is left.
constexpr int DEVICE_MAX = 32;
std::string device_name(const std::string& typed);

// The time left as a clock shows it, "9:05"; "0:00" once past.
std::string clock_left(int64_t deadline, int64_t now);
// The part of the code's life that is left, 1 to 0, for a ring that empties.
float share_left(int64_t deadline, int64_t now, int expires_in);

}   // namespace sign_in
