// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "action/component_logic.hpp"

#include <algorithm>

#include <aurore/cadran/util/text.hpp>

#include "app_id.h"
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
    if (m.ipc) j["protocols"] = { { "relay", m.protocol }, { "ipc", m.ipc } };
    // The size is only said there (component::parse_manifest).
    if (m.size)
        j["files"] = json::array({ { { "platform", c.platform }, { "name", c.file }, { "size", m.size }, { "sha256", m.sha256 } } });
    return j;
}

// The same file as the manifest says: not a release published in between.
bool about(const component::Component& c, const dev_builds::Build& b, const component::Manifest& m)
{
    return b.kind == dev_builds::Kind::Release && (!c.takes_over.empty() || b.version == m.version) && b.sha256 == m.sha256;
}

compat::Answer say(const Facts& f, const component::Manifest& m)
{
    return compat::say(f.component, f.known.compat, m.protocol, m.ipc, m.version, f.app_version);
}

// Whether the numbers of the version on the card are the component's releases'.
bool from_releases(const Facts& f)
{
    return f.installed.installed && f.installed.source == f.component.source && sysmodule::is_release(f.installed.channel);
}

// decide(), and what was tried on a console.
agent_release::Check judge(const Facts& f, const component::Manifest& release)
{
    agent_release::Check c;
    c.release = release;
    c.verdict = agent_release::decide(f.component, f.installed, f.carried, release);
    if (c.verdict == agent_release::Verdict::Newer && !compat::usable(say(f, release).word)) c.verdict = agent_release::Verdict::Incompatible;
    return c;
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
                if (dev_builds::decode_cache(list->dump(), &kept) && !kept.builds.empty() && about(c, kept.builds[0], k.release)) {
                    k.build = kept.builds[0];
                    k.detailed = true;
                }
            }
            if (const json* m = k.read ? json_util::object_at(*one, "compat") : nullptr) compat::parse(m->dump(), APP_ID, &k.compat);
            if (const json* m = k.read ? json_util::object_at(*one, "usable") : nullptr) k.has_usable = component::parse_manifest(m->dump(), c, &k.usable);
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
        for (const char* name : { "none", "manifest", "release", "compat", "usable" }) one.erase(name);
        if (k.none) one["none"] = true;
        if (k.read) one["manifest"] = manifest_json(c, k.release);
        if (k.read && k.detailed) {
            dev_builds::Cache kept;
            kept.builds = { k.build };
            one["release"] = json::parse(dev_builds::encode_cache(kept), nullptr, false);
        }
        if (k.read && k.compat.read) one["compat"] = json::parse(compat::encode(k.compat, APP_ID), nullptr, false);
        if (k.read && k.has_usable) one["usable"] = manifest_json(c, k.usable);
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
    if (f.known.read) check = judge(f, f.known.release);
    const agent_release::Verdict latest = check.verdict;
    if (latest == agent_release::Verdict::Incompatible) {
        v.held = { f.known.release.version, say(f, f.known.release) };
        // An older one that this app can take is still to be had.
        if (f.known.has_usable) check = judge(f, f.known.usable);
    }

    // The release first; decide() answers UpToDate when the copy carried is as new and is offered.
    if (check.verdict == agent_release::Verdict::Newer) {
        v.from = From::Release;
        v.release = check.release;
        v.version = check.release.version;
    } else if (f.carried.present && sysmodule::offer(on_card, f.carried) != sysmodule::Offer::None) {
        v.from = From::Carried;
        v.version = version_label(f.carried.version, f.carried.channel, f.carried.commit);
    }
    const bool by_itself = on_card.installed && (v.from == From::Release   ? agent_release::unasked(on_card, check)
                                                 : v.from == From::Carried ? sysmodule::unasked(on_card, f.carried)
                                                                           : false);

    // Another app may have put an agent there that this one is behind: that comes
    // before the latest release. One that this app is ahead of comes last.
    compat::Answer there;
    if (installed_answer(f, &there) && !compat::usable(there.word) && (v.held.version.empty() || compat::ahead(there.word))) {
        v.held = { on_card.version, there };
        v.held_installed = true;
    }

    if (on_card.installed && f.restart_pending) {
        v.status = Status::Restart;
        v.main = Main::Restart;
        v.attention = true;
    } else if (on_card.installed && !released && v.from != From::Carried) {
        // Left alone until another is picked, or the app comes with a newer one: the releases are a line of their own.
        v.status = Status::TestBuild;
        v.main = Main::Check;
        v.to_releases = v.from == From::Release;
    } else if (v.from != From::None) {
        v.status = on_card.installed ? Status::Update : Status::NotInstalled;
        v.main = on_card.installed ? Main::Update : Main::Install;
        v.set_aside = on_card.installed && !by_itself;
        v.attention = by_itself;
    } else if (!v.held.version.empty()) {
        v.status = Status::Incompatible;
        // Only when there is a version of the app to go to.
        v.main = compat::app_first(v.held.why.word) ? Main::UpdateApp : Main::Check;
        v.version = v.held.version;
    } else if (on_card.installed) {
        v.status = latest == agent_release::Verdict::UpToDate ? Status::UpToDate : Status::Installed;
    }
    return v;
}

bool installed_answer(const Facts& f, compat::Answer* out)
{
    const sysmodule::State& s = f.installed;
    if (!s.installed) return false;
    const Known& k = f.known;
    const component::Manifest* m = s.sha256.empty()                                   ? nullptr
                                   : k.read && k.release.sha256 == s.sha256           ? &k.release
                                   : k.read && k.has_usable && k.usable.sha256 == s.sha256 ? &k.usable
                                                                                      : nullptr;
    if (m) {
        *out = say(f, *m);
        return true;
    }
    const compat::Agent* a = from_releases(f) && f.known.compat.read ? compat::find(f.known.compat, s.version) : nullptr;
    if (a) {
        *out = compat::say(f.component, f.known.compat, a->relay, a->ipc, a->version, f.app_version);
        return true;
    }
    // A module numbered on its own notes its contract beside itself.
    if (!f.component.takes_over.empty() && s.protocol > 0) {
        *out = compat::say(f.component, f.known.compat, s.protocol, f.component.ipc, "", f.app_version);
        return true;
    }
    // The copy the app carries was made for it.
    if (!f.carried.present || f.carried.sha256 != s.sha256) return false;
    *out = {};
    return true;
}

compat::Answer offered_answer(const Facts& f, const View& v)
{
    if (v.from == From::Release) return say(f, v.release);
    // The copy the app carries was made for it; that release may have been tried too (a build of main only has its number).
    const component::Component& c = f.component;
    return compat::say(c, f.known.compat, c.contract, c.ipc, f.carried.source == c.source && sysmodule::is_release(f.carried.channel) ? f.carried.version : "", f.app_version);
}

std::vector<Release> releases(const Facts& f, size_t limit)
{
    std::vector<Release> all;
    if (!f.known.compat.read || !limit) return all;
    for (const compat::Agent& a : f.known.compat.agents)
        all.push_back({ a.version, compat::say(f.component, f.known.compat, a.relay, a.ipc, a.version, f.app_version),
                        from_releases(f) && a.version == f.installed.version });
    if (all.size() <= limit) return all;
    // The one installed takes the last line when it is older than the others.
    const auto here = std::find_if(all.begin() + (std::ptrdiff_t)limit, all.end(), [](const Release& r) { return r.installed; });
    if (here != all.end()) all[limit - 1] = *here;
    all.resize(limit);
    return all;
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

std::vector<std::string> tell_apart(const std::vector<Shown>& shown)
{
    std::vector<std::string> labels;
    for (const Shown& one : shown) {
        const bool clash = std::any_of(shown.begin(), shown.end(), [&one](const Shown& other) {
            return !one.label.empty() && other.label == one.label && !one.sha256.empty() && !other.sha256.empty() && other.sha256 != one.sha256;
        });
        // A label of another channel names its commit already.
        const std::string commit = one.commit.substr(0, 7);
        labels.push_back(clash && !commit.empty() && one.label.find(commit) == std::string::npos ? one.label + " (" + commit + ")" : one.label);
    }
    return labels;
}

bool is_installed(const sysmodule::State& s, const dev_builds::Build& b)
{
    if (!s.installed) return false;
    if (b.kind == dev_builds::Kind::Release) return !b.sha256.empty() && b.sha256 == s.sha256;
    return !sysmodule::is_release(s.channel) && !b.commit.empty() && text::starts_with(s.commit, b.commit);
}

}   // namespace component_logic
