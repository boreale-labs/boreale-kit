// direct_link_hw — the one door from util/direct_link.cpp to the console's
// radio: the games' local communication (ldn), the network the console was on
// (nifm) and the parental controls' communication setting (pctl).
// core/direct_link_nx.c is the console's, sim/sim_direct_link.c the desktop
// simulator's (a radio made of timers), a fake in the host tests.
//
// Every call may take seconds (a scan, a connection): never from the UI
// thread. Nothing here changes a network the console keeps.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// What a network says of itself by radio, at most (util/direct_link's advert
// is 54 bytes; ldn allows 384).
#define DIRECT_LINK_HW_ADVERT_MAX 64
// The networks one scan hands over.
#define DIRECT_LINK_HW_FOUND_MAX 8

typedef enum {
    DirectLinkHw_Ok = 0,
    DirectLinkHw_Airplane = -1,    // the console's wireless is off
    DirectLinkHw_NoService = -2,   // no session on the local communication service
    DirectLinkHw_Failed = -3,      // a call of the service refused (its code is in the journal)
} DirectLinkHwResult;

// A network a scan saw. Nothing of it but the advert leaves this struct.
typedef struct {
    uint8_t  advert[DIRECT_LINK_HW_ADVERT_MAX];
    uint16_t advert_size;
    int16_t  channel;
    int8_t   level;      // the link level, 0 to 3
    uint8_t  consoles;   // on it already
} DirectLinkHwFound;

// The link as it stands now.
typedef struct {
    int      up;         // 1 while this console is on the network it opened or joined
    int      consoles;   // on it, this one included
    uint32_t own;        // this console's IPv4 address on the link, host order, 0 unknown
    uint32_t other;      // the other console's (the opener's for the one that joined), 0 while alone
    int      channel;
} DirectLinkHwLink;

// The two reads of the parental controls, each 1 (communication free), 0
// (restricted) or -1 (could not be read): the setting itself, and the
// system's own answer (IsFreeCommunicationAvailable, 10.0.0 and later).
// Read only; no PIN is asked.
void direct_link_hw_communication(int *setting, int *answer);

// 1 when the console is on a network (Wi-Fi or cable), 0 when not, -1 when
// that cannot be read.
int direct_link_hw_network(void);
// Asks the system to connect again, with the networks it keeps as they are.
// 0 when asked.
int direct_link_hw_network_ask(void);
// Lets go of what the two calls above opened.
void direct_link_hw_network_done(void);

// Takes the radio: from here the console is off its network, until
// direct_link_hw_give_back(). A DirectLinkHwResult.
int direct_link_hw_take(void);
// Opens a network for this console and one other, saying `advert` by radio.
int direct_link_hw_open(const uint8_t *advert, size_t size);
// Gets ready to look for a network (before _scan and _join).
int direct_link_hw_search(void);
// One look around: how many networks of ours were seen (`max` at most), or a
// negative DirectLinkHwResult.
int direct_link_hw_scan(DirectLinkHwFound *found, int max);
// Joins the network at `index` of the last scan.
int direct_link_hw_join(int index);
// Reads the link. A DirectLinkHwResult; `out->up` is 0 once the link is gone
// (the other console closed, a sleep, the radio taken back).
int direct_link_hw_link(DirectLinkHwLink *out);
// Leaves and closes whatever was opened, from any state, and lets go of the
// radio. Safe to call twice, and when nothing was taken.
void direct_link_hw_give_back(void);

// A monotonic clock in ms (wraps after 49 days: compare by subtraction).
uint32_t direct_link_hw_now_ms(void);

// A journal line from the radio's side: level E, W, I, D or V, printf-style.
// Never a network's name, an address, a passphrase or a user's name.
void direct_link_log(char level, const char *fmt, ...) __attribute__((format(printf, 2, 3)));

#ifdef __cplusplus
}
#endif
