// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "lantern_kit/shared_servers.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <optional>

#include <aurore/extern/nlohmann/json.hpp>

#include "lantern_kit/servers.hpp"
#include "util/json_util.hpp"
#include "util/klog.hpp"
#include "util/paths.hpp"
#include "util/secret_box.hpp"
#include "util/shared_json.hpp"

namespace lantern_kit
{
namespace
{
using json = nlohmann::json;

constexpr int ACCESSES_SCHEMA = 1;

std::string own(const char* name) { return paths::data_dir() + "/" + name; }

void erase_file(const std::string& path)
{
    std::remove(path.c_str());
    std::remove((path + ".tmp").c_str());
}

// A {"schema": n, ...} file: an empty object when absent; nothing when it is
// of a newer version or cannot be read, and is then left alone.
std::optional<json> read_object(const std::string& path, int schema)
{
    if (!paths::exists_or_pending(path)) return json::object();
    std::string text;
    json        root;
    if (!paths::read_file(path, text) || !json_util::parse(text, &root) || !root.is_object() || json_util::newer_schema(root, schema))
        return std::nullopt;
    return root;
}

bool write_object(const std::string& path, json root, int schema)
{
    root["schema"] = schema;
    std::string why;
    if (paths::ensure_dir(path.substr(0, path.rfind('/'))) &&
        paths::atomic_write(path, root.dump(2, ' ', false, json::error_handler_t::replace) + "\n", &why))
        return true;
    klog::warn("lantern", "share: {} not written: {}", path.substr(path.rfind('/') + 1), why);
    return false;
}

json& object_in(json& root, const char* key)
{
    if (!root.contains(key) || !root[key].is_object()) root[key] = json::object();
    return root[key];
}

// The access of `uid` in a credentials file's object, nullptr when none.
const json* access_of(const json& root, const std::string& uid)
{
    const json* all = json_util::object_at(root, "servers");
    return all && !uid.empty() ? json_util::object_at(*all, uid.c_str()) : nullptr;
}

std::optional<std::string> open_box(const std::string& box)
{
    if (auto secret = secret_box::open_shared(box)) return secret;
    return secret_box::open(box);
}

std::string token_of(const json& entry) { return open_box(json_util::string_at(entry, "token")).value_or(""); }

// An app's own access, sealed again for all. Nothing when this console cannot
// open it: it was no access any more.
std::optional<json> resealed(json entry)
{
    for (const char* key : { "token", "key" }) {
        if (!entry.contains(key)) continue;
        const auto secret = open_box(json_util::string_at(entry, key));
        const auto box    = secret ? secret_box::seal_shared(*secret) : std::nullopt;
        if (!box) return std::nullopt;
        entry[key] = *box;
    }
    if (!entry.contains("token")) return std::nullopt;
    return entry;
}

bool same_address(const Server& a, const Server& b)
{
    return (!a.lan_url.empty() && a.lan_url == b.lan_url) || (!a.wan_url.empty() && a.wan_url == b.wan_url);
}

bool same_server(const Server& a, const Server& b)
{
    if (!a.uid.empty() && !b.uid.empty()) return a.uid == b.uid;
    return same_address(a, b);
}

bool was_removed(const json& shared, const Server& s)
{
    const auto list = shared.find("removed");
    if (list == shared.end() || !list->is_array()) return false;
    return std::any_of(list->begin(), list->end(), [&](const json& r) {
        if (!r.is_object()) return false;
        const std::string uid = json_util::string_at(r, "uid");
        if (!uid.empty()) return uid == s.uid;
        if (!s.uid.empty()) return false;
        return (!s.lan_url.empty() && json_util::string_at(r, "lan_url") == s.lan_url) ||
               (!s.wan_url.empty() && json_util::string_at(r, "wan_url") == s.wan_url);
    });
}

// An access no longer used: kept for its server to be told (lantern_kit/leaving).
void give_up(json& leaving, const Server& s, json entry)
{
    if (s.uid.empty()) return;
    entry["lan_url"] = s.lan_url;
    entry["wan_url"] = s.wan_url;
    entry["since"]   = (int64_t)std::time(nullptr);
    object_in(leaving, "servers")[s.uid] = std::move(entry);
}

// The rights asked for: a wider access serves both apps.
bool wider(const Server& a, const Server& b) { return a.asked.size() > b.asked.size(); }

bool share_list(Shared& out)
{
    const std::string own_list = own("servers.json"), own_access = own("lantern.json"), own_leaving = own("lantern-leaving.json");
    if (!paths::exists_or_pending(own_list)) return true;
    std::string mine_text;
    json        mine_root;
    if (!paths::read_file(own_list, mine_text) || !json_util::parse(mine_text, &mine_root) || !mine_root.is_object() ||
        servers_foreign(mine_text)) {
        klog::info("lantern", "share: this app's servers.json left where it is (not of this version)");
        return false;
    }
    std::string text;
    if (paths::read_file(servers_file(), text) && servers_foreign(text)) return false;
    const auto list_root = read_object(servers_file(), SERVERS_SCHEMA);
    auto       access    = read_object(shared_json::path("lantern"), 1);
    auto       leaving   = read_object(shared_json::path("lantern-leaving"), 1);
    const auto mine_acc  = read_object(own_access, 1);
    const auto mine_left = read_object(own_leaving, 1);
    if (!access || !leaving || !mine_acc || !mine_left || !secret_box::seal_shared("probe")) {
        klog::warn("lantern", "share: a file of a newer version, or the console's key is missing: nothing moved");
        return false;
    }
    if (!list_root) paths::put_aside(servers_file());   // damaged: a newer one was told apart above

    const std::vector<Server> mine = servers_from_json(mine_text);
    const json                before = list_root.value_or(json::object());
    std::vector<Server>       all = before.empty() ? std::vector<Server>() : servers_from_json(before.dump());
    std::vector<Server>       left;
    for (const Server& s : mine) {
        const json* kept  = access_of(*mine_acc, s.uid);
        const auto  entry = kept ? resealed(*kept) : std::nullopt;
        const auto  at    = std::find_if(all.begin(), all.end(), [&](const Server& o) { return same_server(o, s); });
        if (at == all.end()) {
            if (was_removed(before, s)) {
                if (entry) {
                    give_up(*leaving, s, *entry);
                    out.replaced.push_back(s.uid);
                }
                klog::info("lantern", "share: a server removed by another app is not brought back");
                continue;
            }
            if (all.size() >= MAX_SERVERS) {
                left.push_back(s);
                continue;
            }
            Server added = s;
            if (find_server(all, added.id)) {
                added.id = new_server_id();
                out.renamed.emplace_back(s.id, added.id);
            }
            if (entry && !access_of(*access, s.uid)) object_in(*access, "servers")[s.uid] = *entry;
            all.push_back(std::move(added));
            continue;
        }
        Server& m = *at;
        if (m.id != s.id) out.renamed.emplace_back(s.id, m.id);
        if (m.name.empty()) m.name = s.name;
        if (m.lan_url.empty()) m.lan_url = s.lan_url;
        if (m.wan_url.empty()) m.wan_url = s.wan_url;
        if (!entry) {
            if (m.uid.empty()) m.uid = s.uid;
            continue;
        }
        const json* theirs = access_of(*access, m.uid);
        if (!theirs && was_removed(before, s)) {   // signed out of in another app
            give_up(*leaving, s, *entry);
            out.replaced.push_back(s.uid);
            continue;
        }
        if (!theirs) {
            m.uid   = s.uid;
            m.asked = s.asked;
            object_in(*access, "servers")[s.uid] = *entry;
        } else if (token_of(*theirs) != token_of(*entry)) {
            if (wider(s, m)) {
                give_up(*leaving, m, *theirs);
                object_in(*access, "servers")[m.uid] = *entry;
                m.asked = s.asked;
            } else {
                give_up(*leaving, s, *entry);
                out.replaced.push_back(s.uid);
            }
        }
    }
    // The sign-outs this app had still to tell.
    if (const json* kept = json_util::object_at(*mine_left, "servers"))
        for (const auto& [uid, value] : kept->items())
            if (value.is_object() && !access_of(*leaving, uid))
                if (const auto entry = resealed(value)) object_in(*leaving, "servers")[uid] = *entry;

    json root = json::parse(servers_to_json(all, before.empty() ? "" : before.dump()), nullptr, false);
    if (json_util::string_at(root, "device").empty())
        if (const std::string device = json_util::string_at(mine_root, "device"); !device.empty()) root["device"] = device;
    if (!write_object(shared_json::path("lantern"), *access, 1)) return false;
    if (json_util::object_at(*leaving, "servers") && !write_object(shared_json::path("lantern-leaving"), *leaving, 1)) return false;
    if (!write_object(servers_file(), std::move(root), SERVERS_SCHEMA)) return false;
    erase_file(own_access);
    erase_file(own_leaving);
    if (left.empty()) erase_file(own_list);
    else if (std::string why; !paths::atomic_write(own_list, servers_to_json(left, mine_text), &why))
        klog::warn("lantern", "share: {} server(s) past the limit not kept apart: {}", left.size(), why);
    klog::info("lantern", "share: {} server(s) of this app now every app's, {} already there under another id, {} left out", mine.size() - left.size(),
               out.renamed.size(), left.size());
    return true;
}

// What servers name and what was refused (lantern_kit/companions).
void share_companions()
{
    const std::string mine_file = own("companions.json"), shared_file = shared_json::path("companions");
    if (!paths::exists_or_pending(mine_file)) return;
    const auto mine = read_object(mine_file, 1);
    auto       all  = read_object(shared_file, 1);
    if (!mine || !all) return;
    for (const auto& [key, id] : { std::pair<const char*, const char*>{ "lists", "by" }, { "refused", "uid" } }) {
        json merged = all->contains(key) && (*all)[key].is_array() ? (*all)[key] : json::array();
        if (const auto list = mine->find(key); list != mine->end() && list->is_array())
            for (const json& item : *list)
                if (item.is_object() && std::none_of(merged.begin(), merged.end(), [&](const json& o) {
                        return o.is_object() && json_util::string_at(o, id) == json_util::string_at(item, id);
                    }))
                    merged.push_back(item);
        (*all)[key] = std::move(merged);
    }
    if (write_object(shared_file, std::move(*all), 1)) erase_file(mine_file);
}
}   // namespace

Shared share_servers()
{
    Shared out;
    if (!share_list(out)) out = {};
    share_companions();
    return out;
}

std::string accesses_file() { return own("accesses.json"); }

bool has_access(const std::string& uid)
{
    const auto root = read_object(shared_json::path("lantern"), 1);
    return root && access_of(*root, uid);
}

std::vector<std::string> stale_accesses()
{
    std::vector<std::string> stale;
    const auto               shared = read_object(shared_json::path("lantern"), 1);
    auto                     mine   = read_object(accesses_file(), ACCESSES_SCHEMA);
    if (!shared || !mine) return stale;
    json now = json::object();
    if (const json* all = json_util::object_at(*shared, "servers"))
        for (const auto& [uid, entry] : all->items())
            if (entry.is_object()) now[uid] = json_util::string_at(entry, "access");
    if (const json* seen = json_util::object_at(*mine, "accesses"))
        for (const auto& [uid, access] : seen->items())
            if (!now.contains(uid) || now[uid] != access) stale.push_back(uid);
    if (json_util::object_at(*mine, "accesses") ? (*mine)["accesses"] != now : !now.empty()) {
        (*mine)["accesses"] = std::move(now);
        (void)write_object(accesses_file(), std::move(*mine), ACCESSES_SCHEMA);
    }
    return stale;
}

}   // namespace lantern_kit
