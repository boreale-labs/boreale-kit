// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "lantern_kit/servers.hpp"

#include "util/clear_link.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <mutex>
#include <random>
#include <string>
#include <sys/stat.h>

#include <aurore/extern/nlohmann/json.hpp>

#include "app_id.h"
#include "util/klog.hpp"
#include "util/paths.hpp"
#include "util/shared_json.hpp"

namespace lantern_kit
{
namespace
{
using json = nlohmann::json;

// servers.json as last read, with its size and time: the Home tab asks for
// the servers at every refresh, and a stat costs less than reading and
// parsing it again. save_servers() forgets it.
struct Cache
{
    std::string         path;
    off_t               size  = -1;
    time_t              mtime = 0;
    std::vector<Server> servers;
};
std::mutex s_cache_lock;
Cache      s_cache;

const char* connection_name(Connection c) { return c == Connection::Lan ? "lan" : c == Connection::Wan ? "wan" : "auto"; }

std::string str(const json& j, const char* key, size_t max = 2048)
{
    const auto it = j.find(key);
    if (it == j.end() || !it->is_string()) return "";
    std::string s = it->get<std::string>();
    return s.size() <= max ? s : "";
}

bool https_or_empty(const std::string& u) { return u.empty() || (u.size() > 8 && u.starts_with("https://")); }
bool usable(const std::string& u) { return https_or_empty(u) || clear_link::is_plain(u); }

constexpr size_t MAX_ASKED = 32;   // rights, of a file edited by hand

// The keys of a server servers_to_json writes.
constexpr const char* KNOWN[] = { "id", "name", "lan_url", "wan_url", "connection", "uid", "asked", "elsewhere", "named_by", "clear_ok" };

// The schema of servers.json's text: 1 when it has none (files from before
// it was read), 0 when it is not a whole number.
int64_t schema_of(const json& root)
{
    const auto it = root.find("schema");
    if (it == root.end()) return 1;
    if (it->is_number_unsigned()) return it->get<uint64_t>() > INT32_MAX ? INT32_MAX : (int64_t)it->get<uint64_t>();
    return it->is_number_integer() ? it->get<int64_t>() : 0;
}

json kept_of(const std::string& kept)
{
    json j = kept.empty() ? json::object() : json::parse(kept, nullptr, false);
    return j.is_object() ? j : json::object();
}
}   // namespace

std::string servers_to_json(const std::vector<Server>& servers, const std::string& previous)
{
    json list = json::array();
    for (const Server& s : servers) {
        // What this build does not know first.
        json j = kept_of(s.kept);
        j["id"] = s.id;
        j["name"] = s.name;
        j["lan_url"] = s.lan_url;
        j["wan_url"] = s.wan_url;
        j["connection"] = connection_name(s.connection);
        j["uid"] = s.uid;
        if (!s.asked.empty()) j["asked"] = s.asked;
        if (!s.elsewhere) j["elsewhere"] = false;
        if (!s.named_by.empty()) j["named_by"] = s.named_by;
        if (!s.clear_ok.empty()) j["clear_ok"] = s.clear_ok;
        list.push_back(j);
    }
    json root = previous.empty() ? json::object() : json::parse(previous, nullptr, false);
    if (!root.is_object()) root = json::object();
    root["schema"] = SERVERS_SCHEMA;
    root["servers"] = list;
    return root.dump(2) + "\n";
}

std::vector<Server> servers_from_json(const std::string& text)
{
    std::vector<Server> out;
    const json          root = json::parse(text, nullptr, false);
    if (root.is_discarded() || !root.is_object()) {
        klog::warn("lantern", "servers.json: not a JSON object ({} bytes), no server read", text.size());
        return out;
    }
    const int64_t schema = schema_of(root);
    if (schema != SERVERS_SCHEMA) {
        klog::warn("lantern", "servers.json: schema {} not read (this build reads {})", schema, SERVERS_SCHEMA);
        return out;
    }
    const auto list = root.find("servers");
    if (list == root.end() || !list->is_array()) {
        klog::debug("lantern", "servers.json: no servers list");
        return out;
    }
    size_t dropped = 0;
    for (const json& j : *list) {
        if (!j.is_object() || out.size() >= MAX_SERVERS) {
            dropped++;
            continue;
        }
        Server s;
        s.id = str(j, "id", 64);
        s.name = str(j, "name", 128);
        s.lan_url = str(j, "lan_url");
        s.wan_url = str(j, "wan_url");
        const std::string c = str(j, "connection", 8);
        s.connection = c == "lan" ? Connection::Lan : c == "wan" ? Connection::Wan : Connection::Auto;
        s.uid = str(j, "uid", 64);
        s.named_by = str(j, "named_by", 64);
        s.clear_ok = str(j, "clear_ok", 300);
        if (const auto asked = j.find("asked"); asked != j.end() && asked->is_array())
            for (const json& scope : *asked)
                if (scope.is_string() && s.asked.size() < MAX_ASKED) s.asked.push_back(scope.get<std::string>());
        if (const auto elsewhere = j.find("elsewhere"); elsewhere != j.end() && elsewhere->is_boolean()) s.elsewhere = elsewhere->get<bool>();
        // An address that is neither https nor http (a file edited by hand) is dropped.
        if (!usable(s.lan_url)) {
            klog::warn("lantern", "servers.json: server #{} has a lan address that cannot be used, dropped", out.size() + 1);
            s.lan_url.clear();
        }
        if (!usable(s.wan_url)) {
            klog::warn("lantern", "servers.json: server #{} has a wan address that cannot be used, dropped", out.size() + 1);
            s.wan_url.clear();
        }
        // Without encryption a server has that one address: never a way between the two. Beside an
        // https one, the plain one goes.
        if (!plain_url(s).empty() && !s.lan_url.empty() && !s.wan_url.empty()) {
            klog::warn("lantern", "servers.json: server #{} has a plain address beside another, dropped", out.size() + 1);
            (clear_link::is_plain(s.wan_url) ? s.wan_url : s.lan_url).clear();
        }
        json kept = json::object();
        for (const auto& [key, value] : j.items()) {
            if (std::ranges::find_if(KNOWN, [&](const char* k) { return key == k; }) == std::end(KNOWN)) kept[key] = value;
        }
        if (!kept.empty()) s.kept = kept.dump();
        if (s.id.empty() || (s.lan_url.empty() && s.wan_url.empty())) {
            klog::warn("lantern", "servers.json: an entry without id or address skipped");
            dropped++;
            continue;
        }
        klog::verbose("lantern", "servers.json: server #{} read (lan={} wan={} paired={})", out.size() + 1, !s.lan_url.empty(),
                      !s.wan_url.empty(), !s.uid.empty());
        out.push_back(std::move(s));
    }
    klog::debug("lantern", "servers.json: {} servers read, {} entries dropped (schema {})", out.size(), dropped, schema);
    return out;
}

std::string servers_file() { return shared_json::path("servers"); }

const std::string& plain_url(const Server& s)
{
    static const std::string none;
    if (clear_link::is_plain(s.lan_url)) return s.lan_url;
    return clear_link::is_plain(s.wan_url) ? s.wan_url : none;
}

namespace
{
// What the person accepted to reach without encryption, told to util/clear_link.
void register_clear(const std::vector<Server>& servers)
{
    std::vector<std::string> kept;
    for (const Server& s : servers)
        if (!s.clear_ok.empty() && s.clear_ok == clear_link::endpoint(plain_url(s))) kept.push_back(s.clear_ok);
    clear_link::set_kept(std::move(kept));
}
}   // namespace

std::vector<Server> load_servers()
{
    const std::string file = servers_file();
    struct stat       st{};
    if (::stat(file.c_str(), &st) != 0) {
        klog::debug("lantern", "servers: no servers.json");
        return {};
    }
    {
        std::lock_guard lock(s_cache_lock);
        if (s_cache.path == file && s_cache.size == st.st_size && s_cache.mtime == st.st_mtime) {
            klog::verbose("lantern", "servers: cache hit, {} servers", s_cache.servers.size());
            return s_cache.servers;
        }
    }
    klog::verbose("lantern", "servers: cache miss, reading servers.json ({} bytes)", (long long)st.st_size);
    std::string text;
    if (!paths::read_file(file, text)) {
        klog::warn("lantern", "servers: servers.json cannot be read");
        return {};
    }
    std::vector<Server> servers = servers_from_json(text);
    register_clear(servers);
    std::lock_guard lock(s_cache_lock);
    s_cache = { file, st.st_size, st.st_mtime, servers };
    return servers;
}

bool servers_foreign(const std::string& text)
{
    const json root = json::parse(text, nullptr, false);
    if (!root.is_object()) return false;
    const int64_t schema = schema_of(root);
    return schema > SERVERS_SCHEMA || (schema == 1 && root.contains("servers"));
}

namespace
{
constexpr size_t MAX_REMOVED = 64;

// `text` with the servers that left the list since `old`, or were signed out
// of, under "removed": another app that still kept one for itself does not
// bring it back (lantern_kit/shared_servers). One added again is taken off.
std::string with_removed(const std::string& text, const std::string& old, const std::vector<Server>& now)
{
    json root = json::parse(text, nullptr, false);
    if (!root.is_object()) return text;
    json       removed = root.contains("removed") && root["removed"].is_array() ? root["removed"] : json::array();
    const auto back    = [&](const json& r) {
        const std::string uid = str(r, "uid", 64), lan = str(r, "lan_url"), wan = str(r, "wan_url");
        return std::ranges::any_of(now, [&](const Server& s) {
            if (!uid.empty()) return s.uid == uid;
            return (!lan.empty() && s.lan_url == lan) || (!wan.empty() && s.wan_url == wan);
        });
    };
    if (!old.empty())
        for (const Server& before : servers_from_json(old)) {
            const Server* s = find_server(now, before.id);
            if (s && (before.uid.empty() || s->uid == before.uid)) continue;
            removed.push_back({ { "uid", before.uid }, { "lan_url", before.lan_url }, { "wan_url", before.wan_url } });
        }
    json kept = json::array();
    for (const json& r : removed)
        if (r.is_object() && !back(r)) kept.push_back(r);
    while (kept.size() > MAX_REMOVED) kept.erase(kept.begin());
    if (kept.empty()) root.erase("removed");
    else root["removed"] = std::move(kept);
    return root.dump(2) + "\n";
}

bool write(const std::vector<Server>* servers, const std::string* device, std::string* why)
{
    // Another build's file is left as it is: this one would lose what it
    // cannot read.
    std::string old;
    if (paths::read_file(servers_file(), old) && servers_foreign(old)) {
        if (why) *why = "servers.json is of another version of " APP_NAME;
        klog::warn("lantern", "servers: save refused, servers.json is of another version of " APP_NAME);
        return false;
    }
    const std::string dir = servers_file().substr(0, servers_file().rfind('/'));
    if (!paths::ensure_dir(dir)) {
        if (why) *why = "cannot create " + dir;
        klog::warn("lantern", "servers: save failed, cannot create the data folder");
        return false;
    }
    std::string text = servers ? with_removed(servers_to_json(*servers, old), old, *servers) : old;
    if (device) {
        // The servers as they are.
        json root = json::parse(old.empty() ? servers_to_json({}) : old, nullptr, false);
        if (!root.is_object()) root = json::parse(servers_to_json({}));
        root["device"] = *device;
        text = root.dump(2, ' ', false, json::error_handler_t::replace) + "\n";
    }
    const bool written = paths::atomic_write(servers_file(), text, why);
    // After the write, so that a load meanwhile does not keep the old file.
    std::lock_guard lock(s_cache_lock);
    s_cache = {};
    if (written) klog::info("lantern", "servers saved: {}", servers ? std::to_string(servers->size()) + " servers" : "the console's name");
    else klog::warn("lantern", "servers: write failed");
    return written;
}
}   // namespace

bool save_servers(const std::vector<Server>& servers, std::string* why)
{
    if (!write(&servers, nullptr, why)) return false;
    register_clear(servers);
    return true;
}

namespace
{
bool set_clear(const std::string& id, bool kept)
{
    std::vector<Server> all = load_servers();
    for (Server& s : all) {
        if (s.id != id || plain_url(s).empty()) continue;
        const std::string url = plain_url(s);
        if (!kept) clear_link::withdraw(url);
        s.clear_ok = kept ? clear_link::endpoint(url) : "";
        std::string why;
        const bool  saved = save_servers(all, &why);
        if (saved)
            klog::info("lantern", "a server without encryption: {}", kept ? "accepted for good" : "acceptance withdrawn");
        else
            klog::error("lantern", "a server without encryption: {} could not be saved: {}", kept ? "the acceptance" : "the withdrawal", why);
        return saved;
    }
    return false;
}
}   // namespace

bool keep_clear(const std::string& id) { return set_clear(id, true); }
bool withdraw_clear(const std::string& id) { return set_clear(id, false); }

bool save_device_name(const std::string& name, std::string* why) { return write(nullptr, &name, why); }

std::string load_device_name()
{
    std::string text;
    if (paths::read_file(servers_file(), text)) {
        const json root = json::parse(text, nullptr, false);
        if (root.is_object() && schema_of(root) == SERVERS_SCHEMA)
            if (std::string kept = str(root, "device", 128); !kept.empty()) return kept;
    }
    // The pairing codes' symbols: none to mistake for another.
    static const char  SYMBOLS[] = "23456789ABCDEFGHJKLMNPQRSTUVWXYZ";
    std::random_device rd;
    std::string        name = "Boréale ";
    for (int i = 0; i < 4; i++) name += SYMBOLS[rd() & 31];
    std::string why;
    klog::info("lantern", "servers: a name made for this console");
    if (!save_device_name(name, &why)) klog::warn("lantern", "servers: the console's name is not kept: {}", why);
    return name;
}

std::string new_server_id()
{
    static const char  HEX[] = "0123456789abcdef";
    std::random_device rd;
    std::string        id;
    for (int i = 0; i < 16; i++)
        id += HEX[rd() & 15];
    return id;
}

const Server* find_server(const std::vector<Server>& servers, const std::string& id)
{
    for (const Server& s : servers)
        if (s.id == id) return &s;
    klog::verbose("lantern", "servers: id not found among {}", servers.size());
    return nullptr;
}

bool move_server(std::vector<Server>& servers, const std::string& id, size_t to)
{
    const auto at = std::ranges::find(servers, id, &Server::id);
    if (at == servers.end()) return false;
    const size_t from = at - servers.begin();
    to = std::min(to, servers.size() - 1);
    if (from == to) return false;
    if (from < to) std::rotate(at, at + 1, servers.begin() + to + 1);
    else std::rotate(servers.begin() + to, at, at + 1);
    klog::debug("lantern", "servers: #{} moved to #{} of {}", from + 1, to + 1, servers.size());
    return true;
}

bool may_help(const Server& a, const Server& b)
{
    return a.elsewhere && b.elsewhere && !a.uid.empty() && !b.uid.empty() && a.uid != b.uid;
}

std::string check_server(const Server& s)
{
    if (s.lan_url.empty() && s.wan_url.empty()) {
        klog::debug("lantern", "server check: no address");
        return "an address at least";
    }
    if (const std::string& plain = plain_url(s); !plain.empty()) {
        if (!s.lan_url.empty() && !s.wan_url.empty()) {
            klog::debug("lantern", "server check: a plain address beside another");
            return "an http:// address goes alone";
        }
        if (clear_link::endpoint(plain).empty() || clear_link::public_number(plain)) {
            klog::debug("lantern", "server check: a plain address that is not of a local network");
            return "http:// on the local network only";
        }
        return "";
    }
    for (const std::string* u : {&s.lan_url, &s.wan_url})
        if (!u->empty() && (u->size() <= 8 || u->compare(0, 8, "https://") != 0)) {
            klog::debug("lantern", "server check: an address is not https");
            return "https:// addresses only";
        }
    return "";
}

}   // namespace lantern_kit
