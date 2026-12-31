// link_conf_logic — the broker's settings the Boréale homebrews share
// (sd:/config/boreale/link.conf, boreale-link's bl_link_conf): read, checked
// and written for the kit's settings screen (activity/link_conf_activity),
// no UI and no console call: host-tested (tests/link_conf_logic). A file
// written by a newer version is read and shown but never written over, and
// the keys this version does not know are kept.
//
// The password may be sealed for the console (boreale-link's
// docs/reference.md, "The sealed password"): load() opens the box, save()
// keeps it while the password does not change, judge() says whether it should
// be sealed and settle() makes the file so. A password typed again goes
// through bl_link_conf_set_password(). Never log it.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <string>

#include "bl_link_conf.h"

namespace link_conf_logic
{

// The console's key, as bl_link_conf_unlock() and bl_link_conf_seal() take it
// (util/secret_box's seal_shared / open_shared). An app that reads link.conf
// itself opens the password with it.
const BlLinkKey* key();

// <sd_root>/config/boreale/link.conf
std::string file(const std::string& sd_root);

struct Loaded
{
    BlLinkConf conf;
    bool       found = false;   // the file was there
    bool       newer = false;   // written by a newer version: shown, never written over
};
// The password is opened when this console can: bl_link_conf_password() says.
Loaded load(const std::string& sd_root);

// Writes `conf` (its unknown keys kept), the directory made when needed.
// False with `error` when it could not: a newer file, a settings text that
// does not fit, the card.
bool save(const std::string& sd_root, const BlLinkConf& conf, std::string* error);

// The shared agent, as far as sealing goes (AgentCmd_SealedLink).
enum class Agent
{
    Absent,     // not installed, not running
    Stopped,    // installed, not running: it cannot answer
    Reads,      // running, answered 1
    Older,      // running, answered 0 or does not know the question
    NoAnswer,   // running, not answering now
};
struct Readers
{
    bool  switch2;     // the console's key was never tried there
    bool  listed;      // the app is in the registry of homebrews (config/boreale/apps/)
    bool  deaf;        // one listed there, its .nro present, does not say reads_sealed
    Agent agent;
};
enum class Verdict
{
    Seal,    // every reader can open a box
    Keep,    // not known: the file stays as it is
    Clear,   // a reader cannot: the password back in clear
};
Verdict judge(const Readers& readers);

enum class Settled
{
    Nothing,   // as it should be already, or nothing this console can do
    Sealed,
    Cleared,
    Failed,    // `error` says
};
// link.conf made to follow `verdict`. A box this console cannot open and a
// newer file are never touched.
Settled settle(const std::string& sd_root, Verdict verdict, std::string* error);

// What a value the user typed is worth: "" when it can be kept, else the
// catalog key under "link/invalid/" that says why.
std::string check_host(const std::string& host);
std::string check_port(const std::string& text, int* port);

// Sets the port; moving it to the MQTT TLS port (8883) turns TLS on, as the
// consoles' broker screens always did. Any other port leaves TLS as it is.
void apply_port(BlLinkConf& conf, int port);
std::string check_prefix(const std::string& prefix);   // a topic prefix: no wildcard, no space
std::string check_name(const std::string& name);       // the console's name: may be empty (its own)

// The one line a cell that opens the screen shows: a catalog key under
// "kit/" and its argument ({2}), so the caller says it in its own words.
struct Summary
{
    std::string key;   // "link/summary/" + "off", "not_set", "password" (to type again) or "on"
    std::string arg;   // "host:port" for "on"
    bool        clear = false;   // "on" without TLS: said beside it, in amber
};
Summary summarize(const BlLinkConf& conf);

}   // namespace link_conf_logic
