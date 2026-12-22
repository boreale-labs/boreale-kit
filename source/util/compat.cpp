// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/compat.hpp"

#include <algorithm>

#include "util/json_util.hpp"
#include "util/update.hpp"

using nlohmann::json;

namespace compat
{

namespace
{
// A release's own number and nothing else: it goes in an address.
bool is_release_number(const std::string& s)
{
    int parts[3];
    return s.size() <= 32 && s.find_first_not_of("0123456789.") == std::string::npos && update::parse_version(s, parts);
}
}   // namespace

bool parse(const std::string& text, const std::string& app, Matrix* out)
{
    return json_util::parse_with(text, [&](const json& j) {
        if (!j.is_object() || json_util::newer_schema(j, SCHEMA)) return false;
        const json* agents = json_util::array_at(j, "agents");
        if (!agents) return false;
        Matrix m;
        for (const json& x : *agents) {
            const json* protocols = x.is_object() ? json_util::object_at(x, "protocols") : nullptr;
            if (!protocols) continue;
            Agent a;
            a.version = json_util::string_at(x, "version");
            a.relay = (int)json_util::integer_or(*protocols, "relay");
            a.ipc = (int)json_util::integer_or(*protocols, "ipc");
            if (!is_release_number(a.version) || a.relay < 1 || a.ipc < 1 || find(m, a.version)) continue;
            if (const json* apps = json_util::object_at(x, "apps")) {
                const auto mine = apps->find(app);
                a.none = mine != apps->end() && mine->is_null();
                a.app = json_util::string_at(*apps, app.c_str());
                if (!is_release_number(a.app)) a.app.clear();
            }
            m.agents.push_back(a);
        }
        std::stable_sort(m.agents.begin(), m.agents.end(),
                         [](const Agent& a, const Agent& b) { return update::compare_versions(a.version, b.version) > 0; });
        if (const json* tried = json_util::array_at(j, "tried"))
            for (const json& x : *tried) {
                if (!x.is_object() || json_util::string_at(x, "app") != app) continue;
                const std::string result = json_util::string_at(x, "result");
                Tried t{ json_util::string_at(x, "version"), json_util::string_at(x, "agent"), json_util::string_at(x, "date"), result == "works" };
                if (!is_release_number(t.app) || !is_release_number(t.agent) || (!t.works && result != "fails")) continue;
                m.tried.push_back(t);
            }
        m.read = true;
        *out = std::move(m);
        return true;
    });
}

std::string encode(const Matrix& m, const std::string& app)
{
    json agents = json::array(), tried = json::array();
    for (const Agent& a : m.agents) {
        json x = { { "version", a.version }, { "protocols", { { "relay", a.relay }, { "ipc", a.ipc } } }, { "apps", json::object() } };
        if (a.none) x["apps"][app] = nullptr;
        else if (!a.app.empty()) x["apps"][app] = a.app;
        agents.push_back(x);
    }
    for (const Tried& t : m.tried)
        tried.push_back({ { "app", app }, { "version", t.app }, { "agent", t.agent }, { "result", t.works ? "works" : "fails" }, { "date", t.date } });
    return json{ { "schema", SCHEMA }, { "agents", agents }, { "tried", tried } }.dump(-1, ' ', false, json::error_handler_t::replace);
}

const Agent* find(const Matrix& m, const std::string& version)
{
    const auto it = std::find_if(m.agents.begin(), m.agents.end(), [&version](const Agent& a) { return a.version == version; });
    return it == m.agents.end() ? nullptr : &*it;
}

bool usable(Word word)
{
    return word == Word::Same || word == Word::Untried || word == Word::Works;
}

bool ahead(Word word)
{
    return app_first(word) || word == Word::AppNotOut;
}

bool app_first(Word word)
{
    return word == Word::AppVersion || word == Word::AppNewer;
}

Answer say(const component::Component& c, const Matrix& m, int protocol, int ipc, const std::string& version, const std::string& running)
{
    const Agent* listed = m.read && !version.empty() ? find(m, version) : nullptr;
    switch (component::fit(c, protocol, ipc)) {
        case component::Fit::TooOld: return { Word::TooOld, "" };
        case component::Fit::AppFirst:
            if (!listed) return { Word::AppNewer, "" };
            if (listed->none) return { Word::AppNotOut, "" };
            // A version this app already has would send the user nowhere.
            if (listed->app.empty() || update::compare_versions(listed->app, running) <= 0) return { Word::AppNewer, "" };
            return { Word::AppVersion, listed->app };
        case component::Fit::Yes: break;
    }
    if (!listed) return { Word::Same, "" };
    // Tried more than once: the last word is the one that counts.
    const Tried* last = nullptr;
    for (const Tried& t : m.tried)
        if (t.agent == version && t.app == running && (!last || t.date >= last->date)) last = &t;
    if (!last) return { Word::Untried, "" };
    return { last->works ? Word::Works : Word::Fails, "" };
}

const Agent* newest(const component::Component& c, const Matrix& m, const std::string& running)
{
    if (!m.read) return nullptr;
    for (const Agent& a : m.agents)
        if (usable(say(c, m, a.relay, a.ipc, a.version, running).word)) return &a;
    return nullptr;
}

}   // namespace compat
