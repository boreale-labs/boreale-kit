// haptics (ui) — see haptics.hpp.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "ui/haptics.hpp"

#include <aurore.hpp>
#include <chrono>
#include <mutex>
#include <thread>

#include "kit_settings.hpp"
#include "ui/ui.hpp"
#include "util/klog.hpp"

namespace ui
{

namespace
{
std::mutex       gate_mutex;
haptics::Gate    gate;

int64_t now_ms()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

void rumble(unsigned short low, unsigned short high)
{
#ifdef __SWITCH__
    if (aurore::Platform* platform = aurore::Application::getPlatform())
        if (aurore::InputManager* input = platform->getInputManager())
            input->sendRumble(0, low, high);
#else
    (void)low;
    (void)high;   // the simulators are silent
#endif
}
}   // namespace

void haptic(haptics::Event e)
{
    const bool enabled = kit_settings::get().haptics;
    haptics::Gate::Verdict verdict;
    {
        std::lock_guard<std::mutex> lock(gate_mutex);
        verdict = gate.admit(e, now_ms(), enabled);
    }
    if (verdict != haptics::Gate::Verdict::PLAY)
    {
        klog::verbose("haptics", "{}: not played ({})", haptics::name(e), haptics::verdict_name(verdict));
        return;
    }
    const haptics::Pattern p = haptics::pattern(e);
    klog::debug("haptics", "{}: {} pulses, {} ms", haptics::name(e), p.count, haptics::total_ms(p));
    in_background("haptics", [e, p]() {
        for (int i = 0; i < p.count; i++)
        {
            const haptics::Pulse& pulse = p.pulses[i];
            klog::verbose("haptics", "{}: pulse {} of {}: {} ms, low {:#x}, high {:#x}", haptics::name(e), i + 1, p.count, pulse.ms,
                          pulse.low, pulse.high);
            rumble(pulse.low, pulse.high);
            std::this_thread::sleep_for(std::chrono::milliseconds(pulse.ms));
        }
        rumble(0, 0);   // always leave the motors still
        klog::verbose("haptics", "{}: finished", haptics::name(e));
    });
}

}   // namespace ui
