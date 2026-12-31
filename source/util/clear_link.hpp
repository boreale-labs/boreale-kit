// clear_link — a server reached without encryption (plain HTTP, Lantern
// SPEC.md § 2.6): which address that is, and whether the person accepted it.
// Nothing is sent in clear to an endpoint that is not in allowed(): the SDK
// client (lantern_kit/session) and util/http both ask here first.
//
// An acceptance is for one endpoint, host and port: another address asks
// again. It is kept with the server (lantern_kit/servers, "clear_ok") or
// given for this run alone ("This time").
// Plain C++: host-tested (tests/clear_link). Any thread.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <string>
#include <vector>

namespace clear_link
{

// Whether `url` is an http:// address.
bool is_plain(const std::string& url);

// "host:port" of an http:// address, lower case, an IPv6 host in brackets, the
// port written even when it is 80: the form boreale-link's agent reads. "" for
// anything else.
std::string endpoint(const std::string& url);

// Whether the host of an http:// address is written as a number that is not of
// a local network: plain HTTP is never offered to it. A name is judged on what
// it resolves to, at each connection.
bool public_number(const std::string& url);

// The acceptances kept with the servers, replacing those of before.
void set_kept(std::vector<std::string> endpoints);
// "This time": until the app closes.
void accept_once(const std::string& url);
// Both kinds of the endpoint of `url` are taken back.
void withdraw(const std::string& url);
// Whether plain HTTP may go to `url` now: false for anything but http://.
bool allowed(const std::string& url);
// Whether it is allowed for this run only.
bool once_only(const std::string& url);

}   // namespace clear_link
