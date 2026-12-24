// source/lantern_kit/key_vault.cpp: the recovery key both apps share, sealed
// for this console (`schema`: absent, newer, unknown keys).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include <algorithm>
#include <regex>

#include "check.h"
#include "fake_device_key.hpp"
#include "fs.hpp"
#include "lantern_kit/key_vault.hpp"
#include "temp_dir.hpp"
#include "util/secret_box.hpp"

using namespace lantern_kit;
using app_backup::Key;

namespace
{
// A key's 32 bytes differ from one call to the next.
struct Random final : lantern::RandomSource
{
    uint8_t               seed = 1;
    lantern::Result<void> fill(std::span<std::uint8_t> out) override
    {
        for (size_t i = 0; i < out.size(); i++) out[i] = (uint8_t)(i * 31 + seed);
        seed++;
        return {};
    }
};

std::string id_of(const lantern::SaveKey& key)
{
    const auto id = key.id_text();
    return { id.data(), id.size() };
}

lantern::SaveKey key_of(uint8_t first)
{
    lantern::SaveKeyBytes bytes{};
    for (size_t i = 0; i < bytes.size(); i++) bytes[i] = (uint8_t)(first + i);
    return lantern::SaveKey::from_bytes(bytes);
}

void test_life(const std::string& path)
{
    Random      random;
    std::string why;
    KeyVault    vault(path);
    CHECK(vault.state() == Key::NONE && !vault.current() && vault.held().empty() && !vault.set_checked(&why));

    CHECK(vault.make(random, &why) && vault.state() == Key::UNCHECKED);
    const auto first = vault.current();
    REQUIRE(first);
    CHECK(vault.set_checked(&why) && vault.state() == Key::READY && id_of(*vault.current()) == id_of(*first));

    // Neither the key nor its phrase is in the file.
    const std::string text = fs::read(path);
    const auto        phrase = first->phrase();
    CHECK(text.find(std::string(phrase.data(), phrase.size())) == std::string::npos);
    CHECK(text.find(std::string(first->bytes().begin(), first->bytes().end())) == std::string::npos);
    CHECK(text.find("\"schema\": 1") != std::string::npos);

    // Another one's phrase given to read its backups: the current one stays.
    const auto other = key_of(0x40);
    CHECK(vault.add(other, false, &why) && id_of(*vault.current()) == id_of(*first) && vault.held().size() == 2);
    CHECK(vault.find(id_of(other)) && !vault.find("nothing") && !vault.find(""));
    CHECK(vault.add(other, true, &why) && id_of(*vault.current()) == id_of(other) && vault.held().size() == 2);
    // A new one keeps those from before, to open what they sealed.
    CHECK(vault.make(random, &why) && vault.state() == Key::UNCHECKED && vault.held().size() == 3 && vault.find(id_of(*first)));

    for (uint8_t i = 0; vault.held().size() < VAULT_MAX_KEYS; i++) REQUIRE(vault.add(key_of((uint8_t)(0x60 + i)), false, &why));
    CHECK(!vault.make(random, &why) && !why.empty() && vault.held().size() == VAULT_MAX_KEYS);
}

void test_schema(const std::string& path)
{
    Random      random;
    std::string why;
    KeyVault    vault(path);
    const std::string newer = R"({"schema":2,"current":"x","keys":[]})";
    fs::write(path, newer);
    CHECK(vault.state() == Key::NEWER && !vault.current() && !vault.make(random, &why) && !vault.add(key_of(1), true, &why));
    CHECK(fs::read(path) == newer);

    fs::write(path, R"({"later":7,"keys":[{"id":"x","key":"v1:zz","note":"kept"}]})");
    CHECK(vault.state() == Key::NONE && vault.make(random, &why));
    const std::string text = fs::read(path);
    CHECK(text.find("\"later\"") != std::string::npos && text.find("\"note\"") != std::string::npos);

    // Damaged: read as none, and the bytes kept beside before a new file is written.
    fs::write(path, "{ damaged");
    CHECK(vault.state() == Key::NONE && vault.make(random, &why) && vault.state() == Key::UNCHECKED);
}

// An SD card moved to another console: its key does not open there, and the
// phrase gives it back under the same id.
void test_other_console(const std::string& path)
{
    Random      random;
    std::string why;
    KeyVault    vault(path);
    fs::write(path, "{}");
    const auto key = key_of(9);
    REQUIRE(vault.add(key, true, &why));
    std::string text = fs::read(path);
    const auto  sealed = secret_box::seal(std::string(32, 'k'));   // of another app: not under the shared name
    REQUIRE(sealed);
    text = std::regex_replace(text, std::regex("\"key\": \"[^\"]*\""), "\"key\": \"" + *sealed + "\"");
    fs::write(path, text);
    CHECK(vault.state() == Key::UNREADABLE && !vault.current() && vault.held().empty());
    CHECK(vault.add(key, false, &why) && vault.state() == Key::READY && vault.held().size() == 1);

    // A box that opens to another key than its id says is not used.
    const auto swapped = secret_box::seal_shared(std::string(32, 'k'));
    REQUIRE(swapped);
    fs::write(path, std::regex_replace(fs::read(path), std::regex("\"key\": \"[^\"]*\""), "\"key\": \"" + *swapped + "\""));
    CHECK(vault.state() == Key::UNREADABLE);
}

// One phrase for all the apps: the key one made opens in another. One sealed
// with its app's own key (December 2026) opens in that app only, which seals
// it again for all.
void test_every_app(const std::string& path)
{
    Random      random;
    std::string why;
    KeyVault    vault(path);
    REQUIRE(vault.make(random, &why));
    const std::string id = id_of(*vault.current());
    fake_console::app    = "Another";
    CHECK(vault.state() == Key::UNCHECKED && id_of(*vault.current()) == id);

    const auto      key = key_of(9);
    secret_box::Key own;
    REQUIRE(device_key(own.data()) == 0);
    const std::string alone = secret_box::seal_as(secret_box::SHARED_ID, std::string(key.bytes().begin(), key.bytes().end()), own, {});
    fs::write(path, R"({"schema":1,"current":")" + id_of(key) + R"(","later":7,"keys":[{"id":")" + id_of(key) + R"(","key":")" + alone + R"(","checked":true}]})");
    const std::string before = fs::read(path);
    fake_console::app = APP_NAME;
    CHECK(vault.state() == Key::UNREADABLE && fs::read(path) == before);
    fake_console::app = "Another";
    CHECK(vault.state() == Key::READY && fs::read(path).find(alone) == std::string::npos && fs::read(path).find("\"later\"") != std::string::npos);
    fake_console::app = APP_NAME;
    CHECK(vault.state() == Key::READY && id_of(*vault.current()) == id_of(key));
}
}   // namespace

int main()
{
    TempDir           tmp("key_vault", TempDir::Enter);
    const std::string dir = tmp.path();
    test_life(dir + "/a/backup_key.json");
    test_schema(dir + "/b/backup_key.json");
    test_other_console(dir + "/c/backup_key.json");
    test_every_app(dir + "/d/backup_key.json");
    CHECK(KeyVault::file().ends_with("/config/boreale/backup_key.json"));
    CHECK(tmp.remove());
    return CHECK_DONE("key vault: made, checked, several kept, none in clear, newer schema, damaged, another console's passed");
}
