// server_space — what the shared screens show of a server a person signed in
// to: who it is (activity/server_info_activity), their account there
// (activity/server_account_activity) and their messages with the people who run it
// (activity/server_messages_activity). This is the part without a screen: the
// data, plain structures the app fills from its protocol, and what makes them
// safe to show. Everything here comes from someone else's server: the texts
// are cleaned and cut to a sane length, the lists are bounded, an address is
// https:// or dropped, and a logo is checked before anything decodes it.
//
// Plain C++ for the host tests (tests/server_space).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "util/rich_message.hpp"
#include "util/suspension.hpp"

namespace server_space
{

// ------------------------------------------------------------- the server
struct Server
{
    std::string name{};          // "Living room shelf"; empty: its address
    std::string address{};       // "shelf.example.org"
    std::string provider{};      // who runs it, when it says
    std::string text{};          // a line or two about it
    std::string software{};      // "ExampleShelf 2.7.0"
    std::string website{};       // https://, only ever shown as a QR code
    std::string account_url{};   // the same: where the account is managed
    std::string key{};           // the short fingerprint of its key: "3F9A 1C07 B2E4 55D0"
    bool        key_checked = false;   // the app compared that key with the one it keeps
    // The logo's file as downloaded (PNG or JPEG), its digest already checked
    // by the app; empty: the name's first letter.
    std::vector<uint8_t> logo{};
};
void sanitize(Server* server);

// Whether these bytes may be handed to the image decoder: a square PNG or
// JPEG of LOGO_MIN to LOGO_MAX px, LOGO_BYTES at most, not animated, that does
// not unpack to more than its size says, nor has more scans than a real
// picture. `why` names what is wrong, for the journal.
constexpr size_t LOGO_BYTES = 256 * 1024;
constexpr int    LOGO_MIN = 64;
constexpr int    LOGO_MAX = 512;
bool logo_ok(std::span<const uint8_t> file, std::string* why = nullptr);
// The same for a message's image: of any shape, within rich_message's bounds.
bool image_ok(std::span<const uint8_t> file, std::string* why = nullptr);

// ------------------------------------------------------------- an answer
enum class Got
{
    OK,
    UNREACHABLE,   // no answer
    MAINTENANCE,   // the server is in one: nothing is wrong, it comes back by itself (`detail`: until when, in its words)
    SIGNED_OUT,    // the server no longer knows this console's access (a 401)
    NOT_ALLOWED,   // the access lacks this right: signing in again asks for it
    NOT_OFFERED,   // the server has no such thing, or no more (a 404): nothing to ask for
    TERMS_HELD,    // it waits for the person's agreement to what it requires (SPEC.md § 5.10): the screen of it, not an error
    TERMS_REFUSED, // that was refused, or taken back: the server is not called until the person agrees
    SUSPENDED,     // the person who runs the server suspended this console's access: signing in again changes nothing
    FAILED,        // anything else (`detail` says what)
};
const char* name(Got got);   // for the journal
// Whether the same thing asked again later may be answered: what is known stays meanwhile.
constexpr bool may_pass(Got got) { return got == Got::UNREACHABLE || got == Got::MAINTENANCE || got == Got::FAILED; }
// Whether it is the agreement that is missing: the screen of what the server requires leads out of it.
constexpr bool owes(Got got) { return got == Got::TERMS_HELD || got == Got::TERMS_REFUSED; }
// Shows what the server requires (sharing_flow::agreement_of); `done` on the UI
// thread once the person answered, or at once when there is nothing to ask.
using Agreement = std::function<void(std::function<void()> done)>;
// What a call that answers only yes or no, with why, says in `why` for a server that waits for the agreement.
inline constexpr const char* WHY_TERMS = "agreement: the server requires more than was agreed to";
// Whether a screen leads to the agreement by itself: once, then only after an
// answer that waited for none, so that going back never brings it up again.
struct Lead
{
    bool led = false;
    bool open(bool owed)
    {
        if (!owed) return led = false;
        const bool first = !led;
        led = true;
        return first;
    }
};

// ------------------------------------------------------------ the account
struct Device
{
    std::string name{};       // "Living room"
    std::string app{};        // the app it signed in with, as it said
    int64_t     used = 0;     // when it was last used (POSIX), 0: not known
    bool        current = false;   // this console
};

struct Activity
{
    enum class Kind
    {
        SIGNED_IN,
        SIGNED_OUT,
        DOWNLOAD,
        SAVE,
        REQUEST,
    };
    Kind        kind = Kind::DOWNLOAD;
    std::string subject{};   // the game's or the device's name; may be empty
    int64_t     when = 0;
};

struct Account
{
    std::string name{};
    int64_t     since = 0;        // when it was made, 0: not known
    int         max_age = 0;      // the highest age rating it may see, 0: no limit
    int         unread = 0;       // messages
    int         saves = -1;       // how many the server keeps, -1: not said
    int         requests = -1;    // the same for the games asked for
    // Absent: the server did not say (the access lacks the right, or it does
    // not offer it), which is not the same as none.
    std::optional<std::vector<Device>>   devices{};
    std::optional<std::vector<Activity>> activity{};
    int  activity_days = 0;      // how long the server keeps it, 0: not said
    bool limited = false;        // signing in again would show more
    // The rights this console's access lacks, by their protocol names, which
    // the screen words; empty: not told (`limited` alone is said).
    std::vector<std::string> missing{};
};
struct AccountReply
{
    Got         got = Got::FAILED;
    std::string detail{};
    Account     account{};
    suspension::Notice suspension{};   // with SUSPENDED
};
constexpr size_t MAX_DEVICES = 64;
constexpr size_t MAX_ACTIVITY = 60;
// Texts cleaned; this console first, then the devices and the activity by the
// newest; what is past the limits left out.
void sanitize(Account* account);
// The rights the screen has words for, of `missing`, once each, as the key of
// their text ("account/right_<key>"): sync.read and sync.write are one.
std::vector<std::string> right_keys(const std::vector<std::string>& missing);

// ------------------------------------------------------------ the messages
struct Message
{
    std::string id{};
    bool        mine = false;       // written by the person, else by the server's side
    bool        everyone = false;   // an announcement
    bool        important = false;
    bool        unread = false;
    std::string author{};           // who, on the server's side; may be empty
    std::string device{};           // mine: the console it was sent from; may be empty
    std::string about{};            // the game it speaks of, by its name; may be empty
    std::string body{};             // plain text: nothing in it is ever a link or a mark-up
    int64_t     when = 0;
    // What it holds beyond that text, from the server's side only.
    rich_message::Parts parts{};
    bool operator==(const Message&) const = default;
};
struct Conversation
{
    std::vector<Message> messages{};
    bool   more = false;           // older ones can be asked for
    bool   can_write = true;       // false: announcements only
    size_t max_bytes = 2048;       // of a message written here
    bool operator==(const Conversation&) const = default;
};
struct ConversationReply
{
    Got          got = Got::FAILED;
    std::string  detail{};
    Conversation conversation{};
    suspension::Notice suspension{};   // with SUSPENDED
};
constexpr size_t MAX_MESSAGES = 500;
constexpr size_t MAX_BODY = 4096;
// Texts cleaned; the messages without an id or a text, and the doubles, left
// out; the oldest first.
void sanitize(Conversation* conversation);
// `older` (an answer, not sanitized) put before `now`'s.
void prepend(Conversation* now, Conversation older);
// `fresh`, the newest ones read again (sanitized), in place of `now`'s: the
// older ones asked for before stay when the two lists meet.
void renew(Conversation* now, Conversation fresh);
// Adds `message`, or puts it in place of the one with its id.
void add(Conversation* now, Message message);
int  unread(const Conversation& conversation);

// A message being sent. The same `key` when the same text is tried again: a
// server that had taken it already gives it back instead of making a second.
struct Draft
{
    std::string text{};
    std::string key{};   // 32 hex digits, random
};
enum class Sent
{
    OK,
    TOO_LONG,
    TOO_MANY,      // too many messages in a while: `wait` seconds, 0: not said
    UNREACHABLE,
    MAINTENANCE,   // not sent, to try again once it is over
    SIGNED_OUT,
    NOT_ALLOWED,
    NOT_OFFERED,   // the server takes no message any more
    TERMS,         // not sent: it waits for the person's agreement
    SUSPENDED,     // not sent: the access is suspended
    FAILED,
};
const char* name(Sent sent);
struct SendReply
{
    Sent        sent = Sent::FAILED;
    std::string detail{};
    int         wait = 0;
    Message     message{};   // OK: as the server keeps it
};
// A text as typed made ready to send: cleaned, without the spaces around it.
std::string outgoing(const std::string& typed);

// The start of a long message, `lines` lines and `bytes` bytes at most;
// `cut`: there is more.
std::string preview(const std::string& body, int lines, size_t bytes, bool* cut);

// ---------------------------------------------------------------- the time
// How to say `when`, from now and the starts of today and of yesterday on the
// console's clock.
struct When
{
    enum class Kind
    {
        UNKNOWN,
        NOW,         // less than a minute ago (or ahead: clocks differ)
        MINUTES,     // `n` minutes ago
        HOURS,       // `n` hours ago, today
        YESTERDAY,
        DATE,
    };
    Kind kind = Kind::UNKNOWN;
    int  n = 0;
};
When when(int64_t posix, int64_t now, int64_t today, int64_t yesterday);

// The first letter of `name`, a capital when it is of the ASCII ones ("?" for
// none): what stands for a server without a picture, or for a person.
std::string initial(const std::string& name);

}   // namespace server_space
