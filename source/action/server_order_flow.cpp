// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "action/server_order_flow.hpp"

#include <aurore.hpp>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "activity/settings_activity.hpp"
#include "kit_text.hpp"
#include "lantern_kit/servers.hpp"
#include "ui/ui.hpp"
#include "util/klog.hpp"

using lantern_kit::Server;
using settings_lines::Line;
using settings_lines::Lines;

namespace server_order_flow
{
namespace
{
constexpr size_t NAMED = 2;   // the names the Connections line has room for

std::string name_of(const Server& s)
{
    if (!s.name.empty()) return s.name;
    const std::string& url = s.lan_url.empty() ? s.wan_url : s.lan_url;
    return url.substr(url.find("//") + 2);   // https:// always (check_server)
}

std::string numbered(size_t place, const Server& s)
{
    return std::to_string(place + 1) + ". " + name_of(s);
}

std::string row_id(size_t place)
{
    return "so_" + std::to_string(place);
}

size_t place_of(const std::vector<Server>& all, const std::string& id)
{
    size_t i = 0;
    while (i < all.size() && all[i].id != id) i++;
    return i;
}

// servers.json as it is now, changed: a sign-in may have written it meanwhile.
// False when nothing was written, which is said if it had to be.
bool change(const std::function<bool(std::vector<Server>&)>& how)
{
    if (ui::refuse_read_only()) {
        klog::warn("lantern", "servers not changed: read-only mode");
        return false;
    }
    std::vector<Server> all = lantern_kit::load_servers();
    if (!how(all)) return false;
    std::string why;
    if (lantern_kit::save_servers(all, &why)) return true;
    klog::error("lantern", "servers not saved: {}", why);
    ui::error(kit_text::str("server/not_saved"), why);
    return false;
}

// The focus follows the server that moved, on the list once it is on top again.
void focus_on(const std::string& id)
{
    aurore::sync([id]() {
        const auto    stack = aurore::Application::getActivitiesStack();
        aurore::View* screen = stack.empty() ? nullptr : stack.back()->getContentView();
        aurore::View* row = screen ? screen->getView(row_id(place_of(lantern_kit::load_servers(), id))) : nullptr;
        if (row) aurore::Application::giveFocus(row);
    });
}

void pick_place(const std::string& id, std::function<void()> moved)
{
    const std::vector<Server> all = lantern_kit::load_servers();
    const size_t              now = place_of(all, id);
    if (now == all.size()) return;
    std::vector<std::string> places;
    for (size_t i = 0; i < all.size(); i++) places.push_back(numbered(i, all[i]));
    ui::pick(kit_text::str("server/place"), places, (int)now, [id, moved = std::move(moved)](int to) {
        if (change([&](std::vector<Server>& servers) { return lantern_kit::move_server(servers, id, (size_t)to); })) {
            klog::info("lantern", "a server moved to place {}", to + 1);
            moved();
        }
    });
}

// One server: its place, and whether its downloads may use another one.
void open_server(const Server& server)
{
    const std::string id = server.id;
    Line place = settings_lines::value("so_place", "list", kit_text::str("server/place"), [id]() {
        const auto all = lantern_kit::load_servers();
        return kit_text::str("prefs/count", place_of(all, id) + 1, all.size());
    }, [id](std::function<void()> after) { pick_place(id, std::move(after)); });
    place.help = "kit/setting_help/server_order";
    Line elsewhere = settings_lines::toggle("so_elsewhere", "download", kit_text::str("server/elsewhere"), [id]() {
        const auto    all = lantern_kit::load_servers();
        const Server* s = lantern_kit::find_server(all, id);
        return s && s->elsewhere;
    }, [id](bool on) {
        const bool kept = change([&](std::vector<Server>& servers) {
            const size_t i = place_of(servers, id);
            if (i == servers.size()) return false;
            servers[i].elsewhere = on;
            return true;
        });
        klog::info("lantern", "a server's downloads also elsewhere: {} ({})", on, kept ? "saved" : "not saved");
    });
    elsewhere.help = "kit/setting_help/server_elsewhere";
    SettingsActivity::open({ .id = "server_order_one", .title = name_of(server), .lines = { place, elsewhere },
                             .closed = [id]() { focus_on(id); } });
}

// A row is a place, not a server: moving one changes what the rows say.
Line row(size_t place, Options options)
{
    Line line;
    line.id = row_id(place);
    line.icon = "server";
    line.kind = options.elsewhere ? settings_lines::Kind::OPENS : settings_lines::Kind::VALUE;
    line.applies = [place]() { return place < lantern_kit::load_servers().size(); };
    line.named = [place]() { return numbered(place, lantern_kit::load_servers().at(place)); };
    line.value = [place, options]() {
        return options.elsewhere && !lantern_kit::load_servers().at(place).elsewhere ? kit_text::str("server/apart") : std::string();
    };
    line.act = [place, options](std::function<void()> after) {
        const auto all = lantern_kit::load_servers();
        if (place >= all.size()) return;
        if (options.elsewhere) return open_server(all[place]);
        pick_place(all[place].id, [id = all[place].id, after = std::move(after)]() {
            after();
            focus_on(id);
        });
    };
    line.help = "kit/setting_help/server_order";
    line.help_title = kit_text::str("server/order");
    return line;
}
}   // namespace

Line line(Options options)
{
    Line l = settings_lines::opens("pf_server_order", "server", kit_text::str("server/order"), []() {
        const auto               all = lantern_kit::load_servers();
        std::vector<std::string> names;
        for (size_t i = 0; i < all.size() && i < NAMED; i++) names.push_back(name_of(all[i]));
        if (all.size() > NAMED) names.push_back("+" + std::to_string(all.size() - NAMED));
        return settings_lines::summary(names);
    }, [options]() { open(options); });
    l.applies = []() { return lantern_kit::load_servers().size() > 1; };
    return l;
}

void open(Options options)
{
    const size_t count = lantern_kit::load_servers().size();
    klog::info("lantern", "order of the servers opened: {} server(s), elsewhere {}", count, options.elsewhere ? "offered" : "not offered");
    Lines rows;
    for (size_t i = 0; i < count; i++) rows.push_back(row(i, options));
    SettingsActivity::open({ .id = "server_order", .title = kit_text::str("server/order"), .lines = std::move(rows) });
}

}   // namespace server_order_flow
