// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/secret_box.hpp"

#include <algorithm>
#include <cstring>
#include <random>
#include <vector>

#include "app_id.h"
#include "core/device_key.h"
#include "util/aes.hpp"
#include "util/sha256.hpp"

namespace secret_box
{
namespace
{
const char PREFIX[] = "v1:";

// Each key the HMAC of the console's with the app and its purpose
// ("the app secret box: encrypt"): one to encrypt, one to authenticate.
void derive(const std::string& id, const Key& key, Key* enc, std::array<uint8_t, 32>* mac)
{
    const auto e = hmac_sha256(key, id + " secret box: encrypt");
    std::memcpy(enc->data(), e.data(), 16);
    *mac = hmac_sha256(key, id + " secret box: authenticate");
}

std::vector<std::string>& former_ids()
{
    static std::vector<std::string> ids;
    return ids;
}

std::optional<std::string> open_former(const std::string& box, const Key& key)
{
    for (const std::string& id : former_ids())
        if (auto secret = open_as(id, box, key)) return secret;
    return std::nullopt;
}

bool b64_char(char c)
{
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '+' || c == '/' || c == '=';
}

std::string b64(const std::vector<uint8_t>& d)
{
    static const char T[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string       out;
    for (size_t i = 0; i < d.size(); i += 3) {
        const uint32_t v = (uint32_t)d[i] << 16 | (i + 1 < d.size() ? (uint32_t)d[i + 1] << 8 : 0) | (i + 2 < d.size() ? d[i + 2] : 0);
        out += T[v >> 18 & 63];
        out += T[v >> 12 & 63];
        out += i + 1 < d.size() ? T[v >> 6 & 63] : '=';
        out += i + 2 < d.size() ? T[v & 63] : '=';
    }
    return out;
}

std::optional<std::vector<uint8_t>> unb64(const std::string& s)
{
    std::vector<uint8_t> out;
    uint32_t             acc = 0;
    int                  bits = 0;
    size_t               pad = 0;
    for (char c : s) {
        int v;
        if (c >= 'A' && c <= 'Z')
            v = c - 'A';
        else if (c >= 'a' && c <= 'z')
            v = c - 'a' + 26;
        else if (c >= '0' && c <= '9')
            v = c - '0' + 52;
        else if (c == '+')
            v = 62;
        else if (c == '/')
            v = 63;
        else if (c == '=') {
            pad++;
            continue;
        } else
            return std::nullopt;
        if (pad) return std::nullopt;
        acc = acc << 6 | (uint32_t)v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back((uint8_t)(acc >> bits));
        }
    }
    // The bits left over pad the last byte: zeros, so that one box has one
    // spelling and a changed character never opens as the same bytes.
    if (acc & ((1u << bits) - 1)) return std::nullopt;
    return out;
}

std::array<uint8_t, 32> tag_of(const std::array<uint8_t, 32>& mac, const uint8_t* nonce, const uint8_t* data, size_t size)
{
    std::vector<uint8_t> m(PREFIX, PREFIX + 2);
    m.insert(m.end(), nonce, nonce + 16);
    m.insert(m.end(), data, data + size);
    return hmac_sha256(mac, m);
}

std::optional<Key> console_key()
{
    Key k;
    if (device_key(k.data()) != 0) return std::nullopt;
    return k;
}

// The one the Boréale apps have in common.
std::optional<Key> shared_key()
{
    Key k;
    if (device_key_of(BOREALE_KEY, k.data()) != 0) return std::nullopt;
    return k;
}

std::array<uint8_t, 16> random_nonce()
{
    std::array<uint8_t, 16> nonce;
    std::random_device      rd;
    for (auto& b : nonce)
        b = (uint8_t)rd();
    return nonce;
}
}   // namespace

bool is_sealed(const std::string& text) { return text.compare(0, 3, PREFIX) == 0; }

std::string seal(const std::string& secret, const Key& key, const std::array<uint8_t, 16>& nonce)
{
    return seal_as(APP_ID, secret, key, nonce);
}

std::string seal_as(const std::string& id, const std::string& secret, const Key& key, const std::array<uint8_t, 16>& nonce)
{
    Key                     enc;
    std::array<uint8_t, 32> mac;
    derive(id, key, &enc, &mac);
    std::vector<uint8_t> body(nonce.begin(), nonce.end());
    body.insert(body.end(), secret.begin(), secret.end());
    aes::Aes128Ctr(enc.data(), nonce.data()).crypt(std::span(body).subspan(16), 0);
    const auto tag = tag_of(mac, nonce.data(), body.data() + 16, secret.size());
    body.insert(body.end(), tag.begin(), tag.end());
    return PREFIX + b64(body);
}

std::optional<std::string> open(const std::string& box, const Key& key) { return open_as(APP_ID, box, key); }

std::optional<std::string> open_as(const std::string& id, const std::string& box, const Key& key)
{
    if (!is_sealed(box)) return std::nullopt;
    const auto body = unb64(box.substr(3));
    if (!body || body->size() < 16 + 32) return std::nullopt;
    Key                     enc;
    std::array<uint8_t, 32> mac;
    derive(id, key, &enc, &mac);
    const size_t n = body->size() - 48;
    const auto   tag = tag_of(mac, body->data(), body->data() + 16, n);
    // Compared in constant time: how much of the tag matched says nothing.
    uint8_t diff = 0;
    for (size_t i = 0; i < 32; i++)
        diff |= (uint8_t)(tag[i] ^ (*body)[16 + n + i]);
    if (diff) return std::nullopt;
    std::string out(body->begin() + 16, body->begin() + 16 + (long)n);
    aes::Aes128Ctr(enc.data(), body->data()).crypt({(uint8_t*)out.data(), out.size()}, 0);
    return out;
}

std::optional<std::string> seal(const std::string& secret)
{
    const auto key = console_key();
    if (!key) return std::nullopt;
    return seal(secret, *key, random_nonce());
}

std::optional<std::string> seal_shared(const std::string& secret)
{
    const auto key = shared_key();
    if (!key) return std::nullopt;
    return seal_as(SHARED_ID, secret, *key, random_nonce());
}

std::optional<std::string> open(const std::string& box)
{
    const auto key = console_key();
    if (!key) return std::nullopt;
    if (auto secret = open(box, *key)) return secret;
    return open_former(box, *key);
}

std::optional<std::string> open_shared(const std::string& box, bool* reseal_it)
{
    if (reseal_it) *reseal_it = false;
    if (const auto key = shared_key())
        if (auto secret = open_as(SHARED_ID, box, *key)) return secret;
    const auto own = console_key();
    if (!own) return std::nullopt;
    auto secret = open_as(SHARED_ID, box, *own);
    if (secret && reseal_it) *reseal_it = true;
    return secret;
}

void add_former_id(const std::string& id)
{
    auto& ids = former_ids();
    if (!id.empty() && id != APP_ID && std::find(ids.begin(), ids.end(), id) == ids.end()) ids.push_back(id);
}

Resealed reseal(const std::string& text)
{
    Resealed r;
    if (text.find(PREFIX) == std::string::npos) {
        r.text = text;
        return r;
    }
    const auto key = console_key();
    if (!key) {
        r.text   = text;
        r.no_key = true;
        return r;
    }
    size_t from = 0;   // copied up to here
    for (size_t at = text.find(PREFIX); at != std::string::npos; at = text.find(PREFIX, at)) {
        size_t end = at + sizeof(PREFIX) - 1;
        while (end < text.size() && b64_char(text[end])) end++;
        // Inside a word ("rev1:…"): no box starts there.
        if (at > 0 && b64_char(text[at - 1])) {
            at = end;
            continue;
        }
        const std::string box = text.substr(at, end - at);
        if (open(box, *key))
            r.current++;
        else if (const auto secret = open_former(box, *key)) {
            const auto again = seal(*secret);
            if (again) {
                r.text.append(text, from, at - from).append(*again);
                from = end;
                r.done++;
            } else
                r.unreadable++;
        } else
            r.unreadable++;
        at = end;
    }
    r.text.append(text, from);
    return r;
}

}   // namespace secret_box
