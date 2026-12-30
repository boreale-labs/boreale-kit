// core/sealed_box.c: it opens the boxes another implementation made (the
// vectors of tests/secret_box, python3's hmac and pyca/cryptography), refuses
// another key or id and any change, and leaves nothing of a secret in the room
// it was given when it refuses or has none.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include <algorithm>
#include <cstring>
#include <span>
#include <string>
#include <vector>

#include "check.h"
#include "core/sealed_box.h"
#include "util/aes.hpp"
#include "util/sha256.hpp"

namespace
{
void hmac(const u8* key, size_t key_len, const void* msg, size_t len, u8 out[32])
{
    const auto mac = hmac_sha256(std::span(key, key_len), std::span((const uint8_t*)msg, len));
    std::memcpy(out, mac.data(), mac.size());
}
void ctr(const u8 key[16], const u8 iv[16], u8* data, size_t len) { aes::Aes128Ctr(key, iv).crypt({ data, len }, 0); }
const SealedCrypto CRYPTO = { hmac, ctr };

const u8          KEY[16] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 };
const std::string SECRET  = "hunter2: a password";
const std::string PLAYGUARD_BOX =
    "v1:EBESExQVFhcYGRobHB0eH9NZ5ZSg4/CgfuzIAzQcgdyt62w0Ali7O4KvMtQS+X2Zbc2uoWGnDveFb0Ye6eXA1fvoNA==";

long open(const std::string& box, std::vector<u8>& room, const char* id = "playguard", const u8* key = KEY)
{
    room.assign(SEALED_BOX_ROOM(box.size()), 0xaa);
    return sealed_box_open(&CRYPTO, id, key, box.data(), box.size(), room.data(), room.size());
}

bool empty(const std::vector<u8>& room)
{
    return std::all_of(room.begin(), room.end(), [](u8 b) { return b == 0 || b == 0xaa; });
}

void test_known()
{
    std::vector<u8> room;
    const long      n = open(PLAYGUARD_BOX, room);
    REQUIRE(n == (long)SECRET.size());
    CHECK(std::string((const char*)room.data()) == SECRET);
    // Nothing after the secret but zeros: no tag, no ciphertext left.
    CHECK(std::all_of(room.begin() + n, room.end(), [](u8 b) { return b == 0; }));
}

void test_refused()
{
    std::vector<u8> room;
    u8              other[16];
    std::memcpy(other, KEY, 16);
    other[15] ^= 1;
    CHECK(open(PLAYGUARD_BOX, room, "playguard", other) == -1 && empty(room));
    CHECK(open(PLAYGUARD_BOX, room, SEALED_SHARED_ID) == -1 && empty(room));
    CHECK(open(PLAYGUARD_BOX, room, std::string(SEALED_ID_MAX + 1, 'a').c_str()) == -1);
    for (size_t i = 3; i < PLAYGUARD_BOX.size() - 2; i++) {
        std::string bad = PLAYGUARD_BOX;
        bad[i] = bad[i] == 'A' ? 'B' : 'A';
        CHECK(open(bad, room) == -1);
    }
    for (size_t n = 0; n < PLAYGUARD_BOX.size(); n += 7)
        CHECK(open(PLAYGUARD_BOX.substr(0, n), room) == -1);
    CHECK(open("hunter2", room) == -1);
    CHECK(open("v1:not base64!", room) == -1);
    CHECK(open("v1:====", room) == -1);
    CHECK(open(PLAYGUARD_BOX + "AAAA", room) == -1);
    CHECK(open(PLAYGUARD_BOX + std::string(1, '\0'), room) == -1);
    // A room too small for it: nothing written past it (the sanitizer watches).
    for (size_t cap = 0; cap < 2 + 16 + SECRET.size() + 32; cap++) {
        std::vector<u8> small(cap, 0xaa);
        CHECK(sealed_box_open(&CRYPTO, "playguard", KEY, PLAYGUARD_BOX.data(), PLAYGUARD_BOX.size(), small.data(), cap) == -1);
        CHECK(empty(small));
    }
}
}   // namespace

int main()
{
    test_known();
    test_refused();
    return CHECK_DONE("sealed box: known answer, wrong key and id, changed and cut boxes, a small room passed");
}
