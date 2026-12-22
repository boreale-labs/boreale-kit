// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "action/appearance_flow.hpp"

#include <aurore/core/application.hpp>

#include "kit_settings.hpp"
#include "kit_text.hpp"
#include "util/appearance.hpp"
#include "util/klog.hpp"
#include "util/look_extra.hpp"

namespace appearance_flow
{

std::vector<std::string> choices()
{
    return appearance::choices(aurore::Application::getSystemProfile());
}

void apply(bool live)
{
    const std::string system = aurore::Application::getSystemProfile();
    const std::string saved  = look_extra::appearance(kit_settings::get().look);
    const std::string id     = appearance::profile_for(saved, system);
    klog::info("appearance", "apply: saved '{}' -> profile '{}' ({})", appearance::normalize(saved), id, live ? "live" : "before init");
    aurore::Application::setUserProfile(id);
    if (live)
    {
        aurore::Application::refreshProfile();
        klog::debug("appearance", "profile chosen again");
    }
}

std::string label(const std::string& choice)
{
    if (choice == appearance::NATIVE)
    {
        const std::string system = aurore::Application::getSystemProfile();
        const std::string name   = kit_text::str("prefs/appearance_profiles/" + system);
        return kit_text::str("prefs/appearance_values/native", name);
    }
    return kit_text::str("prefs/appearance_values/aurore");
}

}   // namespace appearance_flow
