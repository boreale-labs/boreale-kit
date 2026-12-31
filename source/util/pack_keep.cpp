// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/pack_keep.hpp"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <sys/stat.h>

#include "util/paths.hpp"
#include "util/shared_json.hpp"

namespace pack_keep
{

namespace
{
constexpr const char* DIR  = "/config/aio-switch-updater";
constexpr const char* FILE_PATH = "/config/aio-switch-updater/preserve.txt";
// Where the installers that read the file are put (AIO-Switch-Updater's own
// folder or the root of /switch, OQB-updater's NRO_PATH).
const char* const TOOL_NRO[] = { "/switch/aio-switch-updater/aio-switch-updater.nro", "/switch/aio-switch-updater.nro",
                                 "/switch/OQB-updater.nro" };
// The note of what the apps added (shared_json).
constexpr const char* NOTE   = "pack-keep";
constexpr int         SCHEMA = 1;
// A list of paths: one larger than this is not read, and never written over.
constexpr off_t MAX_SIZE = 256 * 1024;

std::string on_sd(const std::string& sd_path)
{
    std::string root = paths::sd_root();
    if (!root.empty() && root.back() == '/') root.pop_back();
    return root + sd_path;
}

bool is_dir(const std::string& path)
{
    struct stat st;
    return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

struct Line
{
    std::string text;   // without its end, a "\r" before it included
    std::string end;    // "\n", "\r\n" or "" (the last line of a file that does not end with one)
};

std::vector<Line> lines_of(const std::string& text)
{
    std::vector<Line> out;
    size_t at = 0;
    while (at < text.size()) {
        const size_t nl = text.find('\n', at);
        Line l;
        if (nl == std::string::npos) {
            l.text = text.substr(at);
            at     = text.size();
        } else {
            l.text = text.substr(at, nl - at);
            l.end  = "\n";
            at     = nl + 1;
        }
        // As the readers do: the "\r" of a line that has an end, and that of a last line too.
        if (!l.text.empty() && l.text.back() == '\r') {
            l.text.pop_back();
            l.end = "\r" + l.end;
        }
        out.push_back(std::move(l));
    }
    return out;
}

// `folder` is `path` or holds it (both canonical).
bool holds(const std::string& folder, const std::string& path)
{
    if (folder.empty() || folder.size() > path.size()) return false;
    if (path.compare(0, folder.size(), folder) != 0) return false;
    return folder.size() == path.size() || path[folder.size()] == '/';
}

bool covered_by(const std::vector<Line>& lines, const std::string& path)
{
    const std::string wanted = canonical(path);
    return std::any_of(lines.begin(), lines.end(), [&wanted](const Line& l) { return holds(canonical(l.text), wanted); });
}
}   // namespace

std::string sd_path()
{
    return FILE_PATH;
}

bool tool_found()
{
    if (is_dir(on_sd(DIR))) return true;
    for (const char* p : TOOL_NRO)
        if (paths::file_exists(on_sd(p))) return true;
    return false;
}

std::vector<std::string> own_paths()
{
    // Both shared by the apps: each app's own folder is inside. The lines an
    // earlier build added for its own folders are dropped by sync().
    return { "/config/boreale", "/switch/boreale" };
}

std::string canonical(const std::string& line)
{
    std::string out;
    out.reserve(line.size());
    for (char c : line) {
        if (c == '\\') c = '/';
        if (c == '/' && !out.empty() && out.back() == '/') continue;
        out.push_back((char)std::tolower((unsigned char)c));
    }
    while (out.size() > 1 && out.back() == '/') out.pop_back();
    return out;
}

bool covered(const std::string& existing, const std::string& path)
{
    return covered_by(lines_of(existing), path);
}

Edit edit(const std::string& existing, const std::vector<std::string>& add, const std::vector<std::string>& drop)
{
    Edit e;
    std::vector<Line> lines = lines_of(existing);
    // The file's own line ends, for the lines put at its end.
    const bool crlf = std::any_of(lines.begin(), lines.end(), [](const Line& l) { return l.end == "\r\n"; });
    const std::string end = crlf ? "\r\n" : "\n";

    std::erase_if(lines, [&](const Line& l) {
        if (std::find(drop.begin(), drop.end(), l.text) == drop.end()) return false;
        e.removed.push_back(l.text);
        return true;
    });
    for (const std::string& path : add) {
        // An empty line would be read as a path that matches everything.
        if (path.empty() || path.front() != '/' || path.find_first_of("\r\n") != std::string::npos) continue;
        if (covered_by(lines, path)) continue;
        if (!lines.empty() && lines.back().end.empty()) lines.back().end = end;
        lines.push_back({ path, end });
        e.added.push_back(path);
    }
    for (const Line& l : lines) e.text += l.text + l.end;
    e.changed = e.text != existing;
    return e;
}

namespace
{
// The apps that asked for `line`, in the note.
std::vector<std::string> owners(const nlohmann::json& note, const std::string& line)
{
    std::vector<std::string> out;
    const nlohmann::json* all = json_util::object_at(note, "lines");
    const nlohmann::json* of  = all ? json_util::array_at(*all, line.c_str()) : nullptr;
    if (!of) return out;
    for (const nlohmann::json& app : *of)
        if (app.is_string()) out.push_back(app.get<std::string>());
    return out;
}

void set_owners(nlohmann::json& note, const std::string& line, const std::vector<std::string>& apps)
{
    if (!json_util::object_at(note, "lines")) note["lines"] = nlohmann::json::object();
    if (apps.empty())
        note["lines"].erase(line);
    else
        note["lines"][line] = apps;
}

std::vector<std::string> noted_lines(const nlohmann::json& note)
{
    std::vector<std::string> out;
    if (const nlohmann::json* all = json_util::object_at(note, "lines"))
        for (const auto& [line, apps] : all->items()) out.push_back(line);
    return out;
}

Done failed(std::string* error, const std::string& why)
{
    if (error) *error = why;
    return { Done::Outcome::Failed, 0, 0 };
}
}   // namespace

Done sync(bool on, const std::string& app_id, const std::vector<std::string>& paths, std::string* error)
{
    const std::string note_path = shared_json::path(NOTE);
    shared_json::File note      = shared_json::read(note_path, SCHEMA);
    // A newer version's note: what is whose is not known, nothing is touched.
    if (note.newer) return {};
    const nlohmann::json before = note.root;
    const bool there = tool_found();

    const std::string path = on_sd(FILE_PATH);
    std::string existing;
    if (there) {
        // A write of the app's stopped before its last step: the ".tmp" is the
        // whole file, and the installer does not look for it.
        struct stat st;
        if (stat(path.c_str(), &st) != 0 && stat((path + ".tmp").c_str(), &st) == 0) std::rename((path + ".tmp").c_str(), path.c_str());
        if (stat(path.c_str(), &st) == 0) {
            // Never written over without having been read whole.
            if (!S_ISREG(st.st_mode) || st.st_size > MAX_SIZE) return failed(error, "preserve.txt is not a list this app can read");
            if (!paths::read_file(path, existing)) return failed(error, std::string("preserve.txt cannot be read: ") + std::strerror(errno));
        }
    }

    const std::vector<std::string> wanted = on && there ? paths : std::vector<std::string>{};
    std::vector<std::string> add, drop;
    // What this app no longer asks for: let go, and taken out with its last owner.
    for (const std::string& line : noted_lines(note.root)) {
        std::vector<std::string> apps = owners(note.root, line);
        if (std::find(apps.begin(), apps.end(), app_id) == apps.end()) continue;
        if (std::find(wanted.begin(), wanted.end(), line) != wanted.end()) continue;
        std::erase(apps, app_id);
        set_owners(note.root, line, apps);
        if (apps.empty()) drop.push_back(line);
    }
    for (const std::string& line : wanted) {
        std::vector<std::string> apps = owners(note.root, line);
        if (!apps.empty()) {
            // The apps' own line: one more asks for it; put back when it went.
            if (std::find(apps.begin(), apps.end(), app_id) == apps.end()) apps.push_back(app_id);
            set_owners(note.root, line, apps);
            add.push_back(line);
        } else if (!covered(existing, line)) {
            set_owners(note.root, line, { app_id });
            add.push_back(line);
        }
        // Else a line of the user's keeps it already: theirs, not noted.
    }

    Done done;
    if (there) {
        const Edit e = edit(existing, add, drop);
        if (e.changed) {
            std::string why;
            if (e.text.empty()) {
                // No line left: an empty list is no list.
                if (std::remove(path.c_str()) != 0) return failed(error, std::string("preserve.txt cannot be removed: ") + std::strerror(errno));
            } else if (!paths::atomic_write(path, e.text, &why)) {
                return failed(error, why);
            }
            done.outcome = Done::Outcome::Written;
            done.added   = e.added.size();
            done.removed = e.removed.size();
        }
    }
    // The file first: a note that says less than the file leaves a line in
    // place, never takes one of the user's out.
    if (note.root != before || note.damaged) {
        std::string why;
        const bool empty = noted_lines(note.root).empty();
        if (empty && !note.there && !note.damaged) return done;   // nothing noted, no file to make
        if (!shared_json::write(note_path, note, SCHEMA, &why)) return failed(error, why);
    }
    return done;
}

}   // namespace pack_keep
