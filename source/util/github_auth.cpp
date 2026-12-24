// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/github_auth.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <mutex>
#include <utility>

#include <aurore/extern/nlohmann/json.hpp>

#include <aurore/cadran/util/text.hpp>

#include "util/json_util.hpp"
#include "util/klog.hpp"
#include "util/paths.hpp"
#include "util/secret_box.hpp"
#include "util/shared_json.hpp"

namespace github_auth
{

namespace
{
using nlohmann::json;

// GitHub tokens: letters, digits and '_' ("ghu_…"); nothing that could break a header.
bool token_chars(const std::string& t)
{
    return !t.empty() && t.size() <= 255 &&
           std::all_of(t.begin(), t.end(), [](char c) { return std::isalnum((unsigned char)c) || c == '_'; });
}
}   // namespace

bool parse_device_code(const std::string& text, DeviceCode* out)
{
    json j;
    if (!json_util::parse(text, &j) || !j.is_object()) return false;
    DeviceCode d;
    d.device_code = json_util::string_at(j, "device_code");
    d.user_code = json_util::string_at(j, "user_code");
    d.verification_uri = json_util::string_at(j, "verification_uri");
    d.interval = (int)json_util::integer_or(j, "interval", d.interval);
    d.expires_in = (int)json_util::integer_or(j, "expires_in", d.expires_in);
    if (d.device_code.empty() || d.user_code.empty() || !text::starts_with(d.verification_uri, "https://"))
        return false;
    d.interval = std::min(std::max(d.interval, 1), 60);
    d.expires_in = std::min(std::max(d.expires_in, 60), 3600);
    *out = d;
    return true;
}

Poll parse_poll(const std::string& text, std::string* token, std::string* error)
{
    json j;
    if (!json_util::parse(text, &j) || !j.is_object()) {
        if (error) *error = "unexpected answer";
        return Poll::Failed;
    }
    const std::string t = json_util::string_at(j, "access_token");
    if (!t.empty()) {
        if (!token_chars(t)) {
            if (error) *error = "unexpected token";
            return Poll::Failed;
        }
        *token = t;
        return Poll::Token;
    }
    const std::string e = json_util::string_at(j, "error");
    if (e == "authorization_pending") return Poll::Pending;
    if (e == "slow_down") return Poll::SlowDown;
    if (e == "expired_token") return Poll::Expired;
    if (e == "access_denied") return Poll::Denied;
    if (error) *error = e.empty() ? std::string("unexpected answer") : e;
    return Poll::Failed;
}

namespace
{
// Workers ask for the token too, and reading it may move the app's own.
std::mutex s_lock;

void remove_file(const std::string& path)
{
    std::remove(path.c_str());
    std::remove((path + ".tmp").c_str());
}

bool save(const std::string& t, shared_json::File f, std::string* error)
{
    if (!token_chars(t)) {
        *error = "unexpected token";
        return false;
    }
    const auto sealed = secret_box::seal_shared(t);
    if (!sealed) {
        *error = "the console's key cannot be had: the token is not kept";
        return false;
    }
    f.root["token"] = *sealed;
    f.root.erase("signed_out");
    return shared_json::write(token_file(), std::move(f), SCHEMA, error);
}

// The token the app kept for itself, before the shared file: "" with none, one
// another console sealed (left as it is), or the earlier OAuth app's.
// Migration: goes from 2027-05 on, with take_over().
std::string own_token()
{
    std::string t;
    if (!paths::read_file(own_file(), t)) return "";
    t = text::trim_space_end(t);
    if (secret_box::is_sealed(t)) {
        const auto opened = secret_box::open(t);
        if (!opened) return "";
        t = *opened;
    }
    if (!token_chars(t)) return "";
    if (text::starts_with(t, "gho_")) {
        klog::info("github", "the earlier OAuth app's token dropped");
        remove_file(own_file());
        return "";
    }
    return t;
}

// The app's own token becomes everyone's, unless they already have one or
// signed out; then its file goes. One that cannot be moved is used from where
// it is, and tried again next time.
std::string take_over(shared_json::File f, const std::string& shared)
{
    if (!shared.empty() || json_util::flag_at(f.root, "signed_out")) {
        if (paths::exists_or_pending(own_file())) {
            klog::info("github", "this app's own token dropped: the Boreale apps {}", shared.empty() ? "signed out" : "share one");
            remove_file(own_file());
        }
        return shared;
    }
    const std::string own = own_token();
    if (own.empty()) return "";
    std::string why;
    if (!save(own, std::move(f), &why)) {
        klog::warn("github", "this app's token not shared yet: {}", why);
        return own;
    }
    remove_file(own_file());
    klog::info("github", "this app's token is now every Boreale app's");
    return own;
}

std::string current()
{
    shared_json::File f = shared_json::read(token_file(), SCHEMA);
    if (f.newer) klog::debug("github", "github.json: of a newer version, read as signed out");
    std::string shared;
    if (const std::string box = json_util::string_at(f.root, "token"); !box.empty()) {
        // Sealed for this console (util/secret_box): another's reads as none.
        const auto opened = secret_box::open_shared(box);
        if (opened && token_chars(*opened)) shared = *opened;
        else klog::debug("github", "github.json: a token this console cannot open");
    }
    return take_over(std::move(f), shared);
}

// Without its token, the file says whether that was asked (`signed_out`), so
// that an app updated later drops its own instead of signing everyone in.
void forget(bool asked)
{
    remove_file(own_file());
    shared_json::File f = shared_json::read(token_file(), SCHEMA);
    if (f.newer) return;
    f.root.erase("token");
    f.root.erase("signed_out");
    if (asked) f.root["signed_out"] = true;
    std::string why;
    if (shared_json::write(token_file(), std::move(f), SCHEMA, &why)) return;
    // A full card: the token goes all the same.
    klog::warn("github", "github.json not written ({}): removed", why);
    remove_file(token_file());
}
}   // namespace

std::string token_file()
{
    return shared_json::path("github");
}

std::string own_file()
{
    return paths::data_dir() + "/github_token";
}

std::string token()
{
    const std::lock_guard lock(s_lock);
    return current();
}

bool save_token(const std::string& t, std::string* error)
{
    const std::lock_guard lock(s_lock);
    std::string           why;
    if (!save(t, shared_json::read(token_file(), SCHEMA), &why)) {
        klog::error("github", "token not kept: {}", why);
        if (error) *error = why;
        return false;
    }
    remove_file(own_file());
    return true;
}

void forget_token()
{
    const std::lock_guard lock(s_lock);
    forget(true);
}

void forget_refused(const std::string& t)
{
    const std::lock_guard lock(s_lock);
    if (t.empty() || current() != t) return;
    forget(false);
}

bool forget_if_revoked(long status, const std::string& t)
{
    if (status != 401) return false;
    forget_refused(t);
    return true;
}

std::string api_url(const std::string& path)
{
    return API_ROOT + path;
}

std::vector<std::string> api_headers(const std::string& t)
{
    std::vector<std::string> h{ "Accept: application/vnd.github+json", "X-GitHub-Api-Version: 2022-11-28" };
    if (!t.empty()) h.push_back("Authorization: Bearer " + t);
    return h;
}

}   // namespace github_auth
