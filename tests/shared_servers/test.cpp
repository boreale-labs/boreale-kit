// source/lantern_kit/shared_servers.cpp: what an app kept for itself moved
// into sd:/config/boreale/ (sealed for all the apps, a server both have listed
// once, the narrower access left to be withdrawn), a server another app
// removed not brought back, files of a newer version left where they are, and
// the accesses another app changed told.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include <algorithm>

#include <aurore/extern/nlohmann/json.hpp>

#include "app_id.h"
#include "check.h"
#include "fake_device_key.hpp"
#include "fs.hpp"
#include "lantern_kit/servers.hpp"
#include "lantern_kit/shared_servers.hpp"
#include "temp_dir.hpp"
#include "util/paths.hpp"
#include "util/secret_box.hpp"
#include "util/shared_json.hpp"

using namespace lantern_kit;
using nlohmann::json;

namespace
{
std::string own(const char* name) { return paths::data_dir() + "/" + name; }
std::string shared(const char* name) { return shared_json::path(name); }

json read(const std::string& path)
{
    std::string text;
    if (!paths::read_file(path, text)) return nullptr;
    return json::parse(text, nullptr, false);
}

void put(const std::string& path, const std::string& text)
{
    CHECK(paths::ensure_dir(path.substr(0, path.rfind('/'))));
    CHECK(paths::atomic_write(path, text));
}

// What an app of this console wrote for itself, sealed with its own key.
std::string own_box(const std::string& secret)
{
    u8 key[16];
    device_key(key);
    secret_box::Key k;
    std::copy_n(key, 16, k.begin());
    return secret_box::seal(secret, k, {});
}

Server server(const char* id, const char* uid, const char* url, std::vector<std::string> asked = {})
{
    Server s;
    s.id = id;
    s.name = std::string("name ") + id;
    s.wan_url = url;
    s.uid = uid;
    s.asked = std::move(asked);
    return s;
}

// The files of an app that kept its own, `token` per server.
void keep_own(const std::vector<Server>& servers, const std::vector<std::pair<std::string, std::string>>& tokens)
{
    json root = json::parse(servers_to_json(servers));
    root["device"] = std::string(APP_NAME) + " K7QM";
    put(own("servers.json"), root.dump());
    json all = json::object();
    for (const auto& [uid, token] : tokens)
        all[uid] = { { "token", own_box(token) }, { "later", true } };
    put(own("lantern.json"), json{ { "schema", 1 }, { "servers", all } }.dump());
}

std::string token_of(const char* file, const std::string& uid)
{
    const json root = read(shared(file));
    if (!root.is_object() || !root.contains("servers") || !root["servers"].contains(uid)) return "";
    return secret_box::open_shared(root["servers"][uid].value("token", "")).value_or("<closed>");
}

void test_two_apps()
{
    TempDir tmp("shared_servers", TempDir::Enter);
    fake_console::app = "First";
    keep_own({ server("a1", "uid-a", "https://a.example.org", { "messages" }) }, { { "uid-a", "token-first" } });
    const Shared one = share_servers();
    CHECK(one.renamed.empty() && one.replaced.empty());
    CHECK(!fs::exists(own("servers.json")) && !fs::exists(own("lantern.json")));
    CHECK(load_servers().size() == 1 && load_device_name() == std::string(APP_NAME) + " K7QM");
    CHECK(token_of("lantern", "uid-a") == "token-first");
    CHECK(read(shared("lantern"))["servers"]["uid-a"]["later"] == true);   // unknown keys kept

    // Another app: the same server under its own id, with more rights, and one more.
    fake_console::app = "Second";
    keep_own({ server("z9", "uid-a", "https://a.example.org", { "messages", "library" }), server("b2", "uid-b", "https://b.example.org") },
             { { "uid-a", "token-second" }, { "uid-b", "token-b" } });
    const Shared two = share_servers();
    CHECK(two.renamed == (std::vector<std::pair<std::string, std::string>>{ { "z9", "a1" } }));
    const auto all = load_servers();
    CHECK(all.size() == 2 && all[0].id == "a1" && all[0].asked.size() == 2 && all[1].id == "b2");
    CHECK(token_of("lantern", "uid-a") == "token-second" && token_of("lantern", "uid-b") == "token-b");
    CHECK(token_of("lantern-leaving", "uid-a") == "token-first");   // its server is told
    // Every app opens them.
    fake_console::app = "First";
    CHECK(token_of("lantern", "uid-a") == "token-second");

    // A third one with a narrower access: the shared one stays.
    keep_own({ server("c3", "uid-a", "https://a.example.org") }, { { "uid-a", "token-third" } });
    const Shared three = share_servers();
    CHECK(three.replaced == std::vector<std::string>{ "uid-a" });
    CHECK(token_of("lantern", "uid-a") == "token-second" && token_of("lantern-leaving", "uid-a") == "token-third");
    CHECK(share_servers().renamed.empty());   // nothing of its own left
}

void test_removed_is_not_brought_back()
{
    TempDir tmp("shared_servers_removed", TempDir::Enter);
    fake_console::app = "First";
    std::string why;
    CHECK(save_servers({ server("a1", "uid-a", "https://a.example.org"), server("n1", "", "https://n.example.org") }, &why));
    CHECK(save_servers({}, &why));
    keep_own({ server("z9", "uid-a", "https://a.example.org"), server("n2", "", "https://n.example.org") }, { { "uid-a", "token-old" } });
    CHECK(share_servers().renamed.empty());
    CHECK(load_servers().empty() && !fs::exists(own("servers.json")));
    CHECK(token_of("lantern", "uid-a").empty() && token_of("lantern-leaving", "uid-a") == "token-old");
    // Added again, it is no longer marked as removed.
    CHECK(save_servers({ server("a2", "uid-a", "https://a.example.org") }, &why));
    CHECK(read(servers_file())["removed"].size() == 1);
}

void test_signed_out_is_not_signed_in_again()
{
    TempDir tmp("shared_servers_signed_out", TempDir::Enter);
    fake_console::app = "First";
    std::string why;
    CHECK(save_servers({ server("a1", "uid-a", "https://a.example.org") }, &why));
    CHECK(save_servers({ server("a1", "", "https://a.example.org") }, &why));   // signed out, still listed
    keep_own({ server("z9", "uid-a", "https://a.example.org") }, { { "uid-a", "token-old" } });
    const Shared out = share_servers();
    CHECK(out.replaced == std::vector<std::string>{ "uid-a" });
    CHECK(load_servers().size() == 1 && load_servers()[0].uid.empty());
    CHECK(token_of("lantern", "uid-a").empty() && token_of("lantern-leaving", "uid-a") == "token-old");
}

void test_left_alone()
{
    TempDir tmp("shared_servers_newer", TempDir::Enter);
    fake_console::app = "First";
    keep_own({ server("a1", "uid-a", "https://a.example.org") }, { { "uid-a", "token-a" } });
    // A newer version wrote the shared list: nothing moves.
    put(servers_file(), R"({"schema":9,"servers":[]})");
    CHECK(share_servers().renamed.empty());
    CHECK(fs::exists(own("servers.json")) && fs::exists(own("lantern.json")) && read(servers_file())["schema"] == 9);
    std::remove(servers_file().c_str());
    // No key: nothing moves either.
    fake_console::no_key = true;
    share_servers();
    CHECK(fs::exists(own("servers.json")) && !fs::exists(servers_file()));
    fake_console::no_key = false;
    // The app's own file of another version stays where it is.
    put(own("servers.json"), R"({"servers":[{"url":"x"}]})");
    share_servers();
    CHECK(fs::exists(own("servers.json")) && !fs::exists(servers_file()));
}

void test_stale_accesses()
{
    TempDir tmp("shared_servers_stale", TempDir::Enter);
    const auto write = [](const json& servers) { put(shared("lantern"), json{ { "schema", 1 }, { "servers", servers } }.dump()); };
    CHECK(stale_accesses().empty() && !fs::exists(accesses_file()));
    write({ { "uid-a", { { "access", "1" } } }, { "uid-b", { { "access", "2" } } } });
    CHECK(stale_accesses().empty());   // seen for the first time
    CHECK(has_access("uid-a") && !has_access("uid-c"));
    write({ { "uid-a", { { "access", "9" } } } });   // signed in again, and b removed
    auto stale = stale_accesses();
    std::ranges::sort(stale);
    CHECK(stale == (std::vector<std::string>{ "uid-a", "uid-b" }));
    CHECK(stale_accesses().empty());
}

void test_companions()
{
    TempDir tmp("shared_servers_companions", TempDir::Enter);
    put(shared("companions"), R"({"schema":1,"lists":[{"by":"a","at":1,"items":[]}],"refused":[{"uid":"r1","name":"one"}]})");
    put(own("companions.json"), R"({"schema":1,"lists":[{"by":"a","at":2,"items":[]}],"refused":[{"uid":"r1"},{"uid":"r2","name":"two"}]})");
    share_servers();
    const json all = read(shared("companions"));
    CHECK(all["lists"].size() == 1 && all["refused"].size() == 2 && !fs::exists(own("companions.json")));
}
}   // namespace

int main()
{
    test_two_apps();
    test_removed_is_not_brought_back();
    test_signed_out_is_not_signed_in_again();
    test_left_alone();
    test_stale_accesses();
    test_companions();
    return CHECK_DONE("shared_servers");
}
