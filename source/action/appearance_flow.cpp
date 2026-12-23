// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "action/appearance_flow.hpp"

#include <string_view>
#include <utility>

#include <aurore/cadran/ui/hooks.hpp>
#include <aurore/cadran/ui/live_prefs.hpp>
#include <aurore/core/application.hpp>
#include <aurore/core/profile.hpp>
#include <aurore/core/theme.hpp>

#include "app_id.h"
#include "core/sim_env.h"
#include "kit_settings.hpp"
#include "kit_text.hpp"
#include "ui/look_fonts.hpp"
#include "util/appearance.hpp"
#include "util/klog.hpp"
#include "util/look_extra.hpp"
#include "util/look_palette.hpp"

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

bool has_picture(const aurore::ThemeInfo& info)
{
    return info.lightBackground.hasImage() || info.darkBackground.hasImage();
}

bool file_has_picture(const std::string& file)
{
    return has_picture(aurore::Theme::inspect(file));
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
    // Saved apart before util/look_palette, or a file changed since. Not written now: the next save has it.
    if (!live) {
        look_palette::settle(kit_settings::get().look, choice, file_has_picture);
        // The palette picker lists those that go with the look in use, asked each time it opens.
        ui::hooks::get().palette_offered = [](const aurore::ThemeInfo& info) {
            return look_palette::fits(appearance::normalize(saved()), info.path, [&info](const std::string&) { return has_picture(info); });
        };
    }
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

bool choose(const std::string& choice)
{
    ui::Prefs&        look = kit_settings::get().look;
    const std::string from = appearance::normalize(saved());
    if (!look_extra::set_appearance(look, choice)) return false;
    look_palette::change(look, from, choice, file_has_picture);
    apply(true);
    live_prefs::apply_theme();
    return true;
}

std::string label(const std::string& choice)
{
    if (choice == appearance::NATIVE)
        return kit_text::str("prefs/appearance_values/native", kit_text::str("prefs/appearance_profiles/" + native_profile()));
    return kit_text::str("prefs/appearance_values/" + choice);
}

}   // namespace appearance_flow
