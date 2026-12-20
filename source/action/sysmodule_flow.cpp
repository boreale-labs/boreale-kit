// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "action/sysmodule_flow.hpp"

#include <optional>

#include "util/critical_section.hpp"
#include "util/keep_awake.hpp"

#include <memory>
#include "util/klog.hpp"

namespace sysmodule_flow
{

namespace
{
struct Run
{
    Host              host;
    sysmodule::Module module;
    sysmodule::Bundle bundle;
    bool              was_running = false;
    sysmodule::Step   step = sysmodule::Step::Failed;
    int               tries = 0;
    Outcome           out;
    std::function<void(const Outcome&)> done;
    std::optional<keep_awake::Guard> awake;   // the console stays awake until finish()
    std::optional<critical_section::Guard> critical;   // HOME blocked and the exit held back until finish()
};

bool s_running = false;

void log(const Run& r, const std::string& line)
{
    if (r.host.log) r.host.log(line);
}

void record(const Run& r, const char* what)
{
    if (r.host.record) r.host.record(what);
}

void finish(const std::shared_ptr<Run>& r)
{
    s_running = false;
    r->awake.reset();
    r->critical.reset();
    r->out.end = r->step;
    klog::info("sysmodule", "{}: {}{}", r->module.name, sysmodule::step_name(r->step), r->out.why.empty() ? "" : " - " + r->out.why);
    log(*r, std::string("update: ") + sysmodule::step_name(r->step) + (r->out.why.empty() ? "" : " — " + r->out.why));
    switch (r->step) {
        case sysmodule::Step::Done: record(*r, r->out.update ? "updated" : "installed"); break;
        case sysmodule::Step::RolledBack:
            if (r->out.update) record(*r, "rolled_back");
            break;
        default: record(*r, "failed"); break;
    }
    // The module's session again (or the app's own when it is gone).
    if (r->host.hold) r->host.hold(false);
    if (r->host.link_back) r->host.link_back();
    if (r->done) r->done(r->out);
}

void go(const std::shared_ptr<Run>& r);

void advance(const std::shared_ptr<Run>& r, bool ok)
{
    log(*r, std::string("update: ") + sysmodule::step_name(r->step) + (ok ? " ok" : " failed"));
    const sysmodule::Step before = r->step;
    r->step = sysmodule::next_step(r->step, ok, r->was_running);
    klog::debug("sysmodule", "{}: {} {} -> next {}{}", r->module.name, sysmodule::step_name(before), ok ? "ok" : "failed",
                sysmodule::step_name(r->step), r->out.why.empty() ? "" : " (" + r->out.why + ")");
    go(r);
}

std::string rc_words(const Run& r, uint32_t rc)
{
    return r.host.rc_text ? r.host.rc_text(rc) : "result " + std::to_string(rc);
}

// The new module answers, or does not within the tries.
void check(const std::shared_ptr<Run>& r)
{
    std::string why;
    const Answer a = r->host.answers ? r->host.answers(why) : Answer::Waiting;
    klog::verbose("sysmodule", "{}: answer check {}/{}: {}", r->module.name, r->tries + 1, r->host.check_tries,
                  a == Answer::Yes ? "yes" : a == Answer::Refused ? "refused: " + why : "waiting");
    if (a == Answer::Yes) {
        advance(r, true);
        return;
    }
    if (a == Answer::Refused) {
        r->out.why = why;
        advance(r, false);
        return;
    }
    if (++r->tries >= r->host.check_tries) {
        r->out.why = r->host.no_answer_text;
        advance(r, false);
        return;
    }
    if (r->host.delay) r->host.delay(r->host.check_every_ms, [r]() { check(r); });
    else check(r);
}

void go(const std::shared_ptr<Run>& r)
{
    using S = sysmodule::Step;
    const sysmodule::Module& m = r->module;
    switch (r->step) {
        case S::Shutdown:
            if (r->host.leave) r->host.leave([r]() { advance(r, true); });
            else advance(r, true);
            return;
        case S::Stop:
        case S::StopNew: {
            const uint32_t rc = r->host.terminate ? r->host.terminate(m.tid) : 0;
            klog::debug("sysmodule", "{}: terminate {:016x} -> rc 0x{:x}", m.name, (unsigned long long)m.tid, rc);
            if (r->step == S::Stop && rc != 0) r->out.why = rc_words(*r, rc);
            advance(r, rc == 0);
            return;
        }
        case S::Swap: {
            const auto done = sysmodule::install(r->host.sd_root, m, r->bundle, true);
            if (done) klog::debug("sysmodule", "{}: files swapped in{}", m.name, done->warning.empty() ? "" : ", warning: " + done->warning);
            else klog::warn("sysmodule", "{}: swap failed: {}", m.name, done.error());
            if (!done) r->out.why = done.error();
            if (done && !done->warning.empty() && r->host.warn) r->host.warn(done->warning);
            advance(r, done.has_value());
            return;
        }
        case S::Start:
        case S::Restart: {
            const uint32_t rc = r->host.launch ? r->host.launch(m.tid) : 0;
            klog::debug("sysmodule", "{}: launch {:016x} -> rc 0x{:x}", m.name, (unsigned long long)m.tid, rc);
            if (rc != 0 && (r->step == S::Start || r->out.why.empty())) r->out.why = rc_words(*r, rc);
            advance(r, rc == 0);
            return;
        }
        case S::Check:
            r->tries = 0;
            klog::debug("sysmodule", "{}: waiting for it to answer (every {} ms, {} tries)", m.name, r->host.check_every_ms,
                        r->host.check_tries);
            check(r);
            return;
        case S::Restore: {
            // A first install that does not answer is removed; an update
            // gets the previous module back.
            const auto done = r->out.update ? sysmodule::rollback(r->host.sd_root, m)
                                            : sysmodule::uninstall(r->host.sd_root, m);
            if (!done) r->out.why += (r->out.why.empty() ? "" : " — ") + done.error();
            klog::info("sysmodule", "{}: {} {}", m.name, r->out.update ? "rollback" : "uninstall", done ? "done" : "failed: " + done.error());
            advance(r, done.has_value());
            return;
        }
        case S::Confirm:
            sysmodule::confirm(r->host.sd_root, m);
            advance(r, true);
            return;
        case S::Done:
        case S::RolledBack:
        case S::Failed: finish(r); return;
    }
}
}   // namespace

bool running()
{
    return s_running;
}

void run(const Host& host, const sysmodule::Module& m, const sysmodule::Bundle& bundle,
         std::function<void(const Outcome&)> done)
{
    auto r = std::make_shared<Run>();
    r->host = host;
    r->module = m;
    r->bundle = bundle;
    r->done = std::move(done);
    if (s_running || !bundle.present) {
        klog::debug("sysmodule", "{}: refused ({})", m.name, s_running ? "another update runs" : "not bundled");
        r->out.why = s_running ? host.busy_text : host.not_bundled_text;
        if (r->done) r->done(r->out);
        return;
    }
    s_running = true;
    r->awake.emplace("sysmodule update");
    r->critical.emplace("sysmodule update");
    r->out.update = sysmodule::state(host.sd_root, m).installed;
    r->was_running = r->out.update && host.running && host.running(m.tid);
    r->step = sysmodule::first_step(r->was_running);
    log(*r, "update: to " + bundle.version + " (" + bundle.sha256.substr(0, 12) + "), " +
                (r->was_running ? "running" : "not running"));
    // The link leaves the module alone until the end.
    if (host.hold) host.hold(true);
    go(r);
}

}   // namespace sysmodule_flow
