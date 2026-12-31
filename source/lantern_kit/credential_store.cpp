// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#if __has_include(<lantern/client.hpp>)   // an app without the SDK compiles this file to nothing

#include "lantern_kit/credential_store.hpp"

#include <random>

#include <aurore/extern/nlohmann/json.hpp>

#include "app_id.h"
#include "util/klog.hpp"
#include "util/paths.hpp"
#include "util/secret_box.hpp"
#include "util/shared_json.hpp"

namespace lantern_kit
{
namespace
{
using json = nlohmann::json;

constexpr char HEX[] = "0123456789abcdef";

std::string to_hex(const lantern::KeySeed& seed)
{
    std::string out;
    for (const uint8_t b : seed) {
        out += HEX[b >> 4];
        out += HEX[b & 15];
    }
    return out;
}

int nibble(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; }

std::optional<lantern::KeySeed> seed_of(const std::string& hex)
{
    if (hex.size() != 64) return std::nullopt;
    lantern::KeySeed seed{};
    for (size_t i = 0; i < 32; i++) {
        const int hi = nibble(hex[2 * i]), lo = nibble(hex[2 * i + 1]);
        if (hi < 0 || lo < 0) return std::nullopt;
        seed[i] = (uint8_t)(hi << 4 | lo);
    }
    return seed;
}

std::string new_access()
{
    std::random_device rd;
    std::string        id;
    for (int i = 0; i < 16; i++)
        id += HEX[rd() & 15];
    return id;
}

// The file's object, or an empty one when it is absent or unreadable.
// `newer` tells a file of a later schema, which is never written over.
json read_root(const std::string& path, bool& newer)
{
    newer = false;
    std::string text;
    if (!paths::read_file(path, text)) {
        klog::debug("lantern", "credentials: no file yet");
        return json::object();
    }
    json root = json::parse(text, nullptr, false);
    if (!root.is_object()) {
        klog::warn("lantern", "credentials: file is not a JSON object ({} bytes), read as empty", text.size());
        return json::object();
    }
    const auto s = root.find("schema");
    if (s != root.end() && (!s->is_number_integer() || s->get<int64_t>() != CREDENTIALS_SCHEMA)) {
        newer = !s->is_number_integer() || s->get<int64_t>() > CREDENTIALS_SCHEMA;
        klog::warn("lantern", "credentials: schema not understood (newer={}), read as empty", newer);
        return json::object();
    }
    return root;
}

lantern::Result<void> write_root(const std::string& path, json root)
{
    root["schema"] = CREDENTIALS_SCHEMA;
    if (!paths::ensure_dir(path.substr(0, path.rfind('/')))) {
        klog::warn("lantern", "credentials: cannot create the data folder");
        return lantern::fail(lantern::Category::storage, "cannot create the data folder");
    }
    std::string why;
    if (!paths::atomic_write(path, root.dump(2) + "\n", &why)) {
        klog::warn("lantern", "credentials: write failed: {}", why);
        return lantern::fail(lantern::Category::storage, why);
    }
    klog::debug("lantern", "credentials: file written");
    return {};
}
}   // namespace

std::string credentials_file() { return shared_json::path("lantern"); }

lantern::Result<std::optional<lantern::Credentials>> FileCredentialStore::load(std::string_view uid, lantern::Allocator allocator)
{
    bool       newer = false;
    const json root  = read_root(path_, newer);
    const auto all   = root.find("servers");
    if (all == root.end() || !all->is_object()) {
        klog::verbose("lantern", "credentials load: no servers section");
        return std::optional<lantern::Credentials>{};
    }
    const auto it = all->find(std::string(uid));
    if (it == all->end() || !it->is_object()) {
        klog::verbose("lantern", "credentials load: no entry for this server ({} stored)", all->size());
        return std::optional<lantern::Credentials>{};
    }

    // A token this console cannot open (another console's, or changed) is
    // no token: the server is paired again.
    const auto sealed = it->find("token");
    if (sealed == it->end() || !sealed->is_string()) {
        klog::debug("lantern", "credentials load: entry has no token");
        return std::optional<lantern::Credentials>{};
    }
    const auto token = secret_box::open_shared(sealed->get<std::string>());
    if (!token || token->empty()) {
        klog::warn("lantern", "credentials load: the token cannot be opened on this console, pair again");
        return std::optional<lantern::Credentials>{};
    }

    lantern::Credentials c{allocator};
    c.token.assign(*token);
    if (const auto k = it->find("key"); k != it->end() && k->is_string()) {
        const auto seed = secret_box::open_shared(k->get<std::string>());
        if (!seed) {
            klog::warn("lantern", "credentials load: the device key cannot be opened");
            return std::optional<lantern::Credentials>{};
        }
        c.key = seed_of(*seed);
        if (!c.key) {
            klog::warn("lantern", "credentials load: the device key is malformed");
            return std::optional<lantern::Credentials>{};
        }
    }
    if (const auto p = it->find("spki"); p != it->end() && p->is_string()) {
        c.spki = lantern::digest_from_hex(p->get<std::string>());
        if (!c.spki) {
            klog::warn("lantern", "credentials load: the pinned key is malformed");
            return std::optional<lantern::Credentials>{};
        }
    }
    if (const auto o = it->find("origin"); o != it->end() && o->is_string()) c.origin.assign(o->get<std::string>());
    klog::debug("lantern", "credentials load: found (device key {}, pinned key {})", c.key.has_value(), c.spki.has_value());
    return std::optional<lantern::Credentials>{std::move(c)};
}

lantern::Result<void> FileCredentialStore::store(std::string_view uid, const lantern::Credentials& credentials)
{
    bool  newer = false;
    json  root  = read_root(path_, newer);
    if (newer) {
        klog::warn("lantern", "credentials store: refused, the file is from a newer " APP_NAME);
        return lantern::fail(lantern::Category::storage, "lantern.json is from a newer " APP_NAME);
    }
    const auto token = secret_box::seal_shared(std::string(credentials.token));
    if (!token) {
        klog::warn("lantern", "credentials store: cannot seal the token");
        return lantern::fail(lantern::Category::storage, "cannot seal the token");
    }

    json entry = json::object();
    // What this build does not know of the entry stays.
    if (root.contains("servers") && root["servers"].is_object()) {
        const auto old = root["servers"].find(std::string(uid));
        if (old != root["servers"].end() && old->is_object()) entry = *old;
    }
    // Another token is another access: apps forget what they agreed to for
    // the earlier one (lantern_kit/shared_servers).
    const auto before = entry.find("token");
    if (before == entry.end() || !before->is_string() || secret_box::open_shared(before->get<std::string>()) != std::string(credentials.token))
        entry["access"] = new_access();
    entry["token"] = *token;
    entry.erase("key");
    entry.erase("spki");
    entry.erase("origin");
    if (!credentials.origin.empty()) entry["origin"] = std::string(std::string_view(credentials.origin));
    if (credentials.key) {
        const auto key = secret_box::seal_shared(to_hex(*credentials.key));
        if (!key) {
            klog::warn("lantern", "credentials store: cannot seal the device key");
            return lantern::fail(lantern::Category::storage, "cannot seal the device key");
        }
        entry["key"] = *key;
    }
    if (credentials.spki) {
        const auto hex = lantern::to_hex(*credentials.spki);
        entry["spki"]  = std::string(hex.data(), hex.size());
    }
    if (!root.contains("servers") || !root["servers"].is_object()) root["servers"] = json::object();
    root["servers"][std::string(uid)] = entry;
    klog::info("lantern", "credentials stored ({} servers, device key {}, pinned key {})", root["servers"].size(),
               credentials.key.has_value(), credentials.spki.has_value());
    return write_root(path_, std::move(root));
}

lantern::Result<void> FileCredentialStore::erase(std::string_view uid)
{
    bool newer = false;
    json root  = read_root(path_, newer);
    if (newer) {
        klog::warn("lantern", "credentials erase: refused, the file is from a newer " APP_NAME);
        return lantern::fail(lantern::Category::storage, "lantern.json is from a newer " APP_NAME);
    }
    if (!root.contains("servers") || !root["servers"].is_object()) return {};
    // The device key outlives the token, on every way of erasing it (L-5.8-8). keep_key() may have written it
    // already, with an origin this entry lacks: that one stays.
    if (const auto it = root["servers"].find(std::string(uid)); it != root["servers"].end() && it->is_object() && it->contains("key")) {
        if (!root.contains("kept") || !root["kept"].is_object()) root["kept"] = json::object();
        if (it->contains("origin") || (!root["kept"].contains(std::string(uid)) && it->contains("spki"))) {
            json kept = json::object();
            for (const char* name : { "origin", "key", "spki" })
                if (it->contains(name)) kept[name] = (*it)[name];
            root["kept"][std::string(uid)] = std::move(kept);
        }
    }
    if (root["servers"].erase(std::string(uid)) == 0) {
        klog::debug("lantern", "credentials erase: nothing stored for this server");
        return {};
    }
    klog::info("lantern", "credentials erased ({} servers left)", root["servers"].size());
    return write_root(path_, std::move(root));
}

lantern::Result<std::optional<lantern::KeptKey>> FileCredentialStore::kept_key(std::string_view uid, lantern::Allocator allocator)
{
    bool       newer = false;
    const json root  = read_root(path_, newer);
    const auto all   = root.find("kept");
    if (all == root.end() || !all->is_object()) return std::optional<lantern::KeptKey>{};
    const auto it = all->find(std::string(uid));
    if (it == all->end() || !it->is_object()) return std::optional<lantern::KeptKey>{};
    const auto k = it->find("key");
    if (k == it->end() || !k->is_string()) return std::optional<lantern::KeptKey>{};
    const auto opened = secret_box::open_shared(k->get<std::string>());
    const auto seed   = opened ? seed_of(*opened) : std::nullopt;
    if (!seed) {   // another console's, or changed: a new key is made
        klog::warn("lantern", "credentials: the kept device key cannot be opened");
        return std::optional<lantern::KeptKey>{};
    }
    lantern::KeptKey kept{ allocator };
    kept.seed = *seed;
    if (const auto o = it->find("origin"); o != it->end() && o->is_string()) kept.origin.assign(o->get<std::string>());
    if (const auto p = it->find("spki"); p != it->end() && p->is_string()) kept.spki = lantern::digest_from_hex(p->get<std::string>());
    return std::optional<lantern::KeptKey>{ std::move(kept) };
}

lantern::Result<void> FileCredentialStore::keep_key(std::string_view uid, const lantern::KeptKey& key)
{
    bool newer = false;
    json root  = read_root(path_, newer);
    if (newer) {
        klog::warn("lantern", "credentials keep key: refused, the file is from a newer " APP_NAME);
        return lantern::fail(lantern::Category::storage, "lantern.json is from a newer " APP_NAME);
    }
    const auto seed = secret_box::seal_shared(to_hex(key.seed));
    if (!seed) return lantern::fail(lantern::Category::storage, "cannot seal the device key");
    if (!root.contains("kept") || !root["kept"].is_object()) root["kept"] = json::object();
    json entry    = json::object();
    entry["key"]  = *seed;
    if (!key.origin.empty()) entry["origin"] = std::string(std::string_view(key.origin));
    if (key.spki) {
        const auto hex = lantern::to_hex(*key.spki);
        entry["spki"]  = std::string(hex.data(), hex.size());
    }
    root["kept"][std::string(uid)] = std::move(entry);
    klog::debug("lantern", "credentials: device key kept for the next pairing");
    return write_root(path_, std::move(root));
}

}   // namespace lantern_kit

#endif   // the Lantern SDK
