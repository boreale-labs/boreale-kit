// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#if __has_include(<lantern/client.hpp>)   // an app without the SDK compiles this file to nothing

#include "lantern_kit/line.hpp"

#include <map>
#include <memory>
#include <mutex>

#include "lantern_kit/session.hpp"
#include "util/klog.hpp"

namespace lantern_kit::line
{
namespace
{
std::mutex                                                  s_lock;
std::map<std::string, std::unique_ptr<lantern::ServerLine>> s_lines;   // by uid: a client may still use one, none is removed

using Said = lantern::Read<lantern::QueuePlace>;

Asked told(const char* what, const Said& said, Place* out)
{
    if (!said) {
        const bool none = said.error().code() == lantern::Code::conflict;
        if (none) klog::info("lantern", "line: {}: none left, or no place", what);
        else klog::warn("lantern", "line: {}: {}", what, plain(said.error()));
        return none ? Asked::NO_PASS : Asked::FAILED;
    }
    const std::optional<lantern::QueuePlace>& at = *said;
    if (!at) {
        klog::debug("lantern", "line: {}: a state this app does not know", what);
        return Asked::FAILED;
    }
    const Place p = read(*at);
    klog::debug("lantern", "line: {}: {}, position {}, {} min, first {}, passes {}", what, std::string(at->state), p.position,
                p.minutes.value_or(0), p.priority, p.passes ? (int)*p.passes : -1);
    if (out) *out = p;
    return Asked::OK;
}
}   // namespace

lantern::ServerLine* shared(const std::string& uid)
{
    if (uid.empty()) return nullptr;
    const std::lock_guard hold(s_lock);
    auto&                 line = s_lines[uid];
    if (!line) line = std::make_unique<lantern::ServerLine>();
    return line.get();
}

Place read(const lantern::QueuePlace& p)
{
    using waiting_line::Stand;
    Place out;
    out.stand    = p.state == lantern::place_waiting ? Stand::WAITING : p.state == lantern::place_turn ? Stand::TURN :
                   p.state == lantern::place_full    ? Stand::FULL    : Stand::FREE;
    out.position = (uint32_t)p.position.value_or(0);
    out.minutes  = waiting_line::minutes_of(p.wait);
    out.priority = p.priority.value_or(false);
    if (p.passes) out.passes = (uint32_t)*p.passes;
    out.retry    = (uint32_t)p.retry.value_or(lantern::queue_retry);
    return out;
}

bool queued(const lantern::Error& e) { return e.code() == lantern::Code::queued; }

std::optional<Place> place(const std::string& uid)
{
    const std::lock_guard hold(s_lock);
    const auto            it = s_lines.find(uid);
    if (it == s_lines.end()) return std::nullopt;
    const auto at = it->second->place();
    return at ? std::optional(read(*at)) : std::nullopt;
}

Asked look(lantern::Client& client, Place* out) { return told("where", client.queue_place(), out); }

Asked use_pass(lantern::Client& client, Place* out)
{
    const Asked how = told("pass", client.use_queue_pass(), out);
    if (how == Asked::OK) klog::info("lantern", "line: a pass was used");
    return how;
}

bool leave(lantern::Client& client)
{
    const auto done = client.leave_queue();
    if (done) klog::info("lantern", "line: the place was given back");
    else klog::info("lantern", "line: the place could not be given back, it ends by itself: {}", plain(done.error()));
    return done.has_value();
}

}   // namespace lantern_kit::line

#endif   // the Lantern SDK
