// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/seen_messages.hpp"

#include <algorithm>
#include <cstdio>

#include "util/json_util.hpp"
#include "util/klog.hpp"
#include "util/paths.hpp"

namespace seen_messages
{

namespace
{
nlohmann::json root_of(bool* newer)
{
    std::string    text;
    nlohmann::json root;
    *newer = false;
    if (!paths::read_file(file(), text)) return nlohmann::json::object();
    if (!json_util::parse(text, &root) || !root.is_object()) {
        klog::warn("messages", "seen_messages.json is not a JSON object, read as empty");
        return nlohmann::json::object();
    }
    *newer = json_util::newer_schema(root, SCHEMA);
    if (*newer) {
        klog::warn("messages", "seen_messages.json is of a newer version, left alone");
        return nlohmann::json::object();
    }
    // Schema 1 held one server at the root: PlayGuard's development builds of
    // 2026-12-23. To remove once PlayGuard 1.5.0 is out.
    if (const std::string uid = json_util::string_at(root, "server"); !uid.empty())
        root["servers"][uid] = { { "agreed", json_util::flag_at(root, "agreed") }, { "ids", root.value("ids", nlohmann::json::array()) } };
    for (const char* old : { "server", "agreed", "ids" }) root.erase(old);
    if (const auto all = root.find("servers"); all != root.end() && !all->is_object()) root.erase(all);
    return root;
}

bool write(nlohmann::json& root, std::string* why)
{
    root["schema"] = SCHEMA;
    if (!paths::ensure_dir(paths::data_dir())) {
        *why = "cannot create the data folder";
        return false;
    }
    if (paths::atomic_write(file(), root.dump(2, ' ', false, nlohmann::json::error_handler_t::replace) + "\n", why)) return true;
    klog::warn("messages", "seen_messages.json not written: {}", *why);
    return false;
}
}   // namespace

std::string file() { return paths::data_dir() + "/seen_messages.json"; }

Kept load(const std::string& server)
{
    bool       newer = false;
    const auto root  = root_of(&newer);
    Kept       k;
    k.server = server;
    const nlohmann::json* all  = json_util::object_at(root, "servers");
    const nlohmann::json* mine = all ? json_util::object_at(*all, server.c_str()) : nullptr;
    if (!mine) return k;
    k.agreed = json_util::flag_at(*mine, "agreed");
    if (const nlohmann::json* ids = json_util::array_at(*mine, "ids"); k.agreed && ids)
        for (const auto& id : *ids)
            if (id.is_string()) (void)saw(k, id.get<std::string>());
    klog::verbose("messages", "seen and not said: {}, agreed {}", k.ids.size(), k.agreed);
    return k;
}

bool save(const Kept& kept, std::string* why)
{
    bool newer = false;
    auto root  = root_of(&newer);
    if (newer) {
        *why = "seen_messages.json is of a newer version";
        return false;
    }
    nlohmann::json& mine = root["servers"][kept.server];
    if (!mine.is_object()) mine = nlohmann::json::object();
    mine["agreed"] = kept.agreed;
    mine["ids"]    = kept.ids;
    if (!write(root, why)) return false;
    klog::debug("messages", "seen and not said: {} kept", kept.ids.size());
    return true;
}

bool saw(Kept& kept, const std::string& id)
{
    if (!kept.agreed || id.empty() || std::ranges::find(kept.ids, id) != kept.ids.end()) return false;
    kept.ids.push_back(id);
    if (kept.ids.size() > MAX_KEPT) kept.ids.erase(kept.ids.begin());
    return true;
}

bool agree(Kept& kept, bool agreed)
{
    const Kept before = kept;
    kept.agreed = agreed;
    if (!agreed) kept.ids.clear();
    return kept != before;
}

bool said(Kept& kept, const std::vector<std::string>& ids)
{
    return std::erase_if(kept.ids, [&](const std::string& id) { return std::ranges::find(ids, id) != ids.end(); }) > 0;
}

void forget(const std::string& server)
{
    if (!paths::exists_or_pending(file())) return;
    bool newer = false;
    auto root  = root_of(&newer);
    if (newer) return;
    std::string why;
    const auto  all = root.find("servers");
    if (all != root.end()) all->erase(server);
    if (all != root.end() && !all->empty()) {
        (void)write(root, &why);
        return;
    }
    if (std::remove(file().c_str()) != 0) klog::warn("messages", "seen_messages.json not removed");
    else klog::debug("messages", "seen_messages.json removed");
}

}   // namespace seen_messages
