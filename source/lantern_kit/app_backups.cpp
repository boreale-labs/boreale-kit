// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#if __has_include(<lantern/client.hpp>)   // an app without the SDK compiles this file to nothing

#include "lantern_kit/app_backups.hpp"

#include <algorithm>
#include <cstring>
#include <span>
#include <utility>

#include <lantern/hkdf.hpp>

#include "lantern_kit/backup_choice.hpp"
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
}   // namespace

app_backup::State AppBackups::load()
{
    app_backup::State state;
    state.key = vault_.state();
    Line line(server_, make_world_);
    state.got    = line.got;
    state.detail = line.why;
    if (line.got != Got::OK) {
        klog::warn("backup", "list: not connected: {}", server_space::name(line.got));
        return state;
    }
    lantern::Client& client = *line.to.client;
    state.offer = offer_of(client);
    if (const auto* server = client.server(); server && server->limits) {
        state.max_size = server->limits->app_backup_size.value_or(0);
        state.kept     = server->limits->app_backups_kept.value_or(0);
    }
    const BackupChoice choice = load_choice();
    state.agreed = !line.to.uid.empty() && choice.server == line.to.uid;
    state.last   = state.agreed ? choice.sent : 0;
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
    klog::info("backup", "the person agreed to this server");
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
    if (line.got != Got::OK) {
        klog::warn("backup", "send: not connected: {}", server_space::name(line.got));
        return { sent_of(line.got), line.why };
    }
    BackupChoice choice = load_choice();
    if (choice.server.empty() || choice.server != line.to.uid) {
        klog::warn("backup", "send: refused, the person did not agree to this server");
        return { Sent::FAILED, "this server was not agreed to" };
    }
    lantern::Client& client = *line.to.client;
    const Offer      offer = offer_of(client);
    if (offer != Offer::OPEN) {
        klog::warn("backup", "send: refused: {}", app_backup::name(offer));
        return { offer == Offer::CLOSED ? Sent::CLOSED : Sent::NOT_ALLOWED, "" };
    }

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
    Counted    counted(*sealed, sealed->size(), watch);
    const auto kept = client.send_app_backup(homebrew_, counted, sealed->size());
    if (!kept) {
        const lantern::Error& e = kept.error();
        Sent                  how = sent_of(got_of(e));
        if (e.category() == lantern::Category::limit) how = Sent::TOO_LARGE;
        else if (e.status() == 413) how = Sent::FULL;   // its size was within the limit it gives
        klog::warn("backup", "send: {}: {}", app_backup::name(how), plain(e));
        return { how, maintenance::reason(*line.to.client, e) };
    }
    choice.sent  = line.world.env->clock.unix_seconds();
    choice.print = parcel.print;
    std::string why;
    if (!save_choice(choice, &why)) klog::warn("backup", "send: sent, but not noted: {}", why);
    klog::info("backup", "sent: {} bytes", sealed->size());
    return { Sent::OK, "" };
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
        const lantern::Error& e = done.error();
        Opened                how = opened_of(got_of(e));
        if (e.status() == 404 || e.status() == 410) how = Opened::GONE;
        else if (e.category() == lantern::Category::integrity || e.category() == lantern::Category::refused ||
                 e.category() == lantern::Category::invalid_response)
            how = Opened::DAMAGED;
        klog::warn("backup", "open: {}: {}", app_backup::name(how), plain(e));
        return { how, maintenance::reason(*line.to.client, e), "" };
    }
    klog::info("backup", "opened: {} bytes", out.text.size());
    return { Opened::OK, "", std::move(out.text) };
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
    if (!save_choice({}, &why)) return { Got::FAILED, why };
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
