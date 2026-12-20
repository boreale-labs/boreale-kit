// package3 — the Atmosphère on the SD card against the one that runs: has the
// package3 been replaced since the console booted?
//
// atmosphere/package3 starts with a small header ("PK31"): the release version
// at 0x38 (relstep, micro, minor, major) and the git revision of the build at
// 0x3C (u32, little endian). Exosphère reports the same revision to a program
// (spl config item 65003, ExosphereGitCommitHash) and its version (65000). A
// package3 whose revision is not the running one is an Atmosphère installed
// but not started: the console must restart. Read-only: only the first 64
// bytes of the file are read. Plain C++ (no Aurore): host-tested (tests/package3).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "core/sysinfo.h"

namespace package3
{

// Bytes read from the start of the file: the header is 0x40.
inline constexpr std::size_t HEADER_SIZE = 0x40;

struct Header
{
    std::uint8_t  major = 0, minor = 0, micro = 0;
    std::uint32_t git_revision = 0;   // 0: the build did not record one
};

enum class Read
{
    Ok,
    Absent,      // no file (or not readable)
    TooShort,    // fewer than HEADER_SIZE bytes
    BadMagic,    // does not start with "PK31"
};

// The header of `size` bytes in `data`. `out` is set only on Ok.
[[nodiscard]] Read parse(const unsigned char* data, std::size_t size, Header* out);
// The first bytes of the file at `path`, parsed.
[[nodiscard]] Read read_file(const std::string& path, Header* out);
// "atmosphere/package3" under the SD root (no trailing slash).
[[nodiscard]] std::string path_on(const std::string& sd_root);

// What runs: the console's own report (core/sysinfo.h).
struct Running
{
    bool          version_valid = false;
    std::uint8_t  major = 0, minor = 0, micro = 0;
    bool          git_valid = false;
    std::uint32_t git_revision = 0;   // the low 32 bits of item 65003
};

enum class Restart
{
    Unknown,      // not told: Atmosphère does not run, or the file is not readable
    NotNeeded,    // the SD's package3 is the running one
    Needed,       // the SD's package3 is another build: restart the console
};

// Revisions first (both known and the file's not 0): any difference needs a
// restart. Otherwise the version: a different one needs it, the same one does
// not (two builds of one version cannot be told apart then).
[[nodiscard]] Restart compare(const Header& on_sd, const Running& running);
[[nodiscard]] Running running_from(const SysInfo& info);
// Short stable name for the report and the journal: "unknown", "not needed", "needed".
[[nodiscard]] const char* restart_name(Restart restart);
[[nodiscard]] const char* read_name(Read read);

// The whole question for this console: reads the SD's file now (a package3
// replaced while the app runs is seen at once) and compares. `detail` (may be
// null) gets what the answer rests on, for the report: "package3 1.12.0 rev
// 1a2b3c4d, running 1.12.0 rev 1a2b3c4d", or why it is unknown.
[[nodiscard]] Restart check(const std::string& sd_root, const SysInfo& info, std::string* detail = nullptr);

}   // namespace package3
