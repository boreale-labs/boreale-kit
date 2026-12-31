// zip_write — a zip archive, every file stored (util/table_export: an XLSX) or
// each JSON file deflated on its own (util/backup_pack), so that one entry is
// opened without the others. The reading side is util/zip_read. Plain C++
// (zlib).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <ctime>
#include <string>
#include <utility>
#include <vector>

namespace zip_write
{

// The archive of `files` (name, content), in that order, each dated `now`
// (local time, as zip keeps it).
std::string stored(const std::tm& now, const std::vector<std::pair<std::string, std::string>>& files);

// The same, a file whose name ends in ".json" deflated when that makes it
// smaller; the others, pictures among them, are stored.
std::string json_deflated(const std::tm& now, const std::vector<std::pair<std::string, std::string>>& files);

}   // namespace zip_write
