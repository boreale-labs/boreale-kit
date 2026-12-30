// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/sites.hpp"

#include <cctype>
#include <utility>

#include "util/json_util.hpp"

namespace sites
{

namespace
{
constexpr int SCHEMA = 1;

// The catalogue of `lang` in "texts", else the one of its language alone.
const nlohmann::json* catalog(const nlohmann::json& texts, const std::string& lang)
{
    if (const auto* exact = json_util::object_at(texts, lang.c_str())) return exact;
    return json_util::object_at(texts, lang.substr(0, lang.find('-')).c_str());
}
}   // namespace

std::vector<Group> read(const std::string& text, const std::string& lang)
{
    nlohmann::json doc;
    if (!json_util::parse(text, &doc) || !doc.is_object()) return {};
    const auto schema = doc.find("schema");
    if (schema == doc.end() || !schema->is_number_integer() || *schema > SCHEMA) return {};
    const auto* groups = json_util::array_at(doc, "groups");
    if (!groups) return {};

    const auto*           texts   = json_util::object_at(doc, "texts");
    const nlohmann::json* own     = texts ? catalog(*texts, lang) : nullptr;
    const nlohmann::json* english = texts ? json_util::object_at(*texts, "en-US") : nullptr;
    const auto            word    = [own, english](const std::string& key) {
        std::string found = own ? json_util::string_at(*own, key.c_str()) : std::string();
        if (found.empty() && english) found = json_util::string_at(*english, key.c_str());
        return found;
    };

    std::vector<Group> out;
    for (const nlohmann::json& g : *groups) {
        if (!g.is_object()) continue;
        const auto* list = json_util::array_at(g, "sites");
        if (!list) continue;
        const std::string title = json_util::string_at(g, "title");
        // Boréale itself comes under no group: it takes the sites' own heading,
        // or it would read as one more homebrew of the console.
        Group group{ word(title.empty() ? "sites_label" : title), {} };
        for (const nlohmann::json& s : *list) {
            if (!s.is_object()) continue;
            Site site;
            site.key  = json_util::string_at(s, "key");
            site.name = json_util::string_at(s, "name");
            site.url  = json_util::string_at(s, "url");
            if (site.name.empty() || site.url.rfind("https://", 0) != 0) continue;
            site.about              = word("sites_" + site.key);
            const std::string state = json_util::string_at(s, "status");
            if (!state.empty()) site.state = word("sites_" + state);
            group.sites.push_back(std::move(site));
        }
        if (!group.sites.empty()) out.push_back(std::move(group));
    }
    return out;
}

std::string tracked(const std::string& url, const std::string& source)
{
    const std::string scheme = "https://";
    if (url.rfind(scheme, 0) != 0 || url.find('?') != std::string::npos || url.find('#') != std::string::npos) return url;
    const size_t      end  = url.find('/', scheme.size());
    const std::string host = url.substr(scheme.size(), end == std::string::npos ? std::string::npos : end - scheme.size());
    const std::string ours = "boreale.dev";
    const bool        sub  = host.size() > ours.size() && host.compare(host.size() - ours.size() - 1, std::string::npos, "." + ours) == 0;
    if (host != ours && !sub) return url;
    return url + (end == std::string::npos ? "/" : "") + "?utm_source=" + source + "&utm_medium=qr";
}

}   // namespace sites
