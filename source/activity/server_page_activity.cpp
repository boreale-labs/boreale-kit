// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#if __has_include(<lantern/client.hpp>)   // an app without the SDK compiles this file to nothing

#include "activity/server_page_activity.hpp"

#include <vector>

#include <aurore/cadran/ui/cadran_kit.hpp>
#include <aurore/cadran/ui/cadran_list.hpp>

#include "action/clear_warning.hpp"
#include "action/companion_flow.hpp"
#include "action/lantern_find_flow.hpp"
#include "action/lantern_sign_in_flow.hpp"
#include "action/maintenance_flow.hpp"
#include "action/server_messages_flow.hpp"
#include "action/services_flow.hpp"
#include "action/servers_flow.hpp"
#include "action/sharing_flow.hpp"
#include "activity/settings_activity.hpp"
#include "kit_text.hpp"
#include "lantern_kit/backup_choice.hpp"
#include "lantern_kit/platform.hpp"
#include "util/message_settings.hpp"
#include "util/services.hpp"
#include "ui/ui.hpp"
#include "util/clear_link.hpp"
#include "util/klog.hpp"
#include "view/server_card.hpp"

using lantern_kit::Connection;
using lantern_kit::Server;
using server_list::Reach;
using server_list::Seen;
using server_list::State;
using settings_lines::Line;
using settings_lines::Lines;

namespace
{
std::string name_of(const Server& s) { return server_list::name_of(s.name, s.lan_url, s.wan_url); }

std::optional<Server> find(const std::string& id)
{
    const auto all = lantern_kit::load_servers();
    if (const Server* s = lantern_kit::find_server(all, id)) return *s;
    return std::nullopt;
}

size_t place_of(const std::string& id)
{
    const auto all = lantern_kit::load_servers();
    size_t     i = 0;
    while (i < all.size() && all[i].id != id) i++;
    return i;
}

bool edit(const std::string& id, const std::function<void(Server&)>& how)
{
    return servers_flow::change([&](std::vector<Server>& servers) {
        for (Server& s : servers)
            if (s.id == id) {
                how(s);
                return true;
            }
        return false;
    });
}

// What the card under the title says, for each state.
std::string sentence(const Server& s, State state, const Seen& seen)
{
    switch (state) {
        case State::NOT_SIGNED_IN: return kit_text::str("servers/text_not_signed_in");
        case State::CHECKING:      return kit_text::str("servers/text_checking");
        case State::ONLINE:
            return seen.account.empty() ? server_list::addresses(s.lan_url, s.wan_url) : kit_text::str("servers/as", seen.account);
        case State::UNREACHABLE:   return kit_text::str("signin/unreachable_text");
        case State::MAINTENANCE:   return maintenance_flow::sentence_and_words(s);
        case State::SIGNED_OUT:    return kit_text::str("account/closed_text");
        case State::WAITING:
            if (seen.held || seen.held_from <= 0) return kit_text::str("terms/line_held", name_of(s));
            return kit_text::str("terms/line_from", server_card::date(seen.held_from));
        case State::AWAY:          return kit_text::str(lantern_kit::away_for_service(s.uid) ? "services/away" : "terms/away", name_of(s));
        case State::SUSPENDED: {
            const suspension::Notice& n    = seen.suspension;
            std::string               said = kit_text::str(n.messages ? "account/suspended_text_messages" : "account/suspended_text", name_of(s));
            if (!n.reason.empty()) said += "\n" + kit_text::str("account/suspended_why", n.reason);
            if (n.until > 0) said += "\n" + server_card::suspended_until(n.until);
            return said;
        }
        case State::FAILED:        return kit_text::str("servers/text_failed");
        case State::CLEAR:         return kit_text::str("clear/needs_agreement");
    }
    return "";
}

// How a service's line reads.
std::string status_text(services::Status status)
{
    switch (status) {
        case services::Status::ON:       return kit_text::str("services/on");
        case services::Status::OFF:      return kit_text::str("services/off");
        case services::Status::PROPOSED: return kit_text::str("services/proposed");
        case services::Status::REQUIRED: return kit_text::str("services/required");
    }
    return "";
}

// What a line of the app's two requirable services says and does, read anew each time.
struct ServiceNow
{
    Server           server;
    services::Record record;
    Seen             seen;
    bool             on = false;
    services::Status status() const
    {
        return services::status(on, seen.required.has(one), seen.proposed.has(one), record.pledged.has(one) || record.stopped.has(one));
    }
    services::Service one = services::Service::BACKUPS;
};

std::optional<ServiceNow> read_service(const std::string& id, services::Service one)
{
    const auto server = find(id);
    if (!server || server->uid.empty()) return std::nullopt;
    ServiceNow now{ *server, services::load(server->uid), servers_flow::seen(*server) };
    now.one = one;
    now.on  = !now.record.stopped.has(one) &&
             (one == services::Service::BACKUPS ? lantern_kit::load_choice().server == server->uid : now.record.saves);
    return now;
}

// Whether the page has its "Services" section.
bool has_services() { return servers_flow::app().services.any() || !lantern_kit::extras().empty(); }

const char* extra_icon(services::Extra extra)
{
    using services::Extra;
    switch (extra) {
        case Extra::GAMES:      return "gamepad";
        case Extra::TITLES:     return "tag";
        case Extra::HOMEBREW:   return "code";
        case Extra::CHEATS:     return "bolt";
        case Extra::REQUESTS:   return "plus";
        case Extra::PICKUPS:    return "download";
        case Extra::WISHES:     return "heart";
        case Extra::RANKINGS:   return "list";
        case Extra::MIRRORS:    return "globe";
        case Extra::OFFLINE:    return "pause";
        case Extra::COMPANIONS: return "users";
    }
    return "server";
}

// What a switch is called.
std::string extra_name(services::Extra extra)
{
    using services::Extra;
    switch (extra) {
        case Extra::GAMES: return kit_text::str("services/extra_library");
        case Extra::TITLES: return kit_text::str("services/extra_titles");
        case Extra::HOMEBREW: return kit_text::str("services/extra_homebrew");
        case Extra::CHEATS: return kit_text::str("services/extra_cheats");
        case Extra::REQUESTS: return kit_text::str("services/extra_requests");
        case Extra::PICKUPS: return kit_text::str("services/extra_pickups");
        case Extra::WISHES: return kit_text::str("services/extra_sync");
        case Extra::RANKINGS: return kit_text::str("services/extra_sections");
        case Extra::MIRRORS: return kit_text::str("services/extra_peers");
        case Extra::OFFLINE: return kit_text::str("services/extra_offline");
        case Extra::COMPANIONS: return kit_text::str("services/extra_companions");
    }
    return "";
}

// One switch of § 5.12: on until the person says otherwise.
Line switch_line(const std::string& at, services::Extra extra)
{
    const std::string word = services::name(extra);
    Line out = settings_lines::toggle("pg_extra_" + word, extra_icon(extra), extra_name(extra), [at, extra]() {
        const auto server = find(at);
        return server && services::on(server->uid, extra);
    }, [at, extra](bool on) {
        const auto server = find(at);
        if (!server || server->uid.empty() || ui::refuse_read_only() || !servers_flow::allowed()) return;
        const auto apply = [server = *server, extra, on]() {
            std::string why;
            if (!services::turn(server.uid, extra, on, &why)) {
                klog::error("services", "not kept: {}", why);
                return ui::error(kit_text::str("services/not_kept"), why);
            }
            klog::info("services", "{} turned {}", services::name(extra), on ? "on" : "off");
            // What the app and the lists show follows.
            servers_flow::ask_again(server.id);
            servers_flow::look();
            if (extra == services::Extra::COMPANIONS) companion_flow::say_again();
            if (servers_flow::app().changed) servers_flow::app().changed();
        };
        if (const auto& ask = servers_flow::app().services.switching) ask(*server, extra, on, apply);
        else apply();
    });
    // One line each for what this app has and the server offers; one turned off
    // stays, so that it can be turned on again.
    out.applies = [at, extra]() {
        const auto server = find(at);
        if (!server || server->uid.empty()) return false;
        return servers_flow::seen(*server).families.has(extra) || !services::on(server->uid, extra);
    };
    return out;
}

std::string connection_text(Connection c)
{
    if (c == Connection::Lan) return kit_text::str("servers/connection_lan");
    if (c == Connection::Wan) return kit_text::str("servers/connection_wan");
    return kit_text::str("servers/connection_auto");
}

std::string or_none(const std::string& url) { return url.empty() ? kit_text::str("servers/none") : server_list::host_of(url); }

// One address typed: kept when it is https://, or http:// once accepted, "" clears it. Another server at
// this place is another server: signed out of the one it was first.
void type_address(const std::string& id, bool lan, std::function<void()> after)
{
    const auto s = find(id);
    if (!s || ui::refuse_read_only()) return;
    if (!servers_flow::allowed()) return;
    const std::string old = lan ? s->lan_url : s->wan_url;
    const std::string initial = old.empty() ? "https://" : old;
    ui::prompt_text(kit_text::str("server/address_header"), initial, 1024, [id, lan, old, after](const std::string& text) {
        const bool        none = text.find_first_not_of(' ') == std::string::npos || text == "https://";
        const server_address::Address read = none ? server_address::Address{} : server_address::read(text);
        const std::string             url = read.url;
        if (!none && url.empty()) {
            klog::warn("servers", "address refused: not an https or http address");
            return ui::error(kit_text::str("server/https_only"));
        }
        if (read.public_plain) return ui::info(kit_text::str("clear/server_public"));
        const auto server = find(id);
        if (!server || url == old) return;
        if (url.empty() && (lan ? server->wan_url : server->lan_url).empty()) return ui::error(kit_text::str("servers/need_address"));
        const bool plain = read.plain;
        const auto store = [id, lan, url, plain, after](bool keep) {
            if (edit(id, [&](Server& now) {
                    (lan ? now.lan_url : now.wan_url) = url;
                    std::string& other = lan ? now.wan_url : now.lan_url;
                    // Without encryption a server has one address; with it, none of the plain ones.
                    if (plain || clear_link::is_plain(other)) other.clear();
                    now.clear_ok = keep ? clear_link::endpoint(url) : "";
                }))
                klog::info("servers", "an address changed{}", plain ? ", without encryption" : "");
            servers_flow::forget_seen(id);
            after();
        };
        const auto write = [url, plain, store]() {
            if (!plain) return store(false);
            clear_warning::server(url, store);
        };
        // The same place, or nothing to sign out of: written at once.
        if (server->uid.empty() || url.empty() || lantern_kit::same_origin(old, url)) return write();
        ui::confirm_danger(kit_text::str("servers/address_ask", name_of(*server)), kit_text::str("servers/address_yes"), [server = *server, write]() {
            lantern_sign_in_flow::leave(server, [write](bool left) {
                if (left) write();
            });
        });
    });
}

void open_addresses(const std::string& id)
{
    const auto url = [id](bool lan) {
        const auto s = find(id);
        return s ? or_none(lan ? s->lan_url : s->wan_url) : std::string();
    };
    Line lan = settings_lines::value("pg_lan", "home", kit_text::str("servers/lan"), [url]() { return url(true); },
                                     [id](std::function<void()> after) { type_address(id, true, std::move(after)); });
    Line wan = settings_lines::value("pg_wan", "globe", kit_text::str("servers/wan"), [url]() { return url(false); },
                                     [id](std::function<void()> after) { type_address(id, false, std::move(after)); });
    Line connection = settings_lines::value("pg_connection", "server", kit_text::str("servers/connection"), [id]() {
        const auto s = find(id);
        return s ? connection_text(s->connection) : std::string();
    }, [id](std::function<void()> after) {
        const auto s = find(id);
        if (!s) return;
        std::vector<std::string> labels{ connection_text(Connection::Auto), connection_text(Connection::Lan), connection_text(Connection::Wan) };
        ui::pick(kit_text::str("servers/connection"), labels, s->connection == Connection::Lan ? 1 : s->connection == Connection::Wan ? 2 : 0,
                 [id, after](int i) {
                     if (!servers_flow::allowed()) return;
                     const Connection to = i == 1 ? Connection::Lan : i == 2 ? Connection::Wan : Connection::Auto;
                     if (edit(id, [to](Server& now) { now.connection = to; })) klog::info("servers", "connection mode {}", i);
                     servers_flow::forget_seen(id);
                     after();
                 });
    });
    SettingsActivity::open({ .id = "server_addresses", .title = kit_text::str("servers/addresses"), .lines = { lan, wan, connection } });
}

void rename(const std::string& id, std::function<void()> after)
{
    const auto s = find(id);
    if (!s || ui::refuse_read_only()) return;
    ui::prompt_text(kit_text::str("servers/name"), s->name, 64, [id, after](const std::string& text) {
        if (!servers_flow::allowed()) return;
        if (edit(id, [&](Server& now) { now.name = text; })) klog::info("servers", "a server renamed ({} char(s))", text.size());
        after();
    });
}

void move(const std::string& id, std::function<void()> after)
{
    const auto   all = lantern_kit::load_servers();
    const size_t now = place_of(id);
    if (now >= all.size() || ui::refuse_read_only()) return;
    std::vector<std::string> places;
    for (size_t i = 0; i < all.size(); i++) places.push_back(std::to_string(i + 1) + ". " + name_of(all[i]));
    ui::pick(kit_text::str("server/place"), places, (int)now, [id, after](int to) {
        if (!servers_flow::allowed()) return;
        if (servers_flow::change([&](std::vector<Server>& servers) { return lantern_kit::move_server(servers, id, (size_t)to); })) {
            klog::info("servers", "a server moved to place {}", to + 1);
            after();
        }
    });
}
}   // namespace

ServerPageActivity::~ServerPageActivity()
{
    this->timer.stop();
    if (this->listener) servers_flow::unlisten(this->listener);
}

std::optional<Server> ServerPageActivity::server() const { return find(this->id); }

// What this app has of the server, then what is shared with it. Built once,
// with the server as it is: each line reads it again where it matters.
Lines ServerPageActivity::offers(const Server& s)
{
    const std::string at = this->id;
    const auto        now = [at]() { return find(at); };
    const auto        is = [now](State wanted) {
        const auto server = now();
        return server && servers_flow::state(*server) == wanted;
    };
    Line terms = settings_lines::opens("pg_terms", "shield", kit_text::str("terms/see"), {}, [now]() {
        const auto                server = now();
        const sharing_flow::App* mine = sharing_flow::app();
        if (!server || !mine) return;
        klog::info("servers", "what the server requires asked for");
        const auto again = [id = server->id]() {
            servers_flow::forget_seen(id);
            servers_flow::look();
        };
        if (servers_flow::seen(*server).owes || servers_flow::state(*server) == State::AWAY) sharing_flow::held(*server, *mine, again);
        else sharing_flow::open(*server, *mine);
    });
    terms.applies = [now, is]() {
        const auto server = now();
        return sharing_flow::app() && (is(State::WAITING) || (is(State::AWAY) && server && !lantern_kit::away_for_service(server->uid)));
    };

    Lines lines{ terms };
    if (servers_flow::app().offers) lines = settings_lines::join(std::move(lines), servers_flow::app().offers(s));

    // With the services, among them.
    if (!has_services()) lines.push_back(this->sharing_line());
    return lines;
}

Line ServerPageActivity::sharing_line()
{
    const std::string at = this->id;
    const auto        now = [at]() { return find(at); };
    Line shared = settings_lines::opens("pg_sharing", "eye", kit_text::str("sharing/title"), [now]() {
        const auto server = now();
        if (!server) return std::string();
        const Seen seen = servers_flow::seen(*server);
        if (seen.sharing_required) return kit_text::str("services/required");
        if (seen.shared > 0) return kit_text::str("servers/shared", seen.shared);
        return kit_text::str(seen.sharing_proposed ? "services/proposed" : "servers/shared_none");
    }, [now]() {
        const auto                server = now();
        const sharing_flow::App* mine = sharing_flow::app();
        if (server && mine) sharing_flow::open(*server, *mine);
    });
    shared.applies = [now]() {
        const auto server = now();
        if (!server || !sharing_flow::app()) return false;
        const Seen seen = servers_flow::seen(*server);
        return seen.sharing_read && seen.offers_sharing && servers_flow::state(*server) != State::AWAY;
    };
    return shared;
}

// One line a service this app has: on or off, proposed or required.
Lines ServerPageActivity::services(const Server&)
{
    const std::string at = this->id;
    const auto&       app = servers_flow::app().services;
    const auto        has = lantern_kit::offers();
    Lines             lines;

    const auto line = [at](const char* key, const char* icon, const char* title, services::Service one,
                           std::function<void(const ServiceNow&, std::function<void()>)> act) {
        Line out = settings_lines::value(key, icon, kit_text::str(title), [at, one]() {
            const auto now = read_service(at, one);
            return now ? status_text(now->status()) : std::string();
        }, [at, one, act](std::function<void()> after) {
            const auto now = read_service(at, one);
            if (!now || !servers_flow::allowed()) return;
            // Turned off though required: the only way back.
            if (now->record.stopped.has(one))
                return services_flow::resume(now->server, one, [at, after]() {
                    servers_flow::forget_seen(at);
                    after();
                });
            act(*now, after);
        });
        out.applies = [at, one]() {
            const auto now = read_service(at, one);
            return now && (now->seen.offered.has(one) || now->on || now->record.stopped.has(one));
        };
        out.todo = [at, one]() {
            const auto now = read_service(at, one);
            return now && now->status() == services::Status::REQUIRED && !now->on;
        };
        return out;
    };

    if (app.backups && has.has(services::Service::BACKUPS))
        lines.push_back(line("pg_backups", "upload", "services/backups", services::Service::BACKUPS,
                             [](const ServiceNow& now, std::function<void()>) {
                                 app_backup_flow::open(now.server, servers_flow::app().services.backups(now.server));
                             }));
    if (has.has(services::Service::SAVES))
        lines.push_back(line("pg_saves", "save", "services/saves", services::Service::SAVES,
                             [](const ServiceNow& now, std::function<void()> after) {
                                 const auto manage = servers_flow::app().services.saves;
                                 if (!now.on) return services_flow::ask_saves(now.server, [after](bool) { after(); });
                                 const bool required = now.seen.required.has(services::Service::SAVES);
                                 if (!manage) return services_flow::stop_saves(now.server, required, after);
                                 std::vector<ui::Choice> choices;
                                 choices.emplace_back(kit_text::str("services/manage"), [manage, server = now.server]() { manage(server); }, "settings");
                                 choices.emplace_back(kit_text::str("services/turn_off"),
                                                      [server = now.server, required, after]() { services_flow::stop_saves(server, required, after); },
                                                      "stop", "", "", ui::Choice::Tone::DANGER);
                                 ui::pick_actions(kit_text::str("services/saves"), choices, name_of(now.server));
                             }));
    lines.push_back(this->sharing_line());
    if (app.messages) {
        // The conversation when the app reads this server's messages (its settings
        // are one button away in it), else the settings alone.
        Line messages = settings_lines::value("pg_messages", "bell", kit_text::str("services/messages"), [at]() {
            const auto server = find(at);
            if (!server) return std::string();
            if (server_messages_flow::again(*server)) return kit_text::str("servers/state_signed_out");
            if (const int unread = server_messages_flow::unread(*server)) return kit_text::str("messages/unread", unread);
            const bool told = message_settings::read(message_settings::file()).of(server->uid).allowed;
            return status_text(told ? services::Status::ON : services::Status::OFF);
        }, [at](std::function<void()>) {
            const auto server = find(at);
            if (!server) return;
            if (server_messages_flow::shown(*server)) return server_messages_flow::open(*server);
            server_messages_flow::settings(*server);
        });
        messages.applies = [at]() {
            const auto server = find(at);
            // A server that waits for an agreement, or for a sign-in, answers no probe:
            // its conversation still says so and leads there.
            return server && !server->uid.empty() && (servers_flow::seen(*server).messages || server_messages_flow::shown(*server));
        };
        lines.push_back(messages);
    }
    for (const services::Extra extra : services::EXTRAS)
        if (lantern_kit::extras().has(extra)) lines.push_back(switch_line(at, extra));
    return lines;
}

Lines ServerPageActivity::settings()
{
    const std::string at = this->id;
    const auto        after = ui::guarded(this->alive, [this]() { this->refresh(); });

    Line use = settings_lines::value("pg_use", "check", kit_text::str("servers/use"), {}, [at, after](std::function<void()>) {
        const auto server = find(at);
        const auto& app = servers_flow::app();
        if (!server || !app.use || !servers_flow::allowed()) return;
        klog::info("servers", "another server used from now on");
        app.use(*server);
        after();
    });
    use.applies = [at]() {
        const auto& app = servers_flow::app();
        return app.in_use && app.use && app.in_use() != at;
    };

    Line sign = settings_lines::value("pg_sign_in", "key", kit_text::str("servers/sign_in"), {}, [at, after](std::function<void()>) {
        if (const auto server = find(at)) servers_flow::sign_in(*server, [after](bool) { after(); });
    });
    sign.named = [at]() {
        const auto server = find(at);
        return kit_text::str(server && !server->uid.empty() ? "servers/sign_in_again" : "servers/sign_in");
    };
    // Signed in and well: nothing to sign in for. A right that is missing is
    // said, with the way, by the screen that needs it (account, messages,
    // backups, sharing).
    sign.applies = [at]() {
        const auto server = find(at);
        if (!server) return false;
        if (server->uid.empty()) return true;
        const State state = servers_flow::state(*server);
        return state == State::SIGNED_OUT || state == State::FAILED;
    };
    sign.todo = [at]() {
        const auto server = find(at);
        return server && (server->uid.empty() || servers_flow::state(*server) == State::SIGNED_OUT);
    };

    // Without encryption: said, with the way to take the acceptance back, or to give it.
    const auto plain = [at]() {
        const auto server = find(at);
        return server ? lantern_kit::plain_url(*server) : std::string();
    };
    Line clear = settings_lines::value("pg_clear", "shield", kit_text::str("clear/line"), [plain]() {
        const std::string url = plain();
        if (!clear_link::allowed(url)) return kit_text::str("clear/not_accepted");
        return kit_text::str(clear_link::once_only(url) ? "clear/accepted_once" : "clear/accepted");
    }, [at, plain, after](std::function<void()>) {
        const std::string url = plain();
        if (url.empty() || !servers_flow::allowed()) return;
        if (clear_link::allowed(url)) {
            ui::confirm_danger(kit_text::str("clear/withdraw_ask"), kit_text::str("clear/withdraw"), [at, after]() {
                (void)lantern_kit::withdraw_clear(at);
                servers_flow::forget_seen(at);
                after();
            });
            return;
        }
        clear_warning::server(url, [at, after](bool keep) {
            if (keep) (void)lantern_kit::keep_clear(at);
            servers_flow::forget_seen(at);
            servers_flow::look();
            after();
        });
    });
    clear.applies = [plain]() { return !plain().empty(); };
    clear.todo    = [plain]() { return !plain().empty() && !clear_link::allowed(plain()); };

    Line rename_line = settings_lines::value("pg_name", "pencil", kit_text::str("servers/name"), [at]() {
        const auto server = find(at);
        return server ? name_of(*server) : std::string();
    }, [at](std::function<void()> then) { rename(at, std::move(then)); });

    Line addresses = settings_lines::opens("pg_addresses", "globe", kit_text::str("servers/addresses"), [at]() {
        const auto server = find(at);
        return server ? server_list::addresses(server->lan_url, server->wan_url) : std::string();
    }, [at]() { open_addresses(at); });

    Line place = settings_lines::value("pg_place", "list", kit_text::str("server/place"), [at]() {
        return kit_text::str("prefs/count", place_of(at) + 1, lantern_kit::load_servers().size());
    }, [at](std::function<void()> then) { move(at, std::move(then)); });
    place.applies = []() { return lantern_kit::load_servers().size() > 1; };
    place.help    = "kit/setting_help/server_order";

    Line elsewhere = settings_lines::toggle("pg_elsewhere", "download", kit_text::str("server/elsewhere"), [at]() {
        const auto server = find(at);
        return server && server->elsewhere;
    }, [at](bool on) {
        if (!servers_flow::allowed()) return;
        const bool kept = edit(at, [on](Server& now) { now.elsewhere = on; });
        klog::info("servers", "downloads also elsewhere: {} ({})", on, kept ? "saved" : "not saved");
    });
    elsewhere.applies = []() { return servers_flow::app().elsewhere && lantern_kit::load_servers().size() > 1; };
    elsewhere.help    = "kit/setting_help/server_elsewhere";

    Line remove = settings_lines::value("pg_remove", "trash", kit_text::str("servers/remove"), {}, [this, at](std::function<void()>) {
        if (const auto server = find(at))
            servers_flow::remove(*server, ui::guarded(this->alive, [this]() {
                                     this->closing = true;
                                     aurore::Application::popActivity();
                                 }));
    });
    return { use, sign, clear, rename_line, addresses, place, elsewhere, remove };
}

void ServerPageActivity::onContentAvailable()
{
    const auto s = this->server();
    if (!s) return klog::warn("servers", "page: the server is gone");
    klog::info("servers", "a server's page opened: {}", server_list::name(servers_flow::state(*s)));
    cadran::kit::set_kicker(this->kicker.getView(), kit_text::str("servers/this_server"));
    this->own = std::make_unique<settings_rows::Rows>(this->offers_box.getView(), this->offers(*s));
    if (has_services()) {
        cadran::kit::set_kicker(this->services_kicker.getView(), kit_text::str("services/title"));
        this->turned = std::make_unique<settings_rows::Rows>(this->services_box.getView(), this->services(*s));
        cadran::List(this->root, this->services_box.getView()).apply(this->turned->icons());
        this->turned->set_on_change([this]() { this->refresh(); });
    }
    this->set = std::make_unique<settings_rows::Rows>(this->settings_box.getView(), this->settings());
    // Each column dressed as a list of its own: a card of lines, their icons.
    cadran::List(this->root, this->offers_box.getView()).apply(this->own->icons());
    cadran::List(this->root, this->settings_box.getView()).apply(this->set->icons());
    this->own->set_on_change([this]() { this->refresh(); });
    this->set->set_on_change([this]() { this->refresh(); });
    this->listener = servers_flow::listen(ui::guarded(this->alive, [this]() { this->refresh(); }));
    this->timer.setCallback([this]() {
        servers_flow::look();
        this->refresh();
    });
    this->timer.start(3000);
    servers_flow::look();
    this->refresh();
    if (aurore::View* first = this->root->getDefaultFocus()) aurore::Application::giveFocus(first);
}

void ServerPageActivity::onResume()
{
    aurore::Activity::onResume();
    if (!this->set) return;
    // Back from the sharing or an app's screen: what it did is read.
    // What was read stays up while it is asked again: a line that went for the
    // time of the answer would take the focus with it.
    servers_flow::ask_again(this->id);
    servers_flow::look();
    // Next frame, once the screen that was on top has given the focus back.
    aurore::sync(ui::guarded(this->alive, [this]() {
        this->refresh();
        this->hold_focus();
    }));
}

// A line can go while the focus is on it, or while a screen above is up: the
// first line left takes it. settings_rows only looks in its own column.
void ServerPageActivity::hold_focus()
{
    if (this->closing || !this->set) return;
    aurore::View* focus = aurore::Application::getCurrentFocus();
    bool          shown = focus && focus->getParentActivity() == this;
    for (aurore::View* v = focus; v && shown; v = v->getParent()) shown = v->getVisibility() == aurore::Visibility::VISIBLE;
    if (shown) return;
    for (const auto* rows : { this->own.get(), this->turned.get(), this->set.get() })
        if (!rows) continue;
        else if (aurore::DetailCell* cell = rows->first_shown()) {
            klog::debug("servers", "the line under the focus is gone: moved");
            return aurore::Application::giveFocus(cell);
        }
}

void ServerPageActivity::fill_state(const Server& s)
{
    const State       state = servers_flow::state(s);
    const Seen        seen = servers_flow::seen(s);
    const std::string title = kit_text::str(server_list::text_key(state));
    const std::string text = sentence(s, state, seen);
    const std::string now = title + "|" + text + "|" + name_of(s) + "|" + lantern_kit::plain_url(s);
    if (now == this->said && !this->state_box->getChildren().empty()) return;
    this->said = now;
    this->state_box->clearViews();
    if (auto* frame = dynamic_cast<aurore::AppletFrame*>(this->getContentView())) frame->setTitle(name_of(s));
    const char*  ink = server_list::color_key(state);
    const bool   amber = std::string(ink) == "cadran/amber";
    aurore::Box* card = cadran::kit::top_card(false);
    card->setAxis(aurore::Axis::ROW);
    card->setAlignItems(aurore::AlignItems::CENTER);
    card->setMarginBottom(16);
    card->addView(server_card::badge(cadran::kit::icon(server_list::icon(state), 34, ink), 76, 22, amber ? "cadran/amber_surf" : "cadran/teal_soft"));
    auto* words = new aurore::Box(aurore::Axis::COLUMN);
    words->setAlignItems(aurore::AlignItems::STRETCH);
    words->setWidth(0);
    words->setGrow(1);
    words->setMarginLeft(22);
    words->addView(cadran::kit::display(title, 26, "cadran/text"));
    if (!text.empty()) server_card::add_label(words, text, cadran::kit::TEXT_BODY, "cadran/text2", 6);
    const bool plain = !lantern_kit::plain_url(s).empty();
    if (plain) server_card::add_label(words, kit_text::str("clear/server_sentence"), cadran::kit::TEXT_BODY, "cadran/amber", 6);
    card->addView(words);
    if (plain) card->addView(server_card::clear_pill());
    this->state_box->addView(card);
}

void ServerPageActivity::refresh()
{
    if (!this->set || this->closing) return;
    const auto s = this->server();
    if (!s) {
        // Removed from elsewhere (another app's list, a screen above).
        if (!ui::on_top(this)) return;
        klog::info("servers", "the server of this page is gone: closed");
        this->closing = true;
        aurore::Application::popActivity();
        return;
    }
    this->fill_state(*s);
    this->own->refresh();
    if (this->turned) {
        this->turned->refresh();
        ui::set_visible(this->services_kicker.getView(), this->turned->first_shown() != nullptr);
    }
    this->set->refresh();
    if (ui::on_top(this)) this->hold_focus();
}

#endif   // the Lantern SDK
