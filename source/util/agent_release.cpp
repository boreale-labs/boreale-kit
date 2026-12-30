// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/agent_release.hpp"

#include "util/update.hpp"

namespace agent_release
{

Verdict decide(const component::Component& c, const sysmodule::State& installed, const sysmodule::Bundle& carried,
               const Manifest& release)
{
    // The same build is on the card: nothing to do, whatever the versions say.
    if (installed.installed && installed.sha256 == release.sha256) return Verdict::UpToDate;
    const auto as_new = [&c, &release](const auto& have) {
        return have.source == c.source && update::compare_versions(release.version, have.version) <= 0;
    };
    if (installed.installed && sysmodule::is_release(installed.channel) && as_new(installed)) return Verdict::UpToDate;
    // The carried copy counts when the screen offers it; one of main comes after the release it names.
    if (carried.present && (sysmodule::is_release(carried.channel) || carried.channel == sysmodule::CHANNEL_MAIN) && as_new(carried) &&
        sysmodule::offer(installed, carried) != sysmodule::Offer::None)
        return Verdict::UpToDate;
    return component::compatible(c, release) ? Verdict::Newer : Verdict::Incompatible;
}

bool unasked(const sysmodule::State& installed, const Check& check)
{
    return check.verdict == Verdict::Newer && sysmodule::is_release(installed.channel) &&
           (installed.left.empty() || installed.left != check.release.sha256);
}

std::string manifest_url(const component::Component& c)
{
    return "https://github.com/" + c.repo + "/releases/latest/download/" + c.manifest;
}

std::string manifest_url(const component::Component& c, const std::string& version)
{
    return "https://github.com/" + c.repo + "/releases/download/v" + version + "/" + c.manifest;
}

std::string file_url(const component::Component& c, const std::string& version)
{
    // Its own number is no tag: it is in the latest release, and its checksum says whether it is still that one.
    if (!c.takes_over.empty()) return "https://github.com/" + c.repo + "/releases/latest/download/" + c.file;
    return "https://github.com/" + c.repo + "/releases/download/v" + version + "/" + c.file;
}

}   // namespace agent_release
