// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/kaihen_plugin.hpp"

#include <filesystem>
#include <system_error>

#include "util/paths.hpp"
#include "util/sha256.hpp"

namespace kaihen_plugin
{

namespace
{
bool fail(std::string* error, const std::string& why)
{
    if (error) *error = why;
    return false;
}

std::string hex_of(const std::string& content)
{
    Sha256 h;
    h.update(content);
    return h.hex();
}

std::string nso(const std::string& folder, const std::string& name)
{
    return folder + "/" + name + ".nso";
}

// kaiHEN starts every plugin whose folder has no such file.
std::string manual_flag(const std::string& folder)
{
    return folder + "/flags/manual.flag";
}

// The folder a bundle's .nso is in.
std::string folder_of(const sysmodule::Bundle& b)
{
    return b.nsp.substr(0, b.nsp.find_last_of('/'));
}
}   // namespace

std::string dir(const std::string& sd_root, const std::string& name)
{
    return sd_root + (sd_root.empty() || sd_root.ends_with('/') ? "" : "/") + "kaihen/plugins/" + name;
}

sysmodule::Bundle bundled(const std::string& bundle_dir, const std::string& name)
{
    sysmodule::Bundle b;
    std::string       content;
    if (!paths::read_file(nso(bundle_dir, name), content) || content.empty()) return b;
    b.nsp    = nso(bundle_dir, name);
    b.sha256 = hex_of(content);
    sysmodule::State note;
    note.sha256 = b.sha256;
    sysmodule::read_note(bundle_dir + "/version.txt", &note);
    b.version = note.version;
    b.commit  = note.commit;
    b.source  = note.source;
    b.channel = note.channel;
    b.date    = note.date;
    b.present = true;
    return b;
}

sysmodule::State state(const std::string& sd_root, const std::string& name)
{
    sysmodule::State  s;
    const std::string folder = dir(sd_root, name);
    if (!paths::file_exists(nso(folder, name)) || !sysmodule::file_sha256(nso(folder, name), &s.sha256)) return s;
    s.installed = true;
    s.at_boot   = !paths::file_exists(manual_flag(folder));
    sysmodule::read_note(folder + "/version.txt", &s);
    return s;
}

sysmodule::Offer offer(const sysmodule::State& s, const sysmodule::Bundle& b)
{
    return sysmodule::offer(s, b);
}

bool install(const std::string& sd_root, const std::string& name, const sysmodule::Bundle& b, std::string* error)
{
    if (!b.present) return fail(error, "not carried");
    std::string program, toolbox, note;
    if (!paths::read_file(b.nsp, program) || hex_of(program) != b.sha256)
        return fail(error, "the carried copy does not read back");
    const std::string carried = folder_of(b);
    if (!paths::read_file(carried + "/toolbox.json", toolbox)) return fail(error, "toolbox.json is not carried");
    paths::read_file(carried + "/version.txt", note);
    const std::string folder = dir(sd_root, name);
    if (!paths::ensure_dir(folder + "/flags")) return fail(error, "the plugin's folder cannot be made");
    // toolbox.json first: a .nso never sits there without it. flags/manual.flag is left
    // as it is: none on a first install (kaiHEN starts it), an update keeps the choice.
    sysmodule::forget_files();
    // What the plugin's cards are made of keeps its licences beside it (absent in a copy built without them).
    std::string licenses;
    if (paths::read_file(carried + "/" + LICENSES, licenses) && !paths::atomic_write(folder + "/" + LICENSES, licenses, error)) return false;
    const bool ok = paths::atomic_write(folder + "/toolbox.json", toolbox, error) &&
                    paths::atomic_write(nso(folder, name), program, error) &&
                    paths::atomic_write(folder + "/version.txt", note, error);
    sysmodule::forget_files();
    return ok;
}

bool set_at_boot(const std::string& sd_root, const std::string& name, bool on, std::string* error)
{
    const std::string folder = dir(sd_root, name);
    if (!paths::file_exists(nso(folder, name))) return fail(error, "not installed");
    bool ok = true;
    sysmodule::forget_files();
    if (on) {
        std::error_code ec;
        std::filesystem::remove(manual_flag(folder), ec);
        if (ec) ok = fail(error, ec.message());
    } else {
        ok = paths::ensure_dir(folder + "/flags") ? paths::atomic_write(manual_flag(folder), "", error)
                                                  : fail(error, "the plugin's folder cannot be made");
    }
    sysmodule::forget_files();
    return ok;
}

bool remove(const std::string& sd_root, const std::string& name, std::string* error)
{
    std::error_code ec;
    sysmodule::forget_files();
    std::filesystem::remove_all(dir(sd_root, name), ec);
    sysmodule::forget_files();
    return ec ? fail(error, ec.message()) : true;
}

}   // namespace kaihen_plugin
