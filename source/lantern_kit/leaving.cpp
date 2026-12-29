// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#if __has_include(<lantern/client.hpp>)   // an app without the SDK compiles this file to nothing

#include "lantern_kit/leaving.hpp"

#include <cstdio>
#include <ctime>

#include <aurore/extern/nlohmann/json.hpp>

#include "lantern_kit/credential_store.hpp"
#include "util/klog.hpp"
#include "util/paths.hpp"
#include "util/shared_json.hpp"

namespace lantern_kit
{
namespace
{
using json = nlohmann::json;

// The file's object; not one when it is absent, damaged or of another schema.
json read_file()
{
    std::string text;
    if (!paths::read_file(leaving_file(), text)) return nullptr;
    json root = json::parse(text, nullptr, false);
    const bool ours = root.is_object() && root.value("schema", json()) == json(CREDENTIALS_SCHEMA) && root.contains("servers") && root["servers"].is_object();
    return ours ? root : json(nullptr);
}

std::string text_at(const json& entry, const char* key)
{
    const auto it = entry.find(key);
    return it != entry.end() && it->is_string() ? it->get<std::string>() : "";
}
}   // namespace

std::string leaving_file() { return shared_json::path("lantern-leaving"); }

bool keep_leaving(const Server& server, const lantern::Credentials& credentials, int64_t now, std::string* why)
{
    FileCredentialStore store(leaving_file());
    if (const auto stored = store.store(server.uid, credentials); !stored) {
        *why = std::string(stored.error().detail());
        return false;
    }
    json root = read_file();
    if (!root.is_object() || !root["servers"].contains(server.uid)) {
        *why = "the sign-out kept could not be read back";
        return false;
    }
    json& entry      = root["servers"][server.uid];
    entry["lan_url"] = server.lan_url;
    entry["wan_url"] = server.wan_url;
    entry["since"]   = now;
    if (!paths::atomic_write(leaving_file(), root.dump(2) + "\n", why)) return false;
    klog::info("lantern", "sign-out kept: the server is told once its maintenance is over");
    return true;
}

std::vector<Leaving> load_leaving(int64_t now)
{
    std::vector<Leaving> out;
    const json           root = read_file();
    if (!root.is_object()) return out;
    FileCredentialStore store(leaving_file());
    for (const auto& [uid, entry] : root["servers"].items()) {
        const auto since = entry.is_object() ? entry.find("since") : entry.end();
        const bool dated = entry.is_object() && since != entry.end() && since->is_number_integer();
        const auto kept  = store.load(uid, {});
        Server     server;
        server.uid = uid;
        if (entry.is_object()) {
            server.lan_url = text_at(entry, "lan_url");
            server.wan_url = text_at(entry, "wan_url");
        }
        // Too old, or of no use any more: the person can still remove it on the server.
        if (!dated || now - since->get<int64_t>() > LEAVING_KEPT || !kept || !*kept || (server.lan_url.empty() && server.wan_url.empty())) {
            klog::warn("lantern", "sign-out kept: given up, too old or unreadable");
            drop_leaving(uid);
            continue;
        }
        out.push_back({ std::move(server), **kept });
    }
    return out;
}

void drop_leaving(const std::string& uid)
{
    FileCredentialStore store(leaving_file());
    (void)store.erase(uid);
    const json root = read_file();
    if (root.is_object() && root["servers"].empty() && std::remove(leaving_file().c_str()) == 0) klog::debug("lantern", "sign-outs kept: none left, file removed");
}

SignedOut leave(const Server& server, Env& env, lantern::CredentialStore& store, std::string* why)
{
    const auto      held = store.load(server.uid, {});
    const SignedOut how  = sign_out(server, env, store, why);
    if (how != SignedOut::Later) return how;
    std::string problem = "no access to keep";
    if (!held || !*held || !keep_leaving(server, **held, (int64_t)std::time(nullptr), &problem))
        klog::warn("pairing", "the server will not be told of the sign-out: {}", problem);
    return how;
}

}   // namespace lantern_kit

#endif   // the Lantern SDK
