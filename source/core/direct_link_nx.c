// direct_link_nx — the console's side of core/direct_link_hw.h: the games'
// local communication (ldn), the network before and after (nifm) and the
// parental controls' communication setting (pctl).
//
// Written from libnx's ldn.h, nifm.h and pctl.h, from switchbrew's pages on
// those services, and from boreale-link's probe (probe_ldn.c), which makes
// the same calls. Not tried on a console yet: every call leaves its line in
// the journal with the code it returned, so that a trial reads as a list of
// answers (docs/direct-link.md).
//
// What the journal never holds: a network's name (SSID), a hardware or IP
// address, a passphrase, a user's name, a title id.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include <string.h>

#include "direct_link_hw.h"
#include "nx_types.h"

#define LINK_SCENE 0x4244   // "BD": what the scan filters on (the probe's is 0x424C)
#define LINK_NODES 2        // this console and one other

// Mixed Switch 1 and Switch 2 networks (libnx: LdnProtocol_Unknown3), 20.0.0 and later.
#define LINK_PROTOCOL_MIXED ((LdnProtocol)3)

// ldn wants a passphrase. This one is public, so it protects nothing: what
// goes over the link is HTTPS between pinned certificates (Lantern § 19.8).
static const char LINK_PASSPHRASE[] = "boreale-direct-link-1";
// What ldn shows of this console to the other: never the account's name.
static const char LINK_USER[] = "Boreale";

static bool s_nifm_open, s_ldn_open, s_asked;
static NifmRequest       s_request;
static LdnSecurityConfig s_security;
static LdnUserConfig     s_user;
static LdnNetworkConfig  s_network;
static LdnNetworkInfo    s_found[DIRECT_LINK_HW_FOUND_MAX];
static LdnNetworkInfo    s_info;
static s32               s_found_count;
static LdnState          s_expect;

// Codes a trial is likely to meet, said beside the number.
static const char *hint(Result rc)
{
    switch (rc) {
    case 0x2ecb: return " - seen when a Switch 1 asks for a network with a Switch 2";
    case 0xc2cb: return " - seen when the app runs over a game: open it from the album";
    default:     return "";
    }
}

// Every call leaves its line, whatever it answered.
static Result said(const char *call, Result rc)
{
    direct_link_log(R_SUCCEEDED(rc) ? 'D' : 'W', "%s rc=0x%x%s", call, (unsigned)rc, R_FAILED(rc) ? hint(rc) : "");
    return rc;
}

// ---- the parental controls ----

void direct_link_hw_communication(int *setting, int *answer)
{
    *setting = -1;
    *answer  = -1;
    if (R_FAILED(said("pctlInitialize", pctlInitialize()))) return;
    PctlRestrictionSettings settings;
    memset(&settings, 0, sizeof(settings));
    if (R_SUCCEEDED(said("pctlGetCurrentSettings", pctlGetCurrentSettings(&settings))))
        *setting = settings.free_communication_restriction ? 0 : 1;
    if (hosversionAtLeast(10, 0, 0)) {
        u8 out = 0;   // IsFreeCommunicationAvailable: read only
        if (R_SUCCEEDED(said("pctl 1018 (communication available)", serviceDispatchOut(pctlGetServiceSession_Service(), 1018, out))))
            *answer = out ? 1 : 0;
    }
    pctlExit();
}

// ---- the network, before and after ----

static bool nifm_open(void)
{
    if (!s_nifm_open) s_nifm_open = R_SUCCEEDED(said("nifmInitialize", nifmInitialize(NifmServiceType_User)));
    return s_nifm_open;
}

int direct_link_hw_network(void)
{
    if (!nifm_open()) return -1;
    NifmInternetConnectionType   type     = (NifmInternetConnectionType)0;
    NifmInternetConnectionStatus status   = (NifmInternetConnectionStatus)0;
    u32                          strength = 0;
    // An error here is the usual answer of a console that is on no network.
    const Result rc = nifmGetInternetConnectionStatus(&type, &strength, &status);
    const bool   up = R_SUCCEEDED(rc) && status == NifmInternetConnectionStatus_Connected;
    direct_link_log('V', "network: rc=0x%x connected=%s type=%s bars=%u", (unsigned)rc, up ? "yes" : "no",
                    !up ? "-" : type == NifmInternetConnectionType_Ethernet ? "cable" : "wifi", (unsigned)strength);
    return up ? 1 : 0;
}

int direct_link_hw_network_ask(void)
{
    if (!nifm_open()) return -1;
    if (s_asked) return 0;
    if (R_FAILED(said("nifmCreateRequest", nifmCreateRequest(&s_request, true)))) return -1;
    s_asked = true;
    return R_SUCCEEDED(said("nifmRequestSubmit", nifmRequestSubmit(&s_request))) ? 0 : -1;
}

void direct_link_hw_network_done(void)
{
    if (s_asked) {
        nifmRequestCancel(&s_request);
        nifmRequestClose(&s_request);
        s_asked = false;
    }
    if (s_nifm_open) {
        nifmExit();
        s_nifm_open = false;
    }
}

// ---- the radio ----

int direct_link_hw_take(void)
{
    const u32 hos = hosversionGet();
    direct_link_log('I', "console: applet_type=%d hos=%u.%u.%u", (int)appletGetAppletType(), (unsigned)HOSVER_MAJOR(hos),
                    (unsigned)HOSVER_MINOR(hos), (unsigned)HOSVER_MICRO(hos));
    if (nifm_open()) {
        bool radio = true;
        if (R_SUCCEEDED(said("nifmIsWirelessCommunicationEnabled", nifmIsWirelessCommunicationEnabled(&radio))) && !radio) return DirectLinkHw_Airplane;
    }
    Result rc = said("ldnInitialize(ldn:u)", ldnInitialize(LdnServiceType_User));
    if (R_FAILED(rc)) rc = said("ldnInitialize(ldn:s)", ldnInitialize(LdnServiceType_System));
    if (R_FAILED(rc)) return DirectLinkHw_NoService;
    s_ldn_open = true;
    s_expect   = LdnState_Initialized;
    if (hosversionAtLeast(20, 0, 0)) said("ldnSetProtocol(3, mixed)", ldnSetProtocol(LINK_PROTOCOL_MIXED));
    else direct_link_log('I', "firmware below 20.0.0: only another console below 20.0.0 can be linked");

    memset(&s_security, 0, sizeof(s_security));
    memset(&s_user, 0, sizeof(s_user));
    memset(&s_network, 0, sizeof(s_network));
    s_security.security_mode   = LdnSecurityMode_Product;
    s_security.passphrase_size = sizeof(LINK_PASSPHRASE) - 1;
    memcpy(s_security.passphrase, LINK_PASSPHRASE, sizeof(LINK_PASSPHRASE) - 1);
    memcpy(s_user.user_name, LINK_USER, sizeof(LINK_USER));
    s_network.intent_id.local_communication_id = -1;   // the running title's, if there is one
    s_network.intent_id.scene_id               = LINK_SCENE;
    s_network.node_count_max                   = LINK_NODES;
    s_found_count                              = 0;
    return DirectLinkHw_Ok;
}

static void say_network(const LdnNetworkInfo *info)
{
    direct_link_log('I', "network: channel=%d link_level=%d consoles=%u/%d security=%u version=%u", (int)info->common.channel,
                    (int)info->common.link_level, (unsigned)info->node_count, (int)info->node_count_max, (unsigned)info->security_mode,
                    (unsigned)info->version);
}

int direct_link_hw_open(const uint8_t *advert, size_t size)
{
    if (!s_ldn_open || size > DIRECT_LINK_HW_ADVERT_MAX) return DirectLinkHw_Failed;
    if (R_FAILED(said("ldnOpenAccessPoint", ldnOpenAccessPoint()))) return DirectLinkHw_Failed;
    s_expect = LdnState_AccessPoint;
    if (R_FAILED(said("ldnCreateNetwork", ldnCreateNetwork(&s_security, &s_user, &s_network)))) return DirectLinkHw_Failed;
    s_expect = LdnState_AccessPointCreated;
    if (R_FAILED(said("ldnSetAdvertiseData", ldnSetAdvertiseData(advert, size)))) return DirectLinkHw_Failed;
    if (R_SUCCEEDED(said("ldnGetNetworkInfo", ldnGetNetworkInfo(&s_info)))) say_network(&s_info);
    return DirectLinkHw_Ok;
}

int direct_link_hw_search(void)
{
    if (!s_ldn_open) return DirectLinkHw_Failed;
    if (R_FAILED(said("ldnOpenStation", ldnOpenStation()))) return DirectLinkHw_Failed;
    s_expect = LdnState_Station;
    return DirectLinkHw_Ok;
}

int direct_link_hw_scan(DirectLinkHwFound *found, int max)
{
    if (!s_ldn_open) return DirectLinkHw_Failed;
    LdnScanFilter filter;
    memset(&filter, 0, sizeof(filter));
    filter.network_id.intent_id.scene_id = LINK_SCENE;
    filter.flags                         = LdnScanFilterFlag_SceneId;   // two titles, two ids: only the scene is common
    s32          count = 0;
    const Result rc    = ldnScan(0, &filter, s_found, DIRECT_LINK_HW_FOUND_MAX, &count);
    if (R_FAILED(rc)) {
        said("ldnScan", rc);
        s_found_count = 0;
        return DirectLinkHw_Failed;
    }
    if (count > DIRECT_LINK_HW_FOUND_MAX) count = DIRECT_LINK_HW_FOUND_MAX;
    if (count > max) count = max;
    s_found_count = count;
    direct_link_log('V', "ldnScan found=%d", (int)count);
    for (s32 i = 0; i < count; i++) {
        memset(&found[i], 0, sizeof(found[i]));
        size_t size = s_found[i].advertise_data_size;
        if (size > sizeof(s_found[i].advertise_data)) size = 0;
        if (size > DIRECT_LINK_HW_ADVERT_MAX) size = DIRECT_LINK_HW_ADVERT_MAX;
        memcpy(found[i].advert, s_found[i].advertise_data, size);
        found[i].advert_size = (uint16_t)size;
        found[i].channel     = s_found[i].common.channel;
        found[i].level       = s_found[i].common.link_level;
        found[i].consoles    = s_found[i].node_count;
    }
    return (int)count;
}

int direct_link_hw_join(int index)
{
    if (!s_ldn_open || index < 0 || index >= s_found_count) return DirectLinkHw_Failed;
    say_network(&s_found[index]);
    if (R_FAILED(said("ldnConnect", ldnConnect(&s_security, &s_user, 0, 0, &s_found[index])))) {
        LdnDisconnectReason reason = LdnDisconnectReason_None;
        const Result        rc     = ldnGetDisconnectReason(&reason);
        direct_link_log('I', "disconnect reason rc=0x%x value=%d", (unsigned)rc, (int)reason);
        return DirectLinkHw_Failed;
    }
    s_expect = LdnState_StationConnected;
    return DirectLinkHw_Ok;
}

int direct_link_hw_link(DirectLinkHwLink *out)
{
    memset(out, 0, sizeof(*out));
    if (!s_ldn_open) return DirectLinkHw_Failed;
    LdnState     state = LdnState_None;
    const Result rc    = ldnGetState(&state);
    if (R_FAILED(rc) || state != s_expect) {   // the other console closed, a sleep, the radio taken back
        direct_link_log('W', "link state rc=0x%x value=%d, expected %d", (unsigned)rc, (int)state, (int)s_expect);
        if (R_SUCCEEDED(rc)) {
            LdnDisconnectReason reason = LdnDisconnectReason_None;
            const Result        why    = ldnGetDisconnectReason(&reason);
            direct_link_log('I', "disconnect reason rc=0x%x value=%d", (unsigned)why, (int)reason);
        }
        return DirectLinkHw_Ok;   // read, and gone: out->up stays 0
    }
    if (state != LdnState_AccessPointCreated && state != LdnState_StationConnected) return DirectLinkHw_Ok;
    out->up = 1;
    if (R_FAILED(ldnGetNetworkInfo(&s_info))) return DirectLinkHw_Ok;
    out->consoles = s_info.node_count;
    out->channel  = s_info.common.channel;
    LdnIpv4Address addr = {0};
    LdnSubnetMask  mask = {0};
    if (R_SUCCEEDED(ldnGetIpv4Address(&addr, &mask))) out->own = addr.addr;
    // The opening console is always the first node, the one that joined the second.
    if (state == LdnState_StationConnected) out->other = s_info.nodes[0].ip_addr.addr;
    else if (s_info.node_count >= 2 && s_info.nodes[1].is_connected) out->other = s_info.nodes[1].ip_addr.addr;
    if (state == LdnState_AccessPointCreated && s_info.node_count >= 2)
        direct_link_log('V', "second console: connected=%u platform=%u", (unsigned)s_info.nodes[1].is_connected, (unsigned)s_info.nodes[1].platform);
    return DirectLinkHw_Ok;
}

void direct_link_hw_give_back(void)
{
    if (!s_ldn_open) return;
    LdnState state = LdnState_None;
    if (R_SUCCEEDED(said("ldnGetState", ldnGetState(&state)))) {
        if (state == LdnState_AccessPointCreated) said("ldnDestroyNetwork", ldnDestroyNetwork());
        if (state == LdnState_AccessPoint || state == LdnState_AccessPointCreated) said("ldnCloseAccessPoint", ldnCloseAccessPoint());
        if (state == LdnState_StationConnected) said("ldnDisconnect", ldnDisconnect());
        if (state == LdnState_Station || state == LdnState_StationConnected) said("ldnCloseStation", ldnCloseStation());
    }
    ldnExit();
    s_ldn_open    = false;
    s_found_count = 0;
    direct_link_log('D', "ldn session closed");
}

uint32_t direct_link_hw_now_ms(void)
{
    return (uint32_t)(armTicksToNs(armGetSystemTick()) / 1000000ULL);
}
