// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/component.hpp"

#include <algorithm>
#include <cctype>

#include <aurore/cadran/util/text.hpp>

#include "app_id.h"
#include "util/app_nro.hpp"
#include "util/json_util.hpp"
#include "util/title_id.hpp"
#include "util/update.hpp"

namespace component
{

namespace
{
constexpr uint64_t MIB = 1024 * 1024;

bool lower_hex(const std::string& s)
{
    return std::all_of(s.begin(), s.end(), [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
}

bool is_sha256(const std::string& s)
{
    return s.size() == 64 && lower_hex(s);
}
}   // namespace

Component app_for(bool switch2)
{
    Component a;
    a.id = "app";
    a.workflow = "build.yml";
    a.artifact_head = APP_ID;
    a.artifact_tail = switch2 ? "switch2-nro" : "nro";
    a.file = app_nro::asset_of(APP_ID, switch2);
    a.max_size = 64 * MIB;   // a .nro is about 5 MB, its artifact a little less
    a.source = APP_ID;
    a.test_builds = true;
    return a;
}

const Component& app()
{
    static const Component c = app_for(app_nro::SWITCH2_BUILD);
    return c;
}

Component agent(int relay, int ipc)
{
    Component c;
    c.id = "agent";
    c.repo = "boreale-labs/boreale-link";
    c.workflow = "ci.yml";
    c.artifact_head = "boreale-link";
    c.artifact_tail = "agent";
    c.file = "boreale-link.nsp";
    c.manifest = "boreale-link.json";
    c.format = Format::Nsp;
    c.max_size = 4 * MIB;   // an exefs is a few hundred KiB
    c.contract = relay;
    c.ipc = ipc;
    c.compat = "https://raw.githubusercontent.com/boreale-labs/boreale-link/main/agent/compat.json";
    c.source = sysmodule::AGENT_SOURCE;
    c.place = Place::Module;
    c.module = { "agent", sysmodule::AGENT_TID, true, "Boreale Link" };
    c.test_builds = true;
    return c;
}

bool for_console(const Component& c, bool switch2) { return c.platform == (switch2 ? "switch2" : "switch"); }

Component probe(bool switch2)
{
    Component c;
    c.id = "probe";
    c.repo = "boreale-labs/boreale-probe";
    c.workflow = "ci.yml";
    c.artifact_head = "boreale-probe";
    c.artifact_tail = switch2 ? "switch2" : "switch";
    c.file = switch2 ? "boreale-probe-switch2.nro" : "boreale-probe.nro";
    c.manifest = "boreale-probe.json";
    c.platform = switch2 ? "switch2" : "switch";
    c.max_size = 16 * MIB;
    c.source = "boreale-probe";   // released, and numbered, on its own
    c.place = Place::File;
    c.sd_file = "switch/" + c.file;
    // The probe's own folder; one note each, both may be on the card.
    c.sd_note = switch2 ? "config/boreale/probe/version-switch2.txt" : "config/boreale/probe/version.txt";
    c.developer_only = true;
    c.test_builds = true;
    return c;
}

bool is_artifact(const std::string& name, const Component& c)
{
    // A shim: the app's runs before 1.0.0 (2026-10-12) named it so, and their
    // artifacts expire 90 days later (GitHub's default; the -nro upload sets
    // no retention-days). This line can go in the first release after
    // 2027-01-10, its test with it.
    if (c.place == Place::Self && c.artifact_tail == "nro" && name == APP_ID "_release") return true;
    const std::string head = c.artifact_head + "-", tail = "-" + c.artifact_tail;
    if (name.size() <= head.size() + tail.size() || !text::starts_with(name, head) || !text::ends_with(name, tail)) return false;
    // "…-switch2-nro" ends in "-nro" too: the app built for the other console.
    return c.place != Place::Self || !text::ends_with(name, "-switch2" + tail);
}

const char* channel_name(Channel channel)
{
    switch (channel) {
        case Channel::Release: break;
        case Channel::Main: return sysmodule::CHANNEL_MAIN;
        case Channel::PullRequest: return "pr";
    }
    return sysmodule::CHANNEL_RELEASE;
}

bool channel_open(const Component& c, Channel channel, bool developer_mode)
{
    if (channel == Channel::Release) return developer_mode || !c.developer_only;
    return developer_mode && c.test_builds;
}

bool needs_warning(const Component& c, Channel channel)
{
    return c.at_boot && channel != Channel::Release;
}

std::string folder_on_card(const Component& c)
{
    switch (c.place) {
        case Place::Self: break;
        case Place::Module: return "atmosphere/contents/" + title_id::text(c.module.tid);
        case Place::File: return c.sd_file;
    }
    return "";
}

std::string key(const Component& c)
{
    return c.platform == "switch" ? c.id : c.id + "-" + c.platform;
}

std::string cache_name(const Component& c)
{
    if (c.place == Place::Self) return "dev_builds.json";
    return "dev_builds_" + key(c) + ".json";
}

bool parse_manifest(const std::string& json, const Component& c, Manifest* out)
{
    return json_util::parse_with(json, [&c, out](const nlohmann::json& j) {
        if (!j.is_object() || json_util::newer_schema(j, MANIFEST_SCHEMA)) return false;
        // Its name is its file's: "boreale-link" in boreale-link.json. One without a name is not refused.
        const std::string name = json_util::string_at(j, "name");
        if (!name.empty() && name + ".json" != c.manifest) return false;
        // A field missing or not of its type reads as "" or 0, which no check below takes.
        Manifest m;
        m.version = json_util::string_at(j, "version");
        m.sha256 = json_util::string_at(j, "sha256");
        m.kit = json_util::string_at(j, "kit");
        m.commit = json_util::string_at(j, "commit");
        if (m.commit.size() != 40 || !lower_hex(m.commit)) m.commit.clear();
        const auto p = j.find("protocol");
        if (p != j.end() && p->is_number_integer()) m.protocol = p->get<int>();
        // "protocols" came with the agent's 0.4.0: before it, there was one "ipc" only.
        if (const nlohmann::json* all = json_util::object_at(j, "protocols")) {
            m.ipc = (int)json_util::integer_or(*all, "ipc");
            // "relay" is "protocol" said again, or the manifest is not to be believed.
            if (json_util::integer_or(*all, "relay", m.protocol) != m.protocol) return false;
        } else if (c.ipc > 0) {
            m.ipc = IPC_BEFORE_PROTOCOLS;
        }
        // "files" came later (boreale-link 0.4.0): without it, "sha256" is the one file's.
        if (const nlohmann::json* files = json_util::array_at(j, "files")) {
            const nlohmann::json* mine = nullptr;
            for (const auto& f : *files)
                if (f.is_object() && json_util::string_at(f, "platform") == c.platform && json_util::string_at(f, "name") == c.file) mine = &f;
            if (!mine) return false;
            const std::string sha256 = json_util::string_at(*mine, "sha256");
            const int64_t     size = json_util::integer_or(*mine, "size");
            // The two say the same thing, or the manifest is not to be believed.
            if (size <= 0 || (!m.sha256.empty() && m.sha256 != sha256)) return false;
            m.sha256 = sha256;
            m.size = (uint64_t)size;
        }
        int parts[3];
        if (!update::parse_version(m.version, parts) || !is_sha256(m.sha256)) return false;
        if ((c.contract > 0 && m.protocol < 1) || (c.ipc > 0 && m.ipc < 1)) return false;
        if (out) *out = std::move(m);
        return true;
    });
}

Fit fit(const Component& c, int protocol, int ipc)
{
    // Ahead in one is enough: the app cannot follow it, whatever the other says.
    if ((c.contract && protocol > c.contract) || (c.ipc && ipc > c.ipc)) return Fit::AppFirst;
    if ((c.contract && protocol < c.contract) || (c.ipc && ipc < c.ipc)) return Fit::TooOld;
    return Fit::Yes;
}

bool compatible(const Component& c, const Manifest& m)
{
    return fit(c, m.protocol, m.ipc) == Fit::Yes;
}

}   // namespace component
