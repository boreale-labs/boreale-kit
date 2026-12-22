// privacy — a text without what names the console, its owner or their network:
// the serial number (Atmosphère names its PRODINFO backups after it), the
// console id of the remote link, an account's uid, the broker's address, the
// link of a report already sent, network addresses, e-mail addresses and
// secrets. Each one becomes a mark that says what was there ("<serial>",
// "<id>", "<broker>"), so the line still reads: a report is for diagnosis.
// The lines should be written without them in the first place; this is the net
// under that, passed by everything that leaves the console (util/outgoing).
// Plain C++ (no Aurore, no file): host-tested (tests/privacy).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <string>
#include <vector>

namespace privacy
{

// A value known at run time (the broker's address, a server's) and the mark
// written in its place, wherever it stands as a whole word, whatever its case.
// '-' and '_' are part of a word, except around an "<id>": "boreale_<id>_…".
struct Word
{
    std::string value;
    std::string mark;
};

// `text` with, in the place of each:
//   <serial>    a serial number: three capitals and eleven digits, or what
//               names a PRODINFO or BISKEYS backup
//   <id>        the console id, the device id, an account's uid, on the lines
//               that say them and in the remote link's names ("home/<id>/…"
//               after "publish", "boreale_<id>"); what follows gist.github.com/
//   <broker>    the address in the agent's lines that give it
//   <lan-ip>    a private IPv4 address; <ip> any other one, and IPv6;
//   <lan-host>  a name of the local network (.local, .lan, .internal…)
//   <mac>       a MAC address
//   <email>     an e-mail address; <login> the user:password@ of a URL
//   <secret>    a GitHub token, what follows "Bearer ", the value of a
//               "password", "token" or "secret" key, alone or as the end of
//               a longer one: "mqtt_password" (JSON, URL query)
// then the marks of `words`, the longest value first.
// The blanked serial (XAW00000000000), the BLANK_ and INVALID_ backups and the
// loopback addresses name nobody and stay, as do title ids, content ids,
// result codes and versions. A text already cleaned comes back as it is.
std::string hide(const std::string& text, std::vector<Word> words = {});

}   // namespace privacy
