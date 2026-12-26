// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/package3.hpp"

#include <cstdio>
#include <cstring>
#include <format>

#include "core/sysinfo.h"
#include "util/klog.hpp"

namespace package3
{

namespace
{
constexpr std::size_t OFF_VERSION = 0x38;   // relstep, micro, minor, major
constexpr std::size_t OFF_GIT     = 0x3C;

std::uint32_t le32(const unsigned char* p)
{
    return std::uint32_t(p[0]) | (std::uint32_t(p[1]) << 8) | (std::uint32_t(p[2]) << 16) | (std::uint32_t(p[3]) << 24);
}

std::string describe(const Header& h)
{
    return std::format("package3 {}.{}.{} rev {:08x}", h.major, h.minor, h.micro, h.git_revision);
}
}   // namespace

Read parse(const unsigned char* data, std::size_t size, Header* out)
{
    if (!data || size < HEADER_SIZE) return Read::TooShort;
    if (std::memcmp(data, "PK31", 4) != 0) return Read::BadMagic;
    if (out) {
        out->micro        = data[OFF_VERSION + 1];
        out->minor        = data[OFF_VERSION + 2];
        out->major        = data[OFF_VERSION + 3];
        out->git_revision = le32(data + OFF_GIT);
    }
    return Read::Ok;
}

Read read_file(const std::string& path, Header* out)
{
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return Read::Absent;
    unsigned char buf[HEADER_SIZE];
    const std::size_t got = std::fread(buf, 1, sizeof(buf), f);
    std::fclose(f);
    return parse(buf, got, out);
}

std::string path_on(const std::string& sd_root)
{
    std::string root = sd_root;
    while (!root.empty() && root.back() == '/') root.pop_back();
    return root + "/atmosphere/package3";
}

Restart compare(const Header& on_sd, const Running& running)
{
    if (on_sd.git_revision != 0 && running.git_valid)
        return on_sd.git_revision == running.git_revision ? Restart::NotNeeded : Restart::Needed;
    if (!running.version_valid) return Restart::Unknown;
    const bool same = on_sd.major == running.major && on_sd.minor == running.minor && on_sd.micro == running.micro;
    return same ? Restart::NotNeeded : Restart::Needed;
}

Running running_from(const SysInfo& info)
{
    Running r;
    if (!info.is_atmosphere) return r;
    r.version_valid = info.ams_valid;
    r.major = info.ams_major;
    r.minor = info.ams_minor;
    r.micro = info.ams_micro;
    r.git_valid    = info.ams_git_valid;
    // Exosphère gives 16 hex digits of the commit; package3 carries the first 8
    // (Atmosphère's build_package3.py), so the high half.
    r.git_revision = static_cast<std::uint32_t>(info.ams_git >> 32);
    return r;
}

const char* restart_name(Restart restart)
{
    switch (restart) {
        case Restart::NotNeeded: return "not needed";
        case Restart::Needed:    return "needed";
        default:                 return "unknown";
    }
}

const char* read_name(Read read)
{
    switch (read) {
        case Read::Ok:       return "read";
        case Read::Absent:   return "absent";
        case Read::TooShort: return "too short";
        case Read::BadMagic: return "not a package3";
    }
    return "unknown";
}

Restart check(const std::string& sd_root, const SysInfo& info, std::string* detail)
{
    const std::string path = path_on(sd_root);
    Header on_sd;
    const Read read = read_file(path, &on_sd);
    klog::verbose("package3", "read {}: {}", path, read_name(read));
    if (read != Read::Ok) {
        if (detail) *detail = std::format("package3 {}", read_name(read));
        // Absent is expected off Atmosphère (kaiHEN, stock); a file that is there and wrong is not.
        if (read == Read::Absent) klog::debug("package3", "no package3 on the SD card");
        else klog::warn("package3", "package3 on the SD card is unusable: {}", read_name(read));
        return Restart::Unknown;
    }
    const Running running = running_from(info);
    const Restart answer = compare(on_sd, running);
    klog::debug("package3", "SD: {}.{}.{} rev {:08x}; running: {} {}.{}.{} rev {:08x}{} -> restart {}",
                on_sd.major, on_sd.minor, on_sd.micro, on_sd.git_revision,
                running.version_valid ? "version" : "no version", running.major, running.minor, running.micro,
                running.git_revision, running.git_valid ? "" : " (unread)", restart_name(answer));
    if (answer == Restart::Needed)
        klog::info("package3", "the Atmosphère on the SD card is not the one that runs: restart needed");
    if (detail) {
        if (!running.version_valid && !running.git_valid)
            *detail = describe(on_sd) + ", running Atmosphère unread";
        else
            *detail = std::format("{}, running {}.{}.{}{}", describe(on_sd), running.major, running.minor, running.micro,
                                  running.git_valid ? std::format(" rev {:08x}", running.git_revision) : std::string());
    }
    return answer;
}

}   // namespace package3
