// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "action/app_backup_flow.hpp"

#if __has_include(<lantern/client.hpp>)   // an app without the SDK compiles this file to nothing

#include <atomic>
#include <ctime>
#include <memory>
#include <utility>

#include <aurore.hpp>
#include <aurore/cadran/util/text.hpp>

#include "action/lantern_sign_in_flow.hpp"
#include "action/servers_flow.hpp"
#include "action/services_flow.hpp"
#include "action/notices.hpp"
#include "action/sharing_flow.hpp"
#include "activity/app_backups_activity.hpp"
#include "kit_app.hpp"
#include "kit_text.hpp"
#include "lantern_kit/app_backups.hpp"
#include "lantern_kit/backup_choice.hpp"
#include "lantern_kit/platform.hpp"
#include "lantern_kit/session.hpp"
#include "ui/ui.hpp"
#include "util/keep_awake.hpp"
#include "util/klog.hpp"

namespace app_backup_flow
{
namespace
{
using app_backup::Opened;
using app_backup::Sent;
using lantern_kit::AppBackups;
using lantern_kit::Parcel;

std::atomic<bool> s_sending = false;   // the backup of the day

// What an open screen works with: one task of it runs at a time.
struct Desk
{
    Desk(const lantern_kit::Server& server, App a)
        : app(std::move(a)),
          backups(server, app.homebrew, lantern_kit::make_world, lantern_kit::KeyVault(), lantern_kit::console_courier())
    {
    }
    App                     app;
    AppBackups              backups;
    std::unique_ptr<Parcel> waiting;   // its answer was lost: the same bytes next time
    // The files of the backup last looked into (held), for the restore that follows.
    std::vector<app_backup::File> looked{};
};

std::unique_ptr<Parcel> make(const App& app, std::string* why)
{
    Made made;
    if (!app.parts.empty()) made.parts = app_backup::chosen(app.parts, lantern_kit::load_choice().left_out);
    if (!app.make || !app.make(&made, why)) {
        klog::error("backup", "the backup was not made: {}", *why);
        return nullptr;
    }
    klog::debug("backup", "made: {} bytes", made.content.size());
    auto parcel     = std::make_unique<Parcel>();
    parcel->content = std::move(made.content);
    parcel->print   = std::move(made.print);
    if (!app.parts.empty()) {
        parcel->parts   = std::move(made.parts);
        parcel->version = app::version();
    }
    return parcel;
}

// One server, one app: what a backup on its way is known by.
std::string key_of(const lantern_kit::Server& server, const App& app) { return server.id + "\n" + app.homebrew; }

lantern_kit::SentReply send_watched(AppBackups& backups, const App& app, Parcel& parcel, app_backup::Underway& run)
{
    if (app.contents) run.content(app.contents(parcel.content));
    return backups.send(parcel, [&run](const app_backup::Progress& progress) { run.set(progress); });
}

// What to tell of a backup of the day that did not go: "" for what the next
// start may mend by itself.
std::string problem_of(Sent how)
{
    switch (how) {
        case Sent::TOO_LARGE:   return kit_text::str("backup/too_large");
        case Sent::FULL:        return kit_text::str("backup/full");
        case Sent::CLOSED:      return kit_text::str("backup/closed");
        case Sent::SIGNED_OUT:  return kit_text::str("account/closed");
        case Sent::NOT_ALLOWED: return kit_text::str("account/not_allowed");
        case Sent::TERMS:       return kit_text::str("terms/held");
        case Sent::NOT_MADE:    return kit_text::str("backup/not_read");
        case Sent::PARTS_ASK:   return kit_text::str("backup/parts_ask_notice");
        default:                return "";
    }
}
// Why the agent gave up, for a person.
std::string reason_text(app_backup::Waiting::Reason reason)
{
    using Reason = app_backup::Waiting::Reason;
    switch (reason) {
        case Reason::EXPIRED:      return kit_text::str("backup/agent_expired");
        case Reason::TERMS:        return kit_text::str("terms/held");
        case Reason::SIGNED_OUT:   return kit_text::str("account/closed");
        case Reason::CLOSED:       return kit_text::str("backup/closed");
        case Reason::TOO_LARGE:    return kit_text::str("backup/too_large");
        case Reason::FULL:         return kit_text::str("backup/full");
        case Reason::OTHER_SERVER: return kit_text::str("backup/other_server");
        case Reason::REFUSED:      break;
    }
    return kit_text::str("backup/agent_refused");
}
}   // namespace

void open(const lantern_kit::Server& server, App app)
{
    klog::info("backup", "backups asked for");
    auto desk = std::make_shared<Desk>(server, std::move(app));

    AppBackupsActivity::Service s;
    s.server.address = text::short_url(server.wan_url.empty() ? server.lan_url : server.wan_url);
    s.server.name    = server.name.empty() ? s.server.address : server.name;
    s.what           = desk->app.what;
    s.load           = [desk, uid = server.uid]() {
        const app_backup::Waiting found = app::read_only() ? app_backup::Waiting{} : desk->backups.collect();
        if (found.how == app_backup::Waiting::How::SENT)
            aurore::sync([]() {
                notices::resolved(NOTICE);
                ui::notify(kit_text::str("backup/agent_sent"), ui::Toast::Done);
            });
        else if (found.how == app_backup::Waiting::How::FAILED)
            aurore::sync([reason = found.reason]() { ui::notify(reason_text(reason), ui::Toast::Refused); });
        app_backup::State state = desk->backups.load();
        if (found.how == app_backup::Waiting::How::WAITING && found.server == uid) state.waiting = found.at;
        return state;
    };
    s.send_waiting = [desk, key = key_of(server, desk->app)](std::string* why) {
        auto run = app_backup::Underway::begin(key);
        if (!run) {
            *why = "one is being sent already";
            return Sent::FAILED;
        }
        keep_awake::Guard awake("backup");
        const auto reply = desk->backups.send_waiting([&run](const app_backup::Progress& p) { run->set(p); });
        *why = reply.detail;
        return reply.how;
    };
    s.underway       = [key = key_of(server, desk->app)]() { return app_backup::underway(key); };
    if (desk->app.contents)
        s.contents = [desk](const std::string& id, std::vector<app_backup::Item>* items, std::string* why) {
            const lantern_kit::OpenedReply reply = desk->backups.open(id);
            *why = reply.detail;
            if (reply.how == Opened::OK) *items = desk->app.contents(reply.content);
            return reply.how;
        };
    s.send = [desk, key = key_of(server, desk->app)](std::string* why) {
        auto run = app_backup::Underway::begin(key);
        if (!run) {
            *why = "one is being sent already";
            return Sent::FAILED;
        }
        keep_awake::Guard awake("backup");
        if (!desk->waiting) desk->waiting = make(desk->app, why);
        if (!desk->waiting) return Sent::NOT_MADE;
        const lantern_kit::SentReply reply = send_watched(desk->backups, desk->app, *desk->waiting, *run);
        *why = reply.detail;
        if (reply.how != Sent::UNREACHABLE && reply.how != Sent::MAINTENANCE) desk->waiting.reset();
        return reply.how;
    };
    if (desk->app.parts_of && !desk->app.parts.empty())
        s.held = [desk](const std::string& id, std::vector<app_backup::Held>* held, std::string* why) {
            lantern_kit::LookedReply reply = desk->backups.look(id);
            *why = reply.detail;
            if (reply.how != Opened::OK) return reply.how;
            desk->looked = std::move(reply.files);
            *held        = app_backup::held(desk->app.parts, desk->looked, desk->app.parts_of);
            return reply.how;
        };
    s.restore = [desk](const std::string& id, const std::vector<std::string>& left_out, std::string* why) {
        const lantern_kit::OpenedReply reply =
            left_out.empty() ? desk->backups.open(id)
                             : desk->backups.open(id, app_backup::wanted(desk->looked, desk->app.parts_of, left_out));
        *why = reply.detail;
        if (reply.how != Opened::OK) return reply.how;
        if (desk->app.restore && desk->app.restore(reply.content, why)) return Opened::OK;
        klog::error("backup", "the app did not put it back: {}", *why);
        return Opened::FAILED;
    };
    s.erase = [desk](const std::string& id, std::string* why) {
        const auto reply = desk->backups.erase(id);
        *why = reply.detail;
        return reply.got;
    };
    s.stop = [desk](bool erase, std::string* why) {
        desk->waiting.reset();
        const auto reply = desk->backups.stop(erase);
        *why = reply.detail;
        return reply.got;
    };
    s.agree       = [desk](std::string* why) { return desk->backups.agree(why); };
    s.parts       = desk->app.parts;
    s.choose      = [desk](const std::vector<std::string>& left_out, std::optional<bool> tell, std::string* why) {
        desk->waiting.reset();   // made with the other choice
        return desk->backups.choose(left_out, tell, why);
    };
    s.make_key    = [desk](std::string* why) { return desk->backups.make_key(why); };
    s.phrase      = [desk]() { return desk->backups.phrase(); };
    s.checked     = [desk](std::string* why) { return desk->backups.checked(why); };
    s.take_phrase = [desk](const std::string& phrase, const std::string& key_id, std::string* why) {
        return desk->backups.take_phrase(phrase, key_id, why);
    };
    s.sign_in_again = [desk, server]() {
        const auto done = [desk, id = server.id]() {
            // As it is now: its uid may be new.
            const auto all = lantern_kit::load_servers();
            if (const auto* fresh = lantern_kit::find_server(all, id)) open(*fresh, desk->app);
        };
        // The app's own way asks its gate itself.
        if (desk->app.sign_in_again) return desk->app.sign_in_again(server, done);
        if (!servers_flow::allowed()) {
            klog::info("backup", "not signed in again, the app refused");
            return;
        }
        lantern_sign_in_flow::start(server, [done](bool signed_in) {
            if (signed_in) done();
        });
    };
    s.stop_warning = [server](bool required) {
        return services_flow::warns_before_off(server, services::Service::BACKUPS, required)
                   ? services_flow::warning(server, services::Service::BACKUPS)
                   : std::string();
    };
    s.left      = [server]() {
        services_flow::left(server, services::Service::BACKUPS);
        servers_flow::forget_seen(server.id);
    };
    s.restored  = desk->app.restored;
    s.agreement = sharing_flow::agreement_of(server);
    aurore::Application::pushActivity(new AppBackupsActivity(std::move(s)));
}

app_backup::Offer offer(const lantern_kit::Server& server)
{
    if (server.uid.empty()) return app_backup::Offer::NONE;
    const lantern_kit::SignInWorld world = lantern_kit::make_world();
    if (!world.problem.empty()) return app_backup::Offer::NONE;
    auto to = lantern_kit::connect(server, *world.env, *world.store);
    if (to.status != lantern_kit::Status::Ok) return app_backup::Offer::NONE;
    const auto found = lantern_kit::offer_of(*to.client);
    klog::debug("backup", "offer: {}", app_backup::name(found));
    return found;
}

std::optional<Sent> send_if_due(const lantern_kit::Server& server, const App& app, app_backup::Waiting* found)
{
    AppBackups backups(server, app.homebrew, lantern_kit::make_world, lantern_kit::KeyVault(), lantern_kit::console_courier());
    const app_backup::Waiting waiting = app::read_only() ? app_backup::Waiting{} : backups.collect();
    if (found) *found = waiting;
    const lantern_kit::BackupChoice choice = lantern_kit::load_choice();
    if (app::read_only() || server.uid.empty() || choice.server != server.uid) {
        klog::verbose("backup", "of the day: not agreed to for this server");
        return std::nullopt;
    }
    if (lantern_kit::KeyVault().state() != app_backup::Key::READY) {
        klog::warn("backup", "of the day: no checked key on this console");
        return std::nullopt;
    }
    const int64_t now = (int64_t)std::time(nullptr);
    if (!app_backup::due(choice.sent, choice.print, now, "")) {
        klog::verbose("backup", "of the day: sent less than a day ago");
        return std::nullopt;
    }
    auto run = app_backup::Underway::begin(key_of(server, app));
    if (!run) return std::nullopt;   // one is being sent from the screen
    keep_awake::Guard awake("backup of the day");
    std::string why;
    const auto  parcel = make(app, &why);
    if (!parcel) return Sent::NOT_MADE;
    if (!app_backup::due(choice.sent, choice.print, now, parcel->print)) {
        klog::debug("backup", "of the day: nothing changed");
        return std::nullopt;
    }
    // The one waiting holds the same: its bytes, not others, so that the server
    // keeps one of them.
    // Told of: its parts must be known too.
    const bool same = (!choice.tell || choice.boxed == waiting.at) && waiting.how == app_backup::Waiting::How::WAITING && waiting.server == server.uid &&
                      !parcel->print.empty() && waiting.print == parcel->print;
    const auto once = [&]() {
        if (!same) return send_watched(backups, app, *parcel, *run);
        return backups.send_waiting([&run](const app_backup::Progress& p) { run->set(p); });
    };
    auto reply = once();
    if (reply.how == Sent::UNREACHABLE) reply = once();   // once more, the same bytes
    return reply.how;
}

bool sending() { return s_sending; }

void start_daily(const lantern_kit::Server& server, App app, Bell bell, std::function<void()> sent)
{
    s_sending = true;
    ui::in_background("Backup of the day", [server, app = std::move(app), bell = std::move(bell), sent = std::move(sent)]() {
        app_backup::Waiting       found;
        const std::optional<Sent> how = send_if_due(server, app, &found);
        s_sending = false;
        // What the agent did of the one left when the app was closed.
        if (!ui::quitting() && (found.how == app_backup::Waiting::How::SENT || found.how == app_backup::Waiting::How::FAILED))
            aurore::sync([found, bell, sent]() {
                if (found.how == app_backup::Waiting::How::SENT) {
                    notices::resolved(NOTICE);
                    ui::notify(kit_text::str("backup/agent_sent"), ui::Toast::Done);
                    if (sent) sent();
                } else
                    notices::set(NOTICE, notices::Level::Action, kit_text::str("backup/notice"), reason_text(found.reason),
                                 bell.label, bell.see, "agent");
            });
        // Refused is the person's choice, not a problem to put on the bell every day.
        if (how == Sent::TERMS && lantern_kit::stays_away(server.uid)) return klog::debug("backup", "of the day: the server's terms were refused");
        if (!how) return;
        klog::info("backup", "of the day: {}", app_backup::name(*how));
        if (ui::quitting()) return;
        aurore::sync([how = *how, bell, sent]() {
            if (how == Sent::OK) {
                notices::resolved(NOTICE);
                if (sent) sent();
            } else if (const std::string problem = problem_of(how); !problem.empty())
                notices::set(NOTICE, notices::Level::Action, kit_text::str("backup/notice"), problem, bell.label, bell.see, app_backup::name(how));
        });
    });
}

}   // namespace app_backup_flow

#endif   // the Lantern SDK
