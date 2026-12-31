// app_backups — an app's own backups on a Lantern server (SPEC.md § 9.5): what
// it holds of its user, encrypted on this console with the person's key
// (key_vault) and kept where the server cannot read it. Listed, sent, opened,
// erased; and whether the server offers them to this console at all.
//
// What the protocol asks of a client is held here, so that no screen can
// forget it: nothing is sent to a server the person did not say yes to, nor
// without a key whose phrase was checked with them; bytes whose answer was
// lost are sent again as they were, never encrypted anew; nothing comes out
// of a backup that does not open whole.
//
// Every call blocks: off the UI thread. Each connects for itself.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include <lantern/encrypted_save.hpp>
#include <lantern/lantern.hpp>

#include "lantern_kit/backup_offer.hpp"
#include "lantern_kit/key_vault.hpp"
#include "lantern_kit/outbox_box.hpp"
#include "lantern_kit/servers.hpp"
#include "lantern_kit/sign_in_attempt.hpp"
#include "util/app_backup.hpp"
#include "util/recovery_phrase.hpp"

namespace lantern_kit
{

// A backup being sent, kept until the server answers.
struct Parcel
{
    std::string content{};   // what the app holds, in clear: no token nor key in it
    std::string print{};     // what tells two contents apart, when the app's holds its own date
    // The ids of the kinds of data in `content`, and the app's version: told to the server only once the
    // person agreed. Empty: the app declares none.
    std::vector<std::string> parts{};
    std::string              version{};
    // Made at the first send, for the key of this id.
    std::optional<lantern::SaveHeader> header{};
    std::string                        key_id{};
};

struct SentReply
{
    app_backup::Sent how = app_backup::Sent::FAILED;
    std::string      detail{};
};
struct OpenedReply
{
    app_backup::Opened how = app_backup::Opened::FAILED;
    std::string        detail{};
    std::string        content{};   // OK only
};
struct LookedReply
{
    app_backup::Opened            how = app_backup::Opened::FAILED;
    std::string                   detail{};
    std::vector<app_backup::File> files{};   // OK only
};
struct ErasedReply
{
    server_space::Got got = server_space::Got::FAILED;
    std::string       detail{};
};

struct Peek;   // app_backups.cpp

class AppBackups
{
  public:
    // `homebrew`: the app's id on every server ("dev.boreale.playguard"), which
    // never changes: it is part of what its backups are encrypted with.
    // `courier`: how a backup is left for the console's agent to finish
    // (outbox_box); empty, it is sent from memory alone.
    AppBackups(Server server, std::string homebrew, std::function<SignInWorld()> make_world, KeyVault vault = KeyVault(),
               Courier courier = {})
        : server_(std::move(server)), homebrew_(std::move(homebrew)), make_world_(std::move(make_world)), vault_(std::move(vault)),
          courier_(std::move(courier))
    {
    }

    app_backup::State load();
    // The person said yes to this server, as load() last found it.
    bool        agree(std::string* why);
    // The parts their backups leave out, and, where the server asks (`tell`), whether it is told what
    // they hold, as load() last found it asking.
    bool        choose(const std::vector<std::string>& left_out, std::optional<bool> tell, std::string* why);
    // `watch`: told, on this thread, how far it is (ENCRYPT, SEND, CONFIRM).
    SentReply   send(Parcel& parcel, const std::function<void(const app_backup::Progress&)>& watch = {});
    // The waiting backup, as it is on the card, sent now.
    SentReply   send_waiting(const std::function<void(const app_backup::Progress&)>& watch = {});
    // What became of the waiting backup: notes one the agent sent, and drops
    // one that is not to be sent any more. Not while one is being sent.
    app_backup::Waiting collect();
    OpenedReply open(const std::string& backup_id);   // one load() listed
    // The same, in part: what it holds, then a backup of the files `names`
    // alone. Only the pieces those take are downloaded.
    LookedReply look(const std::string& backup_id);
    OpenedReply open(const std::string& backup_id, const std::set<std::string>& names);
    ErasedReply erase(const std::string& backup_id);
    // No more backups from this app to this server, said or not; then, when
    // `erase`, all it has of this app from every console.
    ErasedReply stop(bool erase);

    // The person's key.
    bool        make_key(std::string* why);
    std::string phrase() const;   // the current key's, "" without one
    bool        checked(std::string* why) { return vault_.set_checked(why); }
    // A phrase typed. `key_id`: the key it must give, "" for any (it then
    // becomes the current one).
    recovery_phrase::Answer take_phrase(const std::string& typed, const std::string& key_id, std::string* why);

  private:
    app_backup::Opened                  peek_at(const std::string& backup_id, Peek& peek, std::string* why);
    app_backup::Opened                  opened_how(const lantern::Error& e) const;
    Server                                  server_;
    std::string                             homebrew_;
    std::function<SignInWorld()>            make_world_;
    KeyVault                                vault_;
    Courier                                 courier_;
    std::mutex                              lock_;
    std::map<std::string, lantern::AppBackup> listed_;
    std::string                             uid_;
    app_backup::Asks                        asks_ = app_backup::Asks::NONE;
};

}   // namespace lantern_kit
