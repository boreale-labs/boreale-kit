// app_backup — an app's own backups on a server, encrypted on this console
// (what the app holds of its user: a history, settings), as the shared screen
// shows them (activity/app_backups_activity). This is the part without a
// screen: plain structures that lantern_kit/app_backups fills, made safe to
// show, since a device's name comes from someone else's server.
//
// Plain C++ for the host tests (tests/app_backup).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "util/server_space.hpp"

namespace app_backup
{

// Whether the server takes this app's backups from this console.
enum class Offer
{
    NONE,         // it has no such thing, or its owner has not turned it on for this account
    OPEN,
    CLOSED,       // no new ones: those it has can be restored and erased
    PAIR_AGAIN,   // the account has the right, this console signed in before it was asked for
    OLD_ACCESS,   // this console's access is too old to tell: signing in again would
};
const char* name(Offer offer);   // for the journal
// Whether an app names these backups in its menus at all: never on a server
// that does not offer them, nor on one that only might.
bool shown(Offer offer);

struct Entry
{
    std::string id{};
    int64_t     created = 0;         // when the server received it, by its clock (POSIX)
    uint64_t    size = 0;            // encrypted
    std::string device{};            // the console's name then; may be empty
    std::string device_id{};
    std::string key_id{};            // which recovery phrase opens it
    bool        here = false;        // sent by this console
    bool        readable = false;    // this console holds its key
};

// The key of the backups on this console.
enum class Key
{
    NONE,
    UNCHECKED,   // made here, its phrase not checked with the person yet
    READY,
    UNREADABLE,  // the SD card's was sealed by another console: the phrase gives it back
    NEWER,       // the file is a newer app's: left alone
};
const char* name(Key key);

// A kind of data a backup holds, as the app declares it (SPEC.md § 9.5).
struct Part
{
    std::string id{};     // "activity": `[a-z][a-z0-9_]{0,31}`, never changed, never the name of a game or a person
    std::string name{};   // in the person's language, for the middle of a sentence: "play history"
    std::string icon{};   // of its line on the screen, "" for none
};
// The ids of `parts` the person has not left out; all of them when that would be none.
std::vector<std::string> chosen(const std::vector<Part>& parts, const std::vector<std::string>& left_out);
// Their names, `between` them.
std::string names_of(const std::vector<Part>& parts, const std::vector<std::string>& ids, const std::string& between);
// `name` with a capital first letter, to stand on a line of its own ("état" -> "État"): the
// Latin and Cyrillic letters of the kit's languages, anything else as it is.
std::string label_of(std::string name);

// The ids of the parts a file of a backup belongs to, as the app says; none:
// it goes with every restore.
using PartsOf = std::function<std::vector<std::string>(const std::string& file)>;
struct File
{
    std::string name{};
    uint64_t    size = 0;   // in clear
};
// A part a backup holds, and how much of it.
struct Held
{
    std::string id{};
    uint64_t    bytes = 0;
};
// Those of `parts` that `files` hold, in the order of `parts`. A file of two
// parts counts in both.
std::vector<Held> held(const std::vector<Part>& parts, const std::vector<File>& files, const PartsOf& parts_of);
// The names to take of `files` when the parts `left_out` are not wanted: all
// but those whose every part is left out.
std::set<std::string> wanted(const std::vector<File>& files, const PartsOf& parts_of, const std::vector<std::string>& left_out);

// How the server asks to be told what a backup holds, each stricter than the one before.
enum class Asks
{
    NONE,       // it takes none of it
    OPTIONAL,   // offered, nothing ticked
    PROPOSED,   // ticked, saying that the server proposes it
    REQUIRED,   // without it, no new backup
};
const char* name(Asks asks);   // for the journal and backups.json; "" for NONE
Asks        asks_of(const std::string& name);

// What stands between the person and the next backup.
enum class Question
{
    NONE,      // send it
    ASK,       // the server asks more than when they answered: ask before sending
    REFUSED,   // they will not say, or the app cannot: nothing new goes there
};
// `answered`: what the server asked when they answered, NONE: never. `can_say`: the app declares its parts.
Question question_of(Asks asks, Asks answered, bool tell, bool can_say);

struct State
{
    server_space::Got  got = server_space::Got::FAILED;
    std::string        detail{};
    suspension::Notice suspension{};   // with SUSPENDED
    Offer              offer = Offer::NONE;
    Key                key = Key::NONE;
    bool               agreed = false;    // the person said yes to this server
    int64_t            last = 0;          // the last one sent from here, 0: none
    std::vector<Entry> entries{};
    bool               more = false;      // past MAX_ENTRIES
    uint64_t           max_size = 0;      // the server's limits, 0: not said
    uint64_t           kept = 0;          // per console
    int64_t            waiting = 0;       // when the backup the agent is to send was made, 0: none
    Asks               asks = Asks::NONE;       // only where a new backup is taken
    bool               required = false;         // the server requires this service (SPEC.md § 5.12)
    Asks               answered = Asks::NONE;   // what it asked when the person answered, NONE: never
    bool               tell = false;            // their answer
    std::vector<std::string> left_out{};        // the parts their backups do not hold
};

// What the outbox says at a start or when the screen opens (lantern_kit/outbox_box).
struct Waiting
{
    enum class How
    {
        NONE,
        WAITING,   // the agent is to send it
        SENT,      // the agent did
        FAILED,    // it gave up: `reason`
    };
    enum class Reason
    {
        EXPIRED,
        TERMS,
        SIGNED_OUT,
        CLOSED,
        TOO_LARGE,
        FULL,
        OTHER_SERVER,
        REFUSED,
    };
    How         how    = How::NONE;
    Reason      reason = Reason::REFUSED;
    int64_t     at     = 0;   // WAITING: when it was made; SENT: when it went
    std::string server{};     // its uid
    std::string print{};      // WAITING: what it holds, as the app said
};
constexpr size_t MAX_ENTRIES = 200;
// Texts cleaned; this console's first, then by console; the newest first in
// each.
void sanitize(State* state);

// Before the first backup: what to ask the person for.
enum class First
{
    NOTHING,   // a checked key is here
    PHRASE,    // the server has backups under a key this console does not hold: the phrase, or "I lost it"
    NEW_KEY,   // nothing to give back: make one
    CHECK,     // one was made and its phrase never checked
    STOP,      // the key's file is a newer app's
};
First first_step(const State& state);

// What the screen's last line ends.
enum class End
{
    NOTHING,
    STOP,    // this console sends some: stop, and maybe erase
    ERASE,   // nothing is sent from here any more, the server still has some
};
End end_of(const State& state);

enum class Sent
{
    OK,
    UNREACHABLE,   // try again: the same bytes are sent
    MAINTENANCE,   // the same, once the server's is over
    TOO_LARGE,
    FULL,          // the account's room on the server is used up
    CLOSED,
    SIGNED_OUT,
    NOT_ALLOWED,
    TERMS,       // the server waits for the person's agreement
    SUSPENDED,   // the access is suspended on the server
    FAILED,
    NOT_MADE,         // a part of the app's data could not be read
    PARTS_ASK,        // the person is to answer whether the server is told what it holds
    PARTS_REQUIRED,   // the server keeps none that does not say what it holds, and this one would not
};
const char* name(Sent sent);

enum class Opened
{
    OK,
    UNREACHABLE,
    MAINTENANCE,
    OTHER_KEY,   // another recovery phrase's
    DAMAGED,     // it does not open whole: nothing of it is used
    GONE,        // erased meanwhile
    SIGNED_OUT,
    TERMS,       // the server waits for the person's agreement
    SUSPENDED,   // the access is suspended on the server
    FAILED,
};
const char* name(Opened opened);

// One thing a backup holds, as the app names it.
struct Item
{
    std::string name{};
    uint64_t    size = 0;   // in clear
};

enum class Step
{
    PREPARE,   // gathered, and the server reached
    ENCRYPT,
    SEND,
    CONFIRM,   // all sent, the server has not answered yet
};

struct Progress
{
    Step              step = Step::PREPARE;
    uint64_t          done = 0;    // bytes sent, or encrypted while ENCRYPT
    uint64_t          total = 0;   // the encrypted backup's, 0: not known yet
    std::vector<Item> items{};
    bool              handed = false;   // the agent finishes it if the app is closed
};

// What the reads of an encrypted backup say of its sending: it is read whole
// once for its digest, then again as it goes out.
class Meter
{
  public:
    void read(Progress* progress, uint64_t offset, uint64_t size, uint64_t total);

  private:
    bool digested_ = false;
};

// A backup on its way, known to every screen until this goes: one at a time
// for a `key` (the server and the app). Any thread.
class Underway
{
  public:
    static std::optional<Underway> begin(const std::string& key);   // nothing: one is
    Underway(Underway&& other) noexcept;
    Underway& operator=(Underway&&) = delete;
    ~Underway();

    void content(std::vector<Item> items);
    void set(const Progress& progress);   // its items are left alone

  private:
    explicit Underway(std::string key) : key_(std::move(key)) {}
    std::string key_;   // "" once moved from
};
std::optional<Progress> underway(const std::string& key);

// Whether one is due without being asked for: a day after the last, and only
// when what it would hold changed.
bool due(int64_t last, const std::string& last_print, int64_t now, const std::string& print);

}   // namespace app_backup
