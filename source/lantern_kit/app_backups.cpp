// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#if __has_include(<lantern/client.hpp>)   // an app without the SDK compiles this file to nothing

#include "lantern_kit/app_backups.hpp"

#include <algorithm>
#include <cstring>
#include <ctime>
#include <span>
#include <utility>

#include <lantern/hkdf.hpp>

#include "lantern_kit/backup_choice.hpp"
#include "util/backup_pack.hpp"
#include "util/date.hpp"
#include "lantern_kit/maintenance.hpp"
#include "util/klog.hpp"

namespace lantern_kit
{
namespace
{
using app_backup::Offer;
using app_backup::Opened;
using app_backup::Sent;
using recovery_phrase::Answer;
using server_space::Got;

// How long a waiting backup is tried: the next one is worth more after that.
constexpr int64_t OUTBOX_KEPT = 3 * 24 * 3600;

class Content final : public lantern::UploadSource
{
  public:
    explicit Content(const std::string& text) : text_(text) {}
    lantern::Result<void> read(std::uint64_t offset, std::span<std::byte> out) override
    {
        if (offset > text_.size() || out.size() > text_.size() - offset)
            return lantern::fail(lantern::Category::usage, "past the end of the backup");
        std::memcpy(out.data(), text_.data() + offset, out.size());
        return {};
    }

  private:
    const std::string& text_;
};

// The same bytes, saying how far they were read.
class Counted final : public lantern::UploadSource
{
  public:
    Counted(lantern::UploadSource& under, uint64_t total, const std::function<void(const app_backup::Progress&)>& watch)
        : under_(under), total_(total), watch_(watch)
    {
    }
    lantern::Result<void> read(std::uint64_t offset, std::span<std::byte> out) override
    {
        const std::uint64_t size = out.size();
        auto done = under_.read(offset, out);
        if (done && watch_) {
            meter_.read(&progress_, offset, size, total_);
            watch_(progress_);
        }
        return done;
    }

  private:
    lantern::UploadSource&                                   under_;
    uint64_t                                                 total_;
    const std::function<void(const app_backup::Progress&)>& watch_;
    app_backup::Meter                                        meter_;
    app_backup::Progress                                     progress_;
};

class Collect final : public lantern::DownloadSink
{
  public:
    std::string text;

    lantern::Result<void> write(std::span<const std::byte> bytes) override
    {
        text.append(reinterpret_cast<const char*>(bytes.data()), bytes.size());
        return {};
    }
    lantern::Result<void> restart() override
    {
        text.clear();
        return {};
    }
};

app_backup::Asks asks_of(const lantern::Client& client)
{
    switch (client.app_backup_parts()) {
        case lantern::AppBackupParts::none:     return app_backup::Asks::NONE;
        case lantern::AppBackupParts::optional: return app_backup::Asks::OPTIONAL;
        case lantern::AppBackupParts::proposed: return app_backup::Asks::PROPOSED;
        case lantern::AppBackupParts::required: return app_backup::Asks::REQUIRED;
    }
    return app_backup::Asks::NONE;
}

// What goes with the bytes.
struct Holds
{
    std::vector<std::string> parts{};
    std::string              version{};
};

app_backup::Question question(const lantern::Client& client, const BackupChoice& choice, const Holds& holds)
{
    return app_backup::question_of(asks_of(client), app_backup::asks_of(choice.answered), choice.tell,
                                   !holds.parts.empty() && !holds.version.empty());
}

Got got_of(const lantern::Error& e)
{
    if (suspended(e)) return Got::SUSPENDED;
    if (session_closed(e)) return Got::SIGNED_OUT;
    if (maintenance::in_maintenance(e)) return Got::MAINTENANCE;
    if (no_answer(e)) return Got::UNREACHABLE;
    if (agreement_required(e)) return Got::TERMS_HELD;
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
    if (c.away) return Got::TERMS_REFUSED;
    return c.closed ? Got::MAINTENANCE : c.silent ? Got::UNREACHABLE : Got::FAILED;
}

Sent sent_of(Got got)
{
    switch (got) {
        case Got::OK:          return Sent::OK;
        case Got::UNREACHABLE: return Sent::UNREACHABLE;
        case Got::MAINTENANCE: return Sent::MAINTENANCE;
        case Got::SIGNED_OUT:  return Sent::SIGNED_OUT;
        case Got::NOT_ALLOWED: return Sent::NOT_ALLOWED;
        case Got::TERMS_HELD:
        case Got::TERMS_REFUSED: return Sent::TERMS;
        case Got::SUSPENDED:   return Sent::SUSPENDED;
        case Got::NOT_OFFERED:
        case Got::FAILED:      break;
    }
    return Sent::FAILED;
}

Opened opened_of(Got got)
{
    return got == Got::SUSPENDED ? Opened::SUSPENDED : got == Got::MAINTENANCE ? Opened::MAINTENANCE : got == Got::UNREACHABLE ? Opened::UNREACHABLE : got == Got::SIGNED_OUT ? Opened::SIGNED_OUT
           : server_space::owes(got) ? Opened::TERMS : Opened::FAILED;
}

// A connection of its own for one call.
struct Line
{
    explicit Line(const Server& server, const std::function<SignInWorld()>& make_world)
        : world(make_world()), to(world.problem.empty() && world.env ? connect(server, *world.env, *world.store) : Connected{})
    {
        if (world.problem.empty() && world.env) {
            got = got_of(to);
            why = to.closed ? maintenance::words(server.uid) : to.why;
        } else {
            klog::warn("backup", "no transport: {}", world.problem);
            why = world.problem;
        }
    }

    SignInWorld world;
    Connected   to;
    Got         got = Got::FAILED;
    std::string why;
};
// What is checked before anything leaves: the server the person said yes to,
// and that it still takes this app's backups.
std::optional<SentReply> refused(Line& line, const Holds& holds)
{
    if (line.got != Got::OK) {
        klog::warn("backup", "send: not connected: {}", server_space::name(line.got));
        return SentReply{ sent_of(line.got), line.why };
    }
    const BackupChoice choice = load_choice();
    if (choice.server.empty() || choice.server != line.to.uid) {
        klog::warn("backup", "send: refused, the person did not agree to this server");
        return SentReply{ Sent::FAILED, "this server was not agreed to" };
    }
    const Offer offer = offer_of(*line.to.client);
    if (offer != Offer::OPEN) {
        klog::warn("backup", "send: refused: {}", app_backup::name(offer));
        return SentReply{ offer == Offer::CLOSED ? Sent::CLOSED : Sent::NOT_ALLOWED, "" };
    }
    switch (question(*line.to.client, choice, holds)) {
        case app_backup::Question::NONE: break;
        case app_backup::Question::ASK:
            klog::info("backup", "send: the server asks what it holds ({}), no answer yet", app_backup::name(asks_of(*line.to.client)));
            return SentReply{ Sent::PARTS_ASK, "" };
        case app_backup::Question::REFUSED:
            klog::info("backup", "send: the server keeps none that does not say what it holds");
            return SentReply{ Sent::PARTS_REQUIRED, "" };
    }
    return std::nullopt;
}

// The bytes to the server, then the choice noted. `later`: the same bytes may
// still pass another time.
SentReply upload(Line& line, const std::string& homebrew, lantern::UploadSource& source, uint64_t size,
                 const std::string& print, const Holds& holds, bool* later)
{
    *later = false;
    // Told only where the server asks, to a person who said yes for this one.
    const BackupChoice            agreed = load_choice();
    std::vector<std::string_view> ids(holds.parts.begin(), holds.parts.end());
    lantern::AppBackupTold        told;
    if (agreed.tell && !agreed.answered.empty() && !ids.empty() && !holds.version.empty() &&
        asks_of(*line.to.client) != app_backup::Asks::NONE)
        told = { ids, holds.version };
    klog::debug("backup", "send: {} part(s) told", told.parts.size());
    const auto kept = line.to.client->send_app_backup(homebrew, source, size, {}, told);
    if (!kept) {
        const lantern::Error& e = kept.error();
        Sent                  how = sent_of(got_of(e));
        if (e.category() == lantern::Category::limit) how = Sent::TOO_LARGE;
        else if (e.status() == 413) how = Sent::FULL;   // its size was within the limit it gives
        // The server may ask more since the handshake: the client read it again.
        if (e.status() == 403 && how == Sent::NOT_ALLOWED) {
            const auto now = question(*line.to.client, agreed, holds);
            if (now == app_backup::Question::ASK) how = Sent::PARTS_ASK;
            if (now == app_backup::Question::REFUSED) how = Sent::PARTS_REQUIRED;
        }
        *later = how == Sent::UNREACHABLE || how == Sent::MAINTENANCE ||
                 (how == Sent::FAILED && (e.status() == 408 || e.status() == 429 || e.status() >= 500));
        klog::warn("backup", "send: {}: {}", app_backup::name(how), plain(e));
        return { how, maintenance::reason(*line.to.client, e) };
    }
    BackupChoice choice = load_choice();
    choice.sent         = line.world.env->clock.unix_seconds();
    choice.print        = print;
    std::string why;
    if (!save_choice(choice, &why)) klog::warn("backup", "send: sent, but not noted: {}", why);
    klog::info("backup", "sent: {} bytes", size);
    return { Sent::OK, "" };
}

// From the card: what is read for the digest is not told as a step.
class FromBox final : public lantern::UploadSource
{
  public:
    // `handed`: an agent holds the box, so it finishes what the app does not.
    FromBox(lantern::UploadSource& under, uint64_t total, const std::function<void(const app_backup::Progress&)>& watch,
            bool handed)
        : under_(under), total_(total), watch_(watch), handed_(handed)
    {
    }
    lantern::Result<void> read(std::uint64_t offset, std::span<std::byte> out) override
    {
        const std::uint64_t size = out.size();
        auto                done = under_.read(offset, out);
        if (done && watch_) {
            meter_.read(&progress_, offset, size, total_);
            progress_.handed = handed_;
            if (progress_.step != app_backup::Step::ENCRYPT) watch_(progress_);
        }
        return done;
    }

  private:
    lantern::UploadSource&                                  under_;
    uint64_t                                                total_;
    const std::function<void(const app_backup::Progress&)>& watch_;
    bool                                                    handed_;
    app_backup::Meter                                       meter_;
    app_backup::Progress                                    progress_;
};

// Whether the agent could send to this server: it cannot check a pinned key.
bool agent_can(Line& line, const Server& server)
{
    // An agent from before C4 sends an http:// address without any of its conditions, and nothing tells the
    // two apart: the app sends such a backup itself.
    if (!plain_url(server).empty()) return false;
    if (line.to.uid.empty() || !line.world.store) return false;
    const auto found = line.world.store->load(line.to.uid, {});
    return found && *found && !(*found)->spki;
}

// Where and what, for the agent. False for a server that does not fit the box.
bool describe(Outbox* box, const Server& server, const std::string& uid, const std::string& homebrew,
              const std::string& platform, const std::string& key_id, const std::string& print, int64_t now)
{
    std::string lan = server.lan_url, wan = server.wan_url;
    if (server.connection == Connection::Lan && !lan.empty()) wan.clear();
    if (server.connection == Connection::Wan && !wan.empty()) lan.clear();
    const auto put = [](char* to, size_t cap, const std::string& from) {
        if (from.size() >= cap) return false;
        std::memcpy(to, from.c_str(), from.size() + 1);
        return true;
    };
    *box         = {};
    box->created = now;
    box->expires = now + OUTBOX_KEPT;
    put(box->print, sizeof(box->print), print);   // too long: none, so never "the same"
    return put(box->uid, sizeof(box->uid), uid) && put(box->lan_url, sizeof(box->lan_url), lan) &&
           put(box->wan_url, sizeof(box->wan_url), wan) && put(box->homebrew, sizeof(box->homebrew), homebrew) &&
           put(box->platform, sizeof(box->platform), platform) && put(box->key_id, sizeof(box->key_id), key_id);
}

app_backup::Waiting::Reason reason_of(OutboxReason reason)
{
    using Reason = app_backup::Waiting::Reason;
    switch (reason) {
        case OUTBOX_EXPIRED:      return Reason::EXPIRED;
        case OUTBOX_TERMS:        return Reason::TERMS;
        case OUTBOX_SIGNED_OUT:   return Reason::SIGNED_OUT;
        case OUTBOX_CLOSED:       return Reason::CLOSED;
        case OUTBOX_TOO_LARGE:    return Reason::TOO_LARGE;
        case OUTBOX_FULL:         return Reason::FULL;
        case OUTBOX_OTHER_SERVER: return Reason::OTHER_SERVER;
        default:                  return Reason::REFUSED;
    }
}
}   // namespace

app_backup::State AppBackups::load()
{
    app_backup::State state;
    state.key = vault_.state();
    Line line(server_, make_world_);
    state.got        = line.got;
    state.detail     = line.why;
    state.suspension = line.to.suspension;
    if (line.got != Got::OK) {
        klog::warn("backup", "list: not connected: {}", server_space::name(line.got));
        return state;
    }
    lantern::Client& client = *line.to.client;
    state.offer = offer_of(client);
    if (const auto* asks = client.asks(); asks && asks->services)
        state.required = std::ranges::any_of(asks->services->required, [](const auto& word) { return std::string_view(word) == "app_backups"; });
    if (const auto* server = client.server(); server && server->limits) {
        state.max_size = server->limits->app_backup_size.value_or(0);
        state.kept     = server->limits->app_backups_kept.value_or(0);
    }
    const BackupChoice choice = load_choice();
    state.agreed = !line.to.uid.empty() && choice.server == line.to.uid;
    state.last   = state.agreed ? choice.sent : 0;
    state.left_out = choice.left_out;
    if (state.offer == Offer::OPEN) state.asks = asks_of(client);
    if (state.agreed) {
        state.answered = app_backup::asks_of(choice.answered);
        state.tell     = choice.tell;
    }
    klog::debug("backup", "list: {}, key {}, agreed {}", app_backup::name(state.offer), app_backup::name(state.key), state.agreed);
    std::map<std::string, lantern::AppBackup> listed;
    if (state.offer == Offer::OPEN || state.offer == Offer::CLOSED) {
        // This console's id, to tell its backups from those of another of the
        // same name; without it none is said to be from here.
        std::string here;
        if (client.offers(lantern::Family::account) > 0)
            if (const auto account = client.account(); account && *account) here = std::string((*account)->device.id);
        const std::vector<std::string> held = vault_.held();

        std::string                cursor;
        lantern::AppBackupsQuery   query;
        query.homebrew = homebrew_;
        do {
            query.cursor    = cursor;
            const auto page = client.app_backups(query);
            if (!page || !*page) {
                state.got    = page ? Got::FAILED : got_of(page.error());
                state.detail = page ? "a newer version of Lantern than this one reads" : maintenance::reason(client, page.error());
                state.entries.clear();
                klog::warn("backup", "list: failed: {}", state.detail);
                return state;
            }
            for (const lantern::AppBackup& b : (*page)->items) {
                if (std::string_view(b.homebrew) != homebrew_) continue;   // asked for one app's
                app_backup::Entry e;
                e.id        = std::string(b.backup_id);
                e.size      = b.size;
                e.device    = std::string(b.device);
                e.device_id = std::string(b.device_id);
                e.key_id    = std::string(b.encryption.key_id);
                e.here      = !here.empty() && e.device_id == here;
                e.readable  = std::ranges::find(held, e.key_id) != held.end();
                if (!date::iso_seconds(std::string(b.created), &e.created)) e.created = 0;
                listed.insert_or_assign(e.id, b);
                state.entries.push_back(std::move(e));
            }
            const std::string next((*page)->next);
            if (next == cursor) break;   // a server that turns in circles
            cursor = next;
        } while (!cursor.empty() && state.entries.size() < app_backup::MAX_ENTRIES);
        state.more = !cursor.empty();
    }
    klog::info("backup", "list: {} backup(s)", state.entries.size());
    const std::lock_guard hold(lock_);
    listed_ = std::move(listed);
    uid_    = line.to.uid;
    asks_   = state.asks;
    return state;
}

bool AppBackups::agree(std::string* why)
{
    BackupChoice choice;
    {
        const std::lock_guard hold(lock_);
        choice.server = uid_;
    }
    if (choice.server.empty()) {
        *why = "the server is not known yet";
        return false;
    }
    const BackupChoice had = load_choice();
    choice.left_out        = had.left_out;
    if (had.server == choice.server) {
        choice.answered = had.answered;
        choice.tell     = had.tell;
    }
    klog::info("backup", "the person agreed to this server");
    return save_choice(choice, why);
}

bool AppBackups::choose(const std::vector<std::string>& left_out, std::optional<bool> tell, std::string* why)
{
    BackupChoice choice = load_choice();
    choice.left_out     = left_out;
    if (tell) {
        const std::lock_guard hold(lock_);
        if (choice.server.empty() || choice.server != uid_ || asks_ == app_backup::Asks::NONE) {
            *why = "this server was not agreed to";
            return false;
        }
        choice.answered = app_backup::name(asks_);
        choice.tell     = *tell;
        klog::info("backup", "what backups hold: {} at {}", *tell ? "told" : "not told", choice.answered);
    }
    klog::info("backup", "{} part(s) left out of the backups", left_out.size());
    return save_choice(choice, why);
}

SentReply AppBackups::send(Parcel& parcel, const std::function<void(const app_backup::Progress&)>& watch)
{
    const auto key = vault_.state() == app_backup::Key::READY ? vault_.current() : std::nullopt;
    if (!key) {
        klog::warn("backup", "send: refused, no key whose phrase was checked");
        return { Sent::FAILED, "no recovery phrase was checked on this console" };
    }
    Line line(server_, make_world_);
    const Holds holds{ parcel.parts, parcel.version };
    if (auto no = refused(line, holds)) return *no;

    // The same header again gives the same bytes: a second copy is never made
    // of a backup whose answer was lost.
    const auto        id_text = key->id_text();
    const std::string key_id(id_text.data(), id_text.size());
    if (!parcel.header || parcel.key_id != key_id) {
        const auto header = lantern::make_save_header(*key, line.world.env->random, homebrew_);
        if (!header) {
            klog::error("backup", "send: no header: {}", plain(header.error()));
            return { Sent::FAILED, plain(header.error()) };
        }
        parcel.header = *header;
        parcel.key_id = key_id;
    } else klog::debug("backup", "send: the same bytes again");
    Content content(parcel.content);
    auto    sealed = lantern::EncryptingSource::create(*key, *parcel.header, content, parcel.content.size(), {}, homebrew_);
    if (!sealed) {
        klog::error("backup", "send: not encrypted: {}", plain(sealed.error()));
        return { Sent::FAILED, plain(sealed.error()) };
    }
    klog::debug("backup", "send: {} bytes, {} encrypted", parcel.content.size(), sealed->size());
    const uint64_t size = sealed->size();
    bool           later = false;

    // Left on the card first, held, so that the agent finishes it if the app
    // is closed. Without an agent, or when the card fails, it goes from memory.
    const std::lock_guard one(outbox_box::lock());
    outbox_box::Hold      hold(courier_, homebrew_);
    // Where it is required, the agent could only send it without: from memory, with what it holds.
    if (hold.held() == Held::YES && agent_can(line, server_) && asks_of(*line.to.client) != app_backup::Asks::REQUIRED) {
        Outbox                     box;
        std::string                why;
        app_backup::Progress       progress;
        progress.step  = app_backup::Step::ENCRYPT;
        progress.total = size;
        const auto written = [&](uint64_t done) {
            progress.done = done;
            if (watch) watch(progress);
        };
        if (describe(&box, server_, line.to.uid, homebrew_, line.world.env->platform, key_id, parcel.print,
                     line.world.env->clock.unix_seconds()) &&
            outbox_box::write(box, *sealed, size, written, &why)) {
            BackupChoice noted  = load_choice();
            noted.boxed         = box.created;
            noted.boxed_parts   = holds.parts;
            noted.boxed_version = holds.version;
            std::string unsaid;
            if (!save_choice(noted, &unsaid)) klog::warn("backup", "send: what the waiting backup holds not noted: {}", unsaid);
            outbox_box::Payload payload(homebrew_);
            FromBox             from(payload, size, watch, true);
            const SentReply     reply = upload(line, homebrew_, from, size, parcel.print, holds, &later);
            if (!later) outbox_box::erase(homebrew_);
            else klog::info("backup", "send: left for the agent");
            return reply;
        }
        klog::warn("backup", "send: not left for the agent: {}", why);
    }
    Counted         counted(*sealed, size, watch);
    const SentReply reply = upload(line, homebrew_, counted, size, parcel.print, holds, &later);
    // Sent: an older one still waiting is not to follow it.
    if (reply.how == Sent::OK && hold.held() != Held::BUSY && outbox_box::read(homebrew_).how != OUTBOX_NEWER)
        outbox_box::erase(homebrew_);
    return reply;
}

SentReply AppBackups::send_waiting(const std::function<void(const app_backup::Progress&)>& watch)
{
    const std::lock_guard one(outbox_box::lock());
    outbox_box::Hold      hold(courier_, homebrew_);
    if (hold.held() == Held::BUSY) return { Sent::FAILED, "the agent is sending it" };
    const outbox_box::Read found = outbox_box::read(homebrew_);
    if (found.how != OUTBOX_READ || found.box.state != OUTBOX_PENDING || !found.payload)
        return { Sent::FAILED, "no backup is waiting" };
    Line line(server_, make_world_);
    const BackupChoice choice = load_choice();
    Holds              holds;
    if (choice.boxed == found.box.created) holds = { choice.boxed_parts, choice.boxed_version };
    if (auto no = refused(line, holds)) return *no;
    if (line.to.uid != found.box.uid) return { Sent::FAILED, "the waiting backup is another server's" };
    outbox_box::Payload payload(homebrew_);
    FromBox             from(payload, found.box.size, watch, hold.held() == Held::YES);
    bool                later = false;
    const SentReply     reply = upload(line, homebrew_, from, found.box.size, found.box.print, holds, &later);
    if (!later) outbox_box::erase(homebrew_);
    return reply;
}

app_backup::Waiting AppBackups::collect()
{
    using How = app_backup::Waiting::How;
    app_backup::Waiting out;
    if (!outbox_box::there(homebrew_)) return out;
    const std::unique_lock one(outbox_box::lock(), std::try_to_lock);
    if (!one.owns_lock()) return out;   // being sent
    outbox_box::Hold hold(courier_, homebrew_);
    if (hold.held() == Held::BUSY) return out;
    const outbox_box::Read found = outbox_box::read(homebrew_);
    if (found.how == OUTBOX_NEWER) return out;
    if (found.how != OUTBOX_READ) {
        outbox_box::erase(homebrew_);   // a write cut short
        return out;
    }
    const Outbox& box = found.box;
    BackupChoice  choice = load_choice();
    out.server           = box.uid;
    if (box.state == OUTBOX_SENT) {
        if (choice.server == box.uid && box.done > choice.sent) {
            choice.sent  = box.done;
            choice.print = box.print;
            std::string why;
            if (!save_choice(choice, &why)) klog::warn("backup", "outbox: sent, but not noted: {}", why);
        }
        klog::info("backup", "outbox: the agent sent the waiting backup");
        out.how = How::SENT;
        out.at  = box.done;
    } else if (box.state == OUTBOX_FAILED) {
        klog::warn("backup", "outbox: the agent gave up");
        out.how    = How::FAILED;
        out.reason = reason_of(box.reason);
    } else {
        const SignInWorld world = make_world_();
        const int64_t     now = world.env ? world.env->clock.unix_seconds() : (int64_t)std::time(nullptr);
        const auto        key = vault_.current();
        const auto        id = key ? std::optional(key->id_text()) : std::nullopt;
        if (choice.server != box.uid || (id && std::string_view(id->data(), id->size()) != box.key_id)) {
            klog::info("backup", "outbox: the waiting backup is not wanted any more");
        } else if (now >= box.expires) {
            out.how    = How::FAILED;
            out.reason = app_backup::Waiting::Reason::EXPIRED;
        } else if (hold.held() == Held::YES && found.payload) {
            out.how   = How::WAITING;
            out.at    = box.created;
            out.print = box.print;
            return out;
        }
    }
    outbox_box::erase(homebrew_);
    return out;
}

Opened AppBackups::opened_how(const lantern::Error& e) const
{
    if (e.status() == 404 || e.status() == 410) return Opened::GONE;
    if (e.category() == lantern::Category::integrity || e.category() == lantern::Category::refused ||
        e.category() == lantern::Category::invalid_response)
        return Opened::DAMAGED;
    return opened_of(got_of(e));
}

OpenedReply AppBackups::open(const std::string& backup_id)
{
    std::optional<lantern::AppBackup> entry;
    {
        const std::lock_guard hold(lock_);
        if (const auto it = listed_.find(backup_id); it != listed_.end()) entry = it->second;
    }
    if (!entry) return { Opened::GONE, "", "" };
    const auto key = vault_.find(entry->encryption.key_id);
    if (!key) {
        klog::debug("backup", "open: its key is not on this console");
        return { Opened::OTHER_KEY, "", "" };
    }
    Line line(server_, make_world_);
    if (line.got != Got::OK) return { opened_of(line.got), line.why, "" };
    Collect    out;
    const auto done = line.to.client->open_app_backup(homebrew_, *entry, *key, out);
    if (!done) {
        const lantern::Error& e   = done.error();
        const Opened          how = this->opened_how(e);
        klog::warn("backup", "open: {}: {}", app_backup::name(how), plain(e));
        return { how, maintenance::reason(*line.to.client, e), "" };
    }
    klog::info("backup", "opened: {} bytes", out.text.size());
    return { Opened::OK, "", std::move(out.text) };
}

// A listed backup read in part, over a connection kept while it lasts.
struct Peek
{
    Peek(const Server& server, const std::function<SignInWorld()>& make_world) : line(server, make_world) {}
    Line                                   line;
    std::optional<lantern::AppBackupReader> reader;
    std::optional<lantern::Error>          error;   // why a read failed
    backup_pack::Index                     index;

    backup_pack::Fetch fetch()
    {
        return [this](uint64_t offset, size_t size, std::string* out) {
            out->resize(size);
            const auto got = reader->read(offset, std::as_writable_bytes(std::span(*out)));
            if (!got) error = got.error();
            return got && *got == size;
        };
    }
};

// The header, the last chunk and the index of a listed backup, on `peek`.
Opened AppBackups::peek_at(const std::string& backup_id, Peek& peek, std::string* why)
{
    std::optional<lantern::AppBackup> entry;
    {
        const std::lock_guard hold(lock_);
        if (const auto it = listed_.find(backup_id); it != listed_.end()) entry = it->second;
    }
    if (!entry) return Opened::GONE;
    const auto key = vault_.find(entry->encryption.key_id);
    if (!key) return Opened::OTHER_KEY;
    if (peek.line.got != Got::OK) {
        *why = peek.line.why;
        return opened_of(peek.line.got);
    }
    auto reader = peek.line.to.client->app_backup_reader(homebrew_, *entry, *key);
    if (!reader) {
        peek.error = reader.error();
    } else {
        peek.reader.emplace(std::move(*reader));
        if (backup_pack::open_index(peek.reader->size(), peek.fetch(), &peek.index) == backup_pack::Status::Ok) return Opened::OK;
    }
    if (!peek.error) return Opened::DAMAGED;
    *why = maintenance::reason(*peek.line.to.client, *peek.error);
    klog::warn("backup", "open in part: {}", plain(*peek.error));
    return this->opened_how(*peek.error);
}

LookedReply AppBackups::look(const std::string& backup_id)
{
    LookedReply reply;
    Peek        peek(server_, make_world_);
    reply.how = this->peek_at(backup_id, peek, &reply.detail);
    if (reply.how != Opened::OK) return reply;
    for (const backup_pack::Listed& file : peek.index.files) reply.files.push_back({ file.name, file.size });
    klog::debug("backup", "looked into: {} files", reply.files.size());
    return reply;
}

OpenedReply AppBackups::open(const std::string& backup_id, const std::set<std::string>& names)
{
    OpenedReply reply;
    Peek        peek(server_, make_world_);
    reply.how = this->peek_at(backup_id, peek, &reply.detail);
    if (reply.how != Opened::OK) return reply;
    backup_pack::Pack pack;
    if (backup_pack::read_files(peek.index, peek.fetch(), names, &pack) != backup_pack::Status::Ok) {
        reply.how = peek.error ? this->opened_how(*peek.error) : Opened::DAMAGED;
        if (peek.error) reply.detail = maintenance::reason(*peek.line.to.client, *peek.error);
        klog::warn("backup", "open in part: {}", app_backup::name(reply.how));
        return reply;
    }
    const std::time_t now = std::time(nullptr);
    std::tm           at{};
    localtime_r(&now, &at);
    reply.content = backup_pack::write(at, pack);
    if (reply.content.empty()) reply.how = Opened::DAMAGED;
    else klog::info("backup", "opened in part: {} files", pack.files.size());
    return reply;
}

ErasedReply AppBackups::erase(const std::string& backup_id)
{
    std::optional<lantern::AppBackup> entry;
    {
        const std::lock_guard hold(lock_);
        if (const auto it = listed_.find(backup_id); it != listed_.end()) entry = it->second;
    }
    if (!entry) return { Got::OK, "" };
    Line line(server_, make_world_);
    if (line.got != Got::OK) return { line.got, line.why };
    const auto done = line.to.client->delete_app_backup(*entry);
    if (!done && done.error().status() != 404) {
        klog::warn("backup", "erase: failed: {}", plain(done.error()));
        return { got_of(done.error()), maintenance::reason(*line.to.client, done.error()) };
    }
    klog::info("backup", "one erased");
    return { Got::OK, "" };
}

ErasedReply AppBackups::stop(bool erase)
{
    std::string why;
    // First, whatever the server answers: nothing more is sent.
    BackupChoice none;
    none.left_out = load_choice().left_out;
    if (!save_choice(none, &why)) return { Got::FAILED, why };
    if (outbox_box::there(homebrew_)) {
        const std::lock_guard one(outbox_box::lock());
        outbox_box::Hold      hold(courier_, homebrew_);
        if (hold.held() != Held::BUSY && outbox_box::read(homebrew_).how != OUTBOX_NEWER) outbox_box::erase(homebrew_);
    }
    klog::info("backup", "stopped, erase {}", erase);
    if (!erase) return { Got::OK, "" };
    Line line(server_, make_world_);
    if (line.got != Got::OK) return { line.got, line.why };
    const auto done = line.to.client->delete_app_backups(homebrew_);
    if (!done) {
        klog::warn("backup", "erase all: failed: {}", plain(done.error()));
        return { got_of(done.error()), maintenance::reason(*line.to.client, done.error()) };
    }
    klog::info("backup", "all erased");
    return { Got::OK, "" };
}

bool AppBackups::make_key(std::string* why)
{
    const SignInWorld world = make_world_();
    if (!world.env) {
        *why = world.problem;
        return false;
    }
    return vault_.make(world.env->random, why);
}

std::string AppBackups::phrase() const
{
    const auto key = vault_.current();
    if (!key) return "";
    const auto text = key->phrase();
    return { text.data(), text.size() };
}

recovery_phrase::Answer AppBackups::take_phrase(const std::string& typed, const std::string& key_id, std::string* why)
{
    const auto key = lantern::SaveKey::from_phrase(typed);
    if (!key) {
        klog::debug("backup", "a phrase typed that is not one");
        return Answer::WRONG;
    }
    const auto id = key->id_text();
    if (!key_id.empty() && std::string_view(id.data(), id.size()) != key_id) {
        klog::debug("backup", "a phrase typed of another key");
        return Answer::OTHER_KEY;
    }
    return vault_.add(*key, key_id.empty(), why) ? Answer::OK : Answer::FAILED;
}

}   // namespace lantern_kit

#endif   // the Lantern SDK
