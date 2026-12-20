// critical_section_flow — wires util/critical_section to Aurore: while a
// critical stretch runs, a close request (HOME menu, quit) is held back
// (aurore::Application::setQuitDeferred) and honoured at its end. The app
// calls install() once, after Application::init.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

namespace critical_section_flow
{
void install();
}   // namespace critical_section_flow
