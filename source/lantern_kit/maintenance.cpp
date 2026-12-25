// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#if __has_include(<lantern/client.hpp>)   // an app without the SDK compiles this file to nothing

#include "lantern_kit/maintenance.hpp"

#include <algorithm>
#include <atomic>
#include <ctime>
#include <map>
#include <memory>
#include <mutex>
#include <utility>

#include "lantern_kit/session.hpp"
#include "util/klog.hpp"

namespace lantern_kit::maintenance
{
namespace
{
struct Kept
{
    std::unique_ptr<lantern::ServerMaintenance> shared = std::make_unique<lantern::ServerMaintenance>();
    std::optional<Said>                         known;   // the last one said in full
};
std::mutex                              s_lock;
std::map<std::string, Kept>             s_kept;   // by uid: a client may still use one, none is removed
std::function<std::string(const Said&)> s_words;

std::atomic<int64_t (*)()>              s_clock{ nullptr };

Said read(const lantern::Maintenance& m)
{
    return ::maintenance::read(m.active, std::string(m.start), std::string(m.end), std::string(m.text), now());
}

bool library_open(const lantern::Maintenance& m)
{
    return std::ranges::any_of(m.open, [](const auto& family) { return std::string_view(family) == "library"; });
}

// What is known of it now. Under s_lock.
std::optional<Said> now_said(Kept& kept)
{
    const auto told = kept.shared->said();
    if (told && told->active) {
        Said s = read(*told);
        if (s.text.empty() && !s.end && kept.known) {   // told without the token: what was said with it stays
            s.text  = kept.known->text;
            s.start = kept.known->start;
            s.end   = kept.known->end;
        }
        // Not said again since: it does not begin anew each time it is asked about.
        if (kept.known && kept.known->active) s.seen = kept.known->seen;
        kept.known = s;
        return s;
    }
    if (told) kept.known = read(*told);
    else if (kept.known && kept.known->active) kept.known.reset();
    if (!kept.known) return std::nullopt;
    if (!::maintenance::ahead(*kept.known, now()) && !::maintenance::under_way(*kept.known, now())) return std::nullopt;
    return kept.known;
}
}   // namespace

void set_clock(int64_t (*clock)()) { s_clock = clock; }

int64_t now()
{
    int64_t (*const clock)() = s_clock;
    return clock ? clock() : (int64_t)std::time(nullptr);
}

lantern::ServerMaintenance* shared(const std::string& uid)
{
    if (uid.empty()) return nullptr;
    const std::lock_guard hold(s_lock);
    return s_kept[uid].shared.get();
}

void note(const lantern::Client& client)
{
    if (!client.server()) return;
    const std::string     uid(client.server()->uid);
    const auto            told = client.maintenance();
    const std::lock_guard hold(s_lock);
    Kept&                 kept = s_kept[uid];
    std::optional<Said>   next;
    if (told) next = read(*told);
    if (next != kept.known) {
        if (!next) klog::info("lantern", "maintenance: over, or called off");
        else klog::info("lantern", "maintenance: {}, start {}, end {}", next->active ? "under way" : "planned", next->start, next->end);
    } else klog::verbose("lantern", "maintenance: {}", next ? "as before" : "none");
    kept.known = std::move(next);
}

std::optional<Said> said(const std::string& uid)
{
    const std::lock_guard hold(s_lock);
    const auto            it = s_kept.find(uid);
    return it == s_kept.end() ? std::nullopt : now_said(it->second);
}

bool closed(const std::string& uid)
{
    const std::lock_guard hold(s_lock);
    const auto            it = s_kept.find(uid);
    if (it == s_kept.end()) return false;
    const auto s = now_said(it->second);
    if (!s || !::maintenance::under_way(*s, now())) return false;
    const auto told = it->second.shared->said();
    return !told || !told->active || !library_open(*told);
}

std::optional<std::chrono::milliseconds> due(const std::string& uid)
{
    const std::lock_guard hold(s_lock);
    const auto            it = s_kept.find(uid);
    return it == s_kept.end() ? std::nullopt : it->second.shared->handshake_due();
}

void forget(const std::string& uid)
{
    const std::lock_guard hold(s_lock);
    const auto            it = s_kept.find(uid);
    if (it != s_kept.end()) it->second.known.reset();
}

bool in_maintenance(const lantern::Error& e) { return e.code() == lantern::Code::maintenance; }

void set_words(std::function<std::string(const Said&)> words)
{
    const std::lock_guard hold(s_lock);
    s_words = std::move(words);
}

std::string words(const std::string& uid)
{
    const auto s = said(uid);
    if (!s) return "";
    std::function<std::string(const Said&)> say;
    {
        const std::lock_guard hold(s_lock);
        say = s_words;
    }
    return say ? say(*s) : s->text;
}

std::string reason(const lantern::Client& client, const lantern::Error& e)
{
    return in_maintenance(e) && client.server() ? words(std::string(client.server()->uid)) : plain(e);
}

}   // namespace lantern_kit::maintenance

#endif   // the Lantern SDK
