// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "sealed_box.h"

#include <stdio.h>
#include <string.h>

// The layout under the base64: nonce (16), ciphertext, tag (32).
#define NONCE 16
#define TAG   32

// Written through a volatile pointer: the compiler does not drop it.
static void wipe(void *p, size_t n)
{
    volatile u8 *b = (volatile u8 *)p;
    while (n--) *b++ = 0;
}

static int b64_value(char c)
{
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

// The bytes of `s` into `out`: their count, -1 for what is not base64 or does
// not fit. '=' only at the end; the bits left over pad the last byte: zeros,
// so that one box has one spelling.
static long unb64(const char *s, size_t len, u8 *out, size_t cap)
{
    u32    acc = 0;
    int    bits = 0;
    bool   padded = false;
    size_t n = 0;
    for (size_t i = 0; i < len; i++) {
        if (s[i] == '=') {
            padded = true;
            continue;
        }
        const int v = b64_value(s[i]);
        if (v < 0 || padded) return -1;
        acc = acc << 6 | (u32)v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            if (n >= cap) return -1;
            out[n++] = (u8)(acc >> bits);
        }
    }
    if (acc & ((1u << bits) - 1)) return -1;
    return (long)n;
}

// The key of one purpose: the HMAC of the console's with the id and the purpose.
static bool derive(const SealedCrypto *crypto, const char *id, const u8 key[16], const char *purpose, u8 out[32])
{
    char      text[SEALED_ID_MAX + 32];
    const int n = snprintf(text, sizeof text, "%s secret box: %s", id, purpose);
    if (n < 0 || (size_t)n >= sizeof text) return false;
    crypto->hmac_sha256(key, 16, text, (size_t)n, out);
    return true;
}

long sealed_box_open(const SealedCrypto *crypto, const char *id, const u8 key[16], const char *box, size_t box_len,
                     u8 *room, size_t cap)
{
    if (box_len < 3 || memcmp(box, "v1:", 3) || strlen(id) > SEALED_ID_MAX || cap < 2) return -1;
    // The tag is over "v1", the nonce and the ciphertext: "v1" first, the
    // box's bytes after it, so it is computed where they stand.
    const long got = unb64(box + 3, box_len - 3, room + 2, cap - 2);
    if (got < NONCE + TAG) {
        wipe(room, cap);
        return -1;
    }
    memcpy(room, "v1", 2);
    const size_t n = (size_t)got - NONCE - TAG;
    u8 *const    nonce = room + 2, *const data = nonce + NONCE;

    u8 enc[32], mac[32], tag[32];
    u8 diff = 1;
    if (derive(crypto, id, key, "encrypt", enc) && derive(crypto, id, key, "authenticate", mac)) {
        crypto->hmac_sha256(mac, sizeof mac, room, 2 + NONCE + n, tag);
        // Compared in constant time: how much of the tag matched says nothing.
        diff = 0;
        for (size_t i = 0; i < TAG; i++) diff |= (u8)(tag[i] ^ data[n + i]);
    }
    if (!diff) crypto->aes128_ctr(enc, nonce, data, n);
    wipe(enc, sizeof enc);
    wipe(mac, sizeof mac);
    wipe(tag, sizeof tag);
    if (diff) {
        wipe(room, cap);
        return -1;
    }
    memmove(room, data, n);
    wipe(room + n, cap - n);   // the '\0' after the secret, and no tag left
    return (long)n;
}
