// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/component_install.hpp"

#include <cerrno>
#include <cstdio>
#include <cstring>

#include "util/klog.hpp"
#include "util/paths.hpp"
#include "util/sha256.hpp"

namespace component_install
{

namespace
{
std::string join(const std::string& root, const std::string& rel)
{
    if (root.empty() || root.back() == '/') return root + rel;
    return root + "/" + rel;
}

std::string folder_of(const std::string& path)
{
    const size_t slash = path.find_last_of('/');
    return slash == std::string::npos ? "" : path.substr(0, slash);
}

std::string sha256_of(const std::string& bytes)
{
    Sha256 h;
    h.update(bytes);
    return h.hex();
}

// Removed, or not there in the first place.
bool gone(const std::string& path)
{
    return std::remove(path.c_str()) == 0 || errno == ENOENT;
}
}   // namespace

const char* channel_of(dev_builds::Kind kind)
{
    switch (kind) {
        case dev_builds::Kind::Release: break;
        case dev_builds::Kind::Main: return component::channel_name(component::Channel::Main);
        case dev_builds::Kind::PullRequest: return component::channel_name(component::Channel::PullRequest);
        case dev_builds::Kind::Commit: return "commit";
    }
    return sysmodule::CHANNEL_RELEASE;
}

std::string version_txt(const component::Component& c, const component::Manifest& m, const std::string& channel, const std::string& date)
{
    sysmodule::Bundle b;
    b.version = m.version;
    // The manifests from before "commit" only named the kit's.
    b.commit = m.commit.empty() ? m.kit : m.commit;
    b.sha256 = m.sha256;
    b.source = c.source;
    b.channel = channel;
    b.date = date;
    // Noted for a module numbered on its own: what tells whether it can be put back.
    b.takes_over = c.takes_over;
    b.protocol = c.takes_over.empty() ? 0 : m.protocol;
    return sysmodule::version_txt(b);
}

namespace
{
// Where sysmodule::bundled() looks for a module's.
std::string staging_folder(const component::Component& c, const std::string& dir)
{
    return dir + "/" + (c.place == component::Place::Module ? std::string(c.module.name) : c.id);
}

std::string staged_file(const component::Component& c, const std::string& dir)
{
    return staging_folder(c, dir) + "/" + (c.place == component::Place::Module ? "exefs.nsp" : c.file);
}
}   // namespace

std::expected<sysmodule::Bundle, std::string> staged(const component::Component& c, const std::string& dir)
{
    if (c.place == component::Place::Self) return std::unexpected("the app is not staged");
    sysmodule::Bundle b;
    sysmodule::State  s;
    std::string       bytes;
    b.nsp = staged_file(c, dir);
    if (!paths::read_file(b.nsp, bytes)) return std::unexpected("cannot read " + b.nsp);
    s.sha256 = sha256_of(bytes);
    sysmodule::read_note(staging_folder(c, dir) + "/version.txt", &s);
    if (s.version.empty()) return std::unexpected(b.nsp + " is not the copy its version.txt describes");
    b.present = true;
    b.version = s.version;
    b.commit = s.commit;
    b.sha256 = s.sha256;
    b.source = s.source;
    b.channel = s.channel;
    b.date = s.date;
    b.protocol = s.protocol;
    b.takes_over = s.takes_over;
    return b;
}

std::expected<sysmodule::Bundle, std::string> stage(const component::Component& c, const component::Manifest& m,
                                                    const std::string& channel, const std::string& file, const std::string& dir,
                                                    const std::string& date)
{
    if (c.place == component::Place::Self) return std::unexpected("the app is not staged");
    const std::string folder = staging_folder(c, dir);
    const std::string target = staged_file(c, dir);
    if (!paths::ensure_dir(folder)) return std::unexpected("cannot create " + folder);
    // Without its version.txt a copy is not one (sysmodule::bundled): it goes
    // first and comes back last, so that a stop in between leaves none.
    const std::string note = folder + "/version.txt";
    if (!gone(note) || !gone(target) || std::rename(file.c_str(), target.c_str()) != 0)
        return std::unexpected("cannot replace " + target + ": " + std::strerror(errno));
    std::string why;
    const std::string text = version_txt(c, m, channel, date);
    if (!paths::atomic_write(note, text, &why)) return std::unexpected(why);
    klog::debug("component", "{}: {} from {} staged in {}", c.id, m.version, channel, folder);
    sysmodule::Bundle b;
    b.present = true;
    b.nsp = target;
    b.version = m.version;
    b.commit = m.commit.empty() ? m.kit : m.commit;
    b.sha256 = m.sha256;
    b.source = c.source;
    b.channel = channel;
    b.date = date;
    // Noted for a module numbered on its own: what tells whether it can be put back.
    b.takes_over = c.takes_over;
    b.protocol = c.takes_over.empty() ? 0 : m.protocol;
    return b;
}

sysmodule::State state(const std::string& sd_root, const component::Component& c)
{
    if (c.place == component::Place::Module) return sysmodule::state(sd_root, c.module);
    sysmodule::State s;
    if (c.place != component::Place::File || !sysmodule::file_sha256(join(sd_root, c.sd_file), &s.sha256)) return s;
    s.installed = true;
    sysmodule::read_note(join(sd_root, c.sd_note), &s);
    return s;
}

sysmodule::Applied install_file(const std::string& sd_root, const component::Component& c, const sysmodule::Bundle& b)
{
    if (c.place != component::Place::File) return std::unexpected(c.id + " is not a file of its own");
    if (!b.present) return std::unexpected("no copy to install");
    std::string bytes;
    if (!paths::read_file(b.nsp, bytes)) return std::unexpected("cannot read " + b.nsp);
    if (sha256_of(bytes) != b.sha256) return std::unexpected("the copy is damaged");
    const std::string target = join(sd_root, c.sd_file), note = join(sd_root, c.sd_note);
    if (!paths::ensure_dir(folder_of(target))) return std::unexpected("cannot create " + folder_of(target));
    std::string why;
    sysmodule::forget_files();
    const bool written = paths::atomic_write(target, bytes, &why);
    sysmodule::forget_files();
    if (!written) return std::unexpected(why);
    std::string back;
    if (!paths::read_file(target, back) || sha256_of(back) != b.sha256) {
        std::remove(target.c_str());
        return std::unexpected("the copy on the SD card does not match");
    }
    // In place: a note that cannot be written only loses which version it is.
    if (!paths::ensure_dir(folder_of(note)) || !paths::atomic_write(note, sysmodule::version_txt(b), &why))
        klog::warn("component", "{}: in place, its version not noted: {}", c.id, why);
    klog::info("component", "{}: {} ({}) in {}", c.id, b.version, b.channel, target);
    return {};
}

sysmodule::Applied remove_file(const std::string& sd_root, const component::Component& c)
{
    if (c.place != component::Place::File) return std::unexpected(c.id + " is not a file of its own");
    const std::string target = join(sd_root, c.sd_file);
    const bool        removed = gone(target);
    const int         why = errno;
    sysmodule::forget_files();
    if (!removed) return std::unexpected("cannot remove " + target + ": " + std::strerror(why));
    if (!gone(join(sd_root, c.sd_note))) klog::warn("component", "{}: removed, its note is still there", c.id);
    klog::info("component", "{}: removed", c.id);
    return {};
}

}   // namespace component_install
