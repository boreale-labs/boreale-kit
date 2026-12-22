// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "action/component_logic.hpp"

#include <aurore/cadran/util/text.hpp>

#include "util/json_util.hpp"

using nlohmann::json;

namespace component_logic
{

namespace
{
json manifest_json(const component::Component& c, const component::Manifest& m)
{
    json j = { { "schema", component::MANIFEST_SCHEMA }, { "version", m.version }, { "protocol", m.protocol },
               { "sha256", m.sha256 }, { "kit", m.kit }, { "commit", m.commit } };
    // The size is only said there (component::parse_manifest).
    if (m.size)
        j["files"] = json::array({ { { "platform", c.platform }, { "name", c.file }, { "size", m.size }, { "sha256", m.sha256 } } });
    return j;
}

// The same file as the manifest says: not a release published in between.
bool about(const dev_builds::Build& b, const component::Manifest& m)
{
    return b.kind == dev_builds::Kind::Release && b.version == m.version && b.sha256 == m.sha256;
}

bool is_date(const std::string& s)
{
    if (s.size() != 10) return false;
    for (size_t i = 0; i < s.size(); i++)
        if (i == 4 || i == 7 ? s[i] != '-' : s[i] < '0' || s[i] > '9') return false;
    return true;
}
}   // namespace

Cache decode(const std::string& text, const std::vector<component::Component>& components)
{
    Cache cache;
    json_util::parse_with(text, [&](const json& j) {
        if (!j.is_object()) return false;
        if (json_util::newer_schema(j, CACHE_SCHEMA)) {
            cache.newer = true;
            return false;
        }
        cache.text = text;
        cache.checked = json_util::string_at(j, "checked");
        if (!is_date(cache.checked)) cache.checked.clear();
        const json* all = json_util::object_at(j, "components");
        if (!all) return true;
        for (const component::Component& c : components) {
            const json* one = json_util::object_at(*all, component::key(c).c_str());
            if (!one) continue;
            Known k;
            k.none = json_util::flag_at(*one, "none");
            if (const json* m = json_util::object_at(*one, "manifest"))
                k.read = !k.none && component::parse_manifest(m->dump(), c, &k.release);
            if (const json* list = k.read ? json_util::object_at(*one, "release") : nullptr) {
                dev_builds::Cache kept;
                if (dev_builds::decode_cache(list->dump(), &kept) && !kept.builds.empty() && about(kept.builds[0], k.release)) {
                    k.build = kept.builds[0];
                    k.detailed = true;
                }
            }
            if (k.read || k.none) cache.found[component::key(c)] = k;
        }
        return true;
    });
    return cache;
}

std::string encode(const Cache& cache, const std::vector<component::Component>& components)
{
    json j;
    if (!json_util::parse(cache.text, &j) || !j.is_object()) j = json::object();
    j["schema"] = CACHE_SCHEMA;
    j["checked"] = cache.checked;
    if (!json_util::object_at(j, "components")) j["components"] = json::object();
    json& all = j["components"];
    for (const component::Component& c : components) {
        const auto it = cache.found.find(component::key(c));
        if (it == cache.found.end()) continue;
        const Known& k = it->second;
        json one = json_util::object_at(all, component::key(c).c_str()) ? all[component::key(c)] : json::object();
        for (const char* name : { "none", "manifest", "release" }) one.erase(name);
        if (k.none) one["none"] = true;
        if (k.read) one["manifest"] = manifest_json(c, k.release);
        if (k.read && k.detailed) {
            dev_builds::Cache kept;
            kept.builds = { k.build };
            one["release"] = json::parse(dev_builds::encode_cache(kept), nullptr, false);
        }
        all[component::key(c)] = one;
    }
    return j.dump(1, ' ', false, json::error_handler_t::replace) + "\n";
}

View view(const Facts& f)
{
    View v;
    const sysmodule::State& on_card = f.installed;
    const bool released = sysmodule::is_release(on_card.channel);
    agent_release::Check check;
    if (f.known.read) {
        check.release = f.known.release;
        check.verdict = agent_release::decide(f.component, on_card, f.carried, f.known.release);
    }

    // The release first; decide() answers UpToDate when the copy carried is as new and is offered.
    if (check.verdict == agent_release::Verdict::Newer) {
        v.from = From::Release;
        v.version = f.known.release.version;
    } else if (f.carried.present && sysmodule::offer(on_card, f.carried) != sysmodule::Offer::None) {
        v.from = From::Carried;
        v.version = f.carried.version;
    }
    const bool by_itself = on_card.installed && (v.from == From::Release   ? agent_release::unasked(on_card, check)
                                                 : v.from == From::Carried ? sysmodule::unasked(on_card, f.carried)
                                                                           : false);

    if (on_card.installed && f.restart_pending) {
        v.status = Status::Restart;
        v.main = Main::Restart;
        v.attention = true;
    } else if (on_card.installed && !released) {
        // Left alone until another is picked: the releases are a line of their own.
        v.status = Status::TestBuild;
        v.main = Main::Check;
        v.to_releases = v.from == From::Release;
    } else if (v.from != From::None) {
        v.status = on_card.installed ? Status::Update : Status::NotInstalled;
        v.main = on_card.installed ? Main::Update : Main::Install;
        v.set_aside = on_card.installed && !by_itself;
        v.attention = by_itself;
    } else if (check.verdict == agent_release::Verdict::Incompatible) {
        v.status = Status::Incompatible;
        v.main = Main::UpdateApp;
        v.version = f.known.release.version;
    } else if (on_card.installed) {
        v.status = check.verdict == agent_release::Verdict::UpToDate ? Status::UpToDate : Status::Installed;
    }
    return v;
}

bool check_due(const Cache& cache, const std::string& today, bool daily)
{
    return daily && cache.checked != today;
}

std::string version_label(const std::string& version, const std::string& channel, const std::string& commit)
{
    if (sysmodule::is_release(channel) || commit.empty()) return version;
    const std::string short_commit = commit.substr(0, 7);
    if (channel == component::channel_name(component::Channel::Main)) return "main " + short_commit;
    if (channel == component::channel_name(component::Channel::PullRequest)) return "PR " + short_commit;
    return short_commit;
}

bool is_installed(const sysmodule::State& s, const dev_builds::Build& b)
{
    if (!s.installed) return false;
    if (b.kind == dev_builds::Kind::Release) return !b.sha256.empty() && b.sha256 == s.sha256;
    return !sysmodule::is_release(s.channel) && !b.commit.empty() && text::starts_with(s.commit, b.commit);
}

}   // namespace component_logic
