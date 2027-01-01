// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "action/companion_flow.hpp"

#if __has_include(<lantern/client.hpp>)   // an app without the SDK compiles this file to nothing

#include <algorithm>
#include <chrono>
#include <map>
#include <set>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <aurore.hpp>

#include "action/notices.hpp"
#include "action/servers_flow.hpp"
#include "core/local_time.h"
#include "kit_app.hpp"
#include "kit_text.hpp"
#include "lantern_kit/companions.hpp"
#include "lantern_kit/platform.hpp"
#include "ui/ui.hpp"
#include "util/klog.hpp"
#include "util/services.hpp"

namespace companion_flow
{
namespace
{
namespace companions = lantern_kit::companions;
using companions::Book;
using companions::How;
using companions::Moved;
using companions::Offer;
using lantern_kit::Server;
using Clock = std::chrono::steady_clock;

constexpr auto AGAIN = std::chrono::minutes(30);   // after a read that failed

App                                      s_app;
bool                                     s_started = false;
bool                                     s_reading = false, s_adding = false;
std::map<std::string, Clock::time_point> s_failed;   // by uid: when it was last asked for nothing
std::map<std::string, Moved>             s_moved;    // by uid: to be asked about
std::set<std::string>                    s_told;     // the bell's entries

int64_t now()
{
    u64 posix = 0;
    time_local_now(&posix, nullptr);
    return (int64_t)posix;
}

std::string name_of(const Server& s)
{
    if (!s.name.empty()) return s.name;
    const std::string& url = s.lan_url.empty() ? s.wan_url : s.lan_url;
    return url.substr(url.find("//") + 2);
}

void changed()
{
    if (s_app.changed) s_app.changed();
}

// The book as it is now, changed and written: false when it could not be.
bool change(const std::function<void(Book&)>& how)
{
    Book book = companions::load();
    how(book);
    std::string why;
    if (companions::save(book, &why)) return true;
    klog::warn("lantern", "companions: not kept: {}", why);
    return false;
}

void question(const Offer& offer, std::function<void()> done = nullptr);
void tell_bell();

void apply(const Moved& m)
{
    std::vector<Server> all = lantern_kit::load_servers();
    const auto          it  = std::ranges::find(all, m.server.uid, &Server::uid);
    if (it == all.end()) return;
    it->lan_url = m.server.lan_url;
    it->wan_url = m.server.wan_url;
    std::string why;
    if (!lantern_kit::save_servers(all, &why)) {
        klog::error("lantern", "companions: a new address was not saved: {}", why);
        return;
    }
    klog::info("lantern", "companions: a server that moved has its new address");
    ui::notify(kit_text::str("companion/moved_done", name_of(*it)), ui::Toast::Done);
    changed();
}

std::string host_of(const Server& s)
{
    const std::string& url = s.wan_url.empty() ? s.lan_url : s.wan_url;
    return url.substr(url.find("//") + 2);
}

void ask_moved(const std::string& uid)
{
    const auto it = s_moved.find(uid);
    if (it == s_moved.end() || ui::refuse_read_only()) {
        klog::verbose("lantern", "companions: no new address to ask about, or read-only");
        return;
    }
    const Moved m = it->second;
    ui::confirm(kit_text::str("companion/moved_text", name_of(m.server), m.by, host_of(m.server)), kit_text::str("companion/moved_use"), [m, uid]() {
        // Refused: the bell keeps it, to be pressed again.
        if (!servers_flow::allowed()) {
            klog::info("lantern", "companions: a new address not taken, the app refused");
            return;
        }
        s_moved.erase(uid);
        apply(m);
        tell_bell();
    });
}

// The person left the switch on for this server's companions (SPEC.md § 5.12).
bool listened(const std::string& uid) { return services::on(uid, services::Extra::COMPANIONS); }

void tell_bell()
{
    if (!s_started) return;
    std::set<std::string> told;
    const auto            servers = lantern_kit::load_servers();
    for (const Offer& o : companions::offers(companions::load(), servers)) {
        if (!listened(o.by.uid)) continue;
        const std::string id = NOTICE + o.there.uid;
        told.insert(id);
        notices::set(id, notices::Level::Info, kit_text::str("companion/title", o.there.name),
                     kit_text::str("companion/bell", name_of(o.by), companions::host(o.there)), kit_text::str("companion/see"),
                     [o]() { question(o); }, companions::host(o.there));
    }
    for (const auto& [uid, m] : s_moved) {
        if (!listened(m.server.named_by)) continue;
        const std::string id = NOTICE_MOVED + uid;
        told.insert(id);
        notices::set(id, notices::Level::Info, kit_text::str("companion/moved_title", name_of(m.server)),
                     kit_text::str("companion/moved_text", name_of(m.server), m.by, host_of(m.server)), kit_text::str("companion/see"),
                     [uid]() { ask_moved(uid); }, host_of(m.server));
    }
    for (const std::string& id : s_told)
        if (!told.contains(id)) notices::resolved(id);
    s_told = std::move(told);
}

void tell(How how, const std::string& why, const Offer& offer)
{
    const std::string& name = offer.there.name;
    const std::string  by   = name_of(offer.by);
    switch (how) {
        case How::ADDED:
            ui::notice("server", ui::Check::Ok, kit_text::str("companion/added", name), kit_text::str("companion/added_text", by));
            break;
        case How::AWAY: ui::notice("server", ui::Check::Warn, kit_text::str("companion/failed", name), kit_text::str("companion/away", name)); break;
        case How::OTHER_SERVER:
            ui::notice("alert", ui::Check::Warn, kit_text::str("companion/failed", name), kit_text::str("companion/other", by));
            break;
        case How::FAILED: ui::error(kit_text::str("companion/failed", name), why); break;
    }
}

void add(const Offer& offer, std::function<void()> done)
{
    if (s_adding) {
        klog::debug("lantern", "companions: one is being added already");
        return;
    }
    // The app's gate (a parent's code): refused, it is still offered.
    if (!servers_flow::allowed()) {
        klog::info("lantern", "companions: not added, the app refused");
        if (done) done();
        return;
    }
    s_adding = true;
    klog::info("lantern", "companions: adding one");
    ui::notify(kit_text::str("companion/adding", offer.there.name));
    ui::in_background("Add a server", [offer, device = lantern_kit::load_device_name(), done = std::move(done)]() {
        const auto joined = companions::join(offer, device, lantern_kit::make_world, [](int seconds) {
            for (int i = 0; i < seconds * 10 && !ui::quitting(); i++) std::this_thread::sleep_for(std::chrono::milliseconds(100));
            return !ui::quitting();
        });
        if (ui::quitting()) return;
        aurore::sync([offer, joined, done]() {
            s_adding = false;
            How         how = joined.how;
            std::string why = joined.why;
            if (how == How::ADDED && !joined.keep(&why)) how = How::FAILED;
            if (how == How::ADDED) {
                change([&](Book& book) { companions::allow(book, offer.there.uid); });
                changed();
            }
            tell(how, why, offer);
            tell_bell();
            if (done) done();
        });
    });
}

void question(const Offer& offer, std::function<void()> done)
{
    const auto over = [done]() {
        if (done) done();
    };
    if (ui::refuse_read_only()) return over();
    auto* dialog = ui::dialog(kit_text::str("companion/question", offer.there.name, companions::host(offer.there), name_of(offer.by)));
    dialog->addButton(kit_text::str("common/later"), over);
    dialog->addButton(kit_text::str("companion/no"), [offer, over]() {
        klog::info("lantern", "companions: refused");
        change([&](Book& book) { companions::refuse(book, offer.there.uid, offer.there.name); });
        tell_bell();
        over();
    });
    dialog->addButton(kit_text::str("companion/add"), [offer, done]() { add(offer, done); });
    ui::on_cancel(dialog, over);
    dialog->open();
}

// The lists of `from` read, then what follows from them. `then` in any case, on the UI thread.
void read(std::vector<Server> from, std::function<void()> then)
{
    s_reading = true;
    ui::in_background("Companions", [from = std::move(from), at = now(), then = std::move(then)]() {
        const lantern_kit::SignInWorld world = lantern_kit::make_world();
        const std::vector<Server>      all   = lantern_kit::load_servers();
        std::vector<companions::List>  lists;
        std::vector<std::string>       failed;
        std::vector<Moved>             moved;
        if (!world.problem.empty()) klog::warn("lantern", "companions: no transport: {}", world.problem);
        for (const Server& by : from) {
            std::string why = world.problem;
            auto        list = why.empty() ? companions::read(by, *world.env, *world.store, at, &why) : std::nullopt;
            if (!list) {
                klog::debug("lantern", "companions: a list was not read: {}", why);
                failed.push_back(by.uid);
                continue;
            }
            for (Moved& m : companions::moved(*list, all, *world.env, *world.store)) moved.push_back(std::move(m));
            lists.push_back(std::move(*list));
        }
        if (ui::quitting()) return;
        aurore::sync([lists = std::move(lists), failed = std::move(failed), moved = std::move(moved), then]() {
            s_reading = false;
            for (const std::string& uid : failed) s_failed[uid] = Clock::now();
            if (!lists.empty())
                change([&](Book& book) {
                    const auto servers = lantern_kit::load_servers();
                    for (const companions::List& list : lists) companions::keep(book, list, servers);
                });
            for (const Moved& m : moved) {
                if (m.ask) s_moved.insert_or_assign(m.server.uid, m);
                else apply(m);
            }
            tell_bell();
            if (then) then();
        });
    });
}
}   // namespace

void start(App app)
{
    s_app     = std::move(app);
    s_started = true;
    tell_bell();
    tick();
}

void tick()
{
    if (!s_started || s_reading || s_adding || app::read_only()) return;
    const Book          book = companions::load();
    const int64_t       at   = now();
    std::vector<Server> from;
    for (const Server& s : lantern_kit::load_servers()) {
        const auto failed = s_failed.find(s.uid);
        if (listened(s.uid) && companions::due(book, s, at) && (failed == s_failed.end() || Clock::now() - failed->second >= AGAIN)) from.push_back(s);
    }
    if (!from.empty()) read(std::move(from), nullptr);
}

void say_again() { tell_bell(); }

void ask(const Server& server, std::function<void()> done)
{
    const auto over = [done]() {
        if (done) done();
    };
    if (app::read_only() || server.uid.empty() || !server.named_by.empty() || s_reading || s_adding || !listened(server.uid)) return over();
    read({ server }, [uid = server.uid, done, over]() {
        for (const Offer& o : companions::offers(companions::load(), lantern_kit::load_servers()))
            if (o.by.uid == uid) return question(o, done);
        over();
    });
}

settings_lines::Line line()
{
    const auto refused = []() { return companions::said_no(companions::load(), lantern_kit::load_servers()); };
    auto       l       = settings_lines::value("pf_companions", "server", kit_text::str("companion/refused"), [refused]() {
        std::vector<std::string> names;
        for (const Offer& o : refused()) names.push_back(o.there.name);
        return settings_lines::summary(names);
    }, [refused](std::function<void()> after) {
        const std::vector<Offer> all = refused();
        std::vector<std::string> names, hosts;
        for (const Offer& o : all) {
            names.push_back(o.there.name);
            hosts.push_back(companions::host(o.there));
        }
        if (all.empty()) return;
        ui::pick(kit_text::str("companion/refused"), names, -1, [all, after](int i) { question(all[(size_t)i], after); }, false, hosts);
    });
    l.applies = [refused]() { return !refused().empty(); };
    l.help    = "kit/setting_help/server_refused";
    return l;
}

void signed_in(const Server& server)
{
    if (std::ranges::contains(companions::load().refused, server.uid, &companions::Refused::uid))
        change([&](Book& book) { companions::allow(book, server.uid); });
    tell_bell();
}

void removed(const Server& server)
{
    change([&](Book& book) { companions::refuse(book, server.uid, server.name); });
    s_moved.erase(server.uid);
    tell_bell();
}

}   // namespace companion_flow

#endif   // the Lantern SDK
