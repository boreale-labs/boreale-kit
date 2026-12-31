// clear_warning — the one warning before anything is sent without encryption,
// for a Lantern server reached in plain HTTP and for an MQTT broker without
// TLS, the same words in every Boréale app (kit/clear/…). Refusing is what
// is selected, and what B does.
//
// The host is resolved first, off the UI thread (boreale-link's
// bl_net_host_local: link bl_net.c and bl_address.c): one on the Internet is
// refused for a server, and said to be so for a broker.
// UI thread only; the answer comes on it.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <functional>
#include <string>

namespace clear_warning
{

// "Refuse", "This time", "Always for this server". Accepted, util/clear_link
// lets the address through at once; `kept` true: the caller saves it with the
// server (lantern_kit::keep_clear). Refused, `accepted` is not called.
void server(const std::string& url, std::function<void(bool kept)> accepted);

// "Refuse", "Always": the agent stays connected, so there is no "this time".
// Accepted, the caller saves it in link.conf (bl_link_conf_accept_clear).
void broker(const std::string& host, std::function<void()> accepted);

}   // namespace clear_warning
