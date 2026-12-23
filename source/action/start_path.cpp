// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "action/start_path.hpp"

#include <utility>

#include <aurore/cadran/ui/hooks.hpp>
#include <aurore/core/hooks.hpp>

#include "util/klog.hpp"
#include "view/path_trail.hpp"

namespace start_path
{

namespace
{
// Screens built again close one by one down to the main one, then a new main
// one covers it: looked at once it has.
constexpr long SETTLE_MS = 60;

struct Path
{
    std::vector<Step> steps;
    size_t            at   = 0;
    bool              open = false;           // the screen of `at` is, or was, on the stack
    bool              done = false;           // done(): the next one, whatever closed it
    aurore::Activity* main = nullptr;         // the main screen under it (compared, never read)
    aurore::HookToken shown;
};

Path& path()
{
    static Path p;
    return p;
}

// The main screen when it is the one shown, else nullptr. Not ui::main_screen():
// the first one stays at the bottom of the stack under those built after it.
aurore::Activity* main_shown()
{
    const auto& stack   = aurore::Application::getActivitiesStack();
    const auto& is_main = ui::hooks::get().is_main;
    return !stack.empty() && is_main && is_main(stack.back()) ? stack.back() : nullptr;
}

void open_step()
{
    Path& p = path();
    p.open = true;
    p.done = false;
    p.main = main_shown();
    klog::info("path", "step {} of {}: {}", p.at + 1, p.steps.size(), p.steps[p.at].id);
    aurore::Application::pushActivity(p.steps[p.at].make());
}

void look()
{
    Path& p = path();
    aurore::Activity* main = main_shown();
    if (p.steps.empty() || !p.open || !main) return;
    if (p.done || main == p.main) p.at++;
    else klog::debug("path", "the screens were built again: '{}' once more", p.steps[p.at].id);
    if (p.at < p.steps.size()) return open_step();
    klog::info("path", "done, {} step(s)", p.steps.size());
    p.steps.clear();
    p.open = false;
    p.shown = {};
}
}   // namespace

void run(std::vector<Step> steps)
{
    if (steps.empty()) return;
    Path& p = path();
    p.steps = std::move(steps);
    p.at    = 0;
    p.shown = aurore::hooks().activity_shown.subscribe([](aurore::Activity* a) {
        if (const auto& is_main = ui::hooks::get().is_main; is_main && is_main(a)) aurore::delay(SETTLE_MS, look);
    });
    open_step();
}

void done()
{
    path().done = true;
}

bool running()
{
    return path().open;
}

aurore::View* trail()
{
    const Path& p = path();
    if (!p.open || p.steps.size() < 2 || p.at >= p.steps.size()) return nullptr;
    std::vector<std::string> labels;
    for (const Step& s : p.steps) labels.push_back(aurore::getStr(s.label));
    return path_trail::make(labels, p.at);
}

}   // namespace start_path
