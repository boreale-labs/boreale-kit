// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/developer_mode.hpp"

#include <atomic>

#include "util/klog.hpp"
#include "util/shared_json.hpp"

namespace developer_mode
{
namespace
{
std::atomic<bool> s_on{ false };
std::atomic<bool> s_followed{ false };
}   // namespace

std::string file() { return shared_json::path("developer"); }

bool start(bool own)
{
    s_followed = true;
    const shared_json::File f = shared_json::read(file(), SCHEMA);
    if (f.newer) {
        klog::warn("dev", "shared developer mode: of a newer version, left alone; this app's own is {}", own);
        s_on = own;
        return !own;
    }
    if (f.damaged) klog::warn("dev", "shared developer mode: not readable, taken as not said");
    if (const auto it = f.root.find("on"); it != f.root.end() && it->is_boolean()) {
        s_on = it->get<bool>();
        klog::debug("dev", "shared developer mode: {} (this app's own was {})", s_on.load(), own);
        return true;
    }
    s_on = own;
    if (!own) {
        klog::debug("dev", "shared developer mode: not said yet, off");
        return true;
    }
    klog::info("dev", "developer mode handed over to every Boreale app");
    return set(true);
}

bool followed() { return s_followed; }

bool on() { return s_on; }

bool set(bool on, std::string* why)
{
    s_on = on;
    std::string       error;
    shared_json::File f = shared_json::read(file(), SCHEMA);
    f.root["on"]        = on;
    if (!shared_json::write(file(), std::move(f), SCHEMA, &error)) {
        klog::error("dev", "shared developer mode {} not saved: {}", on, error);
        if (why) *why = error;
        return false;
    }
    klog::info("dev", "shared developer mode: {}", on);
    return true;
}

}   // namespace developer_mode
