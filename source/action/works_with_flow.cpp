// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "action/works_with_flow.hpp"

#include <atomic>
#include <ctime>
#include <string>
#include <utility>

#include <aurore.hpp>
#include <aurore/cadran/ui/prefs.hpp>

#include "activity/works_with_activity.hpp"
#include "app_id.h"
#include "core/sys_platform.h"
#include "kit_text.hpp"
#include "util/http_cache.hpp"
#include "util/klog.hpp"
#include "util/paths.hpp"

namespace works_with_flow
{

namespace
{
constexpr const char* EMBEDDED = AURORE_ASSET("boreale/works-with.json");
constexpr size_t      MAX_LIST = 256 * 1024;

App               s_app;
std::atomic<bool> s_reading{ false };

std::vector<works_with::Entry> entries(const std::string& lang)
{
    std::string embedded;
    paths::read_file(EMBEDDED, embedded);
    return works_with::load(paths::sd_root(), embedded, lang, APP_ID, sys_platform_get_is_switch2());
}
}   // namespace

void set_app(App app) { s_app = std::move(app); }

std::vector<Item> items()
{
    // The language chosen in the app, else the console's.
    const std::string chosen      = ui::prefs().language;
    const bool        integration = s_app.integration && s_app.integration();
    std::vector<Item> out;
    for (works_with::Entry& e : entries(chosen == "system" ? aurore::Application::getLocale() : chosen)) {
        const works_with::State state = works_with::state(e, paths::sd_root(), integration);
        out.push_back({ std::move(e), state });
    }
    return out;
}

bool refresh()
{
    const auto now = (int64_t)std::time(nullptr);
    if (!works_with::due(paths::sd_root(), now)) {
        klog::debug("works_with", "published list not due");
        return false;
    }
    if (s_reading.exchange(true)) return false;
    const auto before  = entries("en-US");
    bool       changed = false;
    if (const auto reply = http_cache::get(works_with::URL, MAX_LIST)) {
        std::string why;
        if (works_with::keep(paths::sd_root(), reply->body, now, &why)) {
            changed = entries("en-US") != before;
            klog::info("works_with", "published list kept: {} byte(s), changed {}", reply->body.size(), changed);
        } else {
            klog::warn("works_with", "published list not kept: {}", why);
        }
    } else {
        klog::debug("works_with", "published list not read: {} (status {})", reply.error().error, reply.error().status);
    }
    s_reading = false;
    return changed;
}

settings_lines::Line line()
{
    settings_lines::Line l = settings_lines::opens("pf_works_with", "users", kit_text::str("works_with/title"), {}, []() { open(); });
    l.applies = []() { return !entries("en-US").empty(); };
    return l;
}

void open() { aurore::Application::pushActivity(new WorksWithActivity()); }

}   // namespace works_with_flow
