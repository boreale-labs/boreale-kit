// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/app_backup.hpp"

#include <algorithm>
#include <map>

#include <aurore/cadran/util/safe_text.hpp>

namespace app_backup
{

const char* name(Offer offer)
{
    switch (offer) {
        case Offer::NONE:       return "not offered";
        case Offer::OPEN:       return "open";
        case Offer::CLOSED:     return "closed to new ones";
        case Offer::PAIR_AGAIN: return "right missing, the account has it";
        case Offer::OLD_ACCESS: return "access too old to tell";
    }
    return "?";
}

bool shown(Offer offer) { return offer == Offer::OPEN || offer == Offer::CLOSED || offer == Offer::PAIR_AGAIN; }

const char* name(Key key)
{
    switch (key) {
        case Key::NONE:       return "none";
        case Key::UNCHECKED:  return "not checked";
        case Key::READY:      return "ready";
        case Key::UNREADABLE: return "of another console";
        case Key::NEWER:      return "of a newer app";
    }
    return "?";
}

void sanitize(State* state)
{
    std::vector<Entry>& all = state->entries;
    std::erase_if(all, [](const Entry& e) { return e.id.empty(); });
    for (Entry& e : all) {
        e.device  = safe_text::clean(e.device, 128, false);
        e.created = std::max<int64_t>(e.created, 0);
    }
    // A console's place is its newest backup's; the id settles the ties.
    std::map<std::string, int64_t> newest;
    for (const Entry& e : all) newest[e.device_id] = std::max(newest[e.device_id], e.created);
    std::ranges::stable_sort(all, [&](const Entry& a, const Entry& b) {
        if (a.here != b.here) return a.here;
        if (a.device_id != b.device_id) {
            const int64_t x = newest[a.device_id], y = newest[b.device_id];
            return x != y ? x > y : a.device_id < b.device_id;
        }
        return a.created > b.created;
    });
    if (all.size() > MAX_ENTRIES) {
        all.resize(MAX_ENTRIES);
        state->more = true;
    }
}

First first_step(const State& state)
{
    switch (state.key) {
        case Key::READY:     return First::NOTHING;
        case Key::UNCHECKED: return First::CHECK;
        case Key::NEWER:     return First::STOP;
        case Key::UNREADABLE: return First::PHRASE;
        case Key::NONE: break;
    }
    return state.entries.empty() ? First::NEW_KEY : First::PHRASE;
}

End end_of(const State& state)
{
    if (state.agreed) return End::STOP;
    return state.entries.empty() ? End::NOTHING : End::ERASE;
}

const char* name(Sent sent)
{
    switch (sent) {
        case Sent::OK:          return "ok";
        case Sent::UNREACHABLE: return "no answer";
        case Sent::MAINTENANCE: return "in maintenance";
        case Sent::TOO_LARGE:   return "too large";
        case Sent::FULL:        return "no room left";
        case Sent::CLOSED:      return "closed to new ones";
        case Sent::SIGNED_OUT:  return "signed out";
        case Sent::NOT_ALLOWED: return "not allowed";
        case Sent::TERMS:       return "waiting for agreement";
        case Sent::SUSPENDED:   return "access suspended";
        case Sent::FAILED:      return "failed";
    }
    return "?";
}

const char* name(Opened opened)
{
    switch (opened) {
        case Opened::OK:          return "ok";
        case Opened::UNREACHABLE: return "no answer";
        case Opened::MAINTENANCE: return "in maintenance";
        case Opened::OTHER_KEY:   return "another key's";
        case Opened::DAMAGED:     return "does not open";
        case Opened::GONE:        return "erased meanwhile";
        case Opened::SIGNED_OUT:  return "signed out";
        case Opened::TERMS:       return "waiting for agreement";
        case Opened::SUSPENDED:   return "access suspended";
        case Opened::FAILED:      return "failed";
    }
    return "?";
}

bool due(int64_t last, const std::string& last_print, int64_t now, const std::string& print)
{
    if (last <= 0) return true;
    if (!print.empty() && print == last_print) return false;
    // A clock set back does not hold it for ever.
    return now >= last + 24 * 3600 || now < last;
}

}   // namespace app_backup
