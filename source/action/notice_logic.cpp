// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "action/notice_logic.hpp"

#include <algorithm>
#include <format>
#include <initializer_list>
#include <string_view>

#include "util/date.hpp"

namespace notice_logic
{

namespace
{
constexpr int ACK_DAYS = 30;

// FNV-1a over the parts, one after the other: a short print of a text, not a secret.
uint32_t hash_of(std::initializer_list<std::string_view> parts)
{
    uint32_t h = 2166136261u;
    for (std::string_view part : parts)
        for (unsigned char c : part) h = (h ^ c) * 16777619u;
    return h;
}

// The key PlayShelf's development builds wrote (notices_read.txt, before the
// apps shared this code): a line break between the title and the detail.
// Read once: set() replaces it by read_key(). To remove once PlayShelf has
// had a release with this code.
std::string playshelf_read_key(const std::string& id, const std::string& title, const std::string& detail)
{
    return std::format("{}:{:08x}", id, hash_of({ title, "\n", detail }));
}

// What is remembered of information read.
std::string key_of(const std::string& id, const std::string& title, const std::string& detail, const std::string& print)
{
    return print.empty() ? read_key(id, title, detail) : print_key(id, print);
}

// The id of a read key: all but its hash (an id may hold a ':').
std::string_view id_of(std::string_view key)
{
    const size_t colon = key.rfind(':');
    return colon == std::string_view::npos ? std::string_view{} : key.substr(0, colon);
}

bool forget_read(std::vector<std::string>& read, const std::string& id)
{
    return std::erase_if(read, [&id](const std::string& k) { return id_of(k) == id; }) > 0;
}

void keep_newest(std::vector<std::string>& keys, size_t max)
{
    if (keys.size() > max) keys.erase(keys.begin(), keys.end() - (std::ptrdiff_t)max);
}

// One key per entry: an older text of it goes.
void remember_read(std::vector<std::string>& read, const std::string& id, std::string key)
{
    forget_read(read, id);
    read.push_back(std::move(key));
    keep_newest(read, MAX_READ);
}
}   // namespace

// ---------------------------------------------------------------- the table

const Rule* Rules::find(const std::string& id) const
{
    for (const Rule& r : this->rows) {
        const std::string_view key = r.id;
        const bool prefix = key.ends_with('_') || key.ends_with('.');
        if (prefix ? id.starts_with(key) : id == key) return &r;
    }
    return nullptr;
}

int Rules::rank_of(const std::string& id) const
{
    const Rule* r = this->find(id);
    return r ? (int)(r - this->rows.data()) : (int)this->rows.size();
}

Group Rules::group_of(const std::string& id) const
{
    const Rule* r = this->find(id);
    return r ? r->group : Group::Main;
}

std::string Rules::tab_of(const std::string& id) const
{
    const Rule* r = this->find(id);
    return r ? r->tab : this->other_tab;
}

std::string Rules::kind_of(const std::string& id) const
{
    const Rule* r = this->find(id);
    return r ? r->kind : "";
}

bool Rules::ignorable(const std::string& id) const
{
    const Rule* r = this->find(id);
    return r && r->ignorable;
}

// -------------------------------------------------------------- the entries

Store::Slot* Store::find(const std::string& id)
{
    for (Slot& s : this->slots)
        if (s.item.id == id) return &s;
    return nullptr;
}

const Store::Slot* Store::find(const std::string& id) const
{
    for (const Slot& s : this->slots)
        if (s.item.id == id) return &s;
    return nullptr;
}

// Ignored or counted, as the keys say today. True when it moved.
bool Store::recheck(const Saved& saved, Slot& slot) const
{
    bool now = false;
    if (slot.item.level == Level::Action && this->table.ignorable(slot.item.id) &&
        !ack_day(saved.acked, slot.item.id, slot.print).empty())
        now = ack_holds(saved.acked, slot.item.id, slot.print, saved.remind ? saved.today() : "", saved.remind);
    const bool moved = now != slot.acked;
    slot.acked = now;
    return moved;
}

Change Store::set(Saved& saved, const std::string& id, Level level, const std::string& title, const std::string& detail,
                  const std::string& print)
{
    Change     change;
    Slot*      s = this->find(id);
    const bool was_away = !s || s->dismissed;
    bool       moved = false;
    if (!s) {
        this->slots.push_back({});
        s = &this->slots.back();
        s->item.id    = id;
        s->item.group = this->table.group_of(id);
        s->item.rank  = this->table.rank_of(id);
        s->item.order = this->next_order++;
        moved = true;
    } else {
        moved = s->item.level != level || s->item.title != title || s->item.detail != detail;
    }
    if (moved) {
        s->item.level  = level;
        s->item.title  = title;
        s->item.detail = detail;
        s->dismissed   = false;   // something new to say
    }
    if (level == Level::Info && s->print != print) {
        s->dismissed = false;
        moved        = true;
    }
    s->print = print;

    if (level == Level::Info && !s->dismissed) {
        const std::string key = key_of(id, title, detail, print), by_text = read_key(id, title, detail);
        s->dismissed = std::ranges::contains(saved.read, key);
        if (!s->dismissed && (std::ranges::contains(saved.read, by_text) ||
                              std::ranges::contains(saved.read, playshelf_read_key(id, title, detail)))) {
            remember_read(saved.read, id, key);
            s->dismissed = change.saved = true;
        }
        moved |= s->dismissed;
    }
    moved |= this->recheck(saved, *s);
    change.shown = moved && !(was_away && s->dismissed);
    return change;
}

Change Store::clear(const std::string& id)
{
    const auto it = std::ranges::find_if(this->slots, [&id](const Slot& s) { return s.item.id == id; });
    if (it == this->slots.end()) return {};
    const bool away = it->dismissed;
    this->slots.erase(it);
    return { .shown = !away };
}

Change Store::resolved(Saved& saved, const std::string& id)
{
    const Slot* s = this->find(id);
    bool        forgot = ack_forget(saved.acked, id);
    if (s && s->item.level == Level::Info) forgot |= forget_read(saved.read, id);
    Change change = this->clear(id);
    change.saved = forgot;
    return change;
}

Change Store::dismiss(Saved& saved, const std::string& id)
{
    Slot* s = this->find(id);
    if (!s || s->dismissed || s->item.level != Level::Info) return {};
    s->dismissed = true;
    remember_read(saved.read, id, key_of(id, s->item.title, s->item.detail, s->print));
    return { .shown = true, .saved = true };
}

Change Store::ack(Saved& saved, const std::string& id)
{
    Slot* s = this->find(id);
    if (!s || s->acked || s->item.level != Level::Action || !this->table.ignorable(id)) return {};
    s->acked = true;
    ack_forget(saved.acked, id);
    saved.acked.push_back(ack_key(id, s->print, saved.today()));
    keep_newest(saved.acked, MAX_ACKED);
    return { .shown = true, .saved = true };
}

Change Store::unack(Saved& saved, const std::string& id)
{
    Slot* s = this->find(id);
    if (!s || !s->acked) return {};
    s->acked = false;
    return { .shown = true, .saved = ack_forget(saved.acked, id) };
}

Change Store::recheck(Saved& saved)
{
    Change change;
    for (Slot& s : this->slots) change.shown |= this->recheck(saved, s);
    return change;
}

bool Store::has(const std::string& id) const
{
    const Slot* s = this->find(id);
    return s && s->shown();
}

bool Store::acked(const std::string& id) const
{
    const Slot* s = this->find(id);
    return s && s->acked;
}

std::string Store::print_of(const std::string& id) const
{
    const Slot* s = this->find(id);
    return s ? s->print : "";
}

std::vector<Item> Store::visible() const
{
    return this->sorted(false);
}

std::vector<Item> Store::ignored() const
{
    return this->sorted(true);
}

std::vector<Item> Store::sorted(bool acked) const
{
    std::vector<Item> out;
    for (const Slot& s : this->slots)
        if (!s.dismissed && s.acked == acked) out.push_back(s.item);
    std::ranges::stable_sort(out, [](const Item& a, const Item& b) {
        if (a.group != b.group) return a.group == Group::Main;
        if (a.level != b.level) return a.level == Level::Action;
        if (a.rank != b.rank) return a.rank < b.rank;
        return a.order < b.order;
    });
    return out;
}

int Store::count(Group group, Level level) const
{
    return (int)std::ranges::count_if(
        this->slots, [group, level](const Slot& s) { return s.shown() && s.item.group == group && s.item.level == level; });
}

int Store::unread_count() const { return (int)std::ranges::count_if(this->slots, &Slot::shown); }
int Store::todo_count() const { return (int)std::ranges::count_if(this->slots, &Slot::todo); }
int Store::action_count() const { return this->count(Group::Main, Level::Action); }
int Store::info_count() const { return this->count(Group::Main, Level::Info); }
int Store::console_count() const { return this->count(Group::Console, Level::Action); }

int Store::tab_count(const std::string& tab) const
{
    return (int)std::ranges::count_if(this->slots,
                                      [this, &tab](const Slot& s) { return s.todo() && this->table.tab_of(s.item.id) == tab; });
}

int Store::count_of(const std::vector<std::string>& ids) const
{
    return (int)std::ranges::count_if(this->slots,
                                      [&ids](const Slot& s) { return s.todo() && std::ranges::contains(ids, s.item.id); });
}

std::string Store::first_of(const std::vector<std::string>& ids) const
{
    for (const Item& item : this->sorted(false))
        if (item.level == Level::Action && std::ranges::contains(ids, item.id)) return item.id;
    return "";
}

// ----------------------------------------------------------------- the keys

void tidy(std::vector<std::string>& read, std::vector<std::string>& acked)
{
    const auto bad = [](const std::string& k) { return k.empty() || k.size() > MAX_KEY; };
    std::erase_if(read, bad);
    std::erase_if(acked, bad);
    keep_newest(read, MAX_READ);
    keep_newest(acked, MAX_ACKED);
}

std::string read_key(const std::string& id, const std::string& title, const std::string& detail)
{
    return std::format("{}:{:08x}", id, hash_of({ title, detail }));
}

std::string print_key(const std::string& id, const std::string& print)
{
    return std::format("{}:{:08x}", id, hash_of({ "print\n", print }));
}

std::string ack_key(const std::string& id, const std::string& print, const std::string& day)
{
    return id + ":" + print + ":" + day;
}

std::string ack_day(const std::vector<std::string>& keys, const std::string& id, const std::string& print)
{
    const std::string head = id + ":" + print + ":";
    for (const std::string& k : keys)
        if (k.size() == head.size() + 10 && k.starts_with(head)) {
            const std::string day = k.substr(head.size());
            if (!date::add_days(day, 0).empty()) return day;
        }
    return "";
}

std::string ack_until(const std::vector<std::string>& keys, const std::string& id, const std::string& print, bool remind)
{
    const std::string day = ack_day(keys, id, print);
    return remind && !day.empty() ? date::add_days(day, ACK_DAYS) : "";
}

bool ack_holds(const std::vector<std::string>& keys, const std::string& id, const std::string& print,
               const std::string& today, bool remind)
{
    if (ack_day(keys, id, print).empty()) return false;
    return !remind || today < ack_until(keys, id, print, true);
}

bool ack_forget(std::vector<std::string>& keys, const std::string& id)
{
    return std::erase_if(keys, [head = id + ":"](const std::string& k) { return k.starts_with(head); }) > 0;
}

// --------------------------------------------------------- the toasts gone by

void remember_toast(std::vector<Past>& recent, const std::string& text, int64_t when)
{
    if (text.empty()) return;
    std::erase_if(recent, [&text](const Past& p) { return p.text == text; });
    recent.insert(recent.begin(), Past{ text, when });
    if (recent.size() > MAX_RECENT) recent.resize(MAX_RECENT);
}

}   // namespace notice_logic
