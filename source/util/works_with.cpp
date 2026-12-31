// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/works_with.hpp"

#include <algorithm>
#include <sys/stat.h>
#include <utility>

#include "util/json_util.hpp"
#include "util/shared_json.hpp"

namespace works_with
{

namespace
{
// When the copy was read from URL: the one member the kit adds to it.
constexpr const char* CHECKED = "checked";

std::string under(const std::string& sd_root, const std::string& path)
{
    return sd_root + (sd_root.empty() || sd_root.back() != '/' ? "/" : "") + (path.starts_with('/') ? path.substr(1) : path);
}

// The list's words in `lang`, else in its language alone, else in English.
std::string worded(const nlohmann::json& texts, const std::string& lang)
{
    for (const std::string& key : { lang, lang.substr(0, lang.find('-')), std::string("en-US") }) {
        const std::string found = json_util::string_at(texts, key.c_str());
        if (!found.empty()) return found;
    }
    return "";
}

bool has(const nlohmann::json& j, const char* key, const std::string& value)
{
    const auto* list = json_util::array_at(j, key);
    return list && std::ranges::any_of(*list, [&](const nlohmann::json& v) { return v.is_string() && v.get<std::string>() == value; });
}

bool kind_of(const std::string& text, Kind* kind)
{
    if (text == "companion") *kind = Kind::COMPANION;
    else if (text == "app") *kind = Kind::APP;
    else if (text == "integration") *kind = Kind::INTEGRATION;
    else return false;
    return true;
}

// The document of a list this build reads.
bool list_of(const std::string& text, nlohmann::json* doc)
{
    int64_t schema = 0;
    return json_util::parse(text, doc) && doc->is_object() && json_util::integer_at(*doc, "schema", &schema) &&
           schema == SCHEMA && json_util::array_at(*doc, "entries");
}

// `module`'s entry in the "apps" of relay-grants.json, or among the
// "requests" of relay-requests.json (boreale-link's bl_grants).
bool linked(const std::string& sd_root, const std::string& module)
{
    const shared_json::File grants = shared_json::read(under(sd_root, "config/boreale/relay-grants.json"), 1);
    const auto*             apps   = json_util::object_at(grants.root, "apps");
    const auto*             app    = apps ? json_util::object_at(*apps, module.c_str()) : nullptr;
    return app && json_util::flag_at(*app, "allowed");
}

bool asked(const std::string& sd_root, const std::string& module)
{
    const shared_json::File requests = shared_json::read(under(sd_root, "config/boreale/relay-requests.json"), 1);
    const auto*             list     = json_util::array_at(requests.root, "requests");
    return list && std::ranges::any_of(*list, [&](const nlohmann::json& r) {
               return r.is_object() && json_util::string_at(r, "module") == module;
           });
}
}   // namespace

std::vector<Entry> read(const std::string& text, const std::string& lang, const std::string& app, bool switch2, bool* readable)
{
    nlohmann::json doc;
    const bool     list = list_of(text, &doc);
    if (readable) *readable = list;
    std::vector<Entry> out;
    if (!list) return out;
    for (const nlohmann::json& e : *json_util::array_at(doc, "entries")) {
        if (!e.is_object()) continue;
        Entry entry;
        if (!kind_of(json_util::string_at(e, "kind"), &entry.kind)) continue;
        entry.key  = json_util::string_at(e, "key");
        entry.name = json_util::string_at(e, "name");
        entry.url  = json_util::string_at(e, "url");
        if (entry.name.empty() || !entry.url.starts_with("https://")) continue;
        if (!has(e, "with", app) || !has(e, "platforms", switch2 ? "switch2" : "switch")) continue;
        entry.by   = json_util::string_at(e, "by");
        entry.ours = json_util::flag_at(e, "ours");
        if (const auto* about = json_util::object_at(e, "about")) entry.about = worded(*about, lang);
        if (const auto* detect = json_util::object_at(e, "detect")) {
            if (const auto* paths = json_util::array_at(*detect, "nro"))
                for (const nlohmann::json& p : *paths)
                    if (p.is_string() && !p.get<std::string>().empty() && p.get<std::string>().find("..") == std::string::npos)
                        entry.nro.push_back(p.get<std::string>());
            entry.module      = json_util::string_at(*detect, "module");
            entry.integration = json_util::flag_at(*detect, "integration");
        }
        out.push_back(std::move(entry));
    }
    return out;
}

std::string copy_file(const std::string& sd_root)
{
    return under(sd_root, "config/boreale/works-with.json");
}

std::vector<Entry> load(const std::string& sd_root, const std::string& embedded, const std::string& lang,
                        const std::string& app, bool switch2)
{
    std::string text;
    bool        readable = false;
    if (paths::read_file(copy_file(sd_root), text)) {
        std::vector<Entry> entries = read(text, lang, app, switch2, &readable);
        if (readable) return entries;
    }
    return read(embedded, lang, app, switch2);
}

bool due(const std::string& sd_root, int64_t now)
{
    std::string    text;
    nlohmann::json doc;
    int64_t        checked = 0;
    if (!paths::read_file(copy_file(sd_root), text) || !list_of(text, &doc) || !json_util::integer_at(doc, CHECKED, &checked))
        return true;
    return checked > now || now - checked >= EVERY;
}

bool keep(const std::string& sd_root, const std::string& text, int64_t now, std::string* why)
{
    nlohmann::json doc;
    if (!list_of(text, &doc)) {
        *why = "not a list this version reads";
        return false;
    }
    const std::string path = copy_file(sd_root);
    shared_json::File file = shared_json::read(path, SCHEMA);
    doc[CHECKED]           = now;
    file.root              = std::move(doc);
    return shared_json::write(path, std::move(file), SCHEMA, why);
}

State state(const Entry& entry, const std::string& sd_root, bool integration)
{
    if (entry.integration && integration) return State::LINKED;
    if (!entry.module.empty() && linked(sd_root, entry.module)) return State::LINKED;
    struct stat st;
    for (const std::string& nro : entry.nro)
        if (stat(under(sd_root, nro).c_str(), &st) == 0 && S_ISREG(st.st_mode)) return State::PRESENT;
    if (!entry.module.empty() && asked(sd_root, entry.module)) return State::PRESENT;
    return State::NONE;
}

}   // namespace works_with
