// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "activity/linked_apps_activity.hpp"

#include <ctime>
#include <utility>
#include <vector>

#include <aurore/cadran/ui/cadran_kit.hpp>
#include <aurore/cadran/ui/cadran_list.hpp>

#include "action/linked_apps_flow.hpp"
#include "bl_grants.h"
#include "core/local_time.h"
#include "kit_text.hpp"
#include "ui/ui.hpp"
#include "util/klog.hpp"
#include "util/paths.hpp"
#include "view/server_card.hpp"

using linked_apps_logic::App;
using linked_apps_logic::JournalEntry;
using linked_apps_logic::Request;
using linked_apps_logic::Saved;
using linked_apps_logic::State;

namespace
{
int64_t posix_now()
{
    u64 now = 0;
    time_local_now(&now, nullptr);
    return (int64_t)now;
}

// The lines of a screen, with their icons, then put in `root` in one go.
struct Column
{
    aurore::Box*                                     box = new aurore::Box(aurore::Axis::COLUMN);
    std::vector<std::pair<const char*, const char*>> icons;
    std::vector<std::string>                         ids;   // kept for `icons`

    Column()
    {
        box->setAlignItems(aurore::AlignItems::STRETCH);
        ids.reserve(64);
    }
    void header(const std::string& title)
    {
        auto* h = new aurore::Header();
        h->setTitle(title);
        if (!box->getChildren().empty()) h->setMarginTop(18);   // clear of the focus ring above
        box->addView(h);
    }
    void note(const std::string& text, const char* color = "cadran/text3")
    {
        aurore::Label* l = server_card::add_label(box, text, cadran::kit::TEXT_META, color, 6);
        l->setMarginLeft(16);
        l->setMarginRight(16);
        l->setMarginBottom(12);
    }
    void add(aurore::DetailCell* cell, const std::string& id, const char* icon)
    {
        cell->setId(id);
        box->addView(cell);
        ids.push_back(id);
        icons.emplace_back(ids.back().c_str(), icon);
    }
    void line(const std::string& id, const char* icon, const std::string& text, const std::string& detail,
              std::function<void()> run = nullptr)
    {
        auto* cell = new aurore::DetailCell();
        cell->setText(text);
        cell->setDetailText(detail);
        if (run)
            cell->registerClickAction([run = std::move(run)](aurore::View*) {
                aurore::sync(run);
                return true;
            });
        add(cell, id, icon);
    }
    void toggle(const std::string& id, const char* icon, const std::string& text, bool on, std::function<void(bool)> changed)
    {
        auto* cell = new aurore::BooleanCell();
        cell->init(text, on, std::move(changed));
        add(cell, id, icon);
    }
    // In place of what `root` showed; the focus back on `focus`, else the first line.
    void put(aurore::Activity* screen, aurore::Box* root, const std::string& focus)
    {
        cadran::List(box, box).apply(icons);
        const bool mine = ui::has_focus(screen) || !aurore::Application::getCurrentFocus();
        ui::batch_layout(root, [this, root]() {
            root->clearViews(true);
            root->addView(box);
        });
        if (!mine) return;
        aurore::View* to = focus.empty() ? nullptr : box->getView(focus);
        if (!to) to = box->getDefaultFocus();
        if (to) aurore::Application::giveFocus(to);
    }
};

std::string launched_from(const std::string& identity)
{
    if (identity == BL_IDENTITY_HBL) return kit_text::str("linked/from_hbl");
    if (identity == BL_IDENTITY_UNKNOWN) return kit_text::str("linked/from_unknown");
    return kit_text::str("linked/from_title", identity);
}

// A date of the agent's record, as a person reads it.
std::string when_text(int64_t at)
{
    if (at <= 0) return kit_text::str("linked/when_unknown");
    char stamp[48];
    time_format_local((uint64_t)at, stamp, sizeof(stamp));
    return ui::moment_text(stamp);
}

// The agent's word for a refusal (agent_relay.c), said to a person; a word
// this build does not know is shown as it is.
std::string reason_text(const std::string& reason)
{
    static const std::pair<const char*, const char*> said[] = {
        { "app-too-old", "linked/why_app_too_old" },
        { "agent-too-old", "linked/why_agent_too_old" },
        { "name-invalid", "linked/why_name_invalid" },
        { "name-reserved", "linked/why_name_reserved" },
        { "pending", "linked/why_pending" },
        { "revoked", "linked/why_revoked" },
        { "other-program", "linked/why_other_program" },
        { "already-open", "linked/why_already_open" },
        { "no-room", "linked/why_no_room" },
        { "off", "linked/why_off" },
        { "bad-topic", "linked/why_bad_topic" },
        { "no-right", "linked/why_no_right" },
        { "too-large", "linked/why_too_large" },
        { "queue-full", "linked/why_queue_full" },
        { "too-many-retained", "linked/why_too_many_retained" },
        { "app not open", "linked/why_app_not_open" },
        { "no right to orders", "linked/why_no_right_orders" },
        { "queue full", "linked/why_queue_full" },
        { "too large or bad topic", "linked/why_too_large_or_topic" },
    };
    for (const auto& [word, key] : said)
        if (reason == word) return kit_text::str(key);
    return reason;
}

std::string content_text(const std::string& content)
{
    if (content == "(empty)") return kit_text::str("linked/content_empty");
    if (content == "(not text)") return kit_text::str("linked/content_binary");
    if (content.starts_with("(hidden:")) return kit_text::str("linked/content_hidden");
    return content;
}

// What happened, without the topic and the content.
std::string event_name(const JournalEntry& e)
{
    const auto yes_no = [](bool on) { return kit_text::str(on ? "linked/log_yes" : "linked/log_no"); };
    switch (e.kind) {
        case JournalEntry::Kind::Opened:
            return e.version.empty() ? kit_text::str("linked/log_opened") : kit_text::str("linked/log_opened_version", e.version);
        case JournalEntry::Kind::Refused: return kit_text::str("linked/log_refused", reason_text(e.reason));
        case JournalEntry::Kind::Published: return kit_text::str(e.waiting ? "linked/log_publish_waiting" : "linked/log_publish");
        case JournalEntry::Kind::PublishRefused: return kit_text::str("linked/log_publish_refused", reason_text(e.reason));
        case JournalEntry::Kind::OrderReceived: return kit_text::str("linked/log_order_received");
        case JournalEntry::Kind::OrderDropped: return kit_text::str("linked/log_order_dropped", reason_text(e.reason));
        case JournalEntry::Kind::OrderTaken: return kit_text::str("linked/log_order_taken");
        case JournalEntry::Kind::Rights: return kit_text::str("linked/log_rights", yes_no(e.publish), yes_no(e.orders));
        case JournalEntry::Kind::BackupHeld: return kit_text::str("linked/log_backup_held");
        case JournalEntry::Kind::BackupReleased: return kit_text::str("linked/log_backup_released");
        case JournalEntry::Kind::BackupRefused: return kit_text::str("linked/log_backup_refused");
        case JournalEntry::Kind::ShutdownRefused: return kit_text::str("linked/log_shutdown");
        case JournalEntry::Kind::Closed: return kit_text::str("linked/log_closed", e.published, e.taken);
        case JournalEntry::Kind::Ended: return kit_text::str("linked/log_ended", reason_text(e.reason));
        case JournalEntry::Kind::Emptied: return kit_text::str("linked/log_emptied");
        case JournalEntry::Kind::Other: break;
    }
    return kit_text::str("linked/log_other");
}

// The line of the list, or with `whole` the text its dialog shows.
std::string event_text(const JournalEntry& e, bool whole)
{
    const char* between = whole ? "\n" : " · ";
    std::string text    = event_name(e);
    if (!e.topic.empty()) text += between + e.topic;
    if (!e.content.empty()) text += between + content_text(e.content);
    if (whole && (e.unsent || e.untaken)) text += between + kit_text::str("linked/log_left", e.unsent, e.untaken);
    if (e.repeats) text += between + kit_text::str("linked/log_repeated", e.repeats);
    return text;
}

const char* event_icon(JournalEntry::Kind kind)
{
    switch (kind) {
        case JournalEntry::Kind::Opened:
        case JournalEntry::Kind::Published: return "wave";
        case JournalEntry::Kind::OrderReceived:
        case JournalEntry::Kind::OrderTaken: return "bell";
        case JournalEntry::Kind::Refused:
        case JournalEntry::Kind::PublishRefused:
        case JournalEntry::Kind::OrderDropped:
        case JournalEntry::Kind::BackupRefused:
        case JournalEntry::Kind::ShutdownRefused:
        case JournalEntry::Kind::Ended: return "stop";
        default: return "info";
    }
}

const char* agent_text(linked_apps_flow::Agent agent)
{
    switch (agent) {
        case linked_apps_flow::Agent::Absent:  return "linked/agent_absent";
        case linked_apps_flow::Agent::Stopped: return "linked/agent_stopped";
        case linked_apps_flow::Agent::Old:     return "linked/agent_old";
        default:                               return nullptr;
    }
}
}   // namespace

LinkedAppsActivity::Hooks& LinkedAppsActivity::hooks()
{
    static Hooks h;
    return h;
}

std::string LinkedAppsActivity::summary(const char** color)
{
    const State state = linked_apps_logic::load(paths::sd_root());
    size_t      allowed = 0;
    for (const App& app : state.apps) allowed += app.allowed ? 1 : 0;
    if (color) *color = !state.waiting.empty() ? "cadran/amber" : allowed ? "cadran/teal" : "cadran/text3";
    if (!state.waiting.empty()) return kit_text::str("linked/summary_waiting", state.waiting.size());
    if (allowed) return kit_text::str("linked/summary_allowed", allowed);
    return kit_text::str("linked/summary_none");
}

bool LinkedAppsActivity::waiting()
{
    return !linked_apps_logic::load(paths::sd_root()).waiting.empty();
}

settings_lines::Line LinkedAppsActivity::line(std::string id, std::function<bool()> may_open)
{
    settings_lines::Line line = settings_lines::opens(std::move(id), "shield", kit_text::str("linked/title"), []() { return summary(); },
                                                      [may_open = std::move(may_open)]() {
        if (may_open && !may_open()) {
            klog::info("link", "linked apps: not opened, the app said no");
            return;
        }
        klog::debug("link", "linked apps opened");
        aurore::Application::pushActivity(new LinkedAppsActivity());
    });
    line.todo = []() { return waiting(); };
    return line;
}

void LinkedAppsActivity::onContentAvailable()
{
    root->setPadding(10, 72, 32, 72);   // a screen's margins, as the other screens have
    this->build();
}

void LinkedAppsActivity::onResume()
{
    aurore::Activity::onResume();
    // Back from an app's page, or from the agent's.
    aurore::sync(ui::guarded(this->alive, [this]() { this->build(); }));
}

void LinkedAppsActivity::build(const std::string& focus)
{
    const State                   state = linked_apps_logic::load(paths::sd_root());
    const linked_apps_flow::Agent agent = linked_apps_flow::agent();
    klog::debug("linked", "screen: {} waiting, {} decided, agent {}{}", state.waiting.size(), state.apps.size(),
                (int)agent, state.newer ? ", a newer file" : "");
    // Where the focus was, when the screen is made again.
    std::string at = focus;
    if (at.empty() && ui::has_focus(this))
        if (aurore::View* now = aurore::Application::getCurrentFocus()) at = now->getId();

    Column column;
    column.note(kit_text::str("linked/intro"), "cadran/text2");
    column.note(kit_text::str("linked/warning"), "cadran/amber");
    if (const char* said = agent_text(agent)) {
        column.note(kit_text::str(said), "cadran/amber");
        if (hooks().open_agent) column.line("la_agent", "settings", kit_text::str("linked/agent_open"), "", hooks().open_agent);
    }
    if (state.newer) column.note(kit_text::str("linked/newer"), "cadran/amber");

    const auto open = [](const std::string& module, const std::string& identity, bool waiting) {
        aurore::Application::pushActivity(new LinkedAppActivity(module, identity, waiting));
    };
    if (!state.waiting.empty() && !state.newer) {
        column.header(kit_text::str("linked/waiting_header"));
        for (const Request& r : state.waiting)
            column.line("la_wait_" + r.module + "_" + r.identity, "bell", r.name,
                        kit_text::str(r.again ? "linked/wants_again" : "linked/wants"),
                        [open, module = r.module, identity = r.identity]() { open(module, identity, true); });
    }
    if (!state.apps.empty()) {
        column.header(kit_text::str("linked/apps_header"));
        for (const App& app : state.apps)
            column.line("la_app_" + app.module, app.allowed ? "check" : "stop", app.name,
                        kit_text::str(app.allowed ? "linked/allowed" : "linked/withdrawn"),
                        [open, module = app.module]() { open(module, "", false); });
    }
    if (state.apps.empty() && state.waiting.empty() && !state.newer) column.note(kit_text::str("linked/empty"));
    // The focus needs one.
    if (column.ids.empty())
        column.line("la_back", "chevron-left", kit_text::str("signin/back"), "", []() { aurore::Application::popActivity(); });
    column.put(this, root, at);
}

LinkedAppActivity::LinkedAppActivity(std::string app_module, std::string app_identity, bool is_waiting)
    : module(std::move(app_module)), identity(std::move(app_identity)), waiting(is_waiting)
{
}

void LinkedAppActivity::onContentAvailable()
{
    root->setPadding(10, 72, 32, 72);
    this->build();
}

bool LinkedAppActivity::allowed_to_change()
{
    const auto& allowed = LinkedAppsActivity::hooks().allowed;
    return !allowed || allowed();
}

bool LinkedAppActivity::said(Saved saved, const std::string& why)
{
    switch (saved) {
        case Saved::Ok:    return true;
        case Saved::Newer: ui::refuse(kit_text::str("linked/newer")); break;
        case Saved::Full:  ui::refuse(kit_text::str("linked/full")); break;
        case Saved::Gone:  break;   // shown by the screen made again
        case Saved::Card:  ui::refuse(kit_text::str("linked/error", why)); break;
    }
    if (saved != Saved::Gone) klog::warn("linked", "{} not saved: {} {}", module, (int)saved, why);
    return false;
}

void LinkedAppActivity::build(const std::string& focus)
{
    const State    state = linked_apps_logic::load(paths::sd_root());
    const Request* request = nullptr;
    const App*     app = nullptr;
    for (const Request& r : state.waiting)
        if (r.module == module && (!waiting || r.identity == identity)) request = &r;
    for (const App& a : state.apps)
        if (a.module == module) app = &a;
    // Answered or gone meanwhile: the decision, else nothing left to show.
    if (waiting && !request) waiting = false;
    if (!waiting && !app) {
        aurore::Application::popActivity();
        return;
    }

    Column            column;
    const std::string name = waiting ? request->name : app->name;
    column.header(name);
    column.line("la_id", "tag", kit_text::str("linked/id"), module);
    const auto change = [this](const char* id, std::function<Saved(std::string*)> write, const char* done) {
        std::string why;
        const Saved saved = write(&why);
        if (this->said(saved, why) && done) aurore::Application::notify(kit_text::str(done));
        aurore::sync(ui::guarded(this->alive, [this, focus = std::string(id)]() { this->build(focus); }));
    };
    const auto again_shown = [this](const char* id) {
        aurore::sync(ui::guarded(this->alive, [this, focus = std::string(id)]() { this->build(focus); }));
    };

    if (waiting) {
        const Request r = *request;
        if (!seeded) {
            // An app allowed already keeps what it may do.
            publish = r.again && app ? app->publish : true;
            orders  = r.again && app ? app->orders : true;
            seeded  = true;
        }
        if (!r.version.empty()) column.line("la_version", "info", kit_text::str("linked/version"), r.version);
        column.line("la_from", "gamepad", kit_text::str("linked/from"), launched_from(r.identity));
        if (r.first > 0) column.line("la_first", "calendar", kit_text::str("linked/first"), when_text(r.first));
        if (r.again) column.note(kit_text::str("linked/again_note"), "cadran/amber");
        column.header(kit_text::str("linked/rights"));
        column.toggle("la_publish", "wave", kit_text::str("linked/publish"), publish, [this](bool on) { publish = on; });
        column.toggle("la_orders", "bell", kit_text::str("linked/orders"), orders, [this](bool on) { orders = on; });
        column.note(kit_text::str("linked/rights_note"));
        column.line("la_allow", "check", kit_text::str("linked/allow"), "", [this, r, change]() {
            if (!this->allowed_to_change()) return;
            ui::confirm(kit_text::str("linked/allow_ask", r.name) + "\n\n" + kit_text::str("linked/warning"),
                        kit_text::str("linked/allow"), ui::guarded(this->alive, [this, r, change]() {
                            klog::info("linked", "{} allowed ({}), publish {}, orders {}", r.module, r.identity, publish, orders);
                            change("la_publish", [this, r](std::string* why) {
                                return linked_apps_logic::allow(paths::sd_root(), r, publish, orders, posix_now(), why);
                            }, "linked/done_allowed");
                        }));
        });
        // Refusing one more program of an allowed app would take it all back.
        if (!r.again)
            column.line("la_refuse", "stop", kit_text::str("linked/refuse"), "", [this, r, change]() {
                if (!this->allowed_to_change()) return;
                klog::info("linked", "{} refused ({})", r.module, r.identity);
                change("la_allow", [r](std::string* why) { return linked_apps_logic::refuse(paths::sd_root(), r, why); },
                       "linked/done_refused");
            });
    } else {
        const App a = *app;
        column.line("la_state", a.allowed ? "check" : "stop", kit_text::str("linked/state"),
                    kit_text::str(a.allowed ? "linked/allowed" : "linked/withdrawn"));
        // An agent too old keeps no record: what a newer one left would mislead.
        const bool recorded = state.recorded && linked_apps_flow::agent() != linked_apps_flow::Agent::Old;
        if (recorded) {
            column.line("la_last", "calendar", kit_text::str("linked/last"),
                        a.has_last ? when_text(a.last) : kit_text::str("linked/no_activity"));
            if (a.has_refused) column.line("la_last_refused", "stop", kit_text::str("linked/last_refused"), when_text(a.refused));
            if (!a.has_last && state.since > 0) column.note(kit_text::str("linked/since", when_text(state.since)));
        }
        if (a.allowed) {
            column.header(kit_text::str("linked/rights"));
            const auto rights = [this, change, again_shown](const char* id, bool publish_now, bool orders_now) {
                if (!this->allowed_to_change()) return again_shown(id);
                klog::info("linked", "{}: publish {}, orders {}", module, publish_now, orders_now);
                change(id, [this, publish_now, orders_now](std::string* why) {
                    return linked_apps_logic::set_rights(paths::sd_root(), module, publish_now, orders_now, why);
                }, nullptr);
            };
            column.toggle("la_publish", "wave", kit_text::str("linked/publish"), a.publish,
                          [rights, a](bool on) { rights("la_publish", on, a.orders); });
            column.toggle("la_orders", "bell", kit_text::str("linked/orders"), a.orders,
                          [rights, a](bool on) { rights("la_orders", a.publish, on); });
            column.note(kit_text::str("linked/rights_note"));
            column.line("la_withdraw", "stop", kit_text::str("linked/withdraw"), "", [this, a, change]() {
                if (!this->allowed_to_change()) return;
                ui::confirm_danger(kit_text::str("linked/withdraw_ask", a.name), kit_text::str("linked/withdraw"),
                                   ui::guarded(this->alive, [this, change]() {
                                       klog::info("linked", "{} withdrawn", module);
                                       change("la_again", [this](std::string* why) {
                                           return linked_apps_logic::set_allowed(paths::sd_root(), module, false, why);
                                       }, "linked/done_withdrawn");
                                   }));
            });
        } else {
            column.line("la_again", "check", kit_text::str("linked/allow_again"), "", [this, a, change]() {
                if (!this->allowed_to_change()) return;
                ui::confirm(kit_text::str("linked/allow_ask", a.name) + "\n\n" + kit_text::str("linked/warning"),
                            kit_text::str("linked/allow"), ui::guarded(this->alive, [this, change]() {
                                klog::info("linked", "{} allowed again", module);
                                change("la_publish", [this](std::string* why) {
                                    return linked_apps_logic::set_allowed(paths::sd_root(), module, true, why);
                                }, "linked/done_allowed");
                            }));
            });
        }
        const std::vector<JournalEntry> events = linked_apps_logic::journal(paths::sd_root(), module);
        klog::debug("linked", "{}: activity {}, {} journal line(s)", module, recorded ? "recorded" : "not recorded", events.size());
        if (!events.empty()) {
            column.header(kit_text::str("linked/journal"));
            column.note(kit_text::str("linked/journal_note"));
            for (size_t i = 0; i < events.size(); i++) {
                const JournalEntry&      e    = events[i];
                const std::string full = (e.time.empty() ? std::string() : e.time + " · ") + event_text(e, true);
                column.line("la_log_" + std::to_string(i), event_icon(e.kind), event_text(e, false), e.time,
                            [full]() { ui::info(full); });
            }
        }
    }
    column.put(this, root, focus);
}
