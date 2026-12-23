// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/appearance.hpp"

#include <algorithm>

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
        if (!saved.empty()) klog::warn("appearance", "unreadable saved choice ({} bytes), using {}", saved.size(), BOREALE);
        else klog::verbose("appearance", "no saved choice, using {}", BOREALE);
        return BOREALE;
    }
    return std::string(saved);
}

std::string native_profile(std::string_view system, std::string_view console)
{
    if (!system.empty()) return std::string(system);
    return console == "aurore" ? std::string() : std::string(console);
}

std::vector<std::string> choices(std::string_view native, const Known& known, const Looks& homes)
{
    std::vector<std::string> out{ BOREALE };
    for (const std::string& look : homes)
        if (known(look)) out.push_back(look);
    if (!native.empty())
    {
        if (known(native)) out.emplace_back(NATIVE);
        else klog::warn("appearance", "the system's profile '{}' is not one of Aurore's, not offered", native);
    }
    klog::verbose("appearance", "{} choice(s), system profile '{}'", out.size(), native);
    return out;
}

size_t selected(std::string_view saved, const std::vector<std::string>& offered)
{
    const std::string choice = normalize(saved);
    for (size_t i = 0; i < offered.size(); i++)
        if (offered[i] == choice) return i;
    klog::debug("appearance", "'{}' is not offered here, {} shown", choice, BOREALE);
    return 0;
}

std::string profile_for(std::string_view saved, std::string_view native, const Looks& homes)
{
    const std::string choice = normalize(saved);
    std::string       id     = choice;
    if (choice == NATIVE)
    {
        id = native.empty() ? std::string(BOREALE) : std::string(native);
        if (native.empty()) klog::info("appearance", "native asked but the system has no profile: {}", BOREALE);
    }
    if ((choice == MOSAIQUE || choice == HORIZON) && std::ranges::find(homes, choice) == homes.end())
    {
        klog::info("appearance", "'{}' has no main screen in this app: {}", choice, BOREALE);
        id = BOREALE;
    }
    klog::debug("appearance", "'{}' (system '{}') -> profile '{}'", choice, native, id);
    return id;
}

bool has_sidebar(std::string_view profile)
{
    return profile != MOSAIQUE && profile != HORIZON;
}

}   // namespace appearance
