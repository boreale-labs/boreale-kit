// secret_box — a secret kept on the SD card only sealed for this console: a
// password, a token. "v1:" and base64 of a random 16-byte nonce, the secret
// encrypted with AES-128-CTR, and an HMAC-SHA256 of "v1", the nonce and the
// ciphertext (encrypt-then-MAC). It is opened by core/sealed_box.h, which the
// agent, in C, reads a box with too. The two keys are derived from the
// console's own key (core/device_key.h: spl's device-unique key on the
// Switch, a random file on a PC), so a copy of the SD card's files on
// another console or a PC opens nothing; open() refuses a box whose tag
// does not match (another console's, or changed). The keys also carry the
// app's id (APP_ID): an app that changed its name names the earlier one
// with add_former_id(), and reads and reseals what was sealed under it.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>

namespace secret_box
{

using Key = std::array<uint8_t, 16>;

// With `key` (the console's) and `nonce` (random; the tests give theirs).
std::string                seal(const std::string& secret, const Key& key, const std::array<uint8_t, 16>& nonce);
std::optional<std::string> open(const std::string& box, const Key& key);
bool                       is_sealed(const std::string& text);   // starts with "v1:"

// With the console's key and a random nonce; nothing when the console's
// key cannot be had (open: nor a box that is not this console's).
std::optional<std::string> seal(const std::string& secret);
std::optional<std::string> open(const std::string& box);

// An id the app had before (util/app_rename.hpp): open(box) then also opens
// what was sealed under it; seal() only ever uses APP_ID. Told once at
// start-up, before any thread.
void add_former_id(const std::string& id);

// As an app of that id would, with the console's key given.
std::string                seal_as(const std::string& id, const std::string& secret, const Key& key, const std::array<uint8_t, 16>& nonce);
std::optional<std::string> open_as(const std::string& id, const std::string& box, const Key& key);

// What every Boréale app of this console shares (the GitHub token, the
// recovery key of the backups): sealed under SHARED_ID with the console's key
// they have in common (BOREALE_KEY, core/device_key.h), and a random nonce.
// Nothing when the key cannot be had. A box made before that key was, with the
// app's own under the same id, still opens in the app that made it, and
// `reseal_it` says to seal it again, for the others to open it.
// Migration: goes from 2027-05 on (development builds of December 2026).
constexpr const char*      SHARED_ID = "boreale";   // SEALED_SHARED_ID (core/sealed_box.h)
std::optional<std::string> seal_shared(const std::string& secret);
std::optional<std::string> open_shared(const std::string& box, bool* reseal_it = nullptr);

// Each box of `text` (a file's: JSON or the box alone) sealed under a former
// id is sealed again under APP_ID, where it stands; every other byte stays
// as it is, so what the reader of the file does not know is kept. Nothing of
// a secret comes out but in a box.
struct Resealed
{
    std::string text;
    size_t      done       = 0;   // sealed again
    size_t      current    = 0;   // already under APP_ID
    size_t      unreadable = 0;   // another console's, damaged, or no box at all: left as they are
    bool        no_key     = false;   // the console's key cannot be had: nothing was looked at
};
Resealed reseal(const std::string& text);

}   // namespace secret_box
