// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/report_parts.hpp"

#include <exception>

#include "util/perf.hpp"

namespace diagnostic
{

namespace
{
std::string made(const std::function<std::string()>& make, const char* timing)
{
    perf::Timed timed(timing ? timing : "report: a section of the app");
    return make();
}
}   // namespace

std::vector<Part> take(const std::vector<Section>& sections)
{
    std::vector<Part> parts;
    for (const Section& s : sections) {
        if (s.on == On::AnyThread) parts.push_back({ "", s.make, s.timing });
        else parts.push_back({ made(s.make, s.timing), nullptr, s.timing });
    }
    return parts;
}

std::string finish(const std::vector<Part>& parts)
{
    std::string out;
    for (const Part& p : parts) {
        if (!p.make) {
            out += p.text;
            continue;
        }
        // Out of a background task, it would leave the report never finished.
        try {
            out += made(p.make, p.timing);
        } catch (const std::exception& e) {
            out += std::string("(") + (p.timing ? p.timing : "a section of the app") + " failed: " + e.what() + ")\n\n";
        }
    }
    return out;
}

}   // namespace diagnostic
