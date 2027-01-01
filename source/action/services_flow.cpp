// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "action/services_flow.hpp"

#if __has_include(<lantern/client.hpp>)   // an app without the SDK compiles this file to nothing

#include <utility>

#include <lantern/client.hpp>

#include "kit_text.hpp"
#include "lantern_kit/backup_choice.hpp"
#include "lantern_kit/session.hpp"
#include "ui/ui.hpp"
#include "util/klog.hpp"

namespace services_flow
{
namespace
{
using services::Service;

std::string server_name(const lantern_kit::Server& s) { return s.name.empty() ? (s.lan_url.empty() ? s.wan_url : s.lan_url) : s.name; }

std::string service_name(Service service)
{
    return kit_text::str(service == Service::BACKUPS ? "services/backups" : "services/saves");
}

bool keep(const std::string& uid, const services::Record& record)
{
    std::string why;
    if (services::save(uid, record, &why)) return true;
    klog::error("services", "not kept: {}", why);
    ui::error(kit_text::str("services/not_kept"), why);
    return false;
}

// The yes to the backups is one server's: given to this one, what they hold stays.
bool agree_backups(const std::string& uid)
{
    lantern_kit::BackupChoice choice = lantern_kit::load_choice();
    if (choice.server == uid) return true;
    lantern_kit::BackupChoice to;
    to.server   = uid;
    to.left_out = choice.left_out;
    std::string why;
    if (lantern_kit::save_choice(to, &why)) return true;
    klog::error("services", "the yes to the backups not kept: {}", why);
    ui::error(kit_text::str("services/not_kept"), why);
    return false;
}
}   // namespace

void restore()
{
    const auto away = services::stopped_servers();
    for (const std::string& uid : away) lantern_kit::stay_away_for_service(uid, true);
    klog::debug("services", "{} server(s) left for a required service turned off", away.size());
}

void agreed_at_pairing(const lantern_kit::Server& server, services::Set accepted, services::Set required)
{
    if (server.uid.empty()) return;
    klog::info("services", "agreed before pairing: [{}], required [{}]", services::names(accepted), services::names(required));
    services::Record record = services::load(server.uid);
    record.pledged          = required & accepted;
    record.saves            = accepted.has(Service::SAVES);
    record.stopped          = {};
    (void)keep(server.uid, record);
    if (accepted.has(Service::BACKUPS)) (void)agree_backups(server.uid);
    lantern_kit::stay_away_for_service(server.uid, false);
}

void forget(const std::string& uid)
{
    if (uid.empty()) return;
    lantern_kit::stay_away_for_service(uid, false);
    const services::Record record = services::load(uid);
    // The switches the person turned off stay off: they say what this console
    // asks of that server, whatever access it does it with.
    services::Record left;
    left.off = record.off;
    if (record == left) return;
    klog::debug("services", "a server's answers forgotten");
    std::string why;
    if (!services::save(uid, left, &why)) klog::warn("services", "answers not forgotten: {}", why);
}

bool may_send_save(const lantern::Client& client, const std::string& uid)
{
    const bool yes = services::load(uid).saves, open = client.saves_open();
    klog::verbose("services", "a save: agreed {}, the server takes new ones {}", yes, open);
    return yes && open;
}

void ask_saves(const lantern_kit::Server& server, std::function<void(bool)> done)
{
    if (services::load(server.uid).saves) return done(true);
    if (ui::refuse_read_only()) return done(false);
    klog::info("services", "the yes to send saves asked");
    ui::confirm(kit_text::str("services/saves_ask", server_name(server)), kit_text::str("services/turn_on"), [server, done]() {
        services::Record record = services::load(server.uid);
        record.saves            = true;
        const bool kept         = keep(server.uid, record);
        klog::info("services", "saves turned on: {}", kept);
        done(kept);
    });
}

bool warns_before_off(const lantern_kit::Server& server, Service service, bool server_requires)
{
    return services::warns_before_off(server_requires, services::load(server.uid).pledged.has(service));
}

std::string warning(const lantern_kit::Server& server, Service service)
{
    return kit_text::str("services/stop_required", server_name(server), service_name(service));
}

void left(const lantern_kit::Server& server, Service service)
{
    services::Record record = services::load(server.uid);
    record.stopped.add(service);
    if (service == Service::SAVES) record.saves = false;
    (void)keep(server.uid, record);
    lantern_kit::stay_away_for_service(server.uid, true);
    klog::info("services", "{} turned off though required", services::name(service));
}

void stop_saves(const lantern_kit::Server& server, bool server_requires, std::function<void()> done)
{
    if (ui::refuse_read_only()) return;
    if (warns_before_off(server, Service::SAVES, server_requires)) {
        ui::confirm_danger(warning(server, Service::SAVES), kit_text::str("services/stop_required_yes"), [server, done]() {
            left(server, Service::SAVES);
            done();
        });
        return;
    }
    services::Record record = services::load(server.uid);
    record.saves            = false;
    if (!keep(server.uid, record)) return;
    klog::info("services", "saves turned off");
    done();
}

void resume(const lantern_kit::Server& server, Service service, std::function<void()> done)
{
    if (ui::refuse_read_only()) return;
    ui::confirm(kit_text::str("services/resume_ask", server_name(server), service_name(service)), kit_text::str("services/turn_on"),
                [server, service, done]() {
                    services::Record record = services::load(server.uid);
                    record.stopped.remove(service);
                    if (service == Service::SAVES) record.saves = true;
                    if (service == Service::BACKUPS && !agree_backups(server.uid)) return;
                    if (!keep(server.uid, record)) return;
                    lantern_kit::stay_away_for_service(server.uid, !record.stopped.empty());
                    klog::info("services", "{} on again", services::name(service));
                    done();
                });
}

}   // namespace services_flow

#endif   // the Lantern SDK
