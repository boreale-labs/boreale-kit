// look_extra — see look_extra.hpp.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/look_extra.hpp"

#include "util/appearance.hpp"
#include "util/json_util.hpp"
#include "util/klog.hpp"

namespace look_extra
{

namespace
{
constexpr const char* SECTION    = "look_extra";
constexpr const char* FESTIVE    = "kit/festive";
constexpr const char* APPEARANCE = "kit/appearance";
constexpr const char* LOOK_ASK   = "kit/look_ask";
constexpr const char* ASK_FIRST  = "first";
constexpr const char* ASKED      = "done";
// The same two as keys of config.json, before look_extra. Remove them, with
// adopt() and the two erase() of write(), in the second release of PlayGuard
// after the first one that writes look_extra.
constexpr const char* OLD_FESTIVE    = "festive";
constexpr const char* OLD_APPEARANCE = "appearance";
// The app's own look under its first name. Remove it, with rename_appearance(),
// in the second release of PlayGuard after the first one that writes "boreale".
constexpr const char* OLD_BOREALE = "aurore";

std::string value(const ui::Prefs& look, const char* key, const char* fallback)
{
    const auto it = look.extra.find(key);
    return it != look.extra.end() ? it->second : fallback;
}

bool set(ui::Prefs& look, const char* key, const std::string& to)
{
    if (look.extra_locked) {
        klog::warn("prefs", "{} not changed: look_extra comes from a newer version and is kept", key);
        return false;
    }
    klog::info("prefs", "{}: {} -> {}", key, value(look, key, "(default)"), to);
    look.extra[key] = to;
    return true;
}

void adopt(const nlohmann::json& config, ui::Prefs& look)
{
    if (const auto it = config.find(OLD_FESTIVE); it != config.end() && it->is_boolean())
        if (look.extra.try_emplace(FESTIVE, it->get<bool>() ? "on" : "off").second)
            klog::info("prefs", "festive taken over from config.json: {}", it->get<bool>());
    if (const auto it = config.find(OLD_APPEARANCE); it != config.end() && it->is_string())
        if (look.extra.try_emplace(APPEARANCE, it->get<std::string>()).second)
            klog::info("prefs", "appearance taken over from config.json: {}", it->get<std::string>());
}

void rename_appearance(ui::Prefs& look)
{
    const auto it = look.extra.find(APPEARANCE);
    if (it == look.extra.end() || it->second != OLD_BOREALE) return;
    it->second = appearance::BOREALE;
    klog::info("prefs", "appearance: {} is now {}", OLD_BOREALE, appearance::BOREALE);
}
}   // namespace

void read(const nlohmann::json& config, ui::Prefs& look)
{
    look.extra.clear();
    look.extra_schema = ui::EXTRA_SCHEMA;
    look.extra_locked = false;
    if (const nlohmann::json* section = json_util::object_at(config, SECTION)) {
        if (json_util::newer_schema(*section, ui::EXTRA_SCHEMA)) {
            look.extra_locked = true;
            klog::warn("prefs", "look_extra comes from a newer version (schema above {}): read as absent, kept as it is",
                       ui::EXTRA_SCHEMA);
            return;
        }
        if (const nlohmann::json* values = json_util::object_at(*section, "values"))
            for (const auto& item : values->items()) {
                if (item.value().is_string()) look.extra[item.key()] = item.value().get<std::string>();
                else klog::warn("prefs", "look_extra: {} is not a text, left out", item.key());
            }
    }
    adopt(config, look);
    rename_appearance(look);
    klog::debug("prefs", "look_extra: {} setting(s)", look.extra.size());
}

void write(nlohmann::json& config, const ui::Prefs& look)
{
    if (look.extra_locked) return;
    nlohmann::json& section = config[SECTION];
    if (!section.is_object()) section = nlohmann::json::object();
    section["schema"] = ui::EXTRA_SCHEMA;
    section["values"] = look.extra;
    config.erase(OLD_FESTIVE);
    config.erase(OLD_APPEARANCE);
}

bool festive(const ui::Prefs& look)
{
    return value(look, FESTIVE, "on") != "off";
}

std::string appearance(const ui::Prefs& look)
{
    return value(look, APPEARANCE, appearance::BOREALE);
}

bool set_festive(ui::Prefs& look, bool on)
{
    return set(look, FESTIVE, on ? "on" : "off");
}

bool set_appearance(ui::Prefs& look, const std::string& choice)
{
    return set(look, APPEARANCE, choice) && set_asked(look);
}

void first_run(ui::Prefs& look, const std::string& appearance)
{
    set(look, APPEARANCE, appearance);
    set(look, LOOK_ASK, ASK_FIRST);
}

Ask ask(const ui::Prefs& look)
{
    if (look.extra_locked) return Ask::NO;   // the answer could not be kept
    const std::string state = value(look, LOOK_ASK, "");
    if (state == ASK_FIRST) return Ask::FIRST;
    return state.empty() && !look.extra.contains(APPEARANCE) ? Ask::UPGRADE : Ask::NO;
}

bool set_asked(ui::Prefs& look)
{
    return ask(look) == Ask::NO ? !look.extra_locked : set(look, LOOK_ASK, ASKED);
}

}   // namespace look_extra
