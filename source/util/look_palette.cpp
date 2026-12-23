// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/look_palette.hpp"

#include "util/klog.hpp"

namespace look_palette
{

namespace
{
constexpr Rule ANY{ "", OWN, true };

std::string key(const std::string& look)
{
    return "kit/palette/" + look;
}

const char* said(const std::string& file)
{
    return file.empty() ? "(its own)" : file.c_str();
}
}   // namespace

const Rule& rule(std::string_view look)
{
    for (const Rule& r : RULES)
        if (look == r.look) return r;
    return ANY;
}

bool fits(std::string_view look, const std::string& file, const HasPicture& has_picture)
{
    if (file.empty() || rule(look).pictures) return true;
    return file != LANDSCAPE && !has_picture(file);
}

void change(ui::Prefs& look, const std::string& from, const std::string& to, const HasPicture& has_picture)
{
    if (from == to) return;
    if (!look.extra_locked) look.extra[key(from)] = look.theme_file;
    const auto  kept = look.extra.find(key(to));
    std::string file = kept != look.extra.end() ? kept->second : rule(to).palette;
    if (!fits(to, file, has_picture)) {
        klog::info("appearance", "palette {} does not go with '{}'", file, to);
        file = rule(to).palette;
    }
    klog::info("appearance", "palette: {} for '{}' -> {} for '{}'", said(look.theme_file), from, said(file), to);
    look.theme_file = file;
}

bool settle(ui::Prefs& look, const std::string& worn, const HasPicture& has_picture)
{
    if (fits(worn, look.theme_file, has_picture)) return false;
    klog::info("appearance", "palette {} does not go with '{}': {}", look.theme_file, worn, said(rule(worn).palette));
    if (!look.extra_locked) look.extra.try_emplace(key(appearance::BOREALE), look.theme_file);
    look.theme_file = rule(worn).palette;
    return true;
}

}   // namespace look_palette
