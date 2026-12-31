// linked_apps_logic — which homebrews of other authors may use the console's
// link (bl:link): the parent's decisions in config/boreale/relay-grants.json,
// written here, and the apps waiting in relay-requests.json, written by the
// shared agent alone (boreale-link's source/bl_grants.h and
// docs/reference.md, "Who may relay"). No UI, no console call: host-tested
// (tests/linked_apps_logic).
//
// A withdrawal keeps the entry (`allowed: false`): removing it would leave
// what the app published on the broker. Unknown keys are kept, a file of a
// newer schema is never written over, and nothing is written that the agent
// could not read whole (its size and tables are bounded).
//
// An identity is no proof: every .nro is "hbl".
//
// What an app did comes from the agent too, and is only read: its activity
// (relay-activity.json) and its lines in the agent's journal (agent.log,
// util/log_tail and action/log_logic).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace linked_apps_logic
{

struct Request
{
    std::string module;       // "asktime": the level of its topics
    std::string name;         // what it calls itself, cleaned; else the module
    std::string version;      // "" unknown
    std::string identity;     // "hbl", "unknown" or 16 hex digits
    int64_t     first = 0;    // epoch seconds, 0 unknown
    bool        again = false;   // allowed already, under another identity
};

struct App
{
    std::string module;
    std::string name;
    bool        allowed = false;
    bool        publish = false;
    bool        orders  = false;
    // What the agent recorded (State::recorded): when it last spoke to the
    // agent, and was last refused. 0: it did, the clock was not known.
    bool        has_last    = false;
    bool        has_refused = false;
    int64_t     last        = 0;
    int64_t     refused     = 0;
};

// One line of the agent's journal about one app (boreale-link's
// docs/reference.md, "Who may relay").
struct JournalEntry
{
    enum class Kind
    {
        Opened,           // `version`
        Refused,          // `reason`
        Published,        // `topic`, `content`, `waiting`
        PublishRefused,   // `reason`, `topic`
        OrderReceived,    // `topic`, `content`
        OrderDropped,     // `reason`, `topic`, `content`
        OrderTaken,       // `topic`
        Rights,           // `publish`, `orders`, `unsent`, `untaken`
        BackupHeld,
        BackupReleased,
        BackupRefused,    // the request to hold or release it
        ShutdownRefused,
        Closed,           // `published`, `taken`, `unsent`, `untaken`
        Ended,            // closed by the agent: `reason`, and as Closed
        Emptied,          // what it left on the broker was erased
        Other,            // a line this build does not know: `content`
    };
    Kind        kind = Kind::Other;
    std::string time;      // "HH:MM", "" not known: the journal keeps no date
    std::string version;   // "" not said
    std::string reason;    // the agent's words: "pending", "queue-full"...
    std::string topic;     // under the app's own
    std::string content;   // as the agent wrote it: cut, or why it is not there
    bool        waiting = false;   // published while offline
    bool        publish = false;
    bool        orders  = false;
    unsigned    published = 0;
    unsigned    taken     = 0;
    unsigned    unsent    = 0;
    unsigned    untaken   = 0;
    unsigned    repeats   = 0;   // said this many times more before this line
};

struct State
{
    std::vector<Request> waiting;   // not answered yet, the oldest first
    std::vector<App>     apps;      // decided, by name
    bool                 newer = false;   // the decisions are a newer version's: read only
    // The agent records the activity (a file of a schema this build reads);
    // without it, an app's silence means nothing.
    bool                 recorded = false;
    int64_t              since = 0;   // recording since then, 0 not known
};

State load(const std::string& sd_root);

// The last `max` things the journal says of `module`, the newest first. Reads
// no more than the end of agent.log and of the file before it.
std::vector<JournalEntry> journal(const std::string& sd_root, const std::string& module, size_t max = 30);

enum class Saved
{
    Ok,
    Newer,   // written by a newer version
    Full,    // the agent reads no more apps
    Gone,    // no decision for that app any more
    Card,    // `why` says
};
// The request's identity is added to the app's; `now` dates the agreement.
Saved allow(const std::string& sd_root, const Request& request, bool publish, bool orders, int64_t now, std::string* why);
// "No" to a request of an app not allowed yet.
Saved refuse(const std::string& sd_root, const Request& request, std::string* why);
// Withdrawn (false) or given again (true): the entry stays.
Saved set_allowed(const std::string& sd_root, const std::string& module, bool allowed, std::string* why);
Saved set_rights(const std::string& sd_root, const std::string& module, bool publish, bool orders, std::string* why);

}   // namespace linked_apps_logic
