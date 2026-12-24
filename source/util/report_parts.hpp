// report_parts — the app's sections of the diagnostic report (util/diagnostics):
// which thread each may run on, and how long it took. Plain C++ for the host
// tests (tests/report_parts).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <functional>
#include <string>
#include <vector>

namespace diagnostic
{

// Where a section may be made.
enum class On
{
    UiThread,    // it touches the screens, the renderer's caches or a state only that thread writes
    AnyThread,   // files, the console's services: nothing the UI thread may be changing meanwhile
};

struct Section
{
    std::function<std::string()> make;
    On                           on     = On::UiThread;
    const char*                  timing = nullptr;   // its line in the report's timings, a string literal
};

// A section on its way into a report: its text, or what makes it.
struct Part
{
    std::string                  text;
    std::function<std::string()> make;   // set for On::AnyThread, until finish()
    const char*                  timing = nullptr;
};

// On the UI thread: makes the sections that need it, keeps the others to be made.
std::vector<Part> take(const std::vector<Section>& sections);

// On any thread: makes what is left. All the texts, in the order the sections
// were added. A section that throws there leaves a line saying so.
std::string finish(const std::vector<Part>& parts);

}   // namespace diagnostic
