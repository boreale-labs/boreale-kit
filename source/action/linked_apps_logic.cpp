// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "action/linked_apps_logic.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>

#include <aurore/cadran/util/safe_text.hpp>
#include <aurore/extern/nlohmann/json.hpp>

#include "action/log_logic.hpp"
#include "bl_agent_conf.h"
#include "bl_grants.h"
#include "bl_log.h"
#include "util/log_tail.hpp"
#include "util/paths.hpp"
#include "util/shared_json.hpp"

namespace linked_apps_logic
{

namespace
{
using nlohmann::json;

std::string under(const std::string& sd_root, const char* file)
{
    return sd_root + (sd_root.empty() || sd_root.back() != '/' ? "/" : "") + file;
}

std::string text_of(const json& object, const char* key)
{
    const auto it = object.find(key);
    return it != object.end() && it->is_string() ? it->get<std::string>() : std::string();
}

bool flag_of(const json& object, const char* key)
{
    const auto it = object.find(key);
    return it != object.end() && it->is_boolean() && it->get<bool>();
}

int64_t number_of(const json& object, const char* key)
{
    const auto it = object.find(key);
    return it != object.end() && it->is_number_integer() ? it->get<int64_t>() : 0;
}

bool valid_identity(const std::string& identity)
{
    if (identity == BL_IDENTITY_HBL || identity == BL_IDENTITY_UNKNOWN) return true;
    return identity.size() == 16 &&
           std::all_of(identity.begin(), identity.end(), [](unsigned char c) { return std::isxdigit(c); });
}

std::string shown_name(const std::string& name, const std::string& module)
{
    const std::string clean = safe_text::clean(name, BL_APP_NAME_MAX - 1, false);
    return clean.empty() ? module : clean;
}

// The entry of `module` that is a decision (the agent skips one without `allowed`).
const json* decision_of(const json& root, const std::string& module)
{
    const auto apps = root.find("apps");
    if (apps == root.end() || !apps->is_object()) return nullptr;
    const auto it = apps->find(module);
    if (it == apps->end() || !it->is_object()) return nullptr;
    const auto allowed = it->find("allowed");
    return allowed != it->end() && allowed->is_boolean() ? &*it : nullptr;
}

bool has_program(const json& entry, const std::string& identity)
{
    const auto programs = entry.find("programs");
    if (programs == entry.end() || !programs->is_array()) return false;
    return std::any_of(programs->begin(), programs->end(), [&](const json& p) { return p.is_string() && p == identity; });
}

// The identity last, the oldest dropped when the agent's four are taken.
void add_program(json& entry, const std::string& identity)
{
    if (has_program(entry, identity)) return;
    json programs = entry.contains("programs") && entry["programs"].is_array() ? entry["programs"] : json::array();
    programs.push_back(identity);
    while (programs.size() > BL_GRANT_PROGRAMS) programs.erase(programs.begin());
    entry["programs"] = std::move(programs);
}

// Whether the agent reads `text` and finds `module` in it.
bool agent_reads(const std::string& text, const std::string& module)
{
    if (text.size() + 1 >= BL_GRANTS_TEXT) return false;
    auto grants = std::make_unique<BlGrants>();
    auto tokens = std::make_unique<BlJTok[]>(BL_GRANTS_TOKENS);
    return bl_grants_parse(grants.get(), text.data(), text.size(), tokens.get(), BL_GRANTS_TOKENS) == BlGrantsRead_Ok &&
           bl_grants_find(grants.get(), module.c_str()) != nullptr;
}

// Of each journal file, what is read: the screen is built on the UI thread.
constexpr size_t JOURNAL_BYTES = 128 * 1024;

void read_activity(const std::string& sd_root, State& state)
{
    std::string text;
    if (!paths::read_file(under(sd_root, BL_ACTIVITY_FILE), text)) return;
    auto activities = std::make_unique<BlActivities>();
    auto tokens     = std::make_unique<BlJTok[]>(BL_GRANTS_TOKENS);
    if (bl_activities_parse(activities.get(), text.data(), text.size(), tokens.get(), BL_GRANTS_TOKENS) != BlGrantsRead_Ok)
        return;
    state.recorded = true;
    state.since    = activities->since;
    for (App& app : state.apps) {
        const BlActivity* a = bl_activities_find(activities.get(), app.module.c_str());
        if (!a) continue;
        app.has_last    = a->has_last;
        app.has_refused = a->has_refused;
        app.last        = a->last;
        app.refused     = a->refused;
    }
}

// The word at the start of `said`, taken off it.
bool take(std::string& said, const char* lead)
{
    if (!said.starts_with(lead)) return false;
    said.erase(0, std::strlen(lead));
    return true;
}

// The counts a session's last line ends with.
void left_of(const std::string& said, JournalEntry& e)
{
    const size_t at = said.find(" not sent");
    if (at == std::string::npos) return;
    const size_t from = said.rfind(", ", at);
    std::sscanf(said.c_str() + (from == std::string::npos ? 0 : from + 2), "%u not sent, %u", &e.unsent, &e.untaken);
}

// "<sub>[, retained]…, 34 B[, replaces one not sent][, waits: offline]: <content>"
// after "publish ", and "[<sub> ]<what>, 14 B: <content>" after "order ".
// The content may hold anything, so the header is read from its start.
bool split_content(const std::string& said, std::string& head, JournalEntry& e)
{
    for (size_t at = said.find(" B"); at != std::string::npos; at = said.find(" B", at + 1)) {
        const size_t comma = said.rfind(", ", at);
        if (comma == std::string::npos || comma + 2 == at ||
            said.find_first_not_of("0123456789", comma + 2) != at)
            continue;
        std::string rest = said.substr(at + 2);
        take(rest, ", replaces one not sent");
        e.waiting = take(rest, ", waits: offline");
        if (!take(rest, ": ")) continue;
        head      = said.substr(0, comma);
        e.content = rest;
        return true;
    }
    return false;
}

// What follows "app=<module> " in a line of the agent's (agent_relay.c).
JournalEntry event_of(std::string said)
{
    JournalEntry e;
    if (const size_t at = said.rfind(" (after "); at != std::string::npos && said.ends_with(" repeat(s))")) {
        std::sscanf(said.c_str() + at, " (after %u", &e.repeats);
        said.erase(at);
    }
    const std::string whole = said;
    char              version[32] = "", reason[32] = "", yes[4] = "", also[4] = "";
    std::string       head;
    if (said.starts_with("opened: ")) {
        e.kind = JournalEntry::Kind::Opened;
        if (std::sscanf(said.c_str(), "opened: version %31[^,]", version) == 1 && std::string(version) != "?")
            e.version = version;
    } else if (take(said, "refused: ")) {
        e.kind   = JournalEntry::Kind::Refused;
        e.reason = said;
    } else if (take(said, "publish")) {
        // A refusal says why last; its topic is left out when it is not one.
        const size_t at = said.find(" refused: ");
        if (split_content(said, head, e)) {
            e.kind = JournalEntry::Kind::Published;
            take(head, " ");
            e.topic = head.substr(0, head.find(", retained"));
        } else if (at != std::string::npos) {
            e.kind   = JournalEntry::Kind::PublishRefused;
            e.reason = said.substr(at + 10);
            if (at > 1) e.topic = said.substr(1, at - 1);
        }
    } else if (take(said, "order ")) {
        const size_t dropped = said.find("dropped: ");
        if (split_content(said, head, e)) {
            const size_t received = head.find("received, waiting for the app");
            if (dropped != std::string::npos && dropped < head.size()) {
                e.kind   = JournalEntry::Kind::OrderDropped;
                e.reason = head.substr(dropped + 9);
                e.topic  = head.substr(0, dropped);
            } else if (received != std::string::npos) {
                e.kind  = JournalEntry::Kind::OrderReceived;
                e.topic = head.substr(0, received);
            }
        } else if (const size_t at = said.find("taken by the app"); at != std::string::npos) {
            e.kind  = JournalEntry::Kind::OrderTaken;
            e.topic = said.substr(0, at);
        }
        while (e.topic.ends_with(' ')) e.topic.pop_back();
    } else if (std::sscanf(said.c_str(), "rights changed: publish %3[a-z], orders %3[a-z], %u not sent and %u", yes, also,
                           &e.unsent, &e.untaken) >= 2) {
        e.kind    = JournalEntry::Kind::Rights;
        e.publish = std::string(yes) == "yes";
        e.orders  = std::string(also) == "yes";
    } else if (said.starts_with("backup ")) {
        e.kind = said.ends_with(", refused") ? JournalEntry::Kind::BackupRefused
                 : said.starts_with("backup held") ? JournalEntry::Kind::BackupHeld
                                                   : JournalEntry::Kind::BackupReleased;
    } else if (said.starts_with("shutdown refused")) {
        e.kind = JournalEntry::Kind::ShutdownRefused;
    } else if (std::sscanf(said.c_str(), "closed: %u published, %u", &e.published, &e.taken) == 2) {
        e.kind = JournalEntry::Kind::Closed;
        left_of(said, e);
    } else if (std::sscanf(said.c_str(), "ended: %31[^,], %u published, %u", reason, &e.published, &e.taken) == 3) {
        e.kind   = JournalEntry::Kind::Ended;
        e.reason = reason;
        left_of(said, e);
    } else if (take(said, "emptied: ")) {
        e.kind  = JournalEntry::Kind::Emptied;
        e.topic = said.substr(0, said.find(", the app was revoked"));
    }
    if (e.kind == JournalEntry::Kind::Other) e.content = whole;
    // Another app's words: nothing that draws oddly.
    e.content = safe_text::clean(e.content, BL_LOG_LINE_MAX - 1, false);
    e.topic   = safe_text::clean(e.topic, BL_LOG_LINE_MAX - 1, false);
    return e;
}

// The file read again, `change` applied to the entry of `module`, written.
template <typename Change> Saved edit(const std::string& sd_root, const std::string& module, bool create, std::string* why, Change change)
{
    const std::string path = under(sd_root, BL_GRANTS_FILE);
    shared_json::File file = shared_json::read(path, BL_GRANTS_SCHEMA);
    if (file.newer) return Saved::Newer;
    if (!create && !decision_of(file.root, module)) return Saved::Gone;
    json& apps = file.root["apps"];
    if (!apps.is_object()) apps = json::object();
    json& entry = apps[module];
    if (!entry.is_object()) entry = json::object();
    change(entry);
    file.root["schema"] = BL_GRANTS_SCHEMA;
    // Compact: the agent's buffer is small.
    const std::string text = file.root.dump(-1, ' ', false, json::error_handler_t::replace) + "\n";
    if (!agent_reads(text, module)) return Saved::Full;
    if (file.damaged) paths::put_aside(path);
    why->clear();
    if (paths::ensure_dir(path.substr(0, path.rfind('/'))) && paths::atomic_write(path, text, why)) return Saved::Ok;
    if (why->empty()) *why = "the SD card cannot be written";
    return Saved::Card;
}
}   // namespace

State load(const std::string& sd_root)
{
    State                   state;
    const shared_json::File grants = shared_json::read(under(sd_root, BL_GRANTS_FILE), BL_GRANTS_SCHEMA);
    state.newer = grants.newer;
    if (const auto apps = grants.root.find("apps"); apps != grants.root.end() && apps->is_object()) {
        for (const auto& [module, entry] : apps->items()) {
            if (!bl_app_module_valid(module.c_str()) || !decision_of(grants.root, module)) continue;
            state.apps.push_back({ module, shown_name(text_of(entry, "name"), module), flag_of(entry, "allowed"),
                                   flag_of(entry, "publish"), flag_of(entry, "orders") });
        }
    }
    std::sort(state.apps.begin(), state.apps.end(), [](const App& a, const App& b) { return a.name < b.name; });
    read_activity(sd_root, state);

    const shared_json::File requests = shared_json::read(under(sd_root, BL_REQUESTS_FILE), BL_REQUESTS_SCHEMA);
    const auto              list = requests.root.find("requests");
    if (list == requests.root.end() || !list->is_array()) return state;
    for (const json& r : *list) {
        if (!r.is_object() || state.waiting.size() >= BL_REQUESTS_MAX) continue;
        Request request;
        request.module   = text_of(r, "module");
        request.identity = text_of(r, "identity");
        if (!bl_app_module_valid(request.module.c_str()) || !valid_identity(request.identity)) continue;
        // Answered, the agent not having pruned it yet.
        if (const json* entry = decision_of(grants.root, request.module)) {
            if (!flag_of(*entry, "allowed") || has_program(*entry, request.identity)) continue;
            request.again = true;
        }
        request.name    = shown_name(text_of(r, "name"), request.module);
        request.version = safe_text::clean(text_of(r, "version"), BL_APP_VERSION_MAX - 1, false);
        request.first   = number_of(r, "first");
        state.waiting.push_back(std::move(request));
    }
    std::stable_sort(state.waiting.begin(), state.waiting.end(),
                     [](const Request& a, const Request& b) { return a.first < b.first; });
    return state;
}

std::vector<JournalEntry> journal(const std::string& sd_root, const std::string& module, size_t max)
{
    std::vector<JournalEntry> out;
    const std::string  text  = log_tail::read(under(sd_root, BL_AGENT_LOG_FILE), SIZE_MAX, JOURNAL_BYTES, 1);
    const auto         lines = log_logic::parse_text(text);
    const std::string  lead  = "app=" + module + " ";
    for (auto line = lines.rbegin(); line != lines.rend() && out.size() < max; ++line) {
        if (line->module != "relay" || line->level > log_logic::INFO || !line->text.starts_with(lead)) continue;
        JournalEntry e = event_of(line->text.substr(lead.size()));
        if (line->time.size() >= 5 && line->time[0] != '-') e.time = line->time.substr(0, 5);
        out.push_back(std::move(e));
    }
    return out;
}

Saved allow(const std::string& sd_root, const Request& request, bool publish, bool orders, int64_t now, std::string* why)
{
    return edit(sd_root, request.module, true, why, [&](json& entry) {
        entry["name"]    = request.name;
        entry["allowed"] = true;
        entry["publish"] = publish;
        entry["orders"]  = orders;
        add_program(entry, request.identity);
        entry["granted_at"] = now;
    });
}

Saved refuse(const std::string& sd_root, const Request& request, std::string* why)
{
    return edit(sd_root, request.module, true, why, [&](json& entry) {
        entry["name"]    = request.name;
        entry["allowed"] = false;
        // Kept, so that "allow again" admits this program.
        add_program(entry, request.identity);
    });
}

Saved set_allowed(const std::string& sd_root, const std::string& module, bool allowed, std::string* why)
{
    return edit(sd_root, module, false, why, [&](json& entry) {
        entry["allowed"] = allowed;
        // Refused at its first request: it was never given rights.
        if (allowed)
            for (const char* right : { "publish", "orders" })
                if (!entry.contains(right)) entry[right] = true;
    });
}

Saved set_rights(const std::string& sd_root, const std::string& module, bool publish, bool orders, std::string* why)
{
    return edit(sd_root, module, false, why, [&](json& entry) {
        entry["publish"] = publish;
        entry["orders"]  = orders;
    });
}

}   // namespace linked_apps_logic
