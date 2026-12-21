// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/appearance.hpp"

#include "util/klog.hpp"

namespace appearance
{

std::string normalize(std::string_view saved)
{
    bool ok = !saved.empty() && saved.size() <= 32;
    for (char c : saved)
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-')) ok = false;
    if (!ok)
    {
        if (!saved.empty()) klog::warn("appearance", "unreadable saved choice ({} bytes), using {}", saved.size(), AURORE);
        else klog::verbose("appearance", "no saved choice, using {}", AURORE);
        return AURORE;
    }
    return std::string(saved);
}

std::vector<std::string> choices(std::string_view system_profile)
{
    std::vector<std::string> out{ AURORE };
    if (!system_profile.empty()) out.emplace_back(NATIVE);
    klog::verbose("appearance", "{} choice(s), system profile '{}'", out.size(), system_profile);
    return out;
}

std::string profile_for(std::string_view saved, std::string_view system_profile)
{
    const std::string choice = normalize(saved);
    std::string       id     = choice;
    if (choice == NATIVE)
    {
        id = system_profile.empty() ? std::string(AURORE) : std::string(system_profile);
        if (system_profile.empty()) klog::info("appearance", "native asked but the system has no profile: {}", AURORE);
    }
    klog::debug("appearance", "'{}' (system '{}') -> profile '{}'", choice, system_profile, id);
    return id;
}

}   // namespace appearance
