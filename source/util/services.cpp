// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/services.hpp"

#include "util/klog.hpp"
#include "util/paths.hpp"
#include "util/shared_json.hpp"

namespace services
{
namespace
{
constexpr int SCHEMA = 1;

Set set_at(const nlohmann::json& entry, const char* key)
{
    Set        out;
    const auto found = entry.find(key);
    if (found == entry.end() || !found->is_array()) return out;
    for (const auto& word : *found)
        for (const Service s : ALL)
            if (word == name(s)) out.add(s);
    return out;
}

// The words this build does not know are written back.
void put(nlohmann::json& entry, const char* key, Set set)
{
    nlohmann::json words = nlohmann::json::array();
    if (const auto found = entry.find(key); found != entry.end() && found->is_array())
        for (const auto& word : *found)
            if (word != name(Service::BACKUPS) && word != name(Service::SAVES)) words.push_back(word);
    for (const Service s : ALL)
        if (set.has(s)) words.push_back(name(s));
    if (words.empty()) entry.erase(key);
    else entry[key] = std::move(words);
}

shared_json::File read()
{
    shared_json::File f = shared_json::read(file(), SCHEMA);
    if (f.newer) klog::warn("services", "services.json is of a newer version, left alone");
    else if (f.damaged) klog::warn("services", "services.json cannot be read, read as empty");
    return f;
}

Record record_of(const nlohmann::json& entry)
{
    Record r;
    r.saves   = entry.value("saves", nlohmann::json()) == true;
    r.pledged = set_at(entry, "pledged");
    r.stopped = set_at(entry, "stopped");
    return r;
}
}   // namespace

Status status(bool on, bool server_requires, bool server_proposes, bool pledged)
{
    if (server_requires && pledged) return Status::REQUIRED;
    if (on) return Status::ON;
    return server_proposes || server_requires ? Status::PROPOSED : Status::OFF;
}

bool warns_before_off(bool server_requires, bool pledged) { return server_requires && pledged; }

std::string file() { return paths::data_dir() + "/services.json"; }

Record load(const std::string& uid)
{
    const shared_json::File f = read();
    const auto              servers = f.root.find("servers");
    if (uid.empty() || servers == f.root.end() || !servers->is_object()) return {};
    const auto entry = servers->find(uid);
    if (entry == servers->end() || !entry->is_object()) return {};
    const Record r = record_of(*entry);
    klog::verbose("services", "read: saves {}, pledged [{}], stopped [{}]", r.saves, names(r.pledged), names(r.stopped));
    return r;
}

bool save(const std::string& uid, const Record& record, std::string* why)
{
    shared_json::File f = read();
    if (uid.empty()) {
        *why = "the server is not known yet";
        return false;
    }
    auto& servers = f.root["servers"];
    if (!servers.is_object()) servers = nlohmann::json::object();
    nlohmann::json entry = servers.contains(uid) && servers[uid].is_object() ? servers[uid] : nlohmann::json::object();
    if (record.saves) entry["saves"] = true;
    else entry.erase("saves");
    put(entry, "pledged", record.pledged);
    put(entry, "stopped", record.stopped);
    if (entry.empty()) servers.erase(uid);
    else servers[uid] = std::move(entry);
    if (!shared_json::write(file(), std::move(f), SCHEMA, why)) {
        klog::warn("services", "services.json not written: {}", *why);
        return false;
    }
    klog::debug("services", "saved: saves {}, pledged [{}], stopped [{}]", record.saves, names(record.pledged), names(record.stopped));
    return true;
}

std::vector<std::string> stopped_servers()
{
    std::vector<std::string> out;
    const shared_json::File  f = read();
    const auto               servers = f.root.find("servers");
    if (servers == f.root.end() || !servers->is_object()) return out;
    for (const auto& [uid, entry] : servers->items())
        if (entry.is_object() && !record_of(entry).stopped.empty()) out.push_back(uid);
    return out;
}

}   // namespace services
