// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/app_rename.hpp"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <set>
#include <sys/stat.h>
#include <unistd.h>

#include <aurore/extern/nlohmann/json.hpp>

#include "app_id.h"
#include "util/json_util.hpp"
#include "util/klog.hpp"
#include "util/paths.hpp"
#include "util/secret_box.hpp"

namespace app_rename
{
namespace
{
bool is_dir(const std::string& path)
{
    struct stat st;
    return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

bool exists(const std::string& path)
{
    struct stat st;
    return stat(path.c_str(), &st) == 0;
}

// The SD card does not tell upper from lower case.
std::string lower(std::string s)
{
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

std::vector<std::string> entries(const std::string& dir)
{
    std::vector<std::string> names;
    DIR* d = opendir(dir.c_str());
    if (!d) return names;
    while (const dirent* e = readdir(d)) {
        const std::string n = e->d_name;
        if (n != "." && n != "..") names.push_back(n);
    }
    closedir(d);
    std::sort(names.begin(), names.end());
    return names;
}

std::string parent_of(const std::string& name)
{
    const size_t slash = name.find_last_of('/');
    return slash == std::string::npos ? std::string() : name.substr(0, slash);
}

class Carrier
{
  public:
    Carrier(const std::vector<Item>& items, const std::string& from, const std::string& to, Report& report)
        : r_(report), from_(from), to_(to)
    {
        // Named twice, by the kit and by the app: the later one, the app's.
        for (const Item& item : items) {
            const auto same = std::ranges::find(items_, item.name, &Item::name);
            if (same == items_.end()) items_.push_back(item);
            else *same = item;
        }
    }

    void run()
    {
        if (from_.empty() || lower(from_) == lower(to_)) return;
        if (!is_dir(from_)) {
            say('V', "no folder of the earlier name");
            return;
        }
        const std::vector<const Item*> found = look();
        if (found.empty()) {
            say('D', from_ + " holds nothing of ours, left as it is");
            remove_empty();
            return;
        }
        if (!make_folders(found)) {
            r_.state = State::Waiting;
            paths::set_data_dir(from_);
            return;
        }
        r_.state = State::Done;
        for (const Item* item : found) {
            const size_t failed = r_.failed.size();
            if (item->kind == Kind::File)
                move_file(item->name);
            else
                move_folder(item->name);
            if (item->needed && r_.failed.size() > failed) {
                r_.state = State::Stopped;
                say('E', item->name + " is needed and could not be moved: stopping before anything is written in its place");
                return;
            }
        }
        remove_empty();
    }

    void reseal(const std::vector<std::string>& sealed)
    {
        for (const std::string& name : sealed) {
            const std::string file = to_ + "/" + name;
            if (!paths::exists_or_pending(file)) continue;
            std::string text;
            if (!paths::read_file(file, text)) {
                r_.failed.push_back(name);
                say('W', name + ": cannot be read, its secrets not looked at");
                continue;
            }
            const secret_box::Resealed s = secret_box::reseal(text);
            if (s.no_key) {
                r_.failed.push_back(name);
                say('W', name + ": the console's key cannot be had, its secrets left as they are");
                continue;
            }
            r_.unreadable += s.unreadable;
            say('V', name + ": " + std::to_string(s.current) + " secrets under this name, " + std::to_string(s.done) +
                         " under the earlier one, " + std::to_string(s.unreadable) + " unreadable");
            if (s.unreadable)
                say('W', name + ": " + std::to_string(s.unreadable) + " secrets this console cannot open, left as they are");
            if (!s.done) continue;
            std::string why;
            if (!paths::atomic_write(file, s.text, &why)) {
                r_.failed.push_back(name);
                say('W', name + ": secrets not sealed again (" + why + "), they still open; tried again at the next start");
                continue;
            }
            r_.resealed += s.done;
            say('I', name + ": " + std::to_string(s.done) + " secrets sealed again under the new name");
        }
    }

  private:
    void say(char level, const std::string& line) { r_.lines.emplace_back(level, line); }

    void fail(const std::string& name, int err)
    {
        r_.failed.push_back(name);
        say('W', name + ": could not be moved (" + std::strerror(err) + ")");
    }

    // The items of the plan that are in the earlier folder, and ours. One
    // listing first: on the SD card, a look for each name costs about a
    // millisecond, at every start while another program keeps the folder.
    std::vector<const Item*> look()
    {
        std::set<std::string> there;
        for (const std::string& n : entries(from_)) there.insert(lower(n));
        std::vector<const Item*> found;
        for (const Item& item : items_) {
            const std::string top = lower(item.name.substr(0, item.name.find('/')));
            if (!there.contains(top) && !there.contains(top + ".tmp")) continue;
            std::string at = from_ + "/" + item.name;
            if (item.kind == Kind::Folder) {
                if (!is_dir(at)) continue;
            } else if (!paths::file_exists(at)) {
                // paths::atomic_write stopped before its last rename: the
                // ".tmp" is the file, when nothing else has its name.
                if (exists(at) || !paths::file_exists(at + ".tmp")) continue;
                at += ".tmp";
            }
            if (item.ours && !item.ours(at)) {
                r_.foreign.push_back(item.name);
                say('W', item.name + ": not ours by its content, or damaged: left in " + from_);
                continue;
            }
            found.push_back(&item);
        }
        return found;
    }

    // Every folder the moves need, before the first of them: a card with no
    // room is known while everything is still in one place. False when it is
    // and nothing of the app's is in the new folder yet.
    bool make_folders(const std::vector<const Item*>& found)
    {
        std::string missing;
        if (!paths::ensure_dir(to_)) missing = to_;
        for (const Item* item : found) {
            const std::string parent = parent_of(item->name);
            if (missing.empty() && !parent.empty() && !paths::ensure_dir(to_ + "/" + parent)) missing = to_ + "/" + parent;
        }
        if (missing.empty()) return true;
        const std::string why = std::strerror(errno);
        for (const Item* item : found) remove_parents(to_, item->name);
        rmdir(to_.c_str());
        // Something in there: the app has lived in it already, or was cut
        // while moving. What has no folder is left for a later start.
        if (exists(to_)) {
            say('W', missing + " cannot be made (" + why + ")");
            return true;
        }
        say('W', missing + " cannot be made (" + why + "): " + from_ + " is used for this run");
        return false;
    }

    bool rename(const std::string& name, const std::string& source, const std::string& target)
    {
        if (std::rename(source.c_str(), target.c_str()) != 0) {
            fail(name, errno);
            return false;
        }
        r_.moved++;
        say('D', name + ": moved");
        return true;
    }

    void keep(const std::string& name)
    {
        r_.kept.push_back(name);
        say('W', name + ": already in " + to_ + ", the earlier one left in " + from_);
    }

    void move_file(const std::string& name)
    {
        const std::string source = from_ + "/" + name, target = to_ + "/" + name;
        if (paths::exists_or_pending(target)) return keep(name);
        if (!paths::file_exists(source)) {
            rename(name, source + ".tmp", target);
            return;
        }
        // What an atomic_write or a put_aside left beside it goes first, the
        // file last: it is by the file that they are known as ours. A
        // ".tmp" is older than the file it is beside, a ".part" never whole.
        std::remove((source + ".tmp").c_str());
        std::remove((source + ".part").c_str());
        for (const char* suffix : { ".bad", ".bad.1" })
            if (exists(source + suffix) && !exists(target + suffix)) std::rename((source + suffix).c_str(), (target + suffix).c_str());
        rename(name, source, target);
    }

    void move_folder(const std::string& name)
    {
        const std::string source = from_ + "/" + name, target = to_ + "/" + name;
        if (!exists(target)) {
            rename(name, source, target);
            return;
        }
        if (!is_dir(target)) return keep(name);
        for (const std::string& n : entries(source)) {
            if (is_dir(source + "/" + n))
                move_folder(name + "/" + n);
            else if (const std::string base = file_of(source, n); !base.empty())
                move_file(name + "/" + base);
        }
        rmdir(source.c_str());
    }

  public:
    // The file the entry `n` of `folder` stands for: itself, or the one a ".tmp"
    // alone is the whole new copy of. "" for what goes with a file that is there
    // (move_file takes or drops it).
    static std::string file_of(const std::string& folder, const std::string& n)
    {
        for (const char* suffix : { ".tmp", ".part", ".bad", ".bad.1" }) {
            if (!n.ends_with(suffix)) continue;
            const std::string base = n.substr(0, n.size() - std::string(suffix).size());
            if (paths::file_exists(folder + "/" + base)) return "";
            if (std::string(suffix) == ".tmp") return base;
        }
        return n;
    }

  private:
    // The folders above an item, the deepest first, those that are empty.
    static void remove_parents(const std::string& root, const std::string& name)
    {
        for (std::string p = parent_of(name); !p.empty(); p = parent_of(p)) rmdir((root + "/" + p).c_str());
    }

    void remove_empty()
    {
        for (const Item& item : items_)
            if (item.name.find('/') != std::string::npos) remove_parents(from_, item.name);
        // rmdir takes an empty folder only: whatever is left keeps it.
        if (rmdir(from_.c_str()) == 0)
            say('I', from_ + " removed, nothing left in it");
        else
            say('I', from_ + " stays: " + std::to_string(entries(from_).size()) + " entries in it are not ours or were left");
    }

    std::vector<Item> items_;
    Report&           r_;
    const std::string from_, to_;
};

const char* name_of(State s)
{
    switch (s) {
    case State::Nothing: return "nothing to take";
    case State::Done: return "done";
    case State::Waiting: return "waiting for room on the card";
    case State::Stopped: return "stopped";
    }
    return "?";
}

bool is_secret_file(const std::string& path)
{
    std::string text;
    if (!paths::read_file(path, text)) return false;
    while (!text.empty() && std::isspace((unsigned char)text.back())) text.pop_back();
    // A token kept as it is, by an app older than util/secret_box.
    return secret_box::is_sealed(text) ||
           (!text.empty() && text.size() <= 255 && text.starts_with("gh") &&
            std::all_of(text.begin(), text.end(), [](char c) { return std::isalnum((unsigned char)c) || c == '_'; }));
}
}   // namespace

Check json_with(std::initializer_list<const char*> keys)
{
    return [keys = std::vector<std::string>(keys.begin(), keys.end())](const std::string& path) {
        std::string    text;
        nlohmann::json j;
        if (!paths::read_file(path, text) || !json_util::parse(text, &j) || !j.is_object()) return false;
        return std::all_of(keys.begin(), keys.end(), [&j](const std::string& k) { return j.contains(k); });
    };
}

Check first_line(const std::string& start)
{
    return [start](const std::string& path) {
        std::string text;
        return paths::read_ends(path, start.size(), 0, text) && text.starts_with(start);
    };
}

std::vector<Item> kit_items()
{
    return {
        // The desktop's stand-in for the console's key: before any secret.
        { "device.key", Kind::File, true,
          [](const std::string& path) {
              struct stat st;
              return stat(path.c_str(), &st) == 0 && st.st_size == 16;
          } },
        { "github_token", Kind::File, true, is_secret_file },
        // The Lantern servers signed in to, their accesses, and the one the
        // app's backups go to (lantern_kit).
        { "servers.json", Kind::File, true, json_with({ "schema" }) },
        { "lantern.json", Kind::File, true, json_with({ "servers" }) },
        { "backups.json", Kind::File, false, json_with({ "schema", "server" }) },
        { "synced.json", Kind::File, false, json_with({ "schema", "servers" }) },
        { "migrations.json", Kind::File, true, json_with({ "level", "version" }) },
        { "previous_build.json", Kind::File, false, json_with({ "label" }) },
        { "boot_check.json", Kind::File, false, json_with({ "label", "starts" }) },
        { "went_back.json", Kind::File, false, json_with({ "label", "starts" }) },
        { "migration_recheck.json", Kind::File, false, json_with({ "label" }) },
        { "festive_greeted", Kind::File },
        { "themes", Kind::Folder },
        { "exports", Kind::Folder },
        { "nand", Kind::Folder },
        { "logs/sessions", Kind::Folder },
        { "logs/crashes", Kind::Folder },
        { "logs/reports", Kind::Folder },
        { "logs/uploads", Kind::Folder },
        { "logs/frame_stats.txt", Kind::File },
        { "cache", Kind::Folder },
        { "components", Kind::Folder },
        { "agent_release", Kind::Folder },
#ifndef __SWITCH__
        { "sd", Kind::Folder },   // the simulated SD card (paths::sd_root)
#endif
    };
}

Report run(const Plan& plan)
{
    Report r;
    // First, whatever happens next: a secret not sealed again still opens.
    secret_box::add_former_id(plan.from);
    // Where the earlier name's folder was: beside the other apps' own, or
    // already in the shared folder.
    std::string from = plan.from.empty() ? std::string() : paths::earlier_data_dir_of(plan.from);
    if (!from.empty() && !is_dir(from)) from = paths::data_dir_of(plan.from);
    Carrier carrier(plan.items, from, paths::data_dir(), r);
    carrier.run();
    if (r.state == State::Nothing || r.state == State::Done) carrier.reseal(plan.sealed);
    const char level = r.state == State::Stopped ? 'E' : !r.failed.empty() || r.state == State::Waiting ? 'W' : r.moved || r.resealed ? 'I' : 'D';
    r.lines.emplace_back(level, "from " + plan.from + ": " + name_of(r.state) + ", " + std::to_string(r.moved) + " moved, " +
                                    std::to_string(r.kept.size()) + " in both, " + std::to_string(r.foreign.size()) + " not ours, " +
                                    std::to_string(r.failed.size()) + " failed, " + std::to_string(r.resealed) + " secrets sealed again");
    return r;
}

namespace
{
// What the app can do without if the card will not move it: read again, or
// only ever added to.
bool throwaway(const std::string& name)
{
    return name == "cache" || name == "logs" || name.ends_with(".log") || name.ends_with(".part");
}

// Both folders there: each entry of the earlier one moves unless the new one
// has it.
void merge(const std::string& from, const std::string& to, Report& r)
{
    std::vector<Item> items;
    for (const std::string& n : entries(from)) {
        if (is_dir(from + "/" + n))
            items.push_back({ n, Kind::Folder, !throwaway(n) });
        else if (const std::string base = Carrier::file_of(from, n); !base.empty())
            items.push_back({ base, Kind::File, !throwaway(base) });
    }
    if (items.empty()) {
        if (rmdir(from.c_str()) == 0) r.lines.emplace_back('I', from + " removed, it was empty");
        return;
    }
    Carrier(items, from, to, r).run();
}
}   // namespace

Report relocate()
{
    Report r;
    const std::string from = paths::earlier_data_dir_of(APP_ID), to = paths::data_dir_of(APP_ID);
    if (!is_dir(from)) {
        r.lines.emplace_back('V', "no folder at " + from);
        return r;
    }
    if (exists(to) && is_dir(to)) {
        r.lines.emplace_back('D', to + " is there already: what it lacks is taken from " + from);
        merge(from, to, r);
    } else {
        // The whole folder in one rename: there or here, never half of it.
        const size_t slash = to.find_last_of('/');
        if (paths::ensure_dir(to.substr(0, slash)) && std::rename(from.c_str(), to.c_str()) == 0) {
            r.state = State::Done;
            r.moved = 1;
            r.lines.emplace_back('D', from + " moved");
        } else {
            const std::string why = std::strerror(errno);
            r.state = State::Waiting;
            paths::set_data_dir(from);
            r.lines.emplace_back('W', from + " cannot be moved (" + why + "): used for this run, tried again at the next start");
        }
    }
    const char level = r.state == State::Stopped ? 'E' : r.state == State::Waiting || !r.failed.empty() ? 'W' : r.moved ? 'I' : 'D';
    r.lines.emplace_back(level, "to " + to + ": " + name_of(r.state) + ", " + std::to_string(r.moved) + " moved, " +
                                    std::to_string(r.kept.size()) + " in both, " + std::to_string(r.failed.size()) + " failed");
    return r;
}

void log(const Report& report)
{
    for (const auto& [level, line] : report.lines) {
        switch (level) {
        case 'E': klog::error("rename", "{}", line); break;
        case 'W': klog::warn("rename", "{}", line); break;
        case 'I': klog::info("rename", "{}", line); break;
        case 'D': klog::debug("rename", "{}", line); break;
        default: klog::verbose("rename", "{}", line); break;
        }
    }
}

}   // namespace app_rename
