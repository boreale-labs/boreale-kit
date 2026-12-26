// sim_direct_link — the desktop simulator's side of core/direct_link_hw.h: a
// radio made of timers, so that the screens over util/direct_link can be
// built and tried without a console. `<APP>_SIM_DIRECT_LINK` picks the case:
//   (unset)     the other console is there after 3 s, at 169.254.77.1 and .2
//   loop        the same, both at 127.0.0.1 (two simulators on one computer)
//   alone       nobody ever comes
//   lost        the link goes away 5 s after it is made
//   restricted  the parental controls restrict communication
//   unread      the parental controls cannot be read
//   airplane    the wireless is off
//   noradio     the console gives no local communication
//   slow        the network only comes back once the system is asked
//   stuck       the network never comes back
// The network is back 2 s after the radio is given back otherwise.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#define _POSIX_C_SOURCE 200809L
#include <stdbool.h>
#include <string.h>
#include <time.h>

#include "../core/direct_link_hw.h"
#include "../core/sim_env.h"
#include "app_id.h"

#define SIM_ARRIVES_MS 3000u
#define SIM_LOST_MS    5000u
#define SIM_BACK_MS    2000u
#define SIM_OPENER     0xA9FE4D01u   // 169.254.77.1
#define SIM_JOINER     0xA9FE4D02u   // 169.254.77.2
#define SIM_LOOP       0x7F000001u   // 127.0.0.1

static bool     s_taken, s_opened, s_searching, s_joined, s_asked;
static bool     s_away;              // off the network since the radio was taken
static uint32_t s_since, s_linked_at, s_back_at;

static bool is(const char *value)
{
    const char *v = sim_env(APP_ENV "_SIM_DIRECT_LINK");
    return v && strcmp(v, value) == 0;
}

uint32_t direct_link_hw_now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)((uint64_t)ts.tv_sec * 1000u + (uint64_t)ts.tv_nsec / 1000000u);
}

void direct_link_hw_communication(int *setting, int *answer)
{
    *setting = is("unread") ? -1 : is("restricted") ? 0 : 1;
    *answer  = *setting;
    direct_link_log('D', "sim parental controls: setting=%d answer=%d", *setting, *answer);
}

int direct_link_hw_network(void)
{
    if (s_taken) return 0;
    if (!s_away) return 1;
    if (is("stuck") || (is("slow") && !s_asked)) return 0;
    if (direct_link_hw_now_ms() - s_back_at < SIM_BACK_MS) return 0;
    s_away = false;
    return 1;
}

int direct_link_hw_network_ask(void)
{
    s_asked   = true;
    s_back_at = direct_link_hw_now_ms();
    direct_link_log('D', "sim network: asked for");
    return 0;
}

void direct_link_hw_network_done(void)
{
    s_asked = false;
}

int direct_link_hw_take(void)
{
    if (is("airplane")) return DirectLinkHw_Airplane;
    if (is("noradio")) return DirectLinkHw_NoService;
    s_taken = true;
    s_away  = true;
    s_opened = s_searching = s_joined = false;
    s_linked_at = 0;
    direct_link_log('D', "sim radio: taken");
    return DirectLinkHw_Ok;
}

int direct_link_hw_open(const uint8_t *advert, size_t size)
{
    (void)advert;
    if (!s_taken || size > DIRECT_LINK_HW_ADVERT_MAX) return DirectLinkHw_Failed;
    s_opened = true;
    s_since  = direct_link_hw_now_ms();
    direct_link_log('D', "sim radio: network open, advert of %u bytes", (unsigned)size);
    return DirectLinkHw_Ok;
}

int direct_link_hw_search(void)
{
    if (!s_taken) return DirectLinkHw_Failed;
    s_searching = true;
    s_since     = direct_link_hw_now_ms();
    return DirectLinkHw_Ok;
}

static bool arrived(void)
{
    return !is("alone") && direct_link_hw_now_ms() - s_since >= SIM_ARRIVES_MS;
}

int direct_link_hw_scan(DirectLinkHwFound *found, int max)
{
    if (!s_searching) return DirectLinkHw_Failed;
    if (max < 1 || !arrived()) return 0;
    // util/direct_link's advert: magic, schema 1, 16 bytes, the name.
    static const char name[] = "Simulated console";
    memset(&found[0], 0, sizeof(found[0]));
    uint8_t *a = found[0].advert;
    memcpy(a, "BRDL", 4);
    a[4] = 1;
    for (int i = 0; i < 16; i++) a[5 + i] = (uint8_t)(0x51 + i);
    a[21] = (uint8_t)(sizeof(name) - 1);
    memcpy(a + 22, name, sizeof(name) - 1);
    found[0].advert_size = (uint16_t)(22 + sizeof(name) - 1);
    found[0].channel     = 6;
    found[0].level       = 3;
    found[0].consoles    = 1;
    return 1;
}

int direct_link_hw_join(int index)
{
    if (!s_searching || index != 0 || !arrived()) return DirectLinkHw_Failed;
    s_joined    = true;
    s_linked_at = direct_link_hw_now_ms();
    direct_link_log('D', "sim radio: joined");
    return DirectLinkHw_Ok;
}

int direct_link_hw_link(DirectLinkHwLink *out)
{
    memset(out, 0, sizeof(*out));
    if (!s_taken) return DirectLinkHw_Failed;
    const bool     loop = is("loop");
    const uint32_t now  = direct_link_hw_now_ms();
    if (s_opened && arrived() && !s_linked_at) s_linked_at = now;
    if (s_linked_at && is("lost") && now - s_linked_at >= SIM_LOST_MS) return DirectLinkHw_Ok;   // up stays 0
    out->up      = (s_opened || s_joined) ? 1 : 0;
    out->channel = 6;
    if (s_joined) {
        out->consoles = 2;
        out->own      = loop ? SIM_LOOP : SIM_JOINER;
        out->other    = loop ? SIM_LOOP : SIM_OPENER;
    } else if (s_opened) {
        out->consoles = s_linked_at ? 2 : 1;
        out->own      = loop ? SIM_LOOP : SIM_OPENER;
        out->other    = !s_linked_at ? 0 : loop ? SIM_LOOP : SIM_JOINER;
    }
    return DirectLinkHw_Ok;
}

void direct_link_hw_give_back(void)
{
    if (!s_taken) return;
    s_taken = s_opened = s_searching = s_joined = false;
    s_back_at = direct_link_hw_now_ms();
    direct_link_log('D', "sim radio: given back");
}
