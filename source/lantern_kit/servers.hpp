// servers — the Lantern servers the user set up, every Boréale app's of this
// console (lantern_kit/shared_servers), in
// sd:/config/boreale/servers.json (written whole, atomically): apart from
// config.json, which "Send a report online" sends. A server is its name,
// its addresses and its `uid`, learned when it paired; the token, the device
// key and the pinned server key are in lantern.json (lantern_kit/credential_store),
// by that uid. The order of the list is the user's (move_server).
//
// to_json / from_json are plain C++ for the host tests; a file that cannot
// be read keeps nothing of it (the next save writes what the app has).
// A file of another schema is read as none and never written over; the
// keys a server has that this build does not know are written back.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <string>
#include <vector>

#include "lantern_kit/server.hpp"

namespace lantern_kit
{

struct Server
{
    std::string id;     // 16 hex digits, made once
    std::string name;
    // One at least, https:// each. A server without encryption (§ 2.6, util/clear_link) has one
    // http:// address and no other.
    std::string lan_url, wan_url;
    Connection  connection = Connection::Auto;
    std::string uid;    // the server's own (its handshake); "" until it paired
    std::string kept;   // keys this build does not know, as JSON, written back
    // The rights this console asked for when it signed in; empty: it signed in
    // before they were kept here. One asked for and not given was refused.
    std::vector<std::string> asked = {};
    // "Also download elsewhere": off, this server is kept apart, neither helped
    // by another one nor helping one (may_help). Written only when off.
    bool elsewhere = true;
    // The uid of the server that named this one, for one added from there
    // (lantern_kit/companions): whom it names in turn is not offered. "" else.
    std::string named_by = {};
    // The endpoint ("host:port") the person accepted to reach in plain HTTP, "" else. Written only when set.
    std::string clear_ok = {};
};

// Its http:// address, "" for a server reached with TLS.
const std::string& plain_url(const Server& s);

constexpr size_t MAX_SERVERS = 16;
// servers.json's format: one more when a key changes meaning.
constexpr int SERVERS_SCHEMA = 2;

// `previous`: the file's text before, whose other keys are written back.
std::string         servers_to_json(const std::vector<Server>& servers, const std::string& previous = "");
std::vector<Server> servers_from_json(const std::string& text);
// Whether servers.json's text is of a schema this build neither reads nor
// writes over: a newer one, or the first one (Pulka's own, from before
// Lantern, which Pulka carries over itself before it reads this file).
bool                servers_foreign(const std::string& text);

std::string         servers_file();
std::vector<Server> load_servers();
bool                save_servers(const std::vector<Server>& servers, std::string* why);

// What the servers' own lists call this console ("device" in servers.json):
// the name the user gave it on the sign-in screen, else "Boréale K7QM", made
// once. Here and not in config.json, which a report sends.
std::string load_device_name();
bool        save_device_name(const std::string& name, std::string* why);

// A new server's id: 16 random hex digits.
std::string new_server_id();

// The server of this id in `servers`, nullptr when there is none.
const Server* find_server(const std::vector<Server>& servers, const std::string& id);

// The server of this id moved to the place `to` (0: first; past the end: last),
// the others keeping their order. False when nothing moved. The order says whose
// words and pictures a game of several servers shows, never where it is downloaded.
bool move_server(std::vector<Server>& servers, const std::string& id, size_t to);

// Whether a download from one of these servers may go on, or be shared, with
// the other: two servers signed in to, neither kept apart. The same one added
// twice (one uid) counts for one.
bool may_help(const Server& a, const Server& b);

// The person's "Always" for the http:// address of this server, saved; false
// when it could not be. withdraw_clear() takes it back, "This time" included.
bool keep_clear(const std::string& id);
bool withdraw_clear(const std::string& id);

// What is wrong with a server as set up, for the editor: "" when nothing.
// Each address https://, one at least; or one http:// address alone, of a local
// network (a name is judged on what it resolves to).
std::string check_server(const Server& s);

}   // namespace lantern_kit
