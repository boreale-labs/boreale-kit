// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/sysmodule.hpp"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <map>
#include <mutex>
#include <sys/stat.h>
#include <unistd.h>
#include <utility>

#include "app_id.h"
#include "util/date.hpp"
#include "util/klog.hpp"
#include "util/paths.hpp"
#include "util/sha256.hpp"
#include "util/title_id.hpp"
#include "util/update.hpp"

namespace sysmodule
{

namespace
{
std::string join(const std::string& root, const std::string& rel)
{
    if (root.empty() || root.back() == '/') return root + rel;
    return root + "/" + rel;
}

// The "protocol=" line's number, 0 without a plain one.
int protocol_of(const std::string& text);

bool is_dir(const std::string& path)
{
    struct stat st;
    return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

std::string sha256_of(const std::string& bytes)
{
    Sha256 h;
    h.update(bytes);
    return h.hex();
}

// "key=value" lines.
std::string value_of(const std::string& text, const std::string& key)
{
    size_t at = 0;
    while (at < text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.compare(0, key.size() + 1, key + "=") == 0) return line.substr(key.size() + 1);
        at = end + 1;
    }
    return "";
}

int protocol_of(const std::string& text)
{
    const std::string v = value_of(text, "protocol");
    if (v.empty() || v.size() > 6 || v.find_first_not_of("0123456789") != std::string::npos) return 0;
    return std::stoi(v);
}

// The version.txt beside a module, "" when there is none or when it is about
// another file than the one of this SHA-256 (put there by hand since, or by an
// app that knows nothing of this file).
std::string note_about(const std::string& path, const std::string& sha256)
{
    std::string text;
    return paths::read_file(path, text) && value_of(text, "sha256") == sha256 ? text : "";
}

// `from` in the place of `to` (the SD card's file system renames over nothing).
bool move_over(const std::string& from, const std::string& to)
{
    std::remove(to.c_str());
    return std::rename(from.c_str(), to.c_str()) == 0;
}

// `what`, with errno's text when it is set.
std::unexpected<std::string> fail(const std::string& what)
{
    return std::unexpected(what + (errno ? std::string(": ") + std::strerror(errno) : std::string()));
}

bool remove_tree(const std::string& path)
{
    if (!is_dir(path)) return std::remove(path.c_str()) == 0 || errno == ENOENT;
    DIR* d = opendir(path.c_str());
    if (!d) return false;
    bool ok = true;
    while (dirent* e = readdir(d)) {
        if (!std::strcmp(e->d_name, ".") || !std::strcmp(e->d_name, "..")) continue;
        ok = remove_tree(path + "/" + e->d_name) && ok;
    }
    closedir(d);
    return rmdir(path.c_str()) == 0 && ok;
}
}   // namespace

std::string dir(const std::string& sd_root, const Module& m)
{
    return join(sd_root, "atmosphere/contents/" + title_id::text(m.tid));
}

Bundle bundled(const std::string& bundle_dir, const Module& m)
{
    Bundle b;
    b.nsp = join(bundle_dir, std::string(m.name) + "/exefs.nsp");
    std::string text;
    if (!paths::file_exists(b.nsp) || !paths::read_file(join(bundle_dir, std::string(m.name) + "/version.txt"), text)) return b;
    b.version = value_of(text, "version");
    b.commit = value_of(text, "commit");
    b.sha256 = value_of(text, "sha256");
    b.source = value_of(text, "source");
    b.channel = value_of(text, "channel");
    b.date = value_of(text, "date");
    b.protocol = protocol_of(text);
    b.takes_over = value_of(text, "takes_over");
    if (b.source.empty()) b.source = APP_ID;
    if (b.channel.empty()) b.channel = CHANNEL_RELEASE;
    b.present = b.sha256.size() == 64;
    return b;
}

namespace
{
// What file_sha256() read, by path, with the size and date it had then. Read
// from the UI thread and from the background ones, hence the lock, which is
// never held while a file is read.
struct Seen
{
    off_t size = -1;
    time_t mtime = 0;
    std::string sha256;
};
std::mutex                  s_seen_lock;
std::map<std::string, Seen> s_seen;
unsigned                    s_forgotten = 0;   // how many times forget_files() ran
}   // namespace

bool file_sha256(const std::string& file, std::string* out)
{
    struct stat st;
    const bool  there = stat(file.c_str(), &st) == 0;
    unsigned    forgotten = 0;
    {
        const std::lock_guard<std::mutex> hold(s_seen_lock);
        const auto                        it = s_seen.find(file);
        if (there && it != s_seen.end() && it->second.size == st.st_size && it->second.mtime == st.st_mtime) {
            *out = it->second.sha256;
            return true;
        }
        if (it != s_seen.end()) s_seen.erase(it);
        forgotten = s_forgotten;
    }
    std::string bytes;
    if (!there || !paths::read_file(file, bytes)) return false;
    *out = sha256_of(bytes);
    // A file changed while it was read here: what was read is not kept.
    const std::lock_guard<std::mutex> hold(s_seen_lock);
    if (forgotten == s_forgotten) s_seen[file] = { st.st_size, st.st_mtime, *out };
    return true;
}

void forget_files()
{
    const std::lock_guard<std::mutex> hold(s_seen_lock);
    s_seen.clear();
    s_forgotten++;
}

State state(const std::string& sd_root, const Module& m)
{
    State s;
    const std::string d = dir(sd_root, m);
    s.installed = file_sha256(d + "/exefs.nsp", &s.sha256);
    s.at_boot = paths::file_exists(d + "/flags/boot2.flag");
    s.backup = paths::file_exists(d + "/exefs.nsp.bak");
    if (s.installed) read_note(d + "/version.txt", &s);
    return s;
}

void read_note(const std::string& path, State* s)
{
    const std::string note = note_about(path, s->sha256);
    s->version = value_of(note, "version");
    s->source = value_of(note, "source");
    s->channel = value_of(note, "channel");
    s->commit = value_of(note, "commit");
    s->date = value_of(note, "date");
    s->left = value_of(note, "left");
    s->protocol = protocol_of(note);
    s->takes_over = value_of(note, "takes_over");
}

Bundle previous(const std::string& sd_root, const Module& m)
{
    Bundle b;
    const std::string d = dir(sd_root, m);
    b.nsp = d + "/exefs.nsp.previous";
    b.present = file_sha256(b.nsp, &b.sha256);
    if (!b.present) return b;
    b.back = true;
    const std::string note = note_about(d + "/version.txt.previous", b.sha256);
    b.version = value_of(note, "version");
    b.commit = value_of(note, "commit");
    b.source = value_of(note, "source");
    b.channel = value_of(note, "channel");
    b.date = value_of(note, "date");
    b.protocol = protocol_of(note);
    b.takes_over = value_of(note, "takes_over");
    return b;
}

bool is_release(const std::string& channel)
{
    return channel.empty() || channel == CHANNEL_RELEASE;
}

namespace
{
// Whether `b` was built from a later commit than `s`, as far as both say when.
bool later(const State& s, const Bundle& b)
{
    // iso_seconds() ignores what follows the seconds: another zone is not compared.
    const auto utc = [](const std::string& date, int64_t* out) { return date.size() == 20 && date.back() == 'Z' && date::iso_seconds(date, out); };
    int64_t there = 0, here = 0;
    return utc(s.date, &there) && utc(b.date, &here) && here > there;
}

// The same commit, one of the two possibly cut short.
bool same_commit(const std::string& a, const std::string& b)
{
    const size_t n = std::min(a.size(), b.size());
    return n >= 7 && a.compare(0, n, b, 0, n) == 0;
}
}   // namespace

Offer offer(const State& s, const Bundle& b)
{
    if (!b.present) return Offer::None;
    if (!s.installed) return Offer::Install;
    if (s.sha256 == b.sha256) return Offer::None;
    const bool main_there = s.channel == CHANNEL_MAIN, main_here = b.channel == CHANNEL_MAIN;
    if (!is_release(s.channel) && !main_there) return Offer::None;
    if (s.source.empty()) return main_there ? Offer::None : Offer::Update;
    const bool own = !b.takes_over.empty();
    if (s.source != b.source)
        return !main_there && (b.source == AGENT_SOURCE || (own && s.source == b.takes_over)) ? Offer::Update : Offer::None;
    const int newer = update::compare_versions(b.version, s.version);
    if (newer != 0) return newer > 0 ? Offer::Update : Offer::None;
    if (main_there) return main_here && later(s, b) ? Offer::Update : Offer::None;
    if (main_here) return same_commit(s.commit, b.commit) ? Offer::None : Offer::Update;
    return b.source == AGENT_SOURCE || own ? Offer::None : Offer::Update;
}

bool unasked(const State& s, const Bundle& b)
{
    return offer(s, b) != Offer::None && (s.left.empty() || s.left != b.sha256);
}

std::string version_txt(const Bundle& b)
{
    std::string text = "version=" + b.version + "\ncommit=" + b.commit + "\nsha256=" + b.sha256 + "\n";
    if (!b.source.empty()) text += "source=" + b.source + "\n";
    if (!b.channel.empty()) text += "channel=" + b.channel + "\n";
    if (!b.date.empty()) text += "date=" + b.date + "\n";
    if (!b.left.empty()) text += "left=" + b.left + "\n";
    if (b.protocol > 0) text += "protocol=" + std::to_string(b.protocol) + "\n";
    if (!b.takes_over.empty()) text += "takes_over=" + b.takes_over + "\n";
    return text;
}

std::string toolbox_json(const Module& m)
{
    // Read by the sysmodule managers (Hekate Toolbox, ovl-sysmodules):
    // the recovery module only acts at boot, so starting it now is pointless.
    return std::string("{\n  \"name\": \"") + m.title + "\",\n  \"tid\": \"" + title_id::text(m.tid) +
           "\",\n  \"requires_reboot\": " + (m.resident ? "false" : "true") + "\n}\n";
}

std::expected<Installed, std::string> install(const std::string& sd_root, const Module& m, const Bundle& b, bool keep_backup)
{
    forget_files();
    errno = 0;
    if (!b.present) return fail("this build carries no copy of the module");
    std::string bytes;
    if (!paths::read_file(b.nsp, bytes)) return fail("cannot read the bundled module");
    if (sha256_of(bytes) != b.sha256) {
        errno = 0;
        return fail("the bundled module is damaged");
    }
    const std::string d = dir(sd_root, m), target = d + "/exefs.nsp", fresh = target + ".new", old = target + ".bak";
    if (!paths::ensure_dir(d + "/flags")) return fail("cannot create " + d);
    if (std::string werr; !paths::atomic_write(fresh, bytes, &werr)) return std::unexpected(werr);
    std::string check;
    if (!paths::read_file(fresh, check) || sha256_of(check) != b.sha256) {
        std::remove(fresh.c_str());
        errno = 0;
        return fail("the copy on the SD card does not match");
    }
    const bool first = !paths::file_exists(target);
    const std::string note = d + "/version.txt", old_note = note + ".bak";
    // Going back on purpose: the build left is not proposed again unasked.
    Bundle about = b;
    about.left.clear();
    if (std::string leaving; b.back && !first && file_sha256(target, &leaving) && leaving != b.sha256) about.left = leaving;
    if (!first) {
        // What the installed one is goes with it (without: it is only not known any more).
        std::string text;
        std::remove(old_note.c_str());
        if (paths::read_file(note, text) && !paths::atomic_write(old_note, text))
            klog::warn("sysmodule", "{}: {} not written, the previous version will have no number", m.name, old_note);
        std::remove(old.c_str());   // an older backup: this one is newer
        if (std::rename(target.c_str(), old.c_str()) != 0) {
            std::remove(fresh.c_str());
            return fail("cannot move the installed module aside");
        }
    }
    if (std::rename(fresh.c_str(), target.c_str()) != 0) {
        const int err = errno;
        if (!first) std::rename(old.c_str(), target.c_str());
        errno = err;
        return fail("cannot put the module in place");
    }
    if (!keep_backup) confirm(sd_root, m);
    // The module is in place: what the sysmodule managers and the next update
    // read about it follows, its failure said (`warning`), not undoing the install.
    std::string listed_why, noted_why;
    const bool listed = paths::atomic_write(d + "/toolbox.json", toolbox_json(m), &listed_why);
    const bool noted = paths::atomic_write(note, version_txt(about), &noted_why);
    Installed done;
    if (!noted) done.warning = "version.txt not written: " + noted_why;
    else if (!listed) done.warning = "toolbox.json not written: " + listed_why;
    if (first)
        if (auto on = set_at_boot(sd_root, m, true); !on) return std::unexpected(on.error());
    return done;
}

void confirm(const std::string& sd_root, const Module& m)
{
    forget_files();
    const std::string d = dir(sd_root, m), target = d + "/exefs.nsp", old = target + ".bak", old_note = d + "/version.txt.bak";
    std::string now, before;
    if (!file_sha256(old, &before)) return;
    if (file_sha256(target, &now) && now == before)
        klog::debug("sysmodule", "{}: the same build again, the previous version kept stays", m.name);
    else if (move_over(old, target + ".previous")) {
        if (!move_over(old_note, d + "/version.txt.previous"))
            klog::debug("sysmodule", "{}: the previous version kept has no version.txt", m.name);
        klog::debug("sysmodule", "{}: previous version kept ({})", m.name, before.substr(0, 12));
    } else
        klog::warn("sysmodule", "{}: the previous version could not be kept: {}", m.name, std::strerror(errno));
    std::remove(old.c_str());
    std::remove(old_note.c_str());
    forget_files();
}

Applied rollback(const std::string& sd_root, const Module& m)
{
    forget_files();
    errno = 0;
    const std::string d = dir(sd_root, m), target = d + "/exefs.nsp", old = target + ".bak";
    if (!paths::file_exists(old)) return fail("no previous module to put back");
    const std::string failed = target + ".failed";
    std::string bad, back;   // the SHA-256 of the build that did not work, and of the one put back
    file_sha256(target, &bad);
    std::remove(failed.c_str());
    std::rename(target.c_str(), failed.c_str());
    if (std::rename(old.c_str(), target.c_str()) != 0) {
        const int err = errno;
        std::rename(failed.c_str(), target.c_str());
        errno = err;
        return fail("cannot put the previous module back");
    }
    std::remove(failed.c_str());
    // What it is comes back with it (not known when its version.txt was not kept).
    if (!move_over(d + "/version.txt.bak", d + "/version.txt"))
        klog::debug("sysmodule", "{}: put back without its version.txt", m.name);
    forget_files();
    if (!bad.empty() && file_sha256(target, &back) && bad != back) {
        // What it says of itself is kept as it is (an unknown version stays unknown).
        const std::string note = d + "/version.txt";
        Bundle            about;
        about.sha256 = back;
        const std::string text = note_about(note, back);
        about.version = value_of(text, "version");
        about.commit = value_of(text, "commit");
        about.source = value_of(text, "source");
        about.channel = value_of(text, "channel");
        about.date = value_of(text, "date");
        about.protocol = protocol_of(text);
        about.takes_over = value_of(text, "takes_over");
        about.left = bad;
        if (std::string why; !paths::atomic_write(note, version_txt(about), &why))
            klog::warn("sysmodule", "{}: the build that did not work is not noted, it will be proposed again: {}", m.name, why);
        else
            klog::debug("sysmodule", "{}: {} did not work, not proposed again unasked", m.name, bad.substr(0, 12));
    }
    return {};
}

Applied set_at_boot(const std::string& sd_root, const Module& m, bool on)
{
    errno = 0;
    const std::string flag = dir(sd_root, m) + "/flags/boot2.flag";
    if (!on) {
        if (std::remove(flag.c_str()) != 0 && errno != ENOENT) return fail("cannot remove " + flag);
        return {};
    }
    if (std::string werr; !paths::atomic_write(flag, "", &werr)) return std::unexpected(werr);
    return {};
}

Applied uninstall(const std::string& sd_root, const Module& m)
{
    forget_files();
    errno = 0;
    const std::string d = dir(sd_root, m);
    if (!is_dir(d)) return {};
    if (!remove_tree(d)) return fail("cannot remove " + d);
    return {};
}

Step first_step(bool running)
{
    return running ? Step::Shutdown : Step::Swap;
}

Step next_step(Step done, bool ok, bool was_running)
{
    switch (done) {
        case Step::Shutdown: return Step::Stop;   // stopped anyway: the broker's last will says "offline"
        case Step::Stop: return ok ? Step::Swap : Step::Failed;
        // install() leaves the previous one in place when it fails.
        case Step::Swap: return ok ? Step::Start : was_running ? Step::Restart : Step::Failed;
        case Step::Start: return ok ? Step::Check : Step::StopNew;
        case Step::Check: return ok ? Step::Confirm : Step::StopNew;
        case Step::StopNew: return Step::Restore;
        case Step::Restore: return !ok ? Step::Failed : was_running ? Step::Restart : Step::RolledBack;
        case Step::Restart: return ok ? Step::RolledBack : Step::Failed;
        case Step::Confirm: return Step::Done;
        case Step::Done:
        case Step::RolledBack:
        case Step::Failed: return done;
    }
    return Step::Failed;
}

const char* step_name(Step s)
{
    static const char* const NAMES[] = { "shutdown", "stop",    "swap", "start",       "check", "stop_new",
                                         "restore",  "restart", "confirm", "done", "rolled_back", "failed" };
    return NAMES[std::to_underlying(s)];
}

bool step_final(Step s)
{
    return s == Step::Done || s == Step::RolledBack || s == Step::Failed;
}

}   // namespace sysmodule
