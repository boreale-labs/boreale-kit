// github_auth — signs the app in to GitHub with the device flow, for the
// developer tools' development builds (dev_builds.hpp: GitHub hands Actions
// artifacts to signed-in users only) and the reports sent as gists.
//
// The app shows a short code and github.com/login/device (a QR code); the
// developer enters the code on a phone and authorises the app's "<app> dev
// builds" GitHub App; the app polls until GitHub hands it a token. The app
// asks for two permissions only: Actions (read), as GitHub hands artifacts
// only to a token allowed to read Actions, and Gists (write), so that "Send a
// report online" can make a secret gist (log_upload.hpp); otherwise the token
// can only read what is public. It is revoked from GitHub (Settings ›
// Applications › Authorized GitHub Apps) or by Disconnect here, which forgets
// it.
//
// One sign-in serves every Boréale app of the console: they all use this
// GitHub App, with the same permissions. The token is in
// sd:/config/boreale/github.json (`schema` 1, `token`), sealed for this
// console under the key the apps share (secret_box::seal_shared), and in no
// other file: no report, backup or synchronisation takes it. Signing out in
// one app signs them all out: the file then says `signed_out`. A newer
// version's file reads as signed out and is never written over.
//
// An earlier version kept the app's own token in sd:/config/<app>/github_token
// (sealed under the app's key, or as it is before that). The first token()
// moves it to the shared file, unless the apps already share a token or signed
// out, and removes it. An app not updated yet knows only its own file: its
// sign-in stays its own until then. The earlier OAuth app's tokens ("gho_…"),
// refused the artifacts, are dropped.
//
// The token does not expire (the GitHub App has token expiry off:
// the apps' docs/contributing/releases.md), so GitHub hands no refresh token;
// one GitHub answers 401 (revoked, or the app's authorisation removed) is
// forgotten, and the next use asks to sign in.
//
// Parsing and the token file are plain C++ for the host tests
// (tests/dev_builds); start() and poll() are in github_auth_net.cpp.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <string>
#include <vector>

namespace github_auth
{

// The GitHub App's client ID (public: the device flow has no secret).
constexpr const char* CLIENT_ID = "Iv23lipQVAoOXRkdiIc1";

struct DeviceCode
{
    std::string device_code;        // kept by the app, sent back when polling
    std::string user_code;          // "ABCD-1234", shown
    std::string verification_uri;   // "https://github.com/login/device"
    int         interval = 5;       // seconds between polls
    int         expires_in = 900;   // seconds the code is valid
};

enum class Poll
{
    Token,     // signed in: *token set
    Pending,   // not authorised yet: poll again after the interval
    SlowDown,  // too fast: the interval grows by 5 s
    Expired,   // the code expired: start again
    Denied,    // the developer refused
    Offline,   // no answer from GitHub (*error set)
    Failed,    // anything else (*error set)
};

// POST https://github.com/login/device/code's answer.
bool parse_device_code(const std::string& json, DeviceCode* out);
// POST https://github.com/login/oauth/access_token's answer.
Poll parse_poll(const std::string& json, std::string* token, std::string* error);

constexpr int SCHEMA = 1;   // github.json's

// The token the Boréale apps share, or empty; this app's own, from before,
// is handed over on the way. Any thread.
std::string token();
bool        save_token(const std::string& token, std::string* error);
void        forget_token();   // signed out, in every Boréale app
// forget_token(), when the saved token is still `token`: GitHub refused it
// (HTTP 401). A sign-in made since keeps its own.
void        forget_refused(const std::string& token);
// What every request made with `token` does with the HTTP status GitHub
// answered: a 401 (the token revoked) has it forgotten (forget_refused) and
// returns true; any other status, nothing (false).
bool        forget_if_revoked(long status, const std::string& token);
std::string token_file();   // the shared file
std::string own_file();     // the app's own, from before: gone once handed over

// The REST API's root; api_url("gists") -> "https://api.github.com/gists".
constexpr const char* API_ROOT = "https://api.github.com/";
std::string api_url(const std::string& path);

// "Authorization: Bearer <token>" plus the API's media type and version, for
// http::get; only the media type without a token.
std::vector<std::string> api_headers(const std::string& token);

// Asks GitHub for a code: Pending with `out` set, else Offline or Failed.
// Blocking (network). On the desktop build <APP>_SIM_GITHUB_LOGIN ("ok",
// "pending", "denied", "expired" or "offline") replaces it.
[[nodiscard]] Poll start(DeviceCode* out, std::string* error);
// Asks whether the code was authorised. Blocking.
Poll poll(const DeviceCode& code, std::string* token, std::string* error);

}   // namespace github_auth
