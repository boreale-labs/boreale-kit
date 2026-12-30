// kaihen_session on the console: kaiHEN's homebrew session (libkaihen/include/kaihen.h
// and kaihen/protocol.h). The commands are sent here: the plugin ones (100 to
// 102) are newer than the devkit's headers, and the Switch 1 build run on a
// Switch 2 has none.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#ifdef __SWITCH__
#include "util/kaihen_session.hpp"

#include <cstdio>
#include <cstring>

#include <aurore.hpp>

namespace kaihen_session
{

namespace
{
constexpr u32 RO_HOMEBREW_SESSION = 65004;
constexpr u32 GET_PLUGIN_COUNT = 20, GET_PLUGIN_NAME = 21, OPEN_PLUGIN = 22;
constexpr u32 RUN_ACTION = 100, ACTION_STATUS = 101, RUNNING_NAME = 102;
constexpr u32 ACTION_START = 1, ACTION_STOP = 2;
constexpr u32 PHASE_FINISHED = 3;
constexpr Result UNKNOWN_COMMAND = 0x1ba0a;
constexpr u32 MAX_RUNNING = 64;

struct Name
{
    char name[64];
};

Name name_of(const std::string& name)
{
    Name n{};
    std::snprintf(n.name, sizeof(n.name), "%s", name.c_str());
    return n;
}

// A session of kaiHEN's, closed when it goes out of scope.
struct Session
{
    Service srv{};
    Result  rc;
    Session()
    {
        const Handle ro_handle = smGetServiceOverride(smEncodeName("ldr:ro"));
        if (ro_handle == INVALID_HANDLE) {
            rc = MAKERESULT(Module_Libnx, LibnxError_NotFound);
            return;
        }
        Service ro;
        serviceCreate(&ro, ro_handle);
        ro.own_handle = 0;   // hbloader's: not to be closed
        Handle  session = INVALID_HANDLE;
        const u64 pid = 0;
        rc = serviceDispatchIn(&ro, RO_HOMEBREW_SESSION, pid, .in_send_pid = true,
                               .out_handle_attrs = { SfOutHandleAttr_HipcCopy }, .out_handles = &session);
        if (R_SUCCEEDED(rc)) serviceCreate(&srv, session);
    }
    ~Session()
    {
        if (R_SUCCEEDED(rc)) serviceClose(&srv);
    }
    Session(const Session&)            = delete;
    Session& operator=(const Session&) = delete;
};

Result act(const std::string& name, u32 action)
{
    Session s;
    if (R_FAILED(s.rc)) return s.rc;
    const struct {
        Name name;
        u32  action, reserved;
    } in = { name_of(name), action, 0 };
    const Result rc = serviceDispatchIn(&s.srv, RUN_ACTION, in);
    aurore::Logger::info("kaihen: action {} on {}: 0x{:08X}", action, name, (unsigned)rc);
    return rc;
}
}   // namespace

Run running(const std::string& name)
{
    Session s;
    if (R_FAILED(s.rc)) return Run::Unreachable;
    for (u32 i = 0; i < MAX_RUNNING; i++) {
        Name n{};
        const Result rc = serviceDispatchInOut(&s.srv, RUNNING_NAME, i, n);
        if (rc == UNKNOWN_COMMAND) return Run::TooOld;
        if (R_FAILED(rc)) return Run::No;   // NotFound ends the list
        n.name[sizeof(n.name) - 1] = '\0';
        if (name == n.name) return Run::Yes;
    }
    return Run::No;
}

uint32_t start(const std::string& name) { return act(name, ACTION_START); }
uint32_t stop(const std::string& name) { return act(name, ACTION_STOP); }

bool action_done(uint32_t* out)
{
    Session s;
    if (R_FAILED(s.rc)) {
        *out = s.rc;
        return true;
    }
    struct {
        u32    phase, stage;
        Result result;
        u32    outcome;
        u64    process_id;
    } st{};
    const Result rc = serviceDispatchOut(&s.srv, ACTION_STATUS, st);
    if (R_FAILED(rc)) {
        *out = rc;
        return true;
    }
    if (st.phase != PHASE_FINISHED) return false;
    aurore::Logger::info("kaihen: action finished, stage {}, outcome {}: 0x{:08X}", st.stage, st.outcome, (unsigned)st.result);
    *out = st.result;
    return true;
}

bool published(const std::string& name)
{
    Session s;
    if (R_FAILED(s.rc)) return false;
    u32 count = 0;
    if (R_FAILED(serviceDispatchOut(&s.srv, GET_PLUGIN_COUNT, count))) return false;
    for (u32 i = 0; i < count && i < MAX_RUNNING; i++) {
        Name n{};
        if (R_FAILED(serviceDispatchInOut(&s.srv, GET_PLUGIN_NAME, i, n))) return false;
        n.name[sizeof(n.name) - 1] = '\0';
        if (name == n.name) return true;
    }
    return false;
}

Result open(const std::string& name, Service* out)
{
    Session s;
    if (R_FAILED(s.rc)) return s.rc;
    const Name n = name_of(name);
    Handle     session = INVALID_HANDLE;
    const Result rc = serviceDispatchIn(&s.srv, OPEN_PLUGIN, n, .out_handle_attrs = { SfOutHandleAttr_HipcCopy },
                                        .out_handles = &session);
    if (R_SUCCEEDED(rc)) serviceCreate(out, session);
    return rc;
}

}   // namespace kaihen_session
#endif   // __SWITCH__
