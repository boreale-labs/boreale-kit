// sealed_box — opening a box of util/secret_box ("v1:…") in C, for what has no
// C++: the console's agent reads the access an app sealed (lantern.json).
// secret_box opens through it too, so there is one reader of the format; the
// boxes are sealed by secret_box alone.
//
// The AES-128-CTR and HMAC-SHA256 are the caller's: sealed_crypto_nx
// (sealed_box_nx.c, libnx's) on the console, util/aes and util/sha256 in
// secret_box. No allocation.
//
//     u8 key[16];
//     if (device_key_of(BOREALE_KEY, key)) …;
//     u8 room[SEALED_BOX_ROOM(sizeof box)];
//     const long n = sealed_box_open(&sealed_crypto_nx, SEALED_SHARED_ID, key,
//                                    box, strlen(box), room, sizeof room);
//     if (n >= 0) …;   // room holds the secret, '\0' ended: wipe it after use
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <stdbool.h>

#include "nx_types.h"

#ifdef __cplusplus
extern "C" {
#endif

// The id what our apps share is sealed under (secret_box::seal_shared), with
// the console's key of BOREALE_KEY (device_key.h).
#define SEALED_SHARED_ID "boreale"
// The longest id of a box.
#define SEALED_ID_MAX    64
// The room sealed_box_open needs for a box of `box_len` characters.
#define SEALED_BOX_ROOM(box_len) ((box_len) / 4 * 3 + 8)

typedef struct {
    void (*hmac_sha256)(const u8 *key, size_t key_len, const void *msg, size_t len, u8 out[32]);
    // In place, the counter block starting at `iv`.
    void (*aes128_ctr)(const u8 key[16], const u8 iv[16], u8 *data, size_t len);
} SealedCrypto;

#ifdef __SWITCH__
extern const SealedCrypto sealed_crypto_nx;
#endif

// The secret of `box`, sealed under `id` with `key`: its length, with a '\0'
// after it in `room` (of `cap` bytes), or -1 for what is no box, another
// key's or id's, a box changed or cut, or a room too small. On -1 nothing of
// the secret is left in `room`.
long sealed_box_open(const SealedCrypto *crypto, const char *id, const u8 key[16], const char *box, size_t box_len,
                     u8 *room, size_t cap);

#ifdef __cplusplus
}
#endif
