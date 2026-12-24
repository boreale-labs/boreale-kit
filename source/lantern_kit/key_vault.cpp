// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#if __has_include(<lantern/client.hpp>)   // an app without the SDK compiles this file to nothing

#include "lantern_kit/key_vault.hpp"

#include <algorithm>
#include <mutex>
#include <span>

#include <lantern/hkdf.hpp>

#include "util/json_util.hpp"
#include "util/klog.hpp"
#include "util/paths.hpp"
#include "util/secret_box.hpp"

namespace lantern_kit
{
namespace
{
using json = nlohmann::json;

// One reader or writer at a time: reading may seal a key again.
std::mutex s_lock;

void wipe(std::string& s) { lantern::secure_wipe(std::span(reinterpret_cast<uint8_t*>(s.data()), s.size())); }

std::string id_of(const lantern::SaveKey& key)
{
    const auto id = key.id_text();
    return { id.data(), id.size() };
}

// The file's object, an empty one when there is none. A damaged one is read
// as empty: put aside at the next write, never lost.
json read(const std::string& path, bool* newer, bool* damaged = nullptr)
{
    *newer = false;
    std::string text;
    json        root;
    if (!paths::read_file(path, text)) {
        klog::verbose("backup", "key vault: no file");
        if (damaged) *damaged = paths::exists_or_pending(path);
        return json::object();
    }
    if (!json_util::parse(text, &root) || !root.is_object()) {
        klog::warn("backup", "key vault: not a JSON object ({} bytes), read as empty", text.size());
        if (damaged) *damaged = true;
        return json::object();
    }
    if (json_util::newer_schema(root, VAULT_SCHEMA)) {
        klog::warn("backup", "key vault: of a newer app, left alone");
        *newer = true;
        return json::object();
    }
    return root;
}

const json* entry(const json& root, std::string_view id)
{
    if (id.empty()) return nullptr;
    if (const json* keys = json_util::array_at(root, "keys"))
        for (const json& k : *keys)
            if (json_util::string_at(k, "id") == id) return &k;
    return nullptr;
}

// The sealed key, when this console opens it and it is the key its id says.
// `alone` (when given) is set when only this app can open it.
std::optional<lantern::SaveKey> open(const json& k, bool* alone = nullptr)
{
    bool mine = false;
    auto raw  = secret_box::open_shared(json_util::string_at(k, "key"), &mine);
    if (mine && alone) *alone = true;
    if (!raw) {
        klog::debug("backup", "key vault: a key this console cannot open");
        return std::nullopt;
    }
    std::optional<lantern::SaveKey> key;
    if (lantern::SaveKeyBytes bytes; raw->size() == bytes.size()) {
        std::copy(raw->begin(), raw->end(), bytes.begin());
        key = lantern::SaveKey::from_bytes(bytes);
        lantern::secure_wipe(std::span<uint8_t>(bytes));
        if (id_of(*key) != json_util::string_at(k, "id")) key.reset();
    }
    wipe(*raw);
    if (!key) klog::warn("backup", "key vault: a key that is not what its id says");
    return key;
}

bool write(const std::string& path, json root, bool damaged, std::string* why)
{
    root["schema"] = VAULT_SCHEMA;
    if (damaged && !paths::put_aside(path)) klog::warn("backup", "key vault: the damaged file could not be put aside");
    if (!paths::ensure_dir(path.substr(0, path.rfind('/')))) {
        *why = "cannot create the folder of the key";
        klog::error("backup", "key vault: {}", *why);
        return false;
    }
    if (!paths::atomic_write(path, root.dump(2, ' ', false, json::error_handler_t::replace) + "\n", why)) {
        klog::error("backup", "key vault: not written: {}", *why);
        return false;
    }
    return true;
}

// Every key only this app can open, sealed again for all the Boréale apps.
// A file that cannot be written stays as it is: tried again next time.
void share(const std::string& path, json root)
{
    size_t done = 0;
    for (json& k : root["keys"]) {
        bool       alone = false;
        const auto key = open(k, &alone);
        if (!key || !alone) continue;
        std::string raw(key->bytes().begin(), key->bytes().end());
        const auto  sealed = secret_box::seal_shared(raw);
        wipe(raw);
        if (!sealed) continue;
        k["key"] = *sealed;
        done++;
    }
    std::string why;
    if (done && write(path, std::move(root), false, &why)) klog::info("backup", "key vault: {} key(s) sealed again for every Boreale app", done);
}

// open(), and share() when it was this app's alone.
std::optional<lantern::SaveKey> open_in(const std::string& path, const json& root, const json& k)
{
    bool alone = false;
    auto key = open(k, &alone);
    if (key && alone) share(path, root);
    return key;
}

bool put(const std::string& path, const lantern::SaveKey& key, bool checked, bool current, std::string* why)
{
    const std::lock_guard lock(s_lock);
    bool newer = false, damaged = false;
    json root = read(path, &newer, &damaged);
    if (newer) {
        *why = "backup_key.json is of a newer app";
        return false;
    }
    std::string raw(key.bytes().begin(), key.bytes().end());
    const auto  sealed = secret_box::seal_shared(raw);
    wipe(raw);
    if (!sealed) {
        *why = "the key cannot be sealed for this console";
        klog::error("backup", "key vault: {}", *why);
        return false;
    }
    const std::string id = id_of(key);
    if (!json_util::array_at(root, "keys")) root["keys"] = json::array();
    json& keys = root["keys"];
    auto  it = std::ranges::find_if(keys, [&](const json& k) { return json_util::string_at(k, "id") == id; });
    if (it == keys.end()) {
        if (keys.size() >= VAULT_MAX_KEYS) {
            *why = "too many keys are kept already";
            klog::error("backup", "key vault: {}", *why);
            return false;
        }
        keys.push_back(json::object());
        it = keys.end() - 1;
    }
    (*it)["id"]      = id;
    (*it)["key"]     = *sealed;
    (*it)["checked"] = checked || json_util::flag_at(*it, "checked");
    if (!current) {
        const json* now = entry(root, json_util::string_at(root, "current"));
        current         = !now || !open(*now);
    }
    if (current) root["current"] = id;
    const size_t count = keys.size();
    if (!write(path, std::move(root), damaged, why)) return false;
    klog::info("backup", "key vault: a key kept ({} in all, current {}, checked {})", count, current, checked);
    return true;
}
}   // namespace

std::string KeyVault::file()
{
    std::string root = paths::sd_root();
    if (!root.ends_with('/')) root += '/';
    return root + "config/boreale/backup_key.json";
}

app_backup::Key KeyVault::state() const
{
    const std::lock_guard lock(s_lock);
    bool        newer = false;
    const json  root = read(path_, &newer);
    if (newer) return app_backup::Key::NEWER;
    const json* k = entry(root, json_util::string_at(root, "current"));
    if (!k) return app_backup::Key::NONE;
    if (!open_in(path_, root, *k)) return app_backup::Key::UNREADABLE;
    return json_util::flag_at(*k, "checked") ? app_backup::Key::READY : app_backup::Key::UNCHECKED;
}

std::optional<lantern::SaveKey> KeyVault::current() const
{
    const std::lock_guard lock(s_lock);
    bool        newer = false;
    const json  root = read(path_, &newer);
    const json* k = entry(root, json_util::string_at(root, "current"));
    return k ? open_in(path_, root, *k) : std::nullopt;
}

std::optional<lantern::SaveKey> KeyVault::find(std::string_view key_id) const
{
    const std::lock_guard lock(s_lock);
    bool        newer = false;
    const json  root = read(path_, &newer);
    const json* k = entry(root, key_id);
    return k ? open_in(path_, root, *k) : std::nullopt;
}

std::vector<std::string> KeyVault::held() const
{
    const std::lock_guard lock(s_lock);
    bool                     newer = false;
    const json               root = read(path_, &newer);
    std::vector<std::string> ids;
    if (const json* keys = json_util::array_at(root, "keys"))
        for (const json& k : *keys)
            if (open(k)) ids.push_back(json_util::string_at(k, "id"));
    klog::debug("backup", "key vault: {} key(s) this console opens", ids.size());
    return ids;
}

bool KeyVault::make(lantern::RandomSource& random, std::string* why)
{
    const auto key = lantern::SaveKey::generate(random);
    if (!key) {
        *why = std::string(key.error().detail());
        klog::error("backup", "key vault: no key made: {}", *why);
        return false;
    }
    return put(path_, *key, false, true, why);
}

bool KeyVault::add(const lantern::SaveKey& key, bool current, std::string* why) { return put(path_, key, true, current, why); }

bool KeyVault::set_checked(std::string* why)
{
    const auto key = this->current();
    if (!key) {
        *why = "no key on this console";
        return false;
    }
    return put(path_, *key, true, true, why);
}

}   // namespace lantern_kit

#endif   // the Lantern SDK
