// backup_pack — one file that holds many: a zip archive whose first entry,
// manifest.json, names every other one with its size and SHA-256. Each JSON
// entry is deflated on its own (the rules: docs/formats.md). Read back
// whole or not at all: a file cut short, changed or missing an entry is
// Damaged, one of a newer schema Newer, and neither gives anything. What the
// entries are is the caller's (util/full_backup). Plain C++ (zlib): nothing
// here touches the SD card, host-tested (tests/backup_pack).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <cstddef>
#include <cstdint>
#include <ctime>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace backup_pack
{

// "schema" of manifest.json (docs/contributing/formats.md).
constexpr int SCHEMA = 1;
// The whole file, and what its entries hold once unpacked.
constexpr size_t MAX_BYTES = 64u * 1024 * 1024;
constexpr size_t MAX_FILES = 4096;

struct Pack
{
    std::string app;       // who made it, "PlayGuard"
    std::string version;   // the app's
    std::string created;   // local time, "2026-12-22 18:30"
    // The app's own keys of the manifest (text values only).
    std::map<std::string, std::string> about;
    // Name -> content. A name is made of letters, digits and " -_./", with no
    // empty part, "." or ".." (safe_name).
    std::map<std::string, std::string> files;
};

enum class Status
{
    Ok,
    TooBig,
    NotABackup,   // no zip, or one without a manifest of this kind
    OtherApp,     // a pack of another app
    Newer,        // of a newer schema
    Damaged,      // an entry is missing, cut or not the one that was written
};

// The name can be an entry's: it never leads out of the folder it is put in.
bool safe_name(const std::string& name);

// The archive, dated `now` (local time). "" when a name is not safe, or when
// there are too many entries or too much in them.
std::string write(const std::tm& now, const Pack& pack);

// The archive read back; `out` is only filled on Ok. `app`: whose it must be.
Status read(const std::string& bytes, const std::string& app, Pack* out);

// An archive read where it is kept, to take some of its files without the rest
// (a backup on a server). `size` of its bytes from `offset` into `out`, exactly;
// false when they cannot be had, which the readers below answer with Damaged:
// the caller knows why its fetch failed.
using Fetch = std::function<bool(uint64_t offset, size_t size, std::string* out)>;

// A file the manifest names, and where the archive keeps it.
struct Listed
{
    std::string name;
    uint64_t    size = 0;   // unpacked
    std::string sha256;
    uint64_t    from = 0, to = 0;   // its record in the archive
    uint32_t    packed = 0, method = 0, crc = 0;
};
struct Index
{
    Pack                head;   // app, version, created and about; no file
    std::vector<Listed> files;
};

// The end of the archive and its manifest, nothing else. `total`: its size.
// Whose it is stays to the caller of the pack made from it.
Status open_index(uint64_t total, const Fetch& fetch, Index* out);

// `head` and the files of `names`, each checked against the manifest; records
// that follow one another are asked for at once. `out` is only filled on Ok.
Status read_files(const Index& index, const Fetch& fetch, const std::set<std::string>& names, Pack* out);

}   // namespace backup_pack
