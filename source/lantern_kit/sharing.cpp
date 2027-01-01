// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#if __has_include(<lantern/client.hpp>)   // an app without the SDK compiles this file to nothing

#include "lantern_kit/sharing.hpp"

#include <algorithm>
#include <mutex>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "util/json_util.hpp"
#include "lantern_kit/maintenance.hpp"
#include "lantern_kit/telemetry_words.hpp"
#include "util/klog.hpp"
#include "util/paths.hpp"
#include "util/sha256.hpp"

namespace lantern_kit
{
namespace
{
using json = nlohmann::json;
using server_space::Got;
using sharing::Item;
using sharing::Items;
using sharing::Offer;

constexpr int64_t     DAY = 24 * 3600;
constexpr const char* ALL = "*";
constexpr const char* SEEN = "seen";

// One at a time: a document never leaves while a choice is being changed.
std::mutex calls;
// And the files, also read and written by what does not wait for a call.
std::mutex files;

// ------------------------------------------------------------- the downloads
using Download = lantern::MeasuredDownload;
constexpr size_t MOST_DOWNLOADS = 500;   // the last ones: far more than four weeks of long ones
constexpr std::pair<lantern::TransferLink, const char*> LINK_WORDS[] = {
    { lantern::TransferLink::wifi, "wifi" },
    { lantern::TransferLink::wired, "wired" },
};
constexpr std::pair<lantern::TransferStorage, const char*> STORAGE_WORDS[] = {
    { lantern::TransferStorage::internal, "internal" },
    { lantern::TransferStorage::card, "card" },
};

template <typename T, size_t N>
std::string word_of(const std::pair<T, const char*> (&words)[N], T value)
{
    for (const auto& [v, word] : words)
        if (v == value) return word;
    return "";
}
template <typename T, size_t N>
T value_of(const std::pair<T, const char*> (&words)[N], const std::string& word)
{
    for (const auto& [v, w] : words)
        if (word == w) return v;
    return T::unknown;
}

json download_json(const Download& d)
{
    json spent = json::object();
    for (const lantern::SlowCause cause : lantern::slow_causes)
        if (const auto ms = d.spent[(size_t)cause].count(); ms > 0) spent[std::string(lantern::slow_cause_word(cause))] = ms;
    json out = { { "week", std::string(lantern::iso_week(d.week)) }, { "bytes", d.bytes }, { "ms", d.lasted.count() }, { "spent", std::move(spent) } };
    if (const std::string link = word_of(LINK_WORDS, d.link); !link.empty()) out["link"] = link;
    if (d.bars) out["bars"] = *d.bars;
    if (const std::string storage = word_of(STORAGE_WORDS, d.storage); !storage.empty()) out["storage"] = storage;
    return out;
}

// Nothing for one that is damaged, or too short to be sent.
std::optional<Download> download_in(const json& j)
{
    if (!j.is_object()) return {};
    Download   d;
    const auto week = lantern::iso_week_start(json_util::string_at(j, "week"));
    if (!week) return {};
    d.week    = *week;
    d.bytes   = (uint64_t)std::max<int64_t>(json_util::integer_or(j, "bytes"), 0);
    const int64_t lasted = std::clamp<int64_t>(json_util::integer_or(j, "ms"), 0, 1000 * 28 * DAY);
    d.lasted  = std::chrono::milliseconds(lasted);
    d.link    = value_of(LINK_WORDS, json_util::string_at(j, "link"));
    d.storage = value_of(STORAGE_WORDS, json_util::string_at(j, "storage"));
    if (const int64_t bars = json_util::integer_or(j, "bars", -1); bars >= 0 && bars <= sharing::Speeds::MOST_BARS) d.bars = (uint8_t)bars;
    if (const json* spent = json_util::object_at(j, "spent"))
        for (const lantern::SlowCause cause : lantern::slow_causes)
            d.spent_on(cause) = std::chrono::milliseconds(std::clamp<int64_t>(json_util::integer_or(*spent, std::string(lantern::slow_cause_word(cause)).c_str()), 0, lasted));
    return lantern::counts(d) ? std::optional(d) : std::nullopt;
}

// What would be sent, for the person to see.
std::vector<sharing::Speeds> speeds_of(const lantern::TelemetryTransfers& section)
{
    std::vector<sharing::Speeds> out;
    for (const lantern::TelemetryTransferGroup& g : section.groups) {
        sharing::Speeds s;
        s.link      = g.link == "wifi" ? sharing::Speeds::Link::WIFI : g.link == "wired" ? sharing::Speeds::Link::WIRED : sharing::Speeds::Link::UNKNOWN;
        s.storage   = g.storage == "card"       ? sharing::Speeds::Storage::CARD
                      : g.storage == "internal" ? sharing::Speeds::Storage::INTERNAL
                                                : sharing::Speeds::Storage::UNKNOWN;
        s.bars      = g.bars ? (int)*g.bars : -1;
        s.downloads = g.downloads;
        s.rate      = g.rate;
        const auto& by = g.slowed_by;
        s.slowed_by = { by.network.value_or(0), by.limited.value_or(0),    by.busy.value_or(0),
                        by.cold.value_or(0),    by.processing.value_or(0), by.storage.value_or(0) };
        out.push_back(s);
    }
    return out;
}

// ----------------------------------------------------------------- the files
json read_object(const std::string& path, int schema, bool* newer)
{
    std::string text;
    json        root;
    *newer = false;
    if (!paths::read_file(path, text)) return json::object();
    if (!json_util::parse(text, &root) || !root.is_object()) {
        klog::warn("sharing", "{}: not a JSON object, read as empty", path);
        return json::object();
    }
    *newer = json_util::newer_schema(root, schema);
    if (!*newer) return root;
    klog::warn("sharing", "{}: of a newer version, left alone", path);
    return json::object();
}

bool write_object(const std::string& path, json root, int schema, std::string* why)
{
    root["schema"] = schema;
    if (!paths::ensure_dir(path.substr(0, path.rfind('/')))) *why = "cannot create the folder of " + path;
    else if (paths::atomic_write(path, root.dump(2, ' ', false, json::error_handler_t::replace) + "\n", why)) return true;
    klog::error("sharing", "not written: {}", *why);
    return false;
}

// Something stopped that a server is still to hear of.
struct Owed
{
    std::string console{};   // "" for SEEN
    std::string stop{};      // a section or a use, ALL, SEEN
    bool operator==(const Owed&) const = default;
};

// What is kept for a server.
struct Record
{
    json                       other = json::object();   // the entry as read, with what this build does not know
    bool                       newer = false;   // of a newer version: nothing is asked, sent nor written
    std::string                app{};
    std::string                account{};       // the server and its account, hashed
    std::string                console{};
    lantern::TelemetryAgreement agreement{};
    std::string                out{};           // the agreement of the last document that left, "" when none did
    int64_t                    sent = 0;        // when it was taken; 0 also after a change
    std::vector<Owed>          tell{};
    bool                       seen_told = false;
    std::string                print{};         // the question last shown by itself, and how many times
    int64_t                    times = 0;
    std::vector<Download>      downloads{};     // what TRANSFERS is made of, while it is on
    bool                       away = false;    // the person refused what the server requires: this app calls it no more
    Items                      stopped{};       // turned off here and not on again

    std::string consent() const { return std::string(agreement.consent_view()); }
    Items       on() const { return items_of(agreement.accepted.sections, agreement.accepted.uses); }
    bool        shares_speeds() const { return sharing::working(this->on()).has(Item::TRANSFERS); }
    void        owe(Owed what)
    {
        if (what.stop == ALL) std::erase_if(tell, [&](const Owed& o) { return o.console == what.console && o.stop != SEEN; });
        if (std::ranges::find(tell, what) == tell.end()) tell.push_back(std::move(what));
    }
};

Record record_in(const json& root, const std::string& uid)
{
    Record      r;
    const json* servers = json_util::object_at(root, "servers");
    const json* e = servers ? json_util::object_at(*servers, uid.c_str()) : nullptr;
    if (!e) return r;
    r.other     = *e;
    r.app       = json_util::string_at(*e, "app");
    r.account   = json_util::string_at(*e, "account");
    r.console   = json_util::string_at(*e, "console");
    r.out       = json_util::string_at(*e, "out");
    r.sent      = json_util::integer_or(*e, "sent");
    r.seen_told = json_util::flag_at(*e, "seen_told");
    r.print     = json_util::string_at(*e, "print");
    r.times     = json_util::integer_or(*e, "times");
    r.away      = json_util::flag_at(*e, "away");
    if (const json* off = json_util::array_at(*e, "stopped"))
        for (const Item i : sharing::ITEMS)
            if (std::ranges::find(*off, json(sharing::name(i))) != off->end()) r.stopped.add(i);
    if (const json* tell = json_util::array_at(*e, "tell"))
        for (const json& t : *tell)
            if (const std::string stop = json_util::string_at(t, "stop"); !stop.empty()) r.tell.push_back({ json_util::string_at(t, "console"), stop });
    if (const json* all = json_util::array_at(*e, "transfers"))
        for (const json& one : *all)
            if (const auto d = download_in(one)) r.downloads.push_back(*d);
    if (const json* a = json_util::object_at(*e, "agreement")) {
        const auto agreed = lantern::read_telemetry_agreement(a->dump());
        if (!agreed) klog::warn("sharing", "the agreement kept is damaged: nothing is agreed");
        else if (!*agreed) r.newer = true;
        else r.agreement = **agreed;
    }
    return r;
}

void put_record(json* root, const std::string& uid, const Record& r)
{
    json e = r.other;
    lantern::String text;
    lantern::write_telemetry_agreement(r.agreement, text);
    json agreement;
    (void)json_util::parse(std::string(text), &agreement);
    e["app"]       = r.app;
    e["account"]   = r.account;
    e["console"]   = r.console;
    e["agreement"] = std::move(agreement);
    e["out"]       = r.out;
    e["sent"]      = r.sent;
    e["seen_told"] = r.seen_told;
    e["print"]     = r.print;
    e["times"]     = r.times;
    e.erase("away");
    if (r.away) e["away"] = true;
    e.erase("stopped");
    for (const Item i : sharing::ITEMS)
        if (r.stopped.has(i)) e["stopped"].push_back(sharing::name(i));
    e["tell"]      = json::array();
    for (const Owed& o : r.tell) e["tell"].push_back({ { "console", o.console }, { "stop", o.stop } });
    // They go with the yes, however it was taken back.
    e.erase("transfers");
    if (r.shares_speeds() && !r.downloads.empty()) {
        json& all = e["transfers"] = json::array();
        for (const Download& d : r.downloads) all.push_back(download_json(d));
    }
    if (!json_util::object_at(*root, "servers")) (*root)["servers"] = json::object();
    (*root)["servers"][uid] = std::move(e);
}

Record read_record(const std::string& uid)
{
    const std::lock_guard hold(files);
    bool                  newer = false;
    const json            root = read_object(sharing_file(), SHARING_SCHEMA, &newer);
    Record                r = record_in(root, uid);
    r.newer                 = r.newer || newer;
    return r;
}

// The record as it is now, changed by `change` (false: leave it) and written.
bool update(const std::string& uid, const std::function<bool(Record&)>& change, std::string* why)
{
    const std::lock_guard hold(files);
    bool                  newer = false;
    json                  root = read_object(sharing_file(), SHARING_SCHEMA, &newer);
    Record                r = record_in(root, uid);
    if (newer || r.newer) {
        *why = "sharing.json is of a newer version";
        return false;
    }
    if (!change(r)) {
        *why = "the choices changed meanwhile";
        return false;
    }
    put_record(&root, uid, r);
    return write_object(sharing_file(), std::move(root), SHARING_SCHEMA, why);
}

// ------------------------------------------------------------ the console's id
std::string account_key(const std::string& uid, const std::string& account)
{
    Sha256 sum;
    sum.update(uid + "\n" + account);
    return sum.hex();
}

// The one the apps of this console share for this account, drawn when none
// does. "" when none can be drawn. `files` is held.
std::string take_console_id(const std::string& key, const std::string& app, lantern::RandomSource& random)
{
    bool newer = false;
    json root = read_object(console_ids_file(), CONSOLE_IDS_SCHEMA, &newer);
    if (!json_util::object_at(root, "ids")) root["ids"] = json::object();
    json&       ids = root["ids"];
    const json* kept = json_util::object_at(ids, key.c_str());
    std::string id = kept ? json_util::string_at(*kept, "id") : "";
    if (!lantern::is_console_id(id)) {
        const auto drawn = lantern::new_console_id(random);
        if (!drawn) return "";
        id       = std::string(*drawn);
        ids[key] = { { "id", id } };
        klog::debug("sharing", "a console id drawn");
    }
    json& entry = ids[key];
    if (!json_util::array_at(entry, "apps")) entry["apps"] = json::array();
    if (std::ranges::find(entry["apps"], json(app)) == entry["apps"].end()) entry["apps"].push_back(app);
    std::string why;
    // Not shared then, which only makes a server count two consoles.
    if (!newer) (void)write_object(console_ids_file(), std::move(root), CONSOLE_IDS_SCHEMA, &why);
    return id;
}

// `app` uses it no more; the last one takes it away. `files` is held.
void release_console_id(const std::string& key, const std::string& app)
{
    bool newer = false;
    json root = read_object(console_ids_file(), CONSOLE_IDS_SCHEMA, &newer);
    if (newer || !json_util::object_at(root, "ids") || !json_util::object_at(root["ids"], key.c_str())) return;
    json& entry = root["ids"][key];
    if (json_util::array_at(entry, "apps")) {
        json left = json::array();
        for (const json& a : entry["apps"])
            if (a != json(app)) left.push_back(a);
        entry["apps"] = std::move(left);
    }
    if (!json_util::array_at(entry, "apps") || entry["apps"].empty()) root["ids"].erase(key);
    std::string why;
    (void)write_object(console_ids_file(), std::move(root), CONSOLE_IDS_SCHEMA, &why);
}

// ------------------------------------------------------------------ the calls
Got got_of(const lantern::Error& e)
{
    if (suspended(e)) return Got::SUSPENDED;
    if (session_closed(e)) return Got::SIGNED_OUT;
    if (maintenance::in_maintenance(e)) return Got::MAINTENANCE;
    if (no_answer(e)) return Got::UNREACHABLE;
    return e.status() == 403 ? Got::NOT_ALLOWED : Got::FAILED;
}

Got got_of(const Connected& c)
{
    if (c.suspended) return Got::SUSPENDED;
    switch (c.status) {
        case Status::Ok:        return Got::OK;
        case Status::NotPaired:
        case Status::Closed:    return Got::SIGNED_OUT;
        case Status::Failed:    break;
    }
    return c.closed ? Got::MAINTENANCE : c.silent ? Got::UNREACHABLE : Got::FAILED;
}

struct Line
{
    // What shows and changes the agreement reaches a server this app stays away from.
    AgreementCalls agreement;

    Line(const Server& server, const std::function<SignInWorld()>& make_world)
        : world(make_world()), to(world.problem.empty() && world.env ? connect(server, *world.env, *world.store) : Connected{})
    {
        if (world.problem.empty() && world.env) {
            got = got_of(to);
            why = to.closed ? maintenance::words(server.uid) : to.why;
        } else why = world.problem;
        if (got != Got::OK) klog::debug("sharing", "not connected: {}: {}", server_space::name(got), why);
    }
    lantern::Client& client() { return *to.client; }

    SignInWorld world;
    Connected   to;
    Got         got = Got::FAILED;
    std::string why;
};

lantern::Result<void> tell_one(lantern::Client& client, const std::string& homebrew, const Owed& what)
{
    if (what.stop == SEEN) {
        const auto account = client.share_views(false);
        if (!account) return std::unexpected(account.error());
        return {};
    }
    if (what.stop == ALL) return client.stop_telemetry(what.console, homebrew);
    if (const auto section = lantern::find_telemetry_section(what.stop)) return client.stop_telemetry(what.console, homebrew, *section);
    if (const auto use = lantern::find_telemetry_use(what.stop)) return client.stop_telemetry(what.console, homebrew, *use);
    return {};   // a word of another version: nothing here ever sent it
}

// Tells the server what was stopped. OK when nothing is left to tell.
Got settle(lantern::Client& client, const std::string& uid, const std::string& homebrew, std::string* why)
{
    for (const Owed& what : read_record(uid).tell) {
        const auto done = tell_one(client, homebrew, what);
        // Nothing there, or nothing kept of anyone any more: as good as erased.
        const bool gone = !done && (done.error().status() == 404 || done.error().status() == 410 ||
                                    done.error().category() == lantern::Category::unsupported);
        if (!done && !gone) {
            klog::warn("sharing", "a stop not told: {}: {}", what.stop, plain(done.error()));
            *why = maintenance::reason(client, done.error());
            return got_of(done.error());
        }
        klog::info("sharing", "told the server: {} stopped{}", what.stop, gone ? ", it had nothing" : "");
        if (!update(uid, [&](Record& r) { return std::erase(r.tell, what), true; }, why)) return Got::FAILED;
    }
    return Got::OK;
}

bool holds(const lantern::Vector<lantern::String>& scopes, std::string_view scope)
{
    return std::ranges::any_of(scopes, [&](const lantern::String& s) { return std::string_view(s) == scope; });
}

struct NoRandom final : lantern::RandomSource
{
    lantern::Result<void> fill(std::span<std::uint8_t>) override { return lantern::fail(lantern::Category::usage, "nothing to draw for"); }
};

// The agreement after what was stopped on this console: the words to tell.
std::vector<std::string> stop(lantern::TelemetryAgreement* agreed, Items stopped)
{
    std::vector<std::string> words;
    const lantern::TelemetrySections sections = sections_of(stopped);
    const lantern::TelemetryUses     uses = uses_of(stopped);
    for (const lantern::TelemetrySection s : lantern::telemetry_sections)
        if (sections.contains(s)) {
            agreed->stop(s);
            words.emplace_back(lantern::telemetry_word(s));
        }
    for (const lantern::TelemetryUse u : lantern::telemetry_uses)
        if (uses.contains(u)) {
            agreed->stop(u);
            words.emplace_back(lantern::telemetry_word(u));
        }
    return words;
}
}   // namespace

const char* name(SharingSent sent)
{
    switch (sent) {
        case SharingSent::OK:      return "sent";
        case SharingSent::NOTHING: return "nothing to send";
        case SharingSent::STOPPED: return "stopped by its user";
        case SharingSent::FAILED:  return "failed";
    }
    return "?";
}

std::string sharing_file() { return paths::data_dir() + "/sharing.json"; }

std::string console_ids_file()
{
    std::string root = paths::sd_root();
    if (!root.ends_with('/')) root += '/';
    return root + "config/boreale/console_ids.json";
}

sharing::State Sharing::load()
{
    const std::lock_guard hold(calls);
    sharing::State        state;
    const std::string&    uid = server_.uid;
    Record                r = read_record(uid);
    if (r.newer) {
        state.detail = "sharing.json is of a newer version";
        return state;
    }
    state.on      = r.on();
    state.days_on = days_of(r.agreement.accepted.history_days);
    state.untold  = !r.tell.empty();
    const auto speeds = [&]() {
        if (r.shares_speeds()) state.speeds = speeds_of(lantern::transfers_section(r.downloads, today_()));
        else state.speeds.clear();
    };
    speeds();
    if (state.on.has(Item::RANKINGS)) state.accounts = (int64_t)r.agreement.accepted.rankings_accounts.value_or(1);

    Line line(server_, make_world_);
    state.got        = line.got;
    state.detail     = line.why;
    state.suspension = line.to.suspension;
    if (line.got != Got::OK) return state;
    lantern::Client& client = line.client();
    if (std::string why; settle(client, uid, homebrew_, &why) == Got::OK) state.untold = false;

    const lantern::Handshake& hs = *client.server();
    Items                     stopped;   // from elsewhere, seen now
    // Stopped from another device, or on the server's page: their choice here too.
    if (client.offers(lantern::Family::telemetry) > 0 && !r.out.empty() && r.out == r.consent())
        if (const auto entry = client.telemetry_entry(r.console, homebrew_); entry && *entry && !(*entry)->stopped.empty()) {
            std::string why;
            (void)update(uid, [&](Record& now) { return now.agreement.take(**entry), true; }, &why);
            stopped = r.on() - read_record(uid).on();
        }
    r = read_record(uid);
    speeds();

    if (const auto plan = client.plan_telemetry(r.agreement); plan) {
        lantern::TelemetrySections sections;
        lantern::TelemetryUses     uses;
        if (client.offers(lantern::Family::telemetry) > 0 && hs.telemetry) {
            for (const lantern::String& w : hs.telemetry->sections)
                if (const auto s = lantern::find_telemetry_section(w)) sections.insert(*s);
            for (const lantern::String& w : hs.telemetry->uses)
                if (const auto u = lantern::find_telemetry_use(w)) uses.insert(*u);
        }
        const Items readable = (reads_ & sharing::SECTIONS) | sharing::USES;
        // Those that would do something with the rest: a server that ranks and
        // wants nothing this app reads has nothing to ask.
        state.offered = sharing::working(items_of(sections, uses) & readable);
        state.on      = r.on();
        // Agreed to under a higher number of accounts than the server's: off until they answer.
        if (state.on.has(Item::RANKINGS) && (!plan->send || !plan->send->uses.contains(lantern::TelemetryUse::rankings)) && uses.contains(lantern::TelemetryUse::rankings))
            state.on.remove(Item::RANKINGS);
        state.days_on = days_of(r.agreement.accepted.history_days);
        state.days    = days_of(hs.limits ? hs.limits->telemetry_history_days : lantern::HistoryDays());
        state.accounts = (int64_t)std::max<uint64_t>(hs.limits ? hs.limits->rankings_accounts.value_or(1) : 1, 1);
        if (plan->ask) state.ask = sharing::worth_asking(items_of(plan->ask->sections, plan->ask->uses) & state.offered, state.on);
        const auto& had = r.agreement.accepted;
        if (state.ask.has(Item::RANKINGS) && had.uses.contains(lantern::TelemetryUse::rankings)) state.accounts_before = (int64_t)had.rankings_accounts.value_or(1);
        if (state.ask.has(Item::HISTORY) && had.uses.contains(lantern::TelemetryUse::history)) state.days_before = days_of(had.history_days);

        // What the server's owner requires and proposes (L-5.10-65 on). A required
        // section this app does not read is no refusal: it is said, not asked.
        const lantern::AsksRead asked = lantern::read_asks(client.asks());
        state.unread   = items_of(asked.required.sections, {}) - readable;
        state.required = items_of(asked.required) - state.unread;
        state.proposed = items_of(asked.proposed) & state.offered;
        if (const lantern::ServerAsks* asks = client.asks(); asks && asks->telemetry)
            state.held_from = lantern::parse_sync_time(asks->telemetry->held_from).value_or(0) / 1000;   // in seconds
        // Required and not on, even refused before: asked again, it is what keeps the server open.
        state.offered = state.offered | state.required;
        state.ask     = state.ask | sharing::owed(state);
        state.held    = client.held() || sharing::held_at(state, line.world.env->clock.unix_seconds());
        // Their own stop, made elsewhere, of what the server requires: taken as
        // made here (L-5.10-32). This app calls the server no more, and does not ask by itself.
        if (!(stopped & state.required).empty()) {
            std::string why;
            if (update(uid, [](Record& now) { return now.away = true; }, &why)) stay_away(uid, true);
            state.stopped_elsewhere = true;
            klog::info("sharing", "what the server requires was stopped elsewhere: [{}]", sharing::names(stopped & state.required));
        }
        state.away = stays_away(uid);
        if (asked.older) klog::warn("sharing", "the server requires a choice this app does not know: it is to be updated");
        if (!state.required.empty() || !state.proposed.empty())
            klog::info("sharing", "the server requires [{}], proposes [{}], owed [{}], held {}", sharing::names(state.required),
                       sharing::names(state.proposed), sharing::names(sharing::owed(state)), state.held);
    }

    // The messages seen: a setting of the account, whatever its consoles.
    const bool account_open = holds(hs.account.scopes, "account");
    if (reads_.has(Item::SEEN) && client.offers(lantern::Family::messages) > 0 && holds(hs.account.scopes, "messages") &&
        hs.limits && hs.limits->message_views.value_or(false) && account_open && client.offers(lantern::Family::account) > 0)
        if (const auto account = client.account(); account && *account && (*account)->views) {
            state.offered.add(Item::SEEN);
            state.on.set(Item::SEEN, *(*account)->views);
            if (!*(*account)->views && !r.seen_told) state.ask.add(Item::SEEN);
        }

    if (!state.offered.empty()) state.offer = Offer::ASKS;
    else if (client.offers(lantern::Family::account) > 0 && !account_open) state.offer = Offer::OLD_ACCESS;
    klog::debug("sharing", "{}: offered [{}], on [{}], to ask [{}]", sharing::name(state.offer), sharing::names(state.offered),
                sharing::names(state.on), sharing::names(state.ask));
    return state;
}

sharing::Reply Sharing::answer(const sharing::State& shown, Items yes)
{
    return this->apply(shown, shown.ask, yes & shown.ask, {});
}

sharing::Reply Sharing::change(const sharing::State& shown, Items yes)
{
    const Items about = shown.offered | shown.on;
    return this->apply(shown, shown.offered, (yes & about) - shown.on, about - yes);
}

sharing::Reply Sharing::apply(const sharing::State& shown, Items told, Items start, Items cut)
{
    const std::lock_guard hold(calls);
    sharing::Reply        reply;
    std::optional<Line>   line;   // only when there is something to say
    const Items           telemetry = sharing::SECTIONS | sharing::USES;
    const std::string&    uid = server_.uid;

    // A console id needs the account's name, read before the files are held.
    std::string account;
    if (!(start & telemetry).empty()) {
        line.emplace(server_, make_world_);
        if (line->got == Got::OK)
            if (const auto a = line->client().account(); a && *a) account = std::string((*a)->name);
        if (account.empty()) {
            reply.told   = line->got == Got::OK ? Got::FAILED : line->got;
            reply.detail = line->got == Got::OK ? "the account did not say its name" : line->why;
            return reply;
        }
    }

    bool        owed = false, away = false;
    std::string problem;
    reply.kept = update(uid, [&](Record& r) {
        const Items raw = r.on();
        // Only what does something is on: a history of nothing is no choice.
        // An answer to what is asked stops nothing.
        Items want = sharing::working(((raw - cut) | start) & telemetry);
        if ((cut & telemetry).empty()) want = want | raw;
        const Items                 starts = start & want, stops = raw - want;
        lantern::TelemetryAgreement next = r.agreement;
        const std::vector<std::string> words = stop(&next, stops);

        // What the screen named is told, accepted or not: not asked again.
        if (!(told & telemetry).empty()) {
            lantern::TelemetryPlan plan;
            plan.agreed = next;
            plan.ask.emplace();
            plan.ask->sections = sections_of(told);
            plan.ask->uses     = uses_of(told);
            if (told.has(Item::HISTORY)) plan.ask->history_days = days_of(shown.days);
            if (told.has(Item::RANKINGS)) plan.ask->rankings_accounts = (uint64_t)std::max<int64_t>(shown.accounts, 1);
            NoRandom   none;   // nothing is drawn for a refusal
            const auto agreed = plan.answered(sections_of(starts), uses_of(starts), line ? line->world.env->random : none);
            if (!agreed) return problem = plain(agreed.error()), false;
            next = *agreed;
        }
        const bool nothing = (want & sharing::USES).empty();
        if (nothing) next.stop_all();
        if (!r.out.empty() && !stops.empty()) {
            if (nothing) r.owe({ r.console, ALL });
            else
                for (const std::string& w : words) r.owe({ r.console, w });
        }
        if (nothing) r.out.clear();
        if (!starts.empty()) {
            const std::string key = account_key(uid, account);
            const std::string id = take_console_id(key, homebrew_, line->world.env->random);
            if (id.empty()) return problem = "no console id could be drawn", false;
            r.app     = homebrew_;
            r.account = key;
            r.console = id;
        }
        if (!starts.empty() || !stops.empty()) r.sent = 0;
        r.agreement = next;
        if (told.has(Item::SEEN)) r.seen_told = true;
        if (start.has(Item::SEEN)) std::erase(r.tell, Owed{ "", SEEN });
        if (cut.has(Item::SEEN) && shown.on.has(Item::SEEN)) r.owe({ "", SEEN });
        owed = !r.tell.empty();
        // Without what the server requires, their choice is not to use it from this app.
        r.away = !(shown.required - want).empty();
        away   = r.away;
        // Said by the bell until it is on again; a server no longer called gets none of it.
        r.stopped = r.away ? r.stopped | cut | r.on() : r.stopped | cut;
        if (!r.away) r.stopped = r.stopped - r.on();
        r.stopped = r.stopped - start;
        klog::info("sharing", "choices kept: on [{}], started [{}], stopped [{}]", sharing::names(want), sharing::names(starts), sharing::names(stops));
        return true;
    }, &reply.detail);
    const bool see = start.has(Item::SEEN);
    if (reply.kept) stay_away(uid, away);
    if (!reply.kept) {
        if (!problem.empty()) reply.detail = problem;
        klog::error("sharing", "choices not kept: {}", reply.detail);
        return reply;
    }
    if (!owed && !see) return reply;
    if (!line) line.emplace(server_, make_world_);
    reply.told   = line->got;
    reply.detail = line->why;
    bool seen = false;
    if (line->got == Got::OK) {
        reply.told = settle(line->client(), uid, homebrew_, &reply.detail);
        if (see) {
            const auto done = line->client().share_views(true);
            seen = done.has_value();
            if (!seen) {
                klog::warn("sharing", "the messages seen are not shared: {}", plain(done.error()));
                reply.told   = got_of(done.error());
                reply.detail = maintenance::reason(line->client(), done.error());
            }
        }
    }
    if (see && !seen) {   // asked, and not done: it may be asked again
        std::string why;
        (void)update(uid, [](Record& r) { return r.seen_told = false, true; }, &why);
    }
    return reply;
}

bool Sharing::due(int64_t now) const
{
    const Record r = read_record(server_.uid);
    if (r.newer || server_.uid.empty()) return false;
    if (!r.tell.empty()) return true;   // something to say, a document or not
    if (r.consent().empty() || (sharing::working(r.on()) & sharing::USES).empty()) return false;
    return r.sent <= 0 || now < r.sent || now - r.sent >= DAY;
}

SharingSent Sharing::send(const std::string& app_name, const std::string& app_version, const std::function<void(lantern::Telemetry*)>& fill)
{
    const std::lock_guard hold(calls);
    const std::string&    uid = server_.uid;
    Line                  line(server_, make_world_);
    if (line.got != Got::OK) return SharingSent::FAILED;
    lantern::Client& client = line.client();
    const int64_t    now = line.world.env->clock.unix_seconds();
    if (!this->due(now)) return SharingSent::NOTHING;
    std::string why;
    // Nothing else leaves before the server knows what was stopped (L-5.10-12).
    if (settle(client, uid, homebrew_, &why) != Got::OK) return SharingSent::FAILED;
    if (!this->due(now)) return SharingSent::NOTHING;

    const Record      r = read_record(uid);
    const std::string consent = r.consent();
    const auto        plan = client.plan_telemetry(r.agreement);
    if (!plan || !plan->send) {
        klog::debug("sharing", "nothing may leave now");
        return SharingSent::NOTHING;
    }
    lantern::Telemetry document;
    if (fill) fill(&document);
    // Not known to an app that does not measure them; none yet is an empty one.
    document.transfers.reset();
    if (reads_.has(Item::TRANSFERS) && r.shares_speeds()) document.transfers = lantern::transfers_section(r.downloads, today_());
    document.app.name    = app_name;
    document.app.version = app_version;
    const auto ready = lantern::prepare_telemetry(*plan, document);
    if (!ready || !*ready) {
        klog::warn("sharing", "no document: {}", ready ? "nothing may leave" : plain(ready.error()));
        return ready ? SharingSent::NOTHING : SharingSent::FAILED;
    }
    // Noted first: what left is then known to be there, even if the answer is lost.
    if (!update(uid, [&](Record& now_) { return now_.consent() == consent && (now_.out = consent, true); }, &why)) return SharingSent::FAILED;
    const auto entry = client.send_telemetry(r.console, homebrew_, document, r.agreement);
    if (!entry || !*entry) {
        if (entry || entry.error().effective_code() != lantern::Code::gone) {
            klog::warn("sharing", "not sent: {}", entry ? "the answer is of a newer version" : plain(entry.error()));
            return SharingSent::FAILED;
        }
        klog::info("sharing", "stopped by the person elsewhere");
        (void)update(uid, [&](Record& at) {
            if (at.consent() != consent) return false;
            at.agreement.stop_all();
            at.out.clear();
            return true;
        }, &why);
        return SharingSent::STOPPED;
    }
    (void)update(uid, [&](Record& at) {
        if (at.consent() != consent) return false;
        at.agreement.take(**entry);
        at.sent = now;
        return true;
    }, &why);
    klog::info("sharing", "sent: {} bytes", (*entry)->size);
    return SharingSent::OK;
}

bool Sharing::measured(lantern::MeasuredDownload download)
{
    const auto today = lantern::iso_monday(today_());
    download.week = today;
    if (!lantern::counts(download)) {
        klog::verbose("sharing", "a download too short to say how fast it goes");
        return false;
    }
    if (const Record r = read_record(server_.uid); r.newer || !reads_.has(Item::TRANSFERS) || !r.shares_speeds()) {
        klog::verbose("sharing", "how fast a download went is not shared: not kept");
        return false;
    }
    std::string why;
    size_t      kept = 0;
    const bool  ok = update(server_.uid, [&](Record& r) {
        if (!r.shares_speeds()) return false;
        const auto first = today - std::chrono::weeks(lantern::transfer_weeks - 1);
        std::erase_if(r.downloads, [&](const Download& d) { return d.week < first; });
        if (r.downloads.size() >= MOST_DOWNLOADS) r.downloads.erase(r.downloads.begin(), r.downloads.end() - (MOST_DOWNLOADS - 1));
        r.downloads.push_back(download);
        kept = r.downloads.size();
        return true;
    }, &why);
    if (ok) klog::debug("sharing", "how fast a download went is kept, {} in four weeks", kept);
    else klog::warn("sharing", "how fast a download went is not kept: {}", why);
    return ok;
}

size_t Sharing::restore_away()
{
    const std::lock_guard hold(files);
    bool                  newer = false;
    const json            root = read_object(sharing_file(), SHARING_SCHEMA, &newer);
    size_t                count = 0;
    if (const json* servers = json_util::object_at(root, "servers"))
        for (const auto& [uid, entry] : servers->items())
            if (json_util::flag_at(entry, "away")) {
                stay_away(uid, true);
                count++;
            }
    klog::debug("sharing", "{} server(s) this app stays away from", count);
    return count;
}

Items Sharing::stopped(const std::string& uid) { return read_record(uid).stopped; }

bool Sharing::may_show(const std::string& print) const
{
    const Record r = read_record(server_.uid);
    return !r.newer && (r.print != print || r.times < sharing::TIMES);
}

void Sharing::shown(const std::string& print)
{
    std::string why;
    (void)update(server_.uid, [&](Record& r) {
        r.times = r.print == print ? r.times + 1 : 1;
        r.print = print;
        return true;
    }, &why);
}

bool Sharing::forget(const std::string& uid)
{
    if (uid.empty() || !paths::file_exists(sharing_file())) return false;
    std::string why;
    const std::lock_guard hold(files);
    bool newer = false;
    json root = read_object(sharing_file(), SHARING_SCHEMA, &newer);
    if (newer || !json_util::object_at(root, "servers") || !root["servers"].contains(uid)) return false;
    const Record r = record_in(root, uid);
    if (r.newer) return !r.out.empty();
    // The server erases it all when it hears of the sign-out, which it may not.
    Record left;
    left.tell = r.tell;
    std::erase(left.tell, Owed{ "", SEEN });   // the account's, which may be another next time
    if (!r.out.empty()) left.owe({ r.console, ALL });
    stay_away(uid, false);
    if (left.tell.empty()) root["servers"].erase(uid);
    else put_record(&root, uid, left);
    if (write_object(sharing_file(), std::move(root), SHARING_SCHEMA, &why)) klog::info("sharing", "the choices for a server are forgotten");
    if (!r.account.empty()) release_console_id(r.account, r.app);
    return !left.tell.empty();
}

void Sharing::erased(const std::string& uid)
{
    if (uid.empty() || !paths::file_exists(sharing_file())) return;
    std::string why;
    const std::lock_guard hold(files);
    bool newer = false;
    json root = read_object(sharing_file(), SHARING_SCHEMA, &newer);
    if (newer || !json_util::object_at(root, "servers") || !root["servers"].contains(uid)) return;
    // Only what forget() left: a yes given since stands.
    if (const Record r = record_in(root, uid); r.newer || !r.consent().empty()) return;
    root["servers"].erase(uid);
    if (write_object(sharing_file(), std::move(root), SHARING_SCHEMA, &why)) klog::debug("sharing", "nothing left to tell a server that was left");
}

}   // namespace lantern_kit

#endif   // the Lantern SDK
