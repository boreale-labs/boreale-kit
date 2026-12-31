// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/app_nro.hpp"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include "app_id.h"
#include "util/klog.hpp"
#include "util/paths.hpp"
#include "util/update.hpp"

namespace app_nro
{
namespace
{
constexpr const char* AUTHOR = "JigSawFr";

std::string lower(std::string s)
{
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

std::string on_sd(const std::string& root, const std::string& path)
{
    return !root.empty() && root.back() == '/' ? root.substr(0, root.size() - 1) + path : root + path;
}

bool exists(const std::string& path)
{
    struct stat st;
    return stat(path.c_str(), &st) == 0;
}

bool read_at(FILE* f, long at, void* out, size_t size)
{
    return std::fseek(f, at, SEEK_SET) == 0 && std::fread(out, 1, size, f) == size;
}

uint32_t word(const unsigned char* p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

void say(Report& r, char level, std::string line) { r.lines.emplace_back(level, std::move(line)); }

bool ours(const std::optional<Info>& i) { return i && i->name == APP_NAME && i->author == AUTHOR; }

// An app of ours at `path`, of a later version than `version`.
bool newer(const std::string& path, const std::string& version)
{
    const std::optional<Info> i = info(path);
    return ours(i) && update::compare_versions(i->version, version) > 0;
}

// Whether both files are there and hold the same bytes.
bool same(const std::string& a, const std::string& b)
{
    FILE* fa = std::fopen(a.c_str(), "rb");
    FILE* fb = std::fopen(b.c_str(), "rb");
    bool  ok = fa && fb;
    std::vector<char> one(64 * 1024), two(64 * 1024);
    while (ok) {
        const size_t n = std::fread(one.data(), 1, one.size(), fa);
        ok = std::fread(two.data(), 1, two.size(), fb) == n && !std::ferror(fa) && !std::ferror(fb) &&
             std::memcmp(one.data(), two.data(), n) == 0;
        if (n < one.size()) break;
    }
    if (fa) std::fclose(fa);
    if (fb) std::fclose(fb);
    return ok;
}

// `from` written to `to`, on the card before this returns.
bool copy(const std::string& from, const std::string& to)
{
    FILE* in = std::fopen(from.c_str(), "rb");
    // Created 0644 (as paths::atomic_write), not fopen's 0666.
    const int fd  = in ? ::open(to.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644) : -1;
    FILE*     out = fd >= 0 ? ::fdopen(fd, "wb") : nullptr;
    if (fd >= 0 && !out) ::close(fd);
    bool  ok  = out != nullptr;
    std::vector<char> buf(64 * 1024);
    for (size_t n; ok && (n = std::fread(buf.data(), 1, buf.size(), in)) > 0;) ok = std::fwrite(buf.data(), 1, n, out) == n;
    ok = ok && !std::ferror(in) && std::fflush(out) == 0 && fsync(fileno(out)) == 0;
    if (in) std::fclose(in);
    if (out && std::fclose(out) != 0) ok = false;
    return ok;
}

// The build kept to go back to (util/rollback) follows the .nro.
void take_previous(const std::string& from, const std::string& to, Report& r)
{
    const std::string a = from + ".previous", b = to + ".previous";
    if (!paths::file_exists(a) || exists(b)) return;
    if (std::rename(a.c_str(), b.c_str()) == 0)
        say(r, 'D', "the previous build moved with it");
    else
        say(r, 'W', std::string("the previous build could not be moved (") + std::strerror(errno) + ")");
}

void drop(const std::string& file, const std::string& name, Report& r)
{
    if (!exists(file)) return;
    if (std::remove(file.c_str()) == 0) {
        r.removed++;
        say(r, 'D', name + ": removed");
    } else {
        r.failed = true;
        say(r, 'W', name + ": could not be removed (" + std::strerror(errno) + ")");
    }
}

// The folder an earlier .nro had to itself, once it holds nothing but the
// licence our zip put there.
void drop_folder(const std::string& folder, const std::string& name, Report& r)
{
    if (!exists(folder)) return;
    std::vector<std::string> files = paths::list_files(folder, "");   // "." and ".." with them
    std::erase_if(files, [](const std::string& f) { return f == "." || f == ".."; });
    if (files.size() == 1 && lower(files[0]) == "license.txt") drop(folder + "/" + files[0], name + "/" + files[0], r);
    if (rmdir(folder.c_str()) == 0)
        say(r, 'I', name + ": removed, nothing left in it");
    else
        say(r, 'D', name + ": stays, it holds other files");
}
}   // namespace

std::optional<Info> info(const std::string& path)
{
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return std::nullopt;
    // The NRO header ("NRO0" at 0x10, the program's size at 0x18), then the
    // assets ("ASET"; the NACP's place at 0x18 of them, its size at 0x20). A
    // NACP starts with 16 languages of a name (0x200) and an author (0x100);
    // its version is at 0x3060.
    unsigned char      header[0x20], assets[0x28];
    std::vector<char>  nacp(0x3070);
    bool               ok = read_at(f, 0, header, sizeof(header)) && std::memcmp(header + 0x10, "NRO0", 4) == 0;
    const uint32_t     program = ok ? word(header + 0x18) : 0;
    ok = ok && program < 0x10000000 && read_at(f, (long)program, assets, sizeof(assets)) && std::memcmp(assets, "ASET", 4) == 0;
    const uint32_t at = ok ? word(assets + 0x18) : 0, size = ok ? word(assets + 0x20) : 0;
    ok = ok && at < 0x10000000 && size >= nacp.size() && read_at(f, (long)(program + at), nacp.data(), nacp.size());
    std::fclose(f);
    if (!ok) return std::nullopt;
    Info i;
    i.version.assign(&nacp[0x3060], strnlen(&nacp[0x3060], 0x10));
    // The first language with a name; a build fills them all.
    for (size_t lang = 0; lang < 0x3000; lang += 0x300) {
        if (!nacp[lang]) continue;
        i.name.assign(&nacp[lang], strnlen(&nacp[lang], 0x200));
        i.author.assign(&nacp[lang + 0x200], strnlen(&nacp[lang + 0x200], 0x100));
        break;
    }
    return i;
}

Report take(const std::string& sd_root, const std::string& self, const std::string& version)
{
    Report r;
    const std::vector<std::string> before = earlier_places(APP_ID);
    if (std::none_of(before.begin(), before.end(), [&](const std::string& p) { return lower(p) == lower(self); })) {
        say(r, 'V', "nothing to move: not run from an earlier place");
        return r;
    }
    const std::string place = place_of(APP_ID);
    const std::string from = on_sd(sd_root, self), to = on_sd(sd_root, place), part = to + ".part";
    if (!paths::file_exists(from)) return r;
    // A cut between the two renames of the last try.
    paths::recover_replace(to, "");
    if (newer(to, version)) {
        say(r, 'I', place + " is newer than this build: starting that one");
        r.launch = place;
        return r;
    }
    if (!same(from, to)) {
        std::string why;
        const size_t slash = to.find_last_of('/');
        if (!paths::ensure_dir(to.substr(0, slash)))
            why = std::strerror(errno);
        else if (!copy(from, part))
            why = std::string("not copied: ") + std::strerror(errno);
        else if (!same(from, part))
            why = "the copy does not read back";
        else if (!paths::replace_file(to, part, "", &why))
            why = why.empty() ? "not put in place" : why;
        else
            why.clear();
        if (!why.empty()) {
            std::remove(part.c_str());
            r.failed = true;
            say(r, 'W', self + " stays where it is (" + why + "), tried again at the next start");
            return r;
        }
    }
    take_previous(from, to, r);
    r.launch = place;
    say(r, 'I', self + " copied to " + place);
    return r;
}

Report remove_earlier(const std::string& sd_root, const std::string& self, const std::string& version)
{
    Report r;
    const std::string place = place_of(APP_ID);
    if (lower(self) != lower(place)) {
        say(r, 'V', "nothing to remove: not run from " + place);
        return r;
    }
    const std::string to = on_sd(sd_root, place);
    if (!paths::file_exists(to)) return r;   // never without the new one
    drop(to + ".part", place + ".part", r);
    const std::vector<std::string> before = earlier_places(APP_ID);
    for (size_t n = 0; n < before.size(); n++) {
        const std::string& name = before[n];
        const std::string  file = on_sd(sd_root, name);
        if (paths::file_exists(file)) {
            if (!ours(info(file))) {
                say(r, 'D', name + ": not ours, left as it is");
                continue;
            }
            if (newer(file, version)) {
                say(r, 'W', name + " is newer than this build: kept, starting it replaces this one");
                continue;
            }
        }
        take_previous(file, to, r);
        // What an update or a cut left, then the file itself.
        for (const char* suffix : { ".previous", ".old", ".new", ".new.part", "" }) drop(file + suffix, name + suffix, r);
        if (n == 0) drop_folder(file.substr(0, file.find_last_of('/')), name.substr(0, name.find_last_of('/')), r);
    }
    if (r.removed) say(r, 'I', "the earlier copy removed, " + std::to_string(r.removed) + " files");
    return r;
}

void log(const Report& report)
{
    for (const auto& [level, line] : report.lines) {
        switch (level) {
        case 'E': klog::error("app-nro", "{}", line); break;
        case 'W': klog::warn("app-nro", "{}", line); break;
        case 'I': klog::info("app-nro", "{}", line); break;
        case 'D': klog::debug("app-nro", "{}", line); break;
        default: klog::verbose("app-nro", "{}", line); break;
        }
    }
}

}   // namespace app_nro
