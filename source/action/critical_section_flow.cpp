// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "action/critical_section_flow.hpp"

#include <aurore/core/application.hpp>

#include "util/critical_section.hpp"
#include "util/klog.hpp"

namespace critical_section_flow
{
namespace
{
void on_change(bool critical)
{
    klog::verbose("critical", "listener: quit {}", critical ? "deferred" : "allowed");
    aurore::Application::setQuitDeferred(critical);
}
}   // namespace

void install()
{
    klog::info("critical", "install: a close request is held back during a critical stretch");
    critical_section::set_listener(on_change);
}

}   // namespace critical_section_flow
