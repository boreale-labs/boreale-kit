// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "action/led_flow.hpp"

#include <string>

#include "core/led.h"
#include "core/sys_platform.h"
#include "kit_settings.hpp"
#include "util/klog.hpp"
#include "util/session_log.hpp"

namespace led_flow
{

namespace
{
int session_level(char level)
{
    switch (level) {
        case 'E': return session_log::ERROR;
        case 'W': return session_log::WARN;
        case 'I': return session_log::INFO;
        case 'D': return session_log::DEBUG;
        default:  return session_log::VERBOSE;
    }
}

bool log_on(char level) { return klog::enabled(session_level(level)); }
void log_write(char level, const char* text) { klog::emit(level, "led", std::string(text)); }
}   // namespace

void install()
{
    led_set_logger(log_on, log_write);
    // A Switch 2 refuses the light: the kept setting is left alone, and unused.
    const bool on = kit_settings::get().controller_led && !sys_platform_get_is_switch2();
    klog::info("led", "install: controller light {}", on ? "on" : "off");
    led_set_enabled(on);
}

void set_enabled(bool enabled, bool preview)
{
    klog::info("led", "setting: {} -> {}{}", led_enabled() ? "on" : "off", enabled ? "on" : "off", preview ? " (with a preview)" : "");
    led_set_enabled(enabled);
    if (enabled && preview) led_preview();
}

void tick() { led_tick(); }

void shutdown()
{
    klog::debug("led", "shutdown");
    led_shutdown();
}

}   // namespace led_flow
