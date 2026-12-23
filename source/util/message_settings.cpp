// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/message_settings.hpp"

#include <algorithm>
#include <tuple>
#include <utility>

#include "util/json_util.hpp"
#include "util/klog.hpp"
#include "util/paths.hpp"

namespace message_settings
{

namespace
{
using nlohmann::json;
constexpr int64_t SCHEMA = 1;
constexpr int     DAY_MINUTES = 24 * 60;

bool flag(const json& j, const char* key, bool fallback)
{
    const auto it = j.find(key);
    return it != j.end() && it->is_boolean() ? it->get<bool>() : fallback;
}

// The file as it is, an object always; `damaged`: there was something else.
json root_of(const std::string& path, bool* newer, bool* damaged)
{
    *newer = *damaged = false;
    std::string text;
    json        root;
    if (!paths::read_file(path, text)) return json::object();
    if (!json_util::parse(text, &root) || !root.is_object()) {
        *damaged = true;
        return json::object();
    }
    *newer = json_util::newer_schema(root, SCHEMA);
    return root;
}

Server server_of(const json& j)
{
    Server s;
    s.allowed   = flag(j, "allowed", s.allowed);
    s.most      = rich_message::display_of(json_util::string_at(j, "most")).value_or(s.most);
    s.badge     = flag(j, "badge", s.badge);
    s.sound     = flag(j, "sound", s.sound);
    s.important = flag(j, "important", s.important);
    if (const json* told = json_util::array_at(j, "told"))
        for (const json& id : *told)
            if (id.is_string() && s.told.size() < MAX_TOLD) s.told.push_back(id.get<std::string>());
    return s;
}

Settings settings_of(const json& root)
{
    Settings s;
    if (const json* servers = json_util::object_at(root, "servers"))
        for (const auto& item : servers->items())
            if (item.value().is_object()) s.servers[item.key()] = server_of(item.value());
    s.summary = (int)std::clamp<int64_t>(json_util::integer_or(root, "summary", NO_SUMMARY), NO_SUMMARY, DAY_MINUTES - 1);
    s.summary_day = json_util::integer_or(root, "summary_day");
    s.quiet_until = std::max<int64_t>(json_util::integer_or(root, "quiet_until"), FOR_EVER);
    return s;
}

// Over what is there: a key of a later version of the same schema stays.
void put(json& root, const Settings& s)
{
    root["schema"]      = SCHEMA;
    root["summary"]     = s.summary;
    root["summary_day"] = s.summary_day;
    root["quiet_until"] = s.quiet_until;
    if (!json_util::object_at(root, "servers")) root["servers"] = json::object();
    json& servers = root["servers"];
    for (const auto& [id, one] : s.servers) {
        if (!servers.contains(id) && servers.size() >= MAX_SERVERS) {
            klog::warn("messages", "settings: over {} servers, one is not kept", MAX_SERVERS);
            continue;
        }
        json& j = servers[id];
        if (!j.is_object()) j = json::object();
        j["allowed"]   = one.allowed;
        j["most"]      = rich_message::name(one.most);
        j["badge"]     = one.badge;
        j["sound"]     = one.sound;
        j["important"] = one.important;
        j["told"]      = one.told;
    }
}

bool leads(const Waiting& m, const Settings& s) { return m.level == Level::IMPORTANT && s.of(m.server).important; }

// Held until the summary's hour, then told of by it.
bool held(const Waiting& m, const Settings& s) { return s.summary != NO_SUMMARY && !leads(m, s); }
}   // namespace

Server Settings::of(const std::string& server) const
{
    const auto it = servers.find(server);
    return it != servers.end() ? it->second : Server{};
}

std::string file()
{
    std::string root = paths::sd_root();
    if (!root.ends_with('/')) root += '/';
    return root + "config/boreale/messages.json";
}

Settings read(const std::string& path, bool* newer)
{
    bool       later = false, damaged = false;
    const json root = root_of(path, &later, &damaged);
    if (newer) *newer = later;
    if (later) klog::warn("messages", "settings: written by a newer version, read as absent and kept");
    if (damaged) klog::warn("messages", "settings: not readable, the defaults are used");
    if (later) return {};
    Settings s = settings_of(root);
    klog::verbose("messages", "settings: {} server(s), summary {}, quiet until {}", s.servers.size(), s.summary, s.quiet_until);
    return s;
}

bool update(const std::string& path, const std::function<void(Settings&)>& change, std::string* why)
{
    bool newer = false, damaged = false;
    json root = root_of(path, &newer, &damaged);
    if (newer) {
        *why = "messages.json was written by a newer version";
        klog::warn("messages", "settings not written: {}", *why);
        return false;
    }
    if (damaged) paths::put_aside(path);
    const Settings before = settings_of(root);
    Settings       after = before;
    change(after);
    if (after == before && !damaged) return true;
    put(root, after);
    if (!paths::ensure_dir(path.substr(0, path.rfind('/'))) || !paths::atomic_write(path, root.dump(2), why)) {
        if (why->empty()) *why = "the SD card cannot be written";
        klog::error("messages", "settings not written: {}", *why);
        return false;
    }
    klog::debug("messages", "settings written: {} server(s), summary {}, quiet until {}", after.servers.size(), after.summary, after.quiet_until);
    return true;
}

bool was_told(const Server& server, const std::string& message) { return std::ranges::find(server.told, message) != server.told.end(); }

void tell(Settings& settings, const std::string& server, const std::string& message)
{
    std::vector<std::string>& told = settings.servers[server].told;
    std::erase(told, message);
    told.push_back(message);
    if (told.size() > MAX_TOLD) told.erase(told.begin(), told.end() - (std::ptrdiff_t)MAX_TOLD);
}

Display shown_as(const Waiting& m, const Settings& s, const Now& now)
{
    const Server server = s.of(m.server);
    if (!m.unread || m.level == Level::QUIET || !server.allowed || now.playing || s.quiet(now.time)) return Display::LIST;
    if (m.expires > 0 && m.expires <= now.time) return Display::LIST;
    Display d = std::min(m.display, server.most);
    if (!now.opening) d = std::min(d, Display::BANNER);
    if (m.expires == 0) d = std::min(d, Display::BRIEF);
    return d;
}

bool counted(const Waiting& m, const Settings& s, const Now& now)
{
    const Server server = s.of(m.server);
    if (!m.unread || m.level == Level::QUIET || !server.allowed || !server.badge) return false;
    return !held(m, s) || now.minute >= s.summary || m.when < now.time - (int64_t)now.minute * 60;
}

Plan plan(const std::vector<Waiting>& messages, const Settings& s, const Now& now)
{
    std::vector<size_t> order;
    for (size_t i = 0; i < messages.size(); i++)
        if (!was_told(s.of(messages[i].server), messages[i].id) && shown_as(messages[i], s, now) != Display::LIST) order.push_back(i);
    // The important ones first, then the newest.
    std::ranges::stable_sort(order, [&](size_t a, size_t b) {
        return std::tuple(leads(messages[a], s), messages[a].when) > std::tuple(leads(messages[b], s), messages[b].when);
    });
    Plan p;
    for (size_t i : order) {
        if (held(messages[i], s)) {
            p.summary++;
            continue;
        }
        const Display d = shown_as(messages[i], s, now);
        if (d == Display::POSTER && !p.poster) p.poster = i;
        // A second poster waits for the next opening, as a banner until then.
        else if (d >= Display::BANNER && !p.banner) p.banner = i;
        else if (d == Display::BRIEF) p.brief.push_back(i);
    }
    // Once a day, from its hour on, as the app opens.
    if (!now.opening || now.minute < s.summary || s.summary_day >= now.day) p.summary = 0;
    return p;
}

}   // namespace message_settings
