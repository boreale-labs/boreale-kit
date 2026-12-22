// compat — which releases of the shared agent go with which releases of this app:
// boreale-link's agent/compat.json, read on its main branch, since it is written
// after the releases it speaks of (docs/compatibility.md there). It serves to
// choose a release and to say why another cannot be taken; what a build really
// speaks is its own manifest's to say (component::compatible), and this never
// opens what a manifest closes.
//
// Schema 1: "agents" (each release: "version", "protocols", and in "apps" the
// oldest release of each app that can take it, null when none is out) and "tried"
// (the pairs run on a console: "app", "version", "agent", "result", "date").
// Absent, damaged or of a newer schema: nothing is known, and nothing is claimed.
// Plain C++, host-tested (tests/compat).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "util/component.hpp"

namespace compat
{

constexpr int    SCHEMA = 1;
constexpr size_t MAX_SIZE = 256 * 1024;

struct Agent
{
    std::string version;      // "0.6.0"
    int         relay = 0, ipc = 0;
    std::string app;          // the oldest release of this app that can take it; "" when none is known
    bool        none = false; // said to be null: no release of this app can take it yet
};

// An agent and a release of this app, run together on a console.
struct Tried
{
    std::string app, agent, date;
    bool        works = false;
};

struct Matrix
{
    bool               read = false;   // false: nothing below means anything
    std::vector<Agent> agents;         // newest first
    std::vector<Tried> tried;          // this app's
};

// Reads the document for the app `app` ("playguard"). An entry that is malformed
// is left out; without the list of agents, or with a newer schema, false.
bool        parse(const std::string& json, const std::string& app, Matrix* out);
// What parse() reads, for the same app: what is kept from one run to the next.
std::string encode(const Matrix& m, const std::string& app);

const Agent* find(const Matrix& m, const std::string& version);

enum class Word
{
    Same,         // the same protocols; no document says more
    Untried,      // the same protocols, and nobody recorded that pair on a console
    Works,        // tried on a console
    Fails,        // the same protocols, but it was tried and does not work
    AppVersion,   // the app must be updated first, to `app` or later
    AppNotOut,    // ...to a version that is not released yet
    AppNewer,     // ...to a version nobody names
    TooOld,       // the agent is behind this app
};

struct Answer
{
    Word        word = Word::Same;
    std::string app;   // AppVersion only: "1.6.0"
};

// Whether the app can take a build that says so.
bool usable(Word word);
// Whether the build is ahead of the app, a version to go to or not.
bool ahead(Word word);
// Whether updating the app is the way to it, and can be done now.
bool app_first(Word word);

// What to say of a build with these contracts. `version`: its release's, "" for a
// build of main or of a pull request (the document speaks of releases only).
// `running`: this app's version.
Answer say(const component::Component& c, const Matrix& m, int protocol, int ipc, const std::string& version, const std::string& running);

// The newest release of the agent this app can take; nullptr when there is none.
const Agent* newest(const component::Component& c, const Matrix& m, const std::string& running);

}   // namespace compat
