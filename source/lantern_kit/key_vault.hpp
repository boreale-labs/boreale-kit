// key_vault — the key of the encrypted backups (the Lantern save key,
// SPEC.md § 9.4), one for the person and shared by every Boréale app of this
// console: a phrase to write down once, not one per app. It is in
// sd:/config/boreale/backup_key.json, sealed for this console
// (util/secret_box) as what the Boréale apps share: all of them open it. A key
// one app sealed for itself alone (development builds of December 2026) is
// sealed again for all the first time that app reads it.
//
// schema 1: `current` (the id of the key new backups are made with) and
// `keys`, each its `id` (the public key id of the protocol), the sealed
// `key`, and `checked` once the person showed they have its phrase. The
// earlier keys stay when another becomes the current one, to open the backups
// made with them. A newer file is read as none and never written
// over; what this build does not know is kept, and so is a key it cannot
// open (the SD card of another console).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <lantern/device_key.hpp>
#include <lantern/encrypted_save.hpp>

#include "util/app_backup.hpp"

namespace lantern_kit
{

constexpr int         VAULT_SCHEMA = 1;
constexpr size_t      VAULT_MAX_KEYS = 16;

class KeyVault
{
  public:
    KeyVault() : KeyVault(file()) {}
    explicit KeyVault(std::string path) : path_(std::move(path)) {}
    static std::string file();

    app_backup::Key state() const;
    // The current key; nothing unless state() is UNCHECKED or READY.
    std::optional<lantern::SaveKey> current() const;
    // The key of this id, current or not; nothing when it is not held here.
    std::optional<lantern::SaveKey> find(std::string_view key_id) const;
    // The ids this console can open.
    std::vector<std::string> held() const;

    // Each keeps the keys already there. False, with why, when the SD card or
    // the file refuses it.
    bool make(lantern::RandomSource& random, std::string* why);   // a new key, the current one
    // A key given back by its phrase (so checked): the current one when
    // `current`, or when this console has none it can open.
    bool add(const lantern::SaveKey& key, bool current, std::string* why);
    // The current key's phrase was checked with the person.
    bool set_checked(std::string* why);

  private:
    std::string path_;
};

}   // namespace lantern_kit
