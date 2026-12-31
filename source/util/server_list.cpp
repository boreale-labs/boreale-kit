// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/server_list.hpp"

namespace server_list
{

const char* name(State state)
{
    switch (state) {
        case State::NOT_SIGNED_IN: return "not signed in";
        case State::CHECKING:      return "checking";
        case State::ONLINE:        return "online";
        case State::UNREACHABLE:   return "unreachable";
        case State::MAINTENANCE:   return "maintenance";
        case State::SIGNED_OUT:    return "signed out";
        case State::WAITING:       return "waiting for agreement";
        case State::AWAY:          return "not used";
        case State::SUSPENDED:     return "access suspended";
        case State::FAILED:        return "failed";
        case State::CLEAR:         return "not encrypted, not accepted";
    }
    return "?";
}

State state_of(bool signed_in, const Seen& seen, bool in_maintenance, bool clear)
{
    if (!signed_in) return State::NOT_SIGNED_IN;
    if (clear) return State::CLEAR;
    switch (seen.reach) {
        case Reach::ASKING:      return State::CHECKING;
        case Reach::AWAY:        return State::AWAY;
        case Reach::SILENT:      return State::UNREACHABLE;
        case Reach::MAINTENANCE: return State::MAINTENANCE;
        case Reach::SIGNED_OUT:  return State::SIGNED_OUT;
        case Reach::FAILED:      return State::FAILED;
        case Reach::SUSPENDED:   return State::SUSPENDED;
        case Reach::ONLINE:      break;
    }
    if (in_maintenance) return State::MAINTENANCE;
    return seen.owes ? State::WAITING : State::ONLINE;
}

const char* text_key(State state)
{
    switch (state) {
        case State::NOT_SIGNED_IN: return "servers/state_not_signed_in";
        case State::CHECKING:      return "servers/state_checking";
        case State::ONLINE:        return "servers/state_online";
        case State::UNREACHABLE:   return "servers/state_unreachable";
        case State::MAINTENANCE:   return "servers/state_maintenance";
        case State::SIGNED_OUT:    return "servers/state_signed_out";
        case State::WAITING:       return "servers/state_waiting";
        case State::AWAY:          return "servers/state_away";
        case State::SUSPENDED:     return "servers/state_suspended";
        case State::FAILED:        return "servers/state_failed";
        case State::CLEAR:         return "servers/state_clear";
    }
    return "servers/state_failed";
}

const char* color_key(State state)
{
    switch (state) {
        case State::ONLINE:     return "cadran/teal";
        case State::WAITING:
        case State::SIGNED_OUT:
        case State::SUSPENDED:
        case State::UNREACHABLE:
        case State::FAILED:
        case State::CLEAR:      return "cadran/amber";
        default:                return "cadran/text2";
    }
}

const char* icon(State state)
{
    switch (state) {
        case State::NOT_SIGNED_IN: return "key";
        case State::CHECKING:      return "refresh";
        case State::ONLINE:        return "server";
        case State::UNREACHABLE:   return "alert";
        case State::MAINTENANCE:   return "tools";
        case State::SIGNED_OUT:    return "key";
        case State::WAITING:       return "shield";
        case State::AWAY:          return "pause";
        case State::SUSPENDED:     return "pause";
        case State::FAILED:        return "alert";
        case State::CLEAR:         return "shield";
    }
    return "server";
}

bool wants_action(State state)
{
    return state == State::WAITING || state == State::SIGNED_OUT || state == State::CLEAR;
}

bool stale(const Seen& seen, int64_t age)
{
    switch (seen.reach) {
        case Reach::ASKING:      return false;
        case Reach::SILENT:
        case Reach::MAINTENANCE:
        case Reach::SUSPENDED:
        case Reach::FAILED:      return age >= RETRY_SECONDS;
        case Reach::ONLINE:      return age >= (seen.held ? RETRY_SECONDS : KEEP_SECONDS);
        // Only the person changes these: the screen asks again after what they did.
        case Reach::SIGNED_OUT:
        case Reach::AWAY:        return age >= KEEP_SECONDS;
    }
    return true;
}

std::string host_of(const std::string& url)
{
    const size_t slashes = url.find("//");
    if (slashes == std::string::npos) return url;
    const size_t from = slashes + 2;
    const size_t end = url.find_first_of("/?#", from);
    return url.substr(from, end == std::string::npos ? std::string::npos : end - from);
}

std::string name_of(const std::string& name, const std::string& lan_url, const std::string& wan_url)
{
    if (!name.empty()) return name;
    return host_of(lan_url.empty() ? wan_url : lan_url);
}

std::string addresses(const std::string& lan_url, const std::string& wan_url)
{
    const std::string lan = lan_url.empty() ? "" : host_of(lan_url);
    const std::string wan = wan_url.empty() ? "" : host_of(wan_url);
    if (lan.empty() || lan == wan) return wan.empty() ? lan : wan;
    return wan.empty() ? lan : lan + " · " + wan;
}

}   // namespace server_list
