// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "action/update_flow.hpp"

#include <algorithm>
#include <iterator>
#include <chrono>
#include <string_view>

#include "action/dev_build_flow.hpp"
#include "action/notices.hpp"
#include "action/updates_for_all.hpp"
#include "activity/update_activity.hpp"
#include "kit_app.hpp"
#include "kit_text.hpp"
#include "ui/app_hooks.hpp"
#include "ui/ui.hpp"
#include "kit_settings.hpp"
#include "util/date.hpp"
#include "util/klog.hpp"
#include "util/launcher.hpp"
#include "util/app_nro.hpp"
#include "util/sphaira_entry.hpp"

using namespace aurore::literals;

namespace update_flow
{

namespace
{
// The values of About › Update with, in the order listed ("" is none chosen).
constexpr std::string_view METHODS[] = { "inplace", "auto", "sphaira", "appstore", "manual" };

// The start-up screen waits for what is in front of the main screen (first
// steps, What's new, a question) to close: tried every 2 s, for a minute.
constexpr long WAIT_STEP_MS = 2000;
constexpr int  WAIT_STEPS   = 30;

bool  s_checking = false;   // the release's details or the store's version asked
bool  s_check_running = false;   // the update check: one at a time, whoever started it
bool  s_checked = false;    // s_offer is this session's, from the server
Offer s_offer;              // the last check's, for update_now()
// Those waiting for the check under way: each told its result.
std::vector<std::function<void(const Offer&)>> s_waiting;

// A Switch 2 updates in place or by hand: the stores' listings download the
// release zip, which is the Switch's.
bool offered(std::string_view method)
{
    return !app_nro::SWITCH2_BUILD || method == "inplace" || method == "manual";
}

// The way chosen, as this console can follow it ("" when none was chosen).
std::string chosen_method()
{
    const std::string& via = kit_settings::get().update_via;
    return via.empty() || offered(via) ? via : "inplace";
}

bool busy()
{
    return s_checking || s_check_running;
}

std::string store_name(launcher::Store store)
{
    switch (store) {
        case launcher::Store::Sphaira:  return "sphaira";
        case launcher::Store::AppStore: return kit_text::str("update/appstore");
        default:                        return "";
    }
}

const char* verdict_name(update::Verdict v)
{
    switch (v) {
        case update::Verdict::UpToDate:        return "up to date";
        case update::Verdict::NoRelease:       return "no release";
        case update::Verdict::UpdateSupports:  return "newer, supports this firmware";
        case update::Verdict::UpdateNoSupport: return "newer, firmware not supported yet";
        default:                               return "unknown";
    }
}

bool newer(const update::Result& r)
{
    return r.verdict == update::Verdict::UpdateSupports || r.verdict == update::Verdict::UpdateNoSupport;
}

update::Snooze snooze()
{
    const auto& cfg = kit_settings::get();
    return update::Snooze{ cfg.update_snooze_version, cfg.update_snooze_until };
}

void show_result(const Offer& o)
{
    klog::debug("update", "result shown: {}{}", verdict_name(o.result.verdict),
                o.result.verdict == update::Verdict::Unknown ? " (" + o.result.error + ")" : "");
    switch (o.result.verdict) {
        case update::Verdict::UpdateSupports:
        case update::Verdict::UpdateNoSupport:
            UpdateActivity::show(o);
            break;
        case update::Verdict::UpToDate:
            ui::info(kit_text::str("update/up_to_date", app::version()));
            break;
        case update::Verdict::NoRelease:
            ui::info(kit_text::str("update/no_release", app::version()));
            break;
        default:
            ui::error(kit_text::str("update/failed", o.result.error));
            break;
    }
}

// The notifications' entry for a newer version `latest` ("" or not
// newer: none). Information: Later on the update screen does not hide it.
void note_latest(const std::string& latest)
{
    if (latest.empty() || update::compare_versions(latest, app::version()) <= 0) {
        klog::verbose("update", "notice cleared (latest '{}', running {})", latest, app::version());
        notices::clear("update");
        return;
    }
    klog::debug("update", "notice set for {} (running {})", latest, app::version());
    notices::set("update", notices::Level::Info, kit_text::str("update/headline", latest),
                 kit_text::str("update/running", app::version()), kit_text::str("update/update"), []() { update_now(); }, latest);
}

// Remembers the day of a check that reached the server, and what it found.
void record_check(const update::Result& r)
{
    if (r.verdict == update::Verdict::Unknown) {
        klog::debug("update", "check not recorded: the server was not reached");
        return;
    }
    klog::debug("update", "check recorded: {}, latest '{}'", verdict_name(r.verdict), r.latest.version);
    note_latest(r.verdict == update::Verdict::NoRelease ? "" : r.latest.version);
    auto& cfg = kit_settings::get();
    cfg.update_checked = ui::today_date();
    cfg.update_latest  = r.verdict == update::Verdict::NoRelease ? "" : r.latest.version;
    ui::save_config();
}

// Asks the server (or joins the request under way), then tells `done`.
void run_check(std::function<void(const Offer&)> done)
{
    s_waiting.push_back(std::move(done));
    if (s_check_running) {
        klog::debug("update", "check already under way, {} waiting", s_waiting.size());
        return;
    }
    s_check_running = true;
    const uint32_t fw = sysinfo_hos_version();
    klog::info("update", "checking for a newer release (running {}, firmware {}.{}.{})", app::version(), (fw >> 16) & 0xFF,
               (fw >> 8) & 0xFF, fw & 0xFF);
    ui::in_background("update check", [fw]() {
        const auto began = std::chrono::steady_clock::now();
        Offer o;
        o.result = update::check(fw);
        klog::info("update", "check answered: {} (latest '{}') in {} ms", verdict_name(o.result.verdict), o.result.latest.version,
                   std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - began).count());
        if (o.result.verdict == update::Verdict::Unknown) klog::warn("update", "check failed: {}", o.result.error);
        // The newer release's file and notes, for the update screen and an
        // update in place (shown without its notes when they cannot be read).
        if (newer(o.result)) {
            const auto release = dev_builds::fetch_release();
            if (release) o.release = *release;
            o.has_release = release && update::compare_versions(o.release.version, o.result.latest.version) == 0;
            if (release)
                klog::debug("update", "release details: {} (matches the check: {})", release->version, o.has_release);
            if (!release) aurore::Logger::warning("update: no release details ({})", release.error());
        }
        aurore::sync([o]() {
            s_check_running = false;
            s_offer = o;
            klog::verbose("update", "check done, telling {} waiting caller(s)", s_waiting.size());
            s_checked = o.result.verdict != update::Verdict::Unknown;
            record_check(o.result);
            std::vector<std::function<void(const Offer&)>> waiting;
            waiting.swap(s_waiting);
            for (const auto& tell : waiting) tell(o);
        });
        // Then the other Boréale homebrews', each a request of its own: the
        // answer above does not wait for them.
        updates_for_all::check(o.result);
    });
}

// Shows the start-up screen once `main` is on top, waiting for what is in
// front of it to close.
void show_when_free(aurore::Activity* main, const Offer& o, int steps_left)
{
    klog::verbose("update", "start-up screen: on top {}, {} step(s) left", ui::on_top(main), steps_left);
    if (ui::on_top(main)) {
        // Not after another screen of its own this start (First steps): the next.
        if (ui::claim_start_screen("the update screen")) UpdateActivity::show(o);
        return;
    }
    if (steps_left <= 0) {
        klog::debug("update", "start-up screen given up: still busy, next start");
        return;
    }
    // still busy: the next start-up
    aurore::delay(WAIT_STEP_MS, [main, o, steps_left]() { show_when_free(main, o, steps_left - 1); });
}

void install_in_place(const dev_builds::Build& b)
{
    klog::debug("update", "in place: asking to install {}", b.version);
    ui::confirm(kit_text::str("update/inplace_body", b.version), kit_text::str("update/inplace_confirm"),
                [b]() { dev_build_flow::install_now(b); });
}

void update_in_place()
{
    klog::debug("update", "in place requested (details known: {})", s_offer.has_release);
    if (s_offer.has_release && newer(s_offer.result)) {
        install_in_place(s_offer.release);
        return;
    }
    // The details could not be read during the check: fetched now.
    if (busy()) return;
    s_checking = true;
    ui::notify(kit_text::str("update/checking"));
    ui::in_background("update release", []() {
        auto release = dev_builds::fetch_release();
        if (release) klog::debug("update", "release fetched for the in-place update: {}", release->version);
        else klog::warn("update", "release not fetched: {}", release.error());
        aurore::sync([release]() {
            s_checking = false;
            if (!release) ui::error(kit_text::str("update/failed", release.error()));
            else if (update::compare_versions(release->version, app::version()) <= 0)
                ui::info(kit_text::str("update/up_to_date", app::version()));
            else install_in_place(*release);
        });
    });
}

// sphaira's GitHub menu has the app (sphaira_entry): it shows a release as
// soon as it is on GitHub, the store's review does not matter.
bool via_github(const launcher::Target& target)
{
    return target.store == launcher::Store::Sphaira && kit_settings::get().sphaira_entry
        && sphaira_entry::sphaira_found();
}

void hand_over(const launcher::Target& target, const std::string& manual)
{
    const std::string name = store_name(target.store);
    klog::debug("update", "hand over to {} (via GitHub entry: {})", name, via_github(target));
    const char* body = via_github(target) ? "update/open_body_github" : "update/open_body";
    ui::confirm(kit_text::str(body, name), kit_text::str("update/open_confirm", name),
                [target, manual, name]() {
                    const auto& may = ui::app_hooks::get().may_replace_self;
                    if (may && !may(true)) return;
                    const bool launched = launcher::launch(target);
                    klog::info("update", "{} launched: {}", name, launched);
                    if (launched) aurore::Application::quit();
                    else ui::info(manual);
                });
}

// Hands over to sphaira or the App Store; explains how to update by hand
// when neither can be opened. When the App Store installed the app, its
// catalogue is asked first: it publishes a release after a review, days
// after GitHub, and a store that still has the version installed would show
// nothing to update. Then the app offers to update itself instead.
void open_store()
{
    const launcher::Target target = launcher::find(chosen_method());
    klog::debug("update", "store route: via '{}', store {}, can launch {}, installed by a store {}", chosen_method(),
                store_name(target.store), launcher::can_launch(), launcher::installed_by_store());
    const std::string manual = kit_text::str("update/manual_body", std::string(app::repo_url()) + "/releases");
    if (target.store == launcher::Store::None || !launcher::can_launch()) {
        ui::info(manual);
        return;
    }
    const std::string latest = kit_settings::get().update_latest;
    if (latest.empty() || via_github(target) || !launcher::installed_by_store() || busy()) {
        hand_over(target, manual);
        return;
    }
    s_checking = true;
    ui::in_background("store version", [target, manual, latest]() {
        std::string err;
        const std::string listed = launcher::store_version(&err);
        klog::debug("update", "store lists '{}' (latest '{}'){}", listed, latest, err.empty() ? "" : ", " + err);
        aurore::sync([target, manual, latest, listed, err]() {
            s_checking = false;
            // Not known (offline, not listed yet): the store, as asked.
            if (listed.empty() || update::compare_versions(listed, latest) >= 0) {
                if (listed.empty()) aurore::Logger::warning("update: the store's version unknown ({})", err);
                hand_over(target, manual);
                return;
            }
            ui::confirm(kit_text::str("update/store_behind", store_name(launcher::Store::AppStore), listed, latest),
                        kit_text::str("update/store_behind_confirm"), []() { update_in_place(); });
        });
    });
}
}   // namespace

void check_now()
{
    // Pressing again while it runs says so, instead of starting another
    // request and stacking a second result dialog.
    ui::notify(kit_text::str("update/checking"));
    klog::debug("update", "check pressed (busy: {})", busy());
    if (busy()) return;
    run_check([](const Offer& o) { show_result(o); });
    if (const auto& also = ui::app_hooks::get().also_check) also();
}

void check_once(std::function<void(const Offer&)> done)
{
    klog::verbose("update", "check_once: already checked {}, running {}", s_checked, s_check_running);
    if (s_checked && !s_check_running) {
        // Next frame, as after a request.
        aurore::sync([done]() { done(s_offer); });
        return;
    }
    run_check(std::move(done));
}

void sync_sphaira_entry()
{
    const bool on = kit_settings::get().sphaira_entry;
    klog::verbose("update", "sphaira entry sync, wanted {}", on);
    ui::in_background("sphaira entry", [on]() {
        std::string err;
        const auto done = sphaira_entry::sync(on, &err);
        if (done == sphaira_entry::Outcome::Failed)
            aurore::Logger::warning("update: sphaira's GitHub entry not updated ({})", err);
        else if (done != sphaira_entry::Outcome::Unchanged)
            aurore::Logger::info("update: sphaira's GitHub entry {}", done == sphaira_entry::Outcome::Written ? "written" : "removed");
    });
}

void at_start(aurore::Activity* main)
{
    sync_sphaira_entry();
    const auto& cfg = kit_settings::get();
    const std::string today = ui::today_date();
    const bool pending = update::offer_at_start(cfg.update_latest, app::version(), snooze(), today);
    const bool due = cfg.update_daily && cfg.update_checked != today;
    klog::debug("update", "start-up: offer pending {}, daily check due {} (last {}, known latest '{}')", pending, due, cfg.update_checked,
                cfg.update_latest);
    note_latest(cfg.update_latest);   // what the last check found, until the next one
    if (const auto& also = ui::app_hooks::get().also_at_start) also();
    if (s_checking || !(pending || due)) return;
    // Quietly: only a newer version, not postponed, is worth a word.
    check_once([main, today](const Offer& o) {
        if (newer(o.result) && update::offer_at_start(o.result.latest.version, app::version(), snooze(), today))
            show_when_free(main, o, WAIT_STEPS);
    });
}

void update_now()
{
    const std::string via = chosen_method();
    klog::debug("update", "update now via '{}'", via);
    if (via.empty()) choose_method([]() { update_now(); }, true);
    else if (via == "inplace") update_in_place();
    else open_store();
}

void choose_method(std::function<void()> then, bool first)
{
    // Installed by the App Store: updated where it came from, so the store's
    // record follows (sphaira, else the App Store: both read its catalogue).
    const std::string_view recommended = launcher::installed_by_store() && offered("auto") ? "auto" : METHODS[0];
    std::vector<std::string_view> methods;
    std::copy_if(std::begin(METHODS), std::end(METHODS), std::back_inserter(methods), offered);
    std::vector<std::string> labels;
    for (const std::string_view m : methods) {
        std::string label = kit_text::str("tools/update_via_values/" + std::string(m));
        if (first && m == recommended) label = kit_text::str("update/recommended", label);
        labels.push_back(label);
    }
    int selected = 0;
    const std::string via = chosen_method();
    for (size_t i = 0; i < methods.size(); i++)
        if (methods[i] == (via.empty() ? recommended : std::string_view(via))) selected = (int)i;
    ui::pick(first ? kit_text::str("update/method_title") : kit_text::str("tools/update_via"), labels, selected,
             [then, methods](int i) {
                 kit_settings::get().update_via = methods[i];
                 klog::info("update", "method chosen: {}", methods[i]);
                 ui::save_config();
                 if (then) then();
             });
}

std::string method_text()
{
    const std::string via = chosen_method();
    return via.empty() ? kit_text::str("tools/update_via_values/unset")
                       : kit_text::str("tools/update_via_values/" + via);
}

void postpone(const std::string& version, std::function<void()> done)
{
    static const int DAYS[] = { 1, 7, update::SNOOZE_MAX_DAYS };
    const std::vector<std::string> labels = { kit_text::str("update/later_day"), kit_text::str("update/later_week"),
                                              kit_text::str("update/later_days", update::SNOOZE_MAX_DAYS) };
    ui::pick(kit_text::str("update/later_title"), labels, 0, [version, done](int i) {
        const std::string until = date::add_days(ui::today_date(), DAYS[i]);
        klog::info("update", "{} postponed until {}", version, until.empty() ? "(no date)" : until);
        if (until.empty()) return;   // no date on the console clock: nothing to count from
        auto& cfg = kit_settings::get();
        cfg.update_snooze_version = version;
        cfg.update_snooze_until   = until;
        ui::save_config(kit_text::str("update/later_done", ui::day_text(until)));
        if (done) done();
    }, false);
}

std::string status_text(const update::Result& r, const std::string& firmware)
{
    switch (r.verdict) {
        case update::Verdict::UpdateSupports:
            return kit_text::str("fw_gate/status_supports", r.latest.version, firmware);
        case update::Verdict::UpdateNoSupport:
            return kit_text::str("fw_gate/status_no_support", r.latest.version, firmware);
        case update::Verdict::UpToDate:
        case update::Verdict::NoRelease:
            return kit_text::str("fw_gate/status_latest", app::version());
        default:
            return kit_text::str("fw_gate/status_unknown", r.error);
    }
}

std::string update_label()
{
    const std::string via = chosen_method();
    if (via.empty()) return kit_text::str("update/update");
    if (via == "inplace") return kit_text::str("update/update_now");
    const launcher::Target target = launcher::find(via);
    if (target.store == launcher::Store::None || !launcher::can_launch()) return kit_text::str("update/update_manual");
    return kit_text::str("update/update_with", store_name(target.store));
}


bool pending_at_start()
{
    return update::offer_at_start(kit_settings::get().update_latest, app::version(), snooze(), ui::today_date());
}

}   // namespace update_flow
