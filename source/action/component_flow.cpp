// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "action/component_flow.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <utility>

#include <aurore.hpp>

#include <aurore/cadran/util/text.hpp>

#include "action/agent_manage_flow.hpp"
#include "action/dev_build_flow.hpp"
#include "action/notices.hpp"
#include "action/pack_keep_flow.hpp"
#include "activity/component_activity.hpp"
#include "activity/components_activity.hpp"
#include "activity/dev_build_activity.hpp"
#include "core/platform.h"
#include "core/sys_platform.h"
#include "core/sysmodule_nx.h"
#include "kit_app.hpp"
#include "kit_settings.hpp"
#include "kit_text.hpp"
#include "ui/ui.hpp"
#include "util/agent_release.hpp"
#include "util/component_install.hpp"
#include "util/critical_section.hpp"
#include "util/keep_awake.hpp"
#include "util/klog.hpp"
#include "util/paths.hpp"
#include "util/session_log.hpp"
#include "view/download_progress.hpp"

namespace component_flow
{

namespace
{
using component_logic::Facts;
using component_logic::From;
using component_logic::Known;
using component_logic::Main;
using component_logic::View;

std::vector<Entry>            s_entries;
std::function<More()>         s_more;
std::map<std::string, size_t> s_variant;         // by id: the one chosen on its page
std::set<std::string>         s_placed;          // changed in this run: the console still runs the one before
std::map<std::string, std::string> s_before;     // ...which was this version
bool                          s_busy = false;
bool                          s_checking = false;

// The last check's answers, read from the SD card once.
component_logic::Cache s_cache;
bool                   s_cache_read = false;

std::string cache_file() { return paths::cache_dir() + "/components.json"; }
// Where a download waits to be put in place, and only then.
std::string staging_dir() { return paths::data_dir() + "/components"; }

// Every sheet there is, the variants' too: what the cache may speak of.
std::vector<component::Component> sheets()
{
    std::vector<component::Component> all;
    for (const Entry& e : s_entries) {
        if (e.variants.empty()) all.push_back(e.component);
        for (const Variant& v : e.variants) all.push_back(v.component);
    }
    return all;
}

component_logic::Cache& cache()
{
    if (s_cache_read) return s_cache;
    s_cache_read = true;
    std::string text;
    const bool  read = paths::read_file(cache_file(), text);
    s_cache = component_logic::decode(text, sheets());
    if (s_cache.newer) klog::warn("component", "{} is a later version's: left alone, nothing kept", cache_file());
    else klog::debug("component", "last check {}: {} component(s) known, on {}", read ? "read" : "absent", s_cache.found.size(), s_cache.checked);
    return s_cache;
}

void keep_cache()
{
    // A later version's file is not written over: this run's answers are only for this run.
    if (cache().newer) return;
    cache().text = component_logic::encode(cache(), sheets());
    ui::save_later("components check", cache_file(), cache().text);
}

bool is_agent(const component::Component& c)
{
    return c.place == component::Place::Module && c.module.tid == sysmodule::AGENT_TID;
}

std::string name_of(const Entry& e, const std::string& version)
{
    if (e.named) return e.named(version);
    return version.empty() ? e.title : e.title + " " + version;
}

void record(const Entry& e, const char* what)
{
    if (e.record) e.record(what);
}

bool allowed(const Entry& e)
{
    if (is_agent(e.component) && !agent_manage_flow::allowed()) return false;
    return !e.allowed || e.allowed();
}

// The bell: one entry per component that has something to say, gone with it.
void tell_bell()
{
    const std::vector<const Entry*> shown = entries();
    for (const Entry& e : s_entries) {
        const std::string id = "component_" + e.component.id;
        const bool        here = std::find(shown.begin(), shown.end(), &e) != shown.end();
        const Facts       f = here ? facts(e) : Facts{};
        const View        v = here ? component_logic::view(f) : View{};
        if (!v.attention) {
            notices::clear(id);
            continue;
        }
        const bool restart = v.status == component_logic::Status::Restart;
        klog::debug("component", "{}: said in the bell ({})", e.component.id, restart ? "restart" : v.version);
        notices::set(id, restart ? notices::Level::Action : notices::Level::Info,
                     restart ? kit_text::str("component/restart") : kit_text::str("component/notice_update", e.title + " " + v.version),
                     restart ? kit_text::str("component/notice_restart_text", name_of(e, version_text(f.installed)))
                             : kit_text::str("component/notice_update_text", version_text(f.installed)),
                     kit_text::str("component/notice_open"), [which = e.component.id]() { open(which); },
                     restart ? "" : v.version);
    }
}

void changed()
{
    // Off the stack of the cell that asked for it: the screens build their rows again.
    aurore::sync([]() {
        tell_bell();
        changes().notify();
        // A module installed or removed: its line in the pack installer's list follows.
        pack_keep_flow::sync();
    });
}

// One change at a time; the gate is asked here, once.
const Entry* begin(const std::string& id, bool ask = true)
{
    const Entry* e = find(id);
    if (!e) return nullptr;
    if (busy()) {
        klog::debug("component", "{}: refused, a change is under way", id);
        ui::notify(kit_text::str("component/busy"), ui::Toast::Refused);
        return nullptr;
    }
    if (ask && !allowed(*e)) {
        klog::info("component", "{}: stopped by the app's gate", id);
        return nullptr;
    }
    return e;
}

// How a change ended, whatever it went through.
struct End
{
    enum What
    {
        Done,
        PutBack,   // it did not work: the one before is back (or, the first time, nothing is left)
        Failed,    // nothing changed
    } what = Failed;
    bool        update = false;
    bool        no_answer = false;
    std::string why;
};

void finish(const Entry& e, const std::string& before, const sysmodule::Bundle& bundle, const End& end)
{
    s_busy = false;
    const std::string version = component_logic::version_label(bundle.version, bundle.channel, bundle.commit);
    const std::string named = name_of(e, version);
    switch (end.what) {
        case End::Done:
            klog::info("component", "{}: {} in place (it was {})", e.component.id, version, before.empty() ? "not installed" : before);
            if (e.component.at_boot) {
                // A second change before the restart: the console still runs the first one's.
                if (s_placed.insert(e.component.id).second) s_before[e.component.id] = before;
                else if (s_before[e.component.id] == version) s_placed.erase(e.component.id);   // back to what runs
                ui::notify(kit_text::str("component/done_restart", named), ui::Toast::Done);
            } else {
                ui::notify(kit_text::str("component/done", named), ui::Toast::Done);
            }
            break;
        case End::PutBack:
            klog::warn("component", "{}: {} did not work, {} back: {}", e.component.id, version, before.empty() ? "nothing" : before, end.why);
            ui::notice("alert", ui::Check::Bad,
                       end.no_answer ? kit_text::str("component/no_answer", named) : kit_text::str("component/not_started", named),
                       (end.no_answer ? "" : text::capitalise_ascii(end.why) + "\n\n") +
                           (end.update ? kit_text::str("component/put_back", before, version) : kit_text::str("component/put_back_none")));
            break;
        case End::Failed:
            klog::error("component", "{}: {} not put in place: {}", e.component.id, version, end.why);
            ui::notice("alert", ui::Check::Bad, kit_text::str("component/failed", named),
                       text::capitalise_ascii(end.why) + "\n\n" + kit_text::str("component/failed_text"));
            break;
    }
    changed();
}

// Puts `bundle` in place: the agent through its own flow (stopped, swapped,
// started, asked whether it answers, else the one before put back), a module that
// acts at boot and a file as they are. `then` once it is over, before it is said.
void place(const Entry& e, const sysmodule::Bundle& bundle, std::function<void()> then)
{
    const component::Component c = chosen(e);
    const sysmodule::State     had = component_install::state(paths::sd_root(), c);
    const std::string          before = had.installed ? version_text(had) : "";
    const std::string          id = e.component.id;
    klog::info("component", "{}: putting {} in place ({}, over {})", id, bundle.version, bundle.channel, before.empty() ? "nothing" : before);
    const auto over = [id, before, bundle, then](const End& end) {
        if (then) then();
        // The app may have given its list again meanwhile (another language).
        if (const Entry* now = find(id)) finish(*now, before, bundle, end);
        else s_busy = false;
    };
    if (is_agent(c)) {
        const bool started = agent_manage_flow::put(bundle, [over](const sysmodule_flow::Outcome& o) {
            End end;
            end.what = o.end == sysmodule::Step::Done ? End::Done : o.end == sysmodule::Step::RolledBack ? End::PutBack : End::Failed;
            end.update = o.update;
            end.no_answer = o.why == kit_text::str("agent/no_answer");
            end.why = o.why;
            over(end);
        });
        if (!started) over({ End::Failed, had.installed, false, kit_text::str("component/busy") });
        return;
    }
    // Drawn first, then done: the copy holds the UI thread.
    aurore::delay(100, [id, c, bundle, had, over]() {
        End end;
        end.update = had.installed;
        {
            critical_section::Guard critical("component");   // not cut halfway through
            std::string warning;
            if (c.place == component::Place::Module) {
                const auto done = sysmodule::install(paths::sd_root(), c.module, bundle, false);   // seen working at the next start only
                end.what = done ? End::Done : End::Failed;
                end.why = done ? "" : done.error();
                warning = done ? done->warning : "";
            } else {
                const auto done = component_install::install_file(paths::sd_root(), c, bundle);
                end.what = done ? End::Done : End::Failed;
                end.why = done ? "" : done.error();
            }
            if (!warning.empty()) klog::warn("component", "{}: in place, {}", id, warning);
        }
        if (const Entry* now = find(id)) record(*now, end.what == End::Failed ? "failed" : end.update ? "updated" : "installed");
        over(end);
    });
}

// What a download left in the staging folder: it is on the console now, or it is of no use.
void clear_staged(const sysmodule::Bundle& b)
{
    if (b.nsp.empty()) return;
    const std::string folder = b.nsp.substr(0, b.nsp.find_last_of('/'));
    std::remove((folder + "/version.txt").c_str());
    std::remove(b.nsp.c_str());
}

// Downloads (`fetch`, on a worker thread) then puts in place, under one dialog.
using Fetch = std::function<std::expected<sysmodule::Bundle, std::string>(const std::shared_ptr<DownloadProgress>&)>;
void download_and_place(const Entry& e, const std::string& version, uint64_t size, Fetch fetch,
                        std::function<bool(const std::string& why)> refused = nullptr)
{
    s_busy = true;
    const std::string      id = e.component.id;
    const sysmodule::State had = component_install::state(paths::sd_root(), chosen(e));
    auto progress = std::make_shared<DownloadProgress>(
        DownloadProgress::Texts{ kit_text::str("component/downloading"), kit_text::str("component/installing"), e.title + " " + version,
                                 had.installed ? kit_text::str("component/replaces", version_text(had)) : "" },
        size);
    ui::in_background("component download", [id, version, progress, fetch = std::move(fetch), refused = std::move(refused)]() {
        keep_awake::Guard awake("component download");
        const auto got = fetch(progress);
        if (!got) klog::warn("component", "{}: {} not downloaded: {}", id, version, got.error());
        aurore::sync([id, version, progress, got, refused]() {
            const Entry* now = find(id);
            if (progress->was_cancelled() || !now) {
                klog::info("component", "{}: cancelled, nothing changed", id);
                s_busy = false;
                if (got) clear_staged(*got);
                ui::notify(kit_text::str("dev_build/cancelled"));
                return;
            }
            if (!got) {
                s_busy = false;
                progress->close();
                if (refused && refused(got.error())) return;
                ui::notice("alert", ui::Check::Bad, kit_text::str("component/failed", name_of(*now, version)),
                           text::capitalise_ascii(dev_build_flow::error_text(got.error())) + "\n\n" + kit_text::str("component/failed_text"));
                return;
            }
            progress->installing();
            place(*now, *got, [progress, bundle = *got]() {
                progress->close();
                clear_staged(bundle);
            });
        });
    });
}

// What the check asks and what it was told, off the UI thread.
struct Asked
{
    component::Component component;
    sysmodule::State     installed;
    sysmodule::Bundle    carried;
    std::string          app_version;
    Known                known;
    std::string          error;
};

void ask(Asked* a)
{
    const component::Component& c = a->component;
    const agent_release::Check  r = agent_release::check(c, a->installed, a->carried, a->app_version);
    klog::debug("component", "{}: latest release {} (contract {}, second {}), usable instead \"{}\", verdict {}{}", component::key(c), r.release.version,
                r.release.protocol, r.release.ipc, r.usable.version,
                std::to_underlying(r.verdict), r.error.empty() ? "" : ": " + r.error);
    if (r.verdict == agent_release::Verdict::NoRelease) {
        a->known = {};
        a->known.none = true;
        return;
    }
    if (r.verdict == agent_release::Verdict::Unknown) {
        a->error = r.error.empty() ? "?" : r.error;
        return;
    }
    const Known before = a->known;
    a->known = {};
    a->known.read = true;
    a->known.release = r.release;
    a->known.compat = r.compat;
    a->known.has_usable = r.has_usable;
    a->known.usable = r.usable;
    if (before.detailed && before.build.version == r.release.version && before.build.sha256 == r.release.sha256) {
        a->known.detailed = true;
        a->known.build = before.build;
        return;
    }
    a->known.detailed = agent_release::details(c, r.release, &a->known.build);
}

void say_checked(const std::vector<Asked>& asked)
{
    std::string error, news, held;
    size_t      failed = 0;
    for (const Asked& a : asked) {
        if (a.error.empty()) continue;
        error = a.error;
        failed++;
    }
    if (failed && failed == asked.size()) {
        ui::error(kit_text::str("component/check_failed", error));
        return;
    }
    for (const Entry* e : entries()) {
        const View v = component_logic::view(facts(*e));
        if (v.status == component_logic::Status::Update) news += (news.empty() ? "" : ", ") + e->title + " " + v.version;
        if (v.status == component_logic::Status::Incompatible && held.empty()) held = why_held(*e, v.held.version, v.held.why);
    }
    ui::notify(!news.empty() ? kit_text::str("component/check_found", news) : !held.empty() ? held : kit_text::str("component/check_nothing"));
}

// `name`: the build in question, as a sentence names it.
std::string held_text(const std::string& name, const compat::Answer& why)
{
    switch (why.word) {
        case compat::Word::AppVersion: return kit_text::str("component/note_app_version", name, why.app);
        case compat::Word::AppNewer: return kit_text::str("component/note_incompatible", name);
        case compat::Word::AppNotOut: return kit_text::str("component/note_app_not_out", name);
        case compat::Word::TooOld: return kit_text::str("component/note_too_old", name);
        case compat::Word::Fails: return kit_text::str("component/note_fails", name);
        case compat::Word::Same:
        case compat::Word::Untried:
        case compat::Word::Works: break;
    }
    return "";
}

// For the list of its builds and one build's page.
dev_build_flow::Target target_of(const Entry& e)
{
    const std::string id = e.component.id;
    const auto        with = [id](auto fn) {
        const Entry* now = find(id);
        using R = decltype(fn(*now));
        return now ? fn(*now) : R{};
    };
    dev_build_flow::Target t;
    t.component = chosen(e);
    t.name = e.title;
    t.note = kit_text::str(!e.component.takes_over.empty()           ? "component/choose_note_own"
                           : e.component.place == component::Place::Module ? "component/choose_note"
                                                                           : "component/choose_note_file");
    t.installed = [with](const dev_builds::Build& b) {
        return with([&b](const Entry& now) { return component_logic::is_installed(facts(now).installed, b); });
    };
    t.version = [with]() {
        return with([](const Entry& now) {
            const sysmodule::State s = facts(now).installed;
            // A number of its own says nothing next to the releases' tags.
            return s.installed && now.component.takes_over.empty() && sysmodule::is_release(s.channel) ? s.version : std::string();
        });
    };
    t.replaces = [with](const dev_builds::Build&) {
        return with([](const Entry& now) {
            const sysmodule::State s = facts(now).installed;
            if (!s.installed) return kit_text::str("component/build_new");
            return kit_text::str(now.component.place == component::Place::Module ? "component/build_replaces" : "component/build_replaces_file",
                                 version_text(s));
        });
    };
    t.previous = [with](std::string* label) {
        return with([label](const Entry& now) {
            const Facts             f = facts(now);
            const sysmodule::Bundle b = f.previous;
            if (b.present && label) *label = told_apart(now, f)[2];
            if (b.present && label && label->empty()) *label = kit_text::str("component/unknown_version");
            return b.present;
        });
    };
    t.go_back = [id]() { go_back(id); };
    t.install = [id](const dev_builds::Build& b) { install_build(id, b); };
    t.refusal = [with](const dev_builds::Build& b, const component::Manifest& m) {
        return with([&b, &m](const Entry& now) {
            dev_build_flow::Target::Refusal r;
            const sysmodule::State s = facts(now).installed;
            r.title = now.title + " " + component_logic::version_label(m.version, component_install::channel_of(b.kind), b.commit);
            r.facts.push_back({ kit_text::str("component/fact_installed"), s.installed ? version_text(s) : kit_text::str("component/not_installed") });
            for (const auto& f : contract_facts(now, m)) r.facts.push_back(f);
            // The document speaks of releases; a build of main or of a pull request has its last one's number.
            const std::string    release = b.kind == dev_builds::Kind::Release ? m.version : "";
            const compat::Answer why = compat::say(chosen(now), facts(now).known.compat, m.protocol, m.ipc, release, app::version());
            r.text = now.contract.why.empty() ? held_text(r.title, why) : now.contract.why;
            r.app_first = compat::app_first(why.word);
            return r;
        });
    };
    return t;
}
}   // namespace

std::vector<dev_build_flow::Target::Refusal::Fact> contract_facts(const Entry& e, const component::Manifest& m)
{
    const Contract& w = e.contract;
    const auto      plain = [](int n) { return kit_text::str("component/contract_value", n); };
    // The one that differs, of the agent's two.
    const component::Component& c = e.component;
    const bool second = c.ipc && m.protocol == c.contract;
    const int  its = second ? m.ipc : m.protocol, ours = second ? c.ipc : c.contract;
    return { { w.name.empty() ? kit_text::str("component/fact_contract") : w.name, w.value ? w.value(its) : plain(its), "cadran/coral" },
             { std::string(APP_NAME) + " " + app::version(), w.reads.empty() ? plain(ours) : w.reads },
             { kit_text::str("dev_build/fact_checksum"), m.sha256.substr(0, 16) + "…" } };
}

std::string why_held(const Entry& e, const std::string& version, const compat::Answer& why)
{
    if (compat::usable(why.word)) return "";
    return e.contract.why.empty() ? held_text(name_of(e, version), why) : e.contract.why;
}

std::string answer_text(const compat::Answer& a, const char** color)
{
    const char* ink = "cadran/coral";
    std::string text;
    switch (a.word) {
        case compat::Word::Same:
            ink = "cadran/teal";
            text = kit_text::str("component/fits");
            break;
        case compat::Word::Untried:
            ink = "cadran/text";
            text = kit_text::str("component/fits_untried");
            break;
        case compat::Word::Works:
            ink = "cadran/teal";
            text = kit_text::str("component/fits_tried");
            break;
        case compat::Word::Fails: text = kit_text::str("component/state_fails"); break;
        case compat::Word::AppVersion:
            ink = "cadran/amber";
            text = kit_text::str("component/state_app_version", a.app);
            break;
        case compat::Word::AppNotOut:
            ink = "cadran/text2";
            text = kit_text::str("component/state_app_not_out");
            break;
        case compat::Word::AppNewer:
            ink = "cadran/amber";
            text = kit_text::str("component/state_app_newer");
            break;
        case compat::Word::TooOld: text = kit_text::str("component/state_too_old"); break;
    }
    if (color) *color = ink;
    return text;
}

Entry agent_entry()
{
    Entry e;
    e.component = agent_manage_flow::sheet();
    e.icon = "bolt";
    e.title = kit_text::str("agent/title");
    e.named = [](const std::string& version) { return kit_text::str("component/agent_named", version); };
    e.about = kit_text::str("component/agent_about");
    e.update_note = [](const std::string& installed) { return kit_text::str("component/agent_update_note", installed); };
    e.remove_text = kit_text::str("agent/confirm_remove");
    e.carried = []() { return agent_manage_flow::status().bundle; };
    // The gate and the history are agent_manage_flow's hooks.
    return e;
}

Entry probe_entry()
{
    const bool switch2 = sys_platform_get_is_switch2();
    Entry      e;
    e.component = component::probe(switch2);
    e.icon = "activity";
    e.title = kit_text::str("component/probe_title");
    e.named = [](const std::string& version) { return kit_text::str("component/probe_named", version); };
    e.not_installed = kit_text::str("component/probe_not_installed");
    e.about = kit_text::str("component/probe_about");
    e.variants = { { "Switch", component::probe(false) }, { "Switch 2", component::probe(true) } };
    s_variant.try_emplace(e.component.id, switch2 ? 1 : 0);
    return e;
}

void set_more(std::function<More()> make) { s_more = std::move(make); }

More more() { return s_more ? s_more() : More{}; }

void set(std::vector<Entry> list)
{
    s_entries = std::move(list);
    // Read again against the sheets given.
    s_cache_read = false;
    klog::info("component", "{} component(s) followed", s_entries.size());
    for (const Entry& e : s_entries)
        klog::debug("component", "{}: contract {}, test builds {}, at boot {}, developer only {}", e.component.id, e.component.contract,
                    e.component.test_builds, e.component.at_boot, e.component.developer_only);
}

std::vector<const Entry*> entries()
{
    std::vector<const Entry*> shown;
    for (const Entry& e : s_entries)
        if (component::channel_open(e.component, component::Channel::Release, app::dev_mode())) shown.push_back(&e);
    return shown;
}

const Entry* find(const std::string& id)
{
    for (const Entry& e : s_entries)
        if (e.component.id == id) return &e;
    return nullptr;
}

const component::Component& chosen(const Entry& e)
{
    const auto it = s_variant.find(e.component.id);
    return it != s_variant.end() && it->second < e.variants.size() ? e.variants[it->second].component : e.component;
}

void choose_variant(const std::string& id, size_t index)
{
    const Entry* e = find(id);
    if (!e || index >= e->variants.size()) return;
    klog::info("component", "{}: the one for {}", id, e->variants[index].name);
    s_variant[id] = index;
    changed();
    // Nothing known of that one yet: asked now.
    if (!cache().found.contains(component::key(chosen(*e)))) check(true);
}

Facts facts(const Entry& e)
{
    Facts       f;
    std::string active;
    f.component = chosen(e);
    f.app_version = app::version();
    f.installed = component_install::state(paths::sd_root(), f.component);
    if (e.carried) f.carried = e.carried();
    if (f.component.place == component::Place::Module) {
        f.previous = sysmodule::previous(paths::sd_root(), f.component.module);
        if (f.component.module.resident) f.running = sysmodule_running(f.component.module.tid, nullptr);
    }
    f.restart_pending = e.restart_pending ? e.restart_pending(&active) : s_placed.contains(e.component.id);
    if (const auto it = cache().found.find(component::key(f.component)); it != cache().found.end()) f.known = it->second;
    klog::verbose("component", "{}: card {} ({} {} {}), carried {} ({} {} {}), kept {}, known {}, running {}, restart {}", component::key(f.component),
                  f.installed.version, f.installed.channel, f.installed.commit, f.installed.date, f.carried.version, f.carried.channel,
                  f.carried.commit, f.carried.date, f.previous.version, f.known.release.version, f.running,
                  f.restart_pending);
    return f;
}

std::vector<std::string> told_apart(const Entry& e, const Facts& f)
{
    const auto label = [](const std::string& version, const std::string& channel, const std::string& commit) {
        return component_logic::version_label(version, channel, commit);
    };
    component_logic::Shown active;
    if (e.active_build) active = e.active_build();
    active.label = active_version(e);
    return component_logic::tell_apart({
        { label(f.installed.version, f.installed.channel, f.installed.commit), f.installed.sha256, f.installed.commit },
        active,
        { label(f.previous.version, f.previous.channel, f.previous.commit), f.previous.sha256, f.previous.commit },
    });
}

std::string active_version(const Entry& e)
{
    std::string active;
    if (e.restart_pending) return e.restart_pending(&active) ? active : "";
    const auto it = s_before.find(e.component.id);
    return it == s_before.end() ? "" : it->second;
}

Listeners& changes()
{
    static Listeners l;
    return l;
}

void open()
{
    aurore::Application::pushActivity(new ComponentsActivity());
}

void open(const std::string& id)
{
    if (find(id)) aurore::Application::pushActivity(new ComponentActivity(id));
}

bool checking()
{
    return s_checking;
}

std::string last_checked()
{
    return cache().checked;
}

void check(bool quiet)
{
    if (!quiet) ui::notify(kit_text::str("component/checking"));
    if (s_checking) return;
    auto asked = std::make_shared<std::vector<Asked>>();
    for (const Entry* e : entries()) {
        const Facts f = facts(*e);
        asked->push_back({ f.component, f.installed, f.carried, f.app_version, f.known, "" });
    }
    if (asked->empty()) return;
    s_checking = true;
    klog::info("component", "checking {} component(s){}", asked->size(), quiet ? ", quietly" : "");
    ui::in_background("components check", [asked, quiet, today = ui::today_date()]() {
        for (Asked& a : *asked) ask(&a);
        aurore::sync([asked, quiet, today]() {
            s_checking = false;
            bool answered = false;
            for (const Asked& a : *asked) {
                if (!a.error.empty()) continue;
                answered = true;
                cache().found[component::key(a.component)] = a.known;
            }
            if (answered) {
                cache().checked = today;
                keep_cache();
            }
            if (!quiet) say_checked(*asked);
            changed();
        });
    });
}

namespace
{
void read_at_start()
{
    tell_bell();
    const bool due = component_logic::check_due(cache(), ui::today_date(), kit_settings::get().update_daily);
    klog::debug("component", "start-up: last check \"{}\", due {}", cache().checked, due);
    if (due) check(true);
}
}   // namespace

void at_start()
{
    // The files of the components are read and hashed off the UI thread (more
    // than 100 ms each on a console); the bell then finds them known.
    auto files = std::make_shared<std::vector<component::Component>>();
    for (const Entry* e : entries()) files->push_back(chosen(*e));
    pack_keep_flow::sync();
    ui::in_background("components read", [files, root = paths::sd_root()]() {
        const auto from = std::chrono::steady_clock::now();
        for (const component::Component& c : *files) {
            component_install::state(root, c);
            if (c.place == component::Place::Module) sysmodule::previous(root, c.module);
        }
        klog::debug("component", "start-up: {} component(s) read in {} ms", files->size(),
                    std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - from).count());
        aurore::sync(read_at_start);
    });
}

std::string version_text(const sysmodule::State& s)
{
    const std::string label = component_logic::version_label(s.version, s.channel, s.commit);
    return label.empty() ? kit_text::str("component/unknown_version") : label;
}

std::string summary(const Entry& e, const char** color)
{
    using component_logic::Status;
    const Facts f = facts(e);
    const View  v = component_logic::view(f);
    const char* ink = "cadran/text2";
    std::string text;
    if (!f.installed.installed) {
        text = e.not_installed.empty() ? kit_text::str("component/not_installed") : e.not_installed;
    } else {
        text = version_text(f.installed);
        if (f.component.module.resident && f.component.place == component::Place::Module) {
            // Of an unknown version: whether it runs is what there is to say.
            const bool unknown = text == kit_text::str("component/unknown_version");
            text = unknown ? kit_text::str(f.running ? "component/tag_running" : "component/tag_stopped")
                           : kit_text::str(f.running ? "component/short_running" : "component/short_stopped", text);
        }
        switch (v.status) {
            case Status::Update:
                text += " · " + kit_text::str("component/short_available", v.version);
                if (!v.set_aside) ink = "cadran/amber";
                break;
            case Status::Restart:
                text += " · " + kit_text::str("component/short_restart");
                ink = "cadran/amber";
                break;
            case Status::Incompatible:
                text += " · " + (v.held.why.word == compat::Word::AppVersion ? kit_text::str("component/short_app_version", v.version, v.held.why.app)
                                                                             : kit_text::str("component/short_incompatible", v.version));
                if (v.held_installed) ink = "cadran/amber";
                break;
            case Status::UpToDate:
                text += " · " + kit_text::str("component/short_current");
                ink = "cadran/teal";
                break;
            case Status::NotInstalled:
            case Status::Installed:
            case Status::TestBuild: break;
        }
    }
    if (color) *color = ink;
    return text;
}

int attention()
{
    int n = 0;
    for (const Entry* e : entries()) n += component_logic::view(facts(*e)).attention ? 1 : 0;
    return n;
}

bool busy()
{
    return s_busy || agent_manage_flow::busy();
}

void install(const std::string& id)
{
    const Entry* e = begin(id);
    if (!e) return;
    const Facts f = facts(*e);
    const View  v = component_logic::view(f);
    klog::info("component", "{}: {} asked ({})", id, v.version, v.from == From::Carried ? "carried" : v.from == From::Release ? "release" : "nothing");
    if (v.from == From::None) return;
    if (v.from == From::Carried) {
        s_busy = true;
        auto progress = std::make_shared<DownloadProgress>(
            DownloadProgress::Texts{ kit_text::str("component/installing"), kit_text::str("component/installing"), e->title + " " + v.version, "" }, 0);
        progress->installing();
        place(*e, f.carried, [progress]() { progress->close(); });
        return;
    }
    const component::Component c = f.component;
    const component::Manifest  release = v.release;
    const uint64_t             size = release.size ? release.size : f.known.detailed && f.known.build.sha256 == release.sha256 ? f.known.build.size : 0;
    download_and_place(*e, v.version, size,
                       [c, release, dir = staging_dir()](const std::shared_ptr<DownloadProgress>& progress) -> std::expected<sysmodule::Bundle, std::string> {
                           const std::string why = agent_release::download(
                               c, release, dir, [&progress](uint64_t done, uint64_t total) { progress->received(done, total); },
                               progress->cancel_flag());
                           if (!why.empty()) return std::unexpected(why);
                           return component_install::staged(c, dir);
                       });
}

void install_build(const std::string& id, const dev_builds::Build& b)
{
    const auto go = [id, b]() {
        const Entry* e = begin(id);
        if (!e) return;
        const component::Component c = chosen(*e);
        // A release's tag is not the number of a component numbered on its own.
        const std::string version = c.takes_over.empty() || b.kind != dev_builds::Kind::Release
                                        ? component_logic::version_label(b.version, component_install::channel_of(b.kind), b.commit)
                                        : "";
        klog::info("component", "{}: {} picked", id, b.version);
        auto manifest = std::make_shared<component::Manifest>();
        download_and_place(
            *e, version, b.size,
            [c, b, manifest, dir = staging_dir()](const std::shared_ptr<DownloadProgress>& progress) {
                return component_install::fetch(c, b, dir, [&progress](uint64_t done, uint64_t total) { progress->received(done, total); },
                                                progress->cancel_flag(), manifest.get());
            },
            [b, manifest](const std::string& why) {
                // Its page says it, and offers the app's update.
                if (why != dev_builds::OTHER_CONTRACT || manifest->version.empty()) return false;
                DevBuildActivity::refused(b, *manifest);
                return true;
            });
    };
    if (b.sha256.empty()) {
        ui::info(kit_text::str("dev_build/no_digest"));
        return;
    }
    const Entry* e = find(id);
    if (!e) return;
    const component::Channel channel = b.kind == dev_builds::Kind::Release ? component::Channel::Release : component::Channel::Main;
    if (!component::needs_warning(chosen(*e), channel)) {
        go();
        return;
    }
    // It runs while the console starts: how to get out of a bad one comes first.
    ui::confirm_danger(kit_text::str("component/boot_warning", e->title, component::folder_on_card(chosen(*e))),
                       kit_text::str("component/boot_warning_confirm"), go);
}

void go_back(const std::string& id)
{
    const Entry* e = find(id);
    if (!e) return;
    const Facts f = facts(*e);
    if (!f.previous.present) return;
    // One that says its contract, and another than this app's: not put back.
    if (!f.component.takes_over.empty() && f.previous.protocol > 0 && f.previous.protocol != f.component.contract) {
        ui::info(e->contract.why.empty() ? held_text(name_of(*e, f.previous.version), compat::say(f.component, f.known.compat, f.previous.protocol,
                                                                                               f.component.ipc, "", f.app_version))
                                         : e->contract.why);
        return;
    }
    const std::vector<std::string> told = told_apart(*e, f);
    const std::string              from = told[0].empty() ? version_text(f.installed) : told[0];
    std::string                    to = told[2];
    if (to.empty()) to = kit_text::str("component/unknown_version");
    ui::confirm(kit_text::str("component/back_body", from, to), kit_text::str("dev_build/back_confirm"),
                [id, bundle = f.previous]() {
                    const Entry* now = begin(id);
                    if (!now) return;
                    s_busy = true;
                    auto progress = std::make_shared<DownloadProgress>(
                        DownloadProgress::Texts{ kit_text::str("component/installing"), kit_text::str("component/installing"),
                                                 now->title + " " + component_logic::version_label(bundle.version, bundle.channel, bundle.commit), "" },
                        0);
                    progress->installing();
                    place(*now, bundle, [progress]() { progress->close(); });
                });
}

void remove(const std::string& id)
{
    const Entry* e = find(id);
    if (!e) return;
    ui::confirm_danger(e->remove_text.empty() ? kit_text::str("component/confirm_remove", e->title) : e->remove_text, kit_text::str("agent/remove"),
                       [id]() {
                           // The agent's flow asks its own gate.
                           const Entry* now = begin(id, false);
                           if (!now) return;
                           const component::Component c = chosen(*now);
                           if (is_agent(c)) {
                               agent_manage_flow::remove(changed);
                               return;
                           }
                           if (!allowed(*now)) return;
                           const auto done = c.place == component::Place::Module ? sysmodule::uninstall(paths::sd_root(), c.module)
                                                                                : component_install::remove_file(paths::sd_root(), c);
                           if (!done) {
                               klog::error("component", "{}: not removed: {}", id, done.error());
                               ui::error(kit_text::str("component/remove_failed", now->title, done.error()));
                           } else {
                               klog::info("component", "{}: removed", id);
                               s_placed.erase(id);
                               s_before.erase(id);
                               record(*now, "removed");
                               ui::notify(kit_text::str("component/removed", now->title), ui::Toast::Done);
                           }
                           changed();
                       });
}

void start_or_stop(const std::string& id)
{
    const Entry* e = begin(id, false);
    if (!e || !is_agent(e->component)) return;
    if (sysmodule_running(e->component.module.tid, nullptr)) agent_manage_flow::stop(changed);
    else agent_manage_flow::start(changed);
}

void set_at_boot(const std::string& id, bool on)
{
    const Entry* e = find(id);
    if (!e || !is_agent(e->component)) return;
    klog::info("component", "{}: starts with the console: {}", id, on);
    agent_manage_flow::set_at_boot(on);
    changed();   // refused by the gate, or not written: the switch goes back
}

void restart_console()
{
    ui::confirm(kit_text::str("component/restart_body"), kit_text::str("component/restart"), []() {
        if (busy()) {
            ui::notify(kit_text::str("component/busy"), ui::Toast::Refused);
            return;
        }
        klog::info("component", "restart of the console asked");
        // What waits for the SD card is written first.
        ui::in_background("restart", []() {
            ui::settle_writes();
            aurore::sync([]() {
                // Nothing after it runs: a journal without its end line would be
                // taken for a crash by the next start (session_log::unfinished()).
                session_log::end("console restart");
                if (platform_restart()) return;
                session_log::resume();
                klog::error("component", "the console did not restart");
                ui::error(kit_text::str("component/restart_failed"));
            });
        });
    });
}

void choose_version(const std::string& id)
{
    if (const Entry* e = find(id)) dev_build_flow::open(target_of(*e));
}

}   // namespace component_flow
