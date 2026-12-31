// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/app_backup.hpp"

#include <algorithm>
#include <map>
#include <mutex>
#include <utility>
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

std::vector<std::string> chosen(const std::vector<Part>& parts, const std::vector<std::string>& left_out)
{
    std::vector<std::string> kept, all;
    for (const Part& p : parts) {
        all.push_back(p.id);
        if (std::ranges::find(left_out, p.id) == left_out.end()) kept.push_back(p.id);
    }
    return kept.empty() ? all : kept;
}

std::string names_of(const std::vector<Part>& parts, const std::vector<std::string>& ids, const std::string& between)
{
    std::string out;
    for (const Part& p : parts) {
        if (std::ranges::find(ids, p.id) == ids.end()) continue;
        if (!out.empty()) out += between;
        out += p.name;
    }
    return out;
}

std::string label_of(std::string name)
{
    if (name.empty()) return name;
    const unsigned char first = name[0];
    if (first >= 'a' && first <= 'z') {
        name[0] = (char)(first - 'a' + 'A');
        return name;
    }
    if (name.size() < 2) return name;
    unsigned char& a = reinterpret_cast<unsigned char&>(name[0]);
    unsigned char& b = reinterpret_cast<unsigned char&>(name[1]);
    if (a == 0xC3 && b >= 0xA0 && b <= 0xBE && b != 0xB7) b -= 0x20;   // à..þ, not ÷
    else if (a == 0xC5 && b == 0x93) b = 0x92;                          // œ
    else if (a == 0xD0 && b >= 0xB0 && b <= 0xBF) b -= 0x20;            // а..п
    else if (a == 0xD1 && b >= 0x80 && b <= 0x8F) a = 0xD0, b += 0x20;  // р..я
    else if (a == 0xD1 && b == 0x91) a = 0xD0, b = 0x81;                // ё
    return name;
}

const char* name(Asks asks)
{
    switch (asks) {
        case Asks::NONE:     return "";
        case Asks::OPTIONAL: return "optional";
        case Asks::PROPOSED: return "proposed";
        case Asks::REQUIRED: return "required";
    }
    return "";
}

std::vector<Held> held(const std::vector<Part>& parts, const std::vector<File>& files, const PartsOf& parts_of)
{
    std::vector<Held> out;
    if (!parts_of) return out;
    for (const Part& part : parts) {
        Held one{ part.id, 0 };
        bool there = false;
        for (const File& file : files) {
            const std::vector<std::string> of = parts_of(file.name);
            if (std::find(of.begin(), of.end(), part.id) == of.end()) continue;
            there = true;
            one.bytes += file.size;
        }
        if (there) out.push_back(std::move(one));
    }
    return out;
}

std::set<std::string> wanted(const std::vector<File>& files, const PartsOf& parts_of, const std::vector<std::string>& left_out)
{
    std::set<std::string> out;
    for (const File& file : files) {
        const std::vector<std::string> of = parts_of ? parts_of(file.name) : std::vector<std::string>{};
        const bool left = !of.empty() && std::all_of(of.begin(), of.end(), [&](const std::string& id) {
            return std::find(left_out.begin(), left_out.end(), id) != left_out.end();
        });
        if (!left) out.insert(file.name);
    }
    return out;
}

Asks asks_of(const std::string& text)
{
    for (const Asks a : { Asks::OPTIONAL, Asks::PROPOSED, Asks::REQUIRED })
        if (text == name(a)) return a;
    return Asks::NONE;
}

Question question_of(Asks asks, Asks answered, bool tell, bool can_say)
{
    if (asks == Asks::NONE) return Question::NONE;
    if (!can_say) return asks == Asks::REQUIRED ? Question::REFUSED : Question::NONE;
    // Never answered: nothing is told, and only a server that requires it stops the backup.
    if (answered == Asks::NONE) return asks == Asks::REQUIRED ? Question::ASK : Question::NONE;
    if (answered < asks) return Question::ASK;
    return asks == Asks::REQUIRED && !tell ? Question::REFUSED : Question::NONE;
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
        case Sent::NOT_MADE:    return "a part not read";
        case Sent::PARTS_ASK:   return "waiting for an answer on what it holds";
        case Sent::PARTS_REQUIRED: return "what it holds is required";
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

void Meter::read(Progress* progress, uint64_t offset, uint64_t size, uint64_t total)
{
    const uint64_t end = offset + size;
    progress->total = total;
    progress->done  = digested_ ? end : 0;
    progress->step  = !digested_ ? Step::ENCRYPT : end >= total ? Step::CONFIRM : Step::SEND;
    if (end >= total) digested_ = true;
}

namespace
{
std::mutex                      s_lock;
std::map<std::string, Progress> s_underway;
}   // namespace

std::optional<Underway> Underway::begin(const std::string& key)
{
    const std::lock_guard hold(s_lock);
    if (key.empty() || !s_underway.try_emplace(key).second) return std::nullopt;
    return Underway(key);
}

Underway::Underway(Underway&& other) noexcept : key_(std::exchange(other.key_, {})) {}

Underway::~Underway()
{
    if (key_.empty()) return;
    const std::lock_guard hold(s_lock);
    s_underway.erase(key_);
}

void Underway::content(std::vector<Item> items)
{
    const std::lock_guard hold(s_lock);
    s_underway[key_].items = std::move(items);
}

void Underway::set(const Progress& progress)
{
    const std::lock_guard hold(s_lock);
    Progress& p = s_underway[key_];
    p.step  = progress.step;
    p.done  = progress.done;
    p.total = progress.total;
    p.handed = progress.handed;
}

std::optional<Progress> underway(const std::string& key)
{
    const std::lock_guard hold(s_lock);
    const auto it = s_underway.find(key);
    if (it == s_underway.end()) return std::nullopt;
    return it->second;
}

}   // namespace app_backup
