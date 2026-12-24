// shared_json — a small JSON file every Boréale app of the console reads and
// writes (sd:/config/boreale/<name>.json, an integer `schema`): one of a newer
// version is read as none and never written over, what this build does not
// know is kept, and a damaged one is put aside at the next write.
// Header-only, plain C++.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <string>

#include <aurore/extern/nlohmann/json.hpp>

#include "util/json_util.hpp"
#include "util/paths.hpp"

namespace shared_json
{

struct File
{
    nlohmann::json root    = nlohmann::json::object();
    bool           there   = false;   // a file this build can read
    bool           newer   = false;   // a newer version's: never written over
    bool           damaged = false;   // there, and not readable
};

inline std::string path(const std::string& name)
{
    std::string root = paths::sd_root();
    if (!root.ends_with('/')) root += '/';
    return root + "config/boreale/" + name + ".json";
}

inline File read(const std::string& path, int schema)
{
    File           f;
    std::string    text;
    nlohmann::json root;
    if (!paths::read_file(path, text)) {
        f.damaged = paths::exists_or_pending(path);
        return f;
    }
    if (!json_util::parse(text, &root) || !root.is_object()) {
        f.damaged = true;
        return f;
    }
    if (json_util::newer_schema(root, schema)) {
        f.newer = true;
        return f;
    }
    f.root  = std::move(root);
    f.there = true;
    return f;
}

// `f` as read above, its root changed. False, with why, when it is a newer
// version's or the SD card refuses it.
inline bool write(const std::string& path, File f, int schema, std::string* why)
{
    if (f.newer) {
        *why = "written by a newer version of a Boréale app";
        return false;
    }
    if (f.damaged) paths::put_aside(path);
    f.root["schema"] = schema;
    why->clear();
    if (paths::ensure_dir(path.substr(0, path.rfind('/'))) &&
        paths::atomic_write(path, f.root.dump(2, ' ', false, nlohmann::json::error_handler_t::replace) + "\n", why))
        return true;
    if (why->empty()) *why = "the SD card cannot be written";
    return false;
}

}   // namespace shared_json
