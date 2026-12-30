// The console's AES and HMAC for sealed_box: libnx's, on the CPU's
// instructions.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include <switch.h>

#include "sealed_box.h"

static void hmac(const u8 *key, size_t key_len, const void *msg, size_t len, u8 out[32])
{
    hmacSha256CalculateMac(out, key, key_len, msg, len);
}

static void ctr(const u8 key[16], const u8 iv[16], u8 *data, size_t len)
{
    Aes128CtrContext ctx;
    aes128CtrContextCreate(&ctx, key, iv);
    aes128CtrCrypt(&ctx, data, data, len);
    volatile u8 *b = (volatile u8 *)&ctx;   // the key schedule
    for (size_t i = 0; i < sizeof ctx; i++) b[i] = 0;
}

const SealedCrypto sealed_crypto_nx = { hmac, ctr };
