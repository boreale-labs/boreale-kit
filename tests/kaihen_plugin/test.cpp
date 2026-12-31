// Host tests for source/util/kaihen_plugin.cpp: the agent's kaiHEN plugin put on
// the SD card, updated and removed, and never put back to an older one when
// several apps carry it.
#include "check.h"
#include "temp_dir.hpp"

#include <string>

#include "util/kaihen_plugin.hpp"
#include "util/paths.hpp"
#include "util/sha256.hpp"

static std::string read(const std::string& path)
{
    std::string out;
    return paths::read_file(path, out) ? out : std::string("(none)");
}

static std::string sha_of(const std::string& content)
{
    Sha256 h;
    h.update(content);
    return h.hex();
}

// A copy in `dir`, with the version.txt tools/carry_agent.py writes ("" date: none written).
static sysmodule::Bundle carry(const std::string& dir, const std::string& nso, const std::string& version,
                               const std::string& date)
{
    REQUIRE(paths::ensure_dir(dir));
    REQUIRE(paths::atomic_write(dir + "/boreale-link.nso", nso, nullptr));
    REQUIRE(paths::atomic_write(dir + "/toolbox.json", "{\"auto_start\": false}", nullptr));
    const std::string note = date.empty() ? std::string()
                                          : "version=" + version + "\ncommit=0123456789\nsha256=" + sha_of(nso) +
                                                "\nsource=boreale-link\nchannel=main\ndate=" + date + "\n";
    REQUIRE(paths::atomic_write(dir + "/version.txt", note, nullptr));
    return kaihen_plugin::bundled(dir, kaihen_plugin::AGENT);
}

int main()
{
    TempDir           tmp("kaihen_plugin", TempDir::Enter);
    std::string       error;
    const std::string name   = kaihen_plugin::AGENT;
    const std::string folder = kaihen_plugin::dir("sd", name);
    CHECK(folder == "sd/kaihen/plugins/boreale-link");
    const auto on_card = [&]() { return kaihen_plugin::state("sd", name); };

    // Nothing carried, nothing on the card.
    const sysmodule::Bundle none = kaihen_plugin::bundled("nothing", name);
    CHECK(!none.present);
    CHECK(!on_card().installed);
    CHECK(kaihen_plugin::offer(on_card(), none) == sysmodule::Offer::None);
    CHECK(!kaihen_plugin::install("sd", name, none, &error));

    const sysmodule::Bundle first = carry("app-a", "first", "1.0.0", "2026-12-28T10:00:00Z");
    CHECK(first.present && first.version == "1.0.0" && first.source == "boreale-link" && first.channel == "main");
    CHECK(kaihen_plugin::offer(on_card(), first) == sysmodule::Offer::Install);
    CHECK(kaihen_plugin::install("sd", name, first, &error));
    CHECK(read(folder + "/boreale-link.nso") == "first");
    CHECK(read(folder + "/toolbox.json") == "{\"auto_start\": false}");
    CHECK(!paths::file_exists(folder + "/flags/manual.flag"));   // started with kaiHEN unless turned off
    CHECK(on_card().at_boot);
    CHECK(on_card().installed && on_card().version == "1.0.0");
    CHECK(kaihen_plugin::offer(on_card(), first) == sysmodule::Offer::None);

    // Turned off: kaiHEN reads the flag.
    CHECK(kaihen_plugin::set_at_boot("sd", name, false, &error));
    CHECK(paths::file_exists(folder + "/flags/manual.flag"));
    CHECK(!on_card().at_boot);

    // Another app with a newer copy updates it; the first one does not put it back.
    const sysmodule::Bundle second = carry("app-b", "second", "1.0.0", "2026-12-30T10:00:00Z");
    CHECK(kaihen_plugin::offer(on_card(), second) == sysmodule::Offer::Update);
    CHECK(kaihen_plugin::install("sd", name, second, &error));
    CHECK(read(folder + "/boreale-link.nso") == "second");
    CHECK(!on_card().at_boot);   // an update keeps the choice
    CHECK(kaihen_plugin::offer(on_card(), first) == sysmodule::Offer::None);
    // And back: started with kaiHEN, and an update keeps that too.
    CHECK(kaihen_plugin::set_at_boot("sd", name, true, &error));
    CHECK(!paths::file_exists(folder + "/flags/manual.flag"));
    CHECK(on_card().at_boot);
    CHECK(kaihen_plugin::set_at_boot("sd", name, true, &error));   // twice is fine
    CHECK(kaihen_plugin::install("sd", name, second, &error));
    CHECK(on_card().at_boot);
    // The same commit built twice (other bytes): neither app replaces the other's.
    const sysmodule::Bundle again = carry("app-c", "second, built again", "1.0.0", "2026-12-30T10:00:00Z");
    CHECK(kaihen_plugin::offer(on_card(), again) == sysmodule::Offer::None);
    // A higher release number wins whatever the dates say.
    CHECK(kaihen_plugin::offer(on_card(), carry("app-d", "third", "1.1.0", "2026-12-01T00:00:00Z")) == sysmodule::Offer::Update);

    // A carried copy that changed since it was read is not installed.
    REQUIRE(paths::atomic_write("app-a/boreale-link.nso", "tampered", nullptr));
    CHECK(!kaihen_plugin::install("sd", name, first, &error));
    CHECK(read(folder + "/boreale-link.nso") == "second");

    // A plugin put there by hand says nothing about itself: the carried one is offered.
    REQUIRE(paths::atomic_write(folder + "/boreale-link.nso", "by hand", nullptr));
    CHECK(on_card().installed && on_card().version.empty());
    CHECK(kaihen_plugin::offer(on_card(), second) == sysmodule::Offer::Update);

    // The notices of its cards go with a copy that carries them.
    CHECK(!paths::file_exists(folder + "/" + kaihen_plugin::LICENSES));
    REQUIRE(paths::atomic_write(std::string("app-b/") + kaihen_plugin::LICENSES, "MIT, made up", nullptr));
    CHECK(kaihen_plugin::install("sd", name, second, &error));
    CHECK(read(folder + "/" + kaihen_plugin::LICENSES) == "MIT, made up");

    CHECK(kaihen_plugin::remove("sd", name, &error));
    CHECK(!on_card().installed && !on_card().at_boot);
    CHECK(paths::file_exists("app-b/boreale-link.nso"));
    // Nothing to set on a card without the plugin.
    CHECK(!kaihen_plugin::set_at_boot("sd", name, false, &error));
    CHECK(!paths::file_exists(folder + "/flags/manual.flag"));
    // Installed again after a removal: the default, started with kaiHEN.
    CHECK(kaihen_plugin::install("sd", name, second, &error));
    CHECK(on_card().at_boot);
    return CHECK_DONE("kaihen_plugin");
}
