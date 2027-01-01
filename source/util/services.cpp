// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/services.hpp"

#include <algorithm>

#include "util/klog.hpp"
#include "util/paths.hpp"
#include "util/shared_json.hpp"

namespace services
{
namespace
{
constexpr int SCHEMA = 1;

// The words of `ALL` found in the entry's list.
template <class E, size_t N>
Bits<E> set_at(const nlohmann::json& entry, const char* key, const std::array<E, N>& all)
{
    Bits<E>    out;
    const auto found = entry.find(key);
    if (found == entry.end() || !found->is_array()) return out;
    for (const auto& word : *found)
        for (const E e : all)
            if (word == name(e)) out.add(e);
    return out;
}

// The words this build does not know are written back.
template <class E, size_t N>
void put(nlohmann::json& entry, const char* key, Bits<E> set, const std::array<E, N>& all)
{
    nlohmann::json words = nlohmann::json::array();
    if (const auto found = entry.find(key); found != entry.end() && found->is_array())
        for (const auto& word : *found)
            if (std::ranges::none_of(all, [&](E e) { return word == name(e); })) words.push_back(word);
    for (const E e : all)
        if (set.has(e)) words.push_back(name(e));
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
    r.pledged = set_at(entry, "pledged", ALL);
    r.stopped = set_at(entry, "stopped", ALL);
    r.off     = set_at(entry, "off", EXTRAS);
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
    klog::verbose("services", "read: saves {}, pledged [{}], stopped [{}], off [{}]", r.saves, names(r.pledged), names(r.stopped), names(r.off));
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
    put(entry, "pledged", record.pledged, ALL);
    put(entry, "stopped", record.stopped, ALL);
    put(entry, "off", record.off, EXTRAS);
    if (entry.empty()) servers.erase(uid);
    else servers[uid] = std::move(entry);
    if (!shared_json::write(file(), std::move(f), SCHEMA, why)) {
        klog::warn("services", "services.json not written: {}", *why);
        return false;
    }
    klog::debug("services", "saved: saves {}, pledged [{}], stopped [{}], off [{}]", record.saves, names(record.pledged), names(record.stopped),
                names(record.off));
    return true;
}

bool on(const std::string& uid, Extra extra) { return !load(uid).off.has(extra); }

bool turn(const std::string& uid, Extra extra, bool on, std::string* why)
{
    Record record = load(uid);
    record.off.set(extra, !on);
    return save(uid, record, why);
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
