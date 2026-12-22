// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "action/notices.hpp"

#include <aurore.hpp>
#include <aurore/core/hook_types.hpp>
#include <aurore/core/timer.hpp>
#include <ctime>
#include <map>
#include <memory>
#include <optional>

#include "action/shared_bell_logic.hpp"
#include "activity/notices_activity.hpp"
#include "core/platform.h"
#include "kit_app.hpp"
#include "kit_settings.hpp"
#include "kit_text.hpp"
#include "ui/ui.hpp"
#include "util/klog.hpp"
#include "util/listeners.hpp"
#include "util/paths.hpp"

namespace notices
{

namespace
{
struct Act
{
    std::string           label;
    std::function<void()> run;
};

Setup                                   s_setup;
notice_logic::Store                     s_store;
std::map<std::string, Act>              s_actions;   // each entry's button, by id
Listeners                               s_listeners;
bool                                    s_published = false;   // publish() ran: the bell is written at each change
int                                     s_others    = 0;       // the other homebrews' to do or failed, as last read
int                                     s_reading   = 0;       // the last count asked for: an older one's answer is dropped
std::unique_ptr<aurore::RepeatingTimer> s_minute;
std::vector<notice_logic::Past>         s_recent;
std::string                             s_language;   // the main screen's, the last time it was built

notice_logic::Saved saved()
{
    auto& cfg = kit_settings::get();
    return { cfg.notices_read, cfg.notices_acked, cfg.notices_ack_remind, []() { return ui::today_date(); } };
}

// The bell as the other Boréale homebrews read it, written off the UI thread
// when it changed.
void write_shared_bell()
{
    std::vector<shared_bell_logic::Entry> entries;
    for (const notice_logic::Item& i : s_store.visible())
        entries.push_back({ i.id, i.level == Level::Action, i.title, i.detail, s_store.rules().tab_of(i.id) });
    const std::string file = shared_bell_logic::file(paths::sd_root());
    const std::string lang = aurore::Application::getLocale(), nro = app::self_path();
    klog::verbose("notices", "shared bell: {} entry(ies) in {}", entries.size(), lang);
    ui::write_later("shared bell", [entries, lang, nro, file]() {
        std::string before;
        paths::read_file(file, before);
        const std::string text = shared_bell_logic::text(entries, lang, nro, before, (int64_t)std::time(nullptr));
        if (text.empty()) {
            klog::verbose("notices", "shared bell unchanged ({} bytes)", before.size());
            return;
        }
        std::string why = "cannot make its folder";
        if (!paths::ensure_dir(file.substr(0, file.rfind('/'))) || !paths::atomic_write(file, text, &why))
            klog::warn("notices", "shared bell: {} not saved: {}", file, why);
        else
            klog::debug("notices", "shared bell written: {} -> {} bytes", before.size(), text.size());
    }, file);
}

void apply(const notice_logic::Change& change)
{
    if (change.saved) {
        const auto& cfg = kit_settings::get();
        klog::debug("notices", "saved: {} read, {} ignored", cfg.notices_read.size(), cfg.notices_acked.size());
        ui::save_config();
    }
    if (!change.shown) return;
    klog::verbose("notices", "changed: {} listed, {} to do", s_store.unread_count(), s_store.todo_count());
    if (s_published) write_shared_bell();
    s_listeners.notify();
}

bool kind_shown(const std::string& id)
{
    const std::string kind = s_store.rules().kind_of(id);
    return kind.empty() || !s_setup.kind_shown || s_setup.kind_shown(kind);
}

// Every toast is kept for the list, and made as before. For the whole run,
// whichever way it ends: detached, so no token is left to unplug from a list
// already destroyed.
void keep_toasts()
{
    static bool done = false;
    if (done) return;
    done = true;
    aurore::hooks().notice_sink.subscribe([](const aurore::Notice& notice) -> std::optional<bool> {
        // Not the list's own "nothing to see".
        if (notice.text != kit_text::str("notices/none"))
            notice_logic::remember_toast(s_recent, notice.text, (int64_t)std::time(nullptr));
        return std::nullopt;
    }).detach();
}

std::vector<Entry> with_actions(const std::vector<notice_logic::Item>& items)
{
    std::vector<Entry> out;
    for (const notice_logic::Item& item : items) {
        Entry e;
        e.item = item;
        if (const auto it = s_actions.find(item.id); it != s_actions.end()) {
            e.action_label = it->second.label;
            e.action       = it->second.run;
        }
        out.push_back(std::move(e));
    }
    return out;
}
}   // namespace

void start(Setup setup)
{
    // Set before the app said what it knows of its entries (a setting that
    // could not be read): set again, in their place.
    const std::vector<Entry> early = list();
    std::vector<std::string> prints;
    for (const Entry& e : early) prints.push_back(s_store.print_of(e.item.id));
    if (!early.empty()) klog::warn("notices", "{} entry(ies) set before the start: set again", early.size());
    s_setup = std::move(setup);
    s_store = notice_logic::Store(s_setup.rules);
    for (size_t i = 0; i < early.size(); i++) {
        const Entry& e = early[i];
        set(e.item.id, e.item.level, e.item.title, e.item.detail, e.action_label, e.action, prints[i]);
    }
    keep_toasts();
    const auto& cfg = kit_settings::get();
    klog::info("notices", "started: {} read and {} ignored remembered, {} badged tab(s)", cfg.notices_read.size(),
               cfg.notices_acked.size(), s_setup.tabs.size());
}

void set(const std::string& id, Level level, const std::string& title, const std::string& detail,
         const std::string& action_label, std::function<void()> action, const std::string& print)
{
    if (!kind_shown(id)) {
        klog::verbose("notices", "{}: its kind is turned off in Preferences", id);
        clear(id);
        return;
    }
    s_actions[id] = Act{ action ? action_label : "", std::move(action) };
    auto       memory = saved();
    const auto change = s_store.set(memory, id, level, title, detail, print);
    if (change.shown)
        klog::debug("notices", "{}: {} ({})", id, level == Level::Action ? "to do" : "for information",
                    s_store.acked(id) ? "ignored" : "listed");
    apply(change);
}

void clear(const std::string& id)
{
    s_actions.erase(id);
    const auto change = s_store.clear(id);
    if (change.shown) klog::debug("notices", "{}: cleared", id);
    apply(change);
}

void resolved(const std::string& id)
{
    s_actions.erase(id);
    auto       memory = saved();
    const auto change = s_store.resolved(memory, id);
    if (change.shown || change.saved) klog::debug("notices", "{}: over{}", id, change.saved ? ", forgotten" : "");
    apply(change);
}

void toggle(bool on, const std::string& id, Level level, const std::string& title, const std::string& detail,
            const std::string& action_label, std::function<void()> action, const std::string& print)
{
    if (on) set(id, level, title, detail, action_label, std::move(action), print);
    else clear(id);
}

void toggle_or_resolve(bool known, bool on, const std::string& id, Level level, const std::string& title,
                       const std::string& detail, const std::string& action_label, std::function<void()> action,
                       const std::string& print)
{
    if (known && !on) resolved(id);
    else toggle(on, id, level, title, detail, action_label, std::move(action), print);
}

std::string open_label(const std::string& tab)
{
    return kit_text::str("notices/open_tab", tab);
}

void dismiss(const std::string& id)
{
    auto       memory = saved();
    const auto change = s_store.dismiss(memory, id);
    if (change.shown) klog::info("notices", "{} read", id);
    apply(change);
}

void dismiss_all()
{
    notice_logic::Change all;
    int                  n = 0;
    auto                 memory = saved();
    for (const notice_logic::Item& item : s_store.visible()) {
        const auto change = s_store.dismiss(memory, item.id);
        all.shown |= change.shown;
        all.saved |= change.saved;
        n += change.shown;
    }
    klog::info("notices", "all read: {}", n);
    apply(all);
}

void acknowledge(const std::string& id)
{
    auto       memory = saved();
    const auto change = s_store.ack(memory, id);
    if (change.shown) klog::info("notices", "{} ignored", id);
    apply(change);
}

void reactivate(const std::string& id)
{
    auto       memory = saved();
    const auto change = s_store.unack(memory, id);
    if (change.shown) klog::info("notices", "{} counted again", id);
    apply(change);
}

bool can_ignore(const std::string& id) { return s_store.rules().ignorable(id); }

bool may_ignore()
{
    const bool allowed = !s_setup.may_ignore || s_setup.may_ignore();
    if (!allowed) klog::info("notices", "ignoring refused by the app");
    return allowed;
}

void recheck()
{
    auto memory = saved();
    apply(s_store.recheck(memory));
}

void apply_preferences()
{
    klog::debug("notices", "preferences changed: entries read again");
    for (const auto& items : { s_store.visible(), s_store.ignored() })
        for (const notice_logic::Item& item : items)
            if (!kind_shown(item.id)) clear(item.id);
    recheck();
    count_others();
    if (s_setup.refresh) s_setup.refresh();
}

std::vector<Entry> list() { return with_actions(s_store.visible()); }
std::vector<Entry> ignored() { return with_actions(s_store.ignored()); }

std::string ignored_until(const std::string& id)
{
    const auto& cfg = kit_settings::get();
    return notice_logic::ack_until(cfg.notices_acked, id, s_store.print_of(id), cfg.notices_ack_remind);
}

int bell_count() { return s_store.unread_count() + s_others; }
int todo_count() { return s_store.todo_count() + s_others; }
int action_count() { return s_store.action_count(); }
int info_count() { return s_store.info_count(); }
int console_count() { return s_store.console_count(); }
int others_count() { return s_others; }
int tab_count(const std::string& tab) { return s_store.tab_count(tab); }

int tabbed_count()
{
    int n = 0;
    for (const BadgedTab& t : s_setup.tabs) n += s_store.tab_count(t.tab);
    return n;
}

const std::vector<BadgedTab>& tabs() { return s_setup.tabs; }
int count_of(const std::vector<std::string>& ids) { return s_store.count_of(ids); }
std::string first_of(const std::vector<std::string>& ids) { return s_store.first_of(ids); }

// Their files are read off the UI thread, the number applied on it.
void count_others()
{
    const int  reading = ++s_reading;
    const auto apply_count = [reading](int count) {
        if (reading != s_reading || count == s_others) return;
        klog::debug("notices", "other homebrews: {} to do or failed (was {})", count, s_others);
        s_others = count;
        s_listeners.notify();   // the app's own file does not change
    };
    if (!kit_settings::get().notices_others) {
        apply_count(0);
        return;
    }
    ui::in_background("other homebrews' notices", [apply_count, lang = aurore::Application::getLocale()]() {
        int count = 0;
        for (const auto& other : shared_bell_logic::others(paths::sd_root(), lang, (int64_t)std::time(nullptr)))
            for (const auto& n : other.notices) count += n.attention;
        if (ui::quitting()) return;
        aurore::sync([apply_count, count]() { apply_count(count); });
    });
}

void publish()
{
    if (s_published) return;
    s_published = true;
    klog::debug("notices", "published: {} listed, the other homebrews read every minute", s_store.unread_count());
    write_shared_bell();
    count_others();
    s_minute = std::make_unique<aurore::RepeatingTimer>();
    s_minute->setPeriod(60 * 1000);
    s_minute->setCallback([]() {
        if (!platform_in_focus()) return;
        recheck();
        count_others();
    });
    s_minute->start();
}

std::vector<notice_logic::Past> recent() { return s_recent; }

void follow_language()
{
    const std::string now = aurore::Application::getLocale();
    const bool        changed = !s_language.empty() && s_language != now;
    s_language = now;
    if (!changed || !s_setup.refresh) return;
    klog::debug("notices", "language now {}: the app's entries read again", now);
    s_setup.refresh();
}

void open() { NoticesActivity::open(); }

int  listen(std::function<void()> fn) { return s_listeners.listen(std::move(fn)); }
void unlisten(int id) { s_listeners.unlisten(id); }

}   // namespace notices
