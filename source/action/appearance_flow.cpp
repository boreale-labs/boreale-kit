// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "action/appearance_flow.hpp"

#include <string_view>
#include <utility>

#include <aurore/cadran/ui/live_prefs.hpp>
#include <aurore/core/application.hpp>
#include <aurore/core/profile.hpp>

#include "app_id.h"
#include "core/sim_env.h"
#include "kit_settings.hpp"
#include "kit_text.hpp"
#include "ui/look_fonts.hpp"
#include "util/appearance.hpp"
#include "util/klog.hpp"
#include "util/look_extra.hpp"

namespace appearance_flow
{

namespace
{
static_assert(std::string_view(appearance::BOREALE) == aurore::PROFILE_DEFAULT, "the app's own look is Aurore's default profile");

// The profile of the system the app runs on, "" when it has none or Aurore
// does not run yet.
std::string native_profile()
{
    if (const char* sim = sim_env(APP_ENV "_SIM_NATIVE_PROFILE"); sim && *sim) return sim;
    aurore::Platform* platform = aurore::Application::getPlatform();
    if (!platform) return "";
    return appearance::native_profile(platform->getSystemProfile(), platform->getNativeProfile());
}

std::vector<std::string>& home_looks()
{
    static std::vector<std::string> looks{ appearance::MOSAIQUE };
    return looks;
}

std::string saved()
{
    return look_extra::appearance(kit_settings::get().look);
}

void choose_again()
{
    aurore::Application::setUserProfile(appearance::profile_for(saved(), native_profile(), home_looks()));
    aurore::Application::refreshProfile();
    ui::load_look_font();
    klog::info("appearance", "profile '{}' in use", aurore::Application::getProfileId());
}
}   // namespace

std::vector<std::string> choices()
{
    return appearance::choices(native_profile(), [](std::string_view id) {
        return aurore::Application::getProfiles().find(id) != nullptr;
    }, home_looks());
}

void set_home_looks(std::vector<std::string> looks)
{
    klog::debug("appearance", "{} look(s) with a main screen of their own", looks.size());
    home_looks() = std::move(looks);
}

void apply(bool live)
{
    const std::string choice = appearance::normalize(saved());
    klog::info("appearance", "apply: saved '{}' ({})", choice, live ? "live" : "before init");
    if (live)
    {
        choose_again();
        // Aurore has no call that only builds the screens again: this one also
        // applies the density of the preferences, which has not changed.
        live_prefs::density_changed();
        return;
    }
    if (choice == appearance::NATIVE && !aurore::Application::getPlatform())
    {
        klog::debug("appearance", "the system is not known before Aurore starts: chosen with the window");
        aurore::Application::getWindowCreationDoneEvent()->subscribe([]() { choose_again(); });
        return;
    }
    aurore::Application::setUserProfile(appearance::profile_for(choice, native_profile(), home_looks()));
    aurore::Application::getWindowCreationDoneEvent()->subscribe([]() { ui::load_look_font(); });
}

std::string label(const std::string& choice)
{
    if (choice == appearance::NATIVE)
        return kit_text::str("prefs/appearance_values/native", kit_text::str("prefs/appearance_profiles/" + native_profile()));
    return kit_text::str("prefs/appearance_values/" + choice);
}

}   // namespace appearance_flow
