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
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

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
};

struct State
{
    std::vector<Request> waiting;   // not answered yet, the oldest first
    std::vector<App>     apps;      // decided, by name
    bool                 newer = false;   // the decisions are a newer version's: read only
};

State load(const std::string& sd_root);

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
