// app_nro — the app's .nro, sd:/switch/boreale/<app>.nro beside the other
// Boréale apps, and the move there from sd:/switch/<app>/<app>.nro (or the
// root of /switch), where the releases before put it and where they update
// themselves. The file is copied, never renamed (it is the one running):
//
// - take(), run from an earlier place: copied beside its new name, read back,
//   then put in place; the app starts that one (Report::launch) and quits.
//   A newer build already there is not written over: it is the one started.
// - remove_earlier(), run from the new place: the earlier copy is removed,
//   with what updates left beside it and the folder once empty. One that is
//   newer than the running build stays: started, it replaces this one.
//
// Both do nothing anywhere else (nxlink, a folder of the user's own). Never
// switch/boreale/boreale.nro: sphaira would list that one alone. A cut at any
// step leaves a .nro that starts, and the next start goes on. This goes with
// the first release after PlayGuard 1.6.0 and Pulka 1.0.0.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace app_nro
{

// From the SD card root: "/switch/boreale/<id>.nro".
inline std::string place_of(const std::string& id) { return "/switch/boreale/" + id + ".nro"; }
// Whether this .nro is the one compiled for the Switch 2 (`make switch2`).
#ifdef __SWITCH2__
inline constexpr bool SWITCH2_BUILD = true;
#else
inline constexpr bool SWITCH2_BUILD = false;
#endif
// The file a release and an artifact hold it under, one per console:
// "<id>.nro", "<id>-switch2.nro". On the SD card both are place_of()'s.
inline std::string asset_of(const std::string& id, bool switch2) { return id + (switch2 ? "-switch2.nro" : ".nro"); }
// Where the releases before put it, the usual one first.
inline std::vector<std::string> earlier_places(const std::string& id)
{
    return { "/switch/" + id + "/" + id + ".nro", "/switch/" + id + ".nro" };
}

struct Report
{
    // take(): the .nro to start instead of this one, "" to go on.
    std::string launch;
    size_t      removed = 0;       // files, by remove_earlier()
    bool        failed  = false;   // tried again at the next start
    std::vector<std::pair<char, std::string>> lines;
};

// `self` is app::self_path(), `version` app::version(), `sd_root`
// paths::sd_root().
Report take(const std::string& sd_root, const std::string& self, const std::string& version);
Report remove_earlier(const std::string& sd_root, const std::string& self, const std::string& version);

// The report's lines, once the session journal is open.
void log(const Report& report);

// What a .nro says it is (its NACP); none when it is not one.
struct Info
{
    std::string name, author, version;
};
std::optional<Info> info(const std::string& path);

}   // namespace app_nro
