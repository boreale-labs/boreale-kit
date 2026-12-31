// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/synced.hpp"

#include "util/json_util.hpp"
#include "util/klog.hpp"
#include "util/paths.hpp"

namespace synced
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
        klog::warn("account", "synced.json is not a JSON object, read as empty");
        return nlohmann::json::object();
    }
    *newer = json_util::newer_schema(root, SCHEMA);
    if (*newer) return nlohmann::json::object();
    return root;
}
}   // namespace

std::string file() { return paths::data_dir() + "/synced.json"; }

std::string load(const std::string& server)
{
    bool       newer = false;
    const auto root  = root_of(&newer);
    const nlohmann::json* all = json_util::object_at(root, "servers");
    return all ? json_util::string_at(*all, server.c_str()) : "";
}

bool save(const std::string& server, const std::string& stamp)
{
    bool newer = false;
    auto root  = root_of(&newer);
    if (newer || server.empty()) return false;
    nlohmann::json& all = root["servers"];
    if (!all.is_object()) all = nlohmann::json::object();
    all[server]    = stamp;
    root["schema"] = SCHEMA;
    std::string why;
    if (paths::ensure_dir(paths::data_dir())
        && paths::atomic_write(file(), root.dump(2, ' ', false, nlohmann::json::error_handler_t::replace) + "\n", &why))
        return true;
    klog::warn("account", "synced.json not written: {}", why);
    return false;
}

}   // namespace synced
