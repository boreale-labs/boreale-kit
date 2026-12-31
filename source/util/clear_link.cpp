// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/clear_link.hpp"

#include <cctype>
#include <mutex>
#include <set>

#include "bl_address.h"
#include "util/klog.hpp"

namespace clear_link
{
namespace
{
constexpr const char* SCHEME = "http://";
constexpr size_t      SCHEME_LEN = 7;

std::mutex            s_lock;
std::set<std::string> s_kept, s_once;

struct Parts
{
    std::string host;   // without brackets
    std::string port;
};

Parts parts(const std::string& url)
{
    if (!is_plain(url)) return {};
    std::string authority = url.substr(SCHEME_LEN);
    authority = authority.substr(0, authority.find_first_of("/?#"));
    for (char& c : authority) c = (char)std::tolower((unsigned char)c);
    if (authority.find('@') != std::string::npos) return {};
    Parts p;
    std::string rest;
    if (authority.starts_with("[")) {
        const size_t close = authority.find(']');
        if (close == std::string::npos) return {};
        p.host = authority.substr(1, close - 1);
        rest   = authority.substr(close + 1);
    } else {
        const size_t colon = authority.find(':');
        p.host = authority.substr(0, colon);
        if (colon != std::string::npos) rest = authority.substr(colon);
    }
    if (rest.empty()) p.port = "80";
    else if (rest.size() > 1 && rest.size() <= 6 && rest[0] == ':' && rest.find_first_not_of("0123456789", 1) == std::string::npos)
        p.port = rest.substr(1);
    else return {};
    return p.host.empty() ? Parts{} : p;
}
}   // namespace

bool is_plain(const std::string& url) { return url.size() > SCHEME_LEN && url.compare(0, SCHEME_LEN, SCHEME) == 0; }

std::string endpoint(const std::string& url)
{
    const Parts p = parts(url);
    if (p.host.empty()) return "";
    return (p.host.find(':') != std::string::npos ? "[" + p.host + "]" : p.host) + ":" + p.port;
}

bool public_number(const std::string& url)
{
    const Parts p = parts(url);
    return !p.host.empty() && bl_address_local(p.host.c_str()) == 0;
}

void set_kept(std::vector<std::string> endpoints)
{
    const std::lock_guard hold(s_lock);
    std::set<std::string> now(endpoints.begin(), endpoints.end());
    now.erase("");
    if (now != s_kept) klog::debug("clear", "{} server(s) accepted without encryption", now.size());
    s_kept = std::move(now);
}

void accept_once(const std::string& url)
{
    const std::string e = endpoint(url);
    if (e.empty()) return klog::warn("clear", "no plain address to accept");
    const std::lock_guard hold(s_lock);
    s_once.insert(e);
    klog::info("clear", "an unencrypted server accepted for this run");
}

void withdraw(const std::string& url)
{
    const std::string     e = endpoint(url);
    const std::lock_guard hold(s_lock);
    const size_t          gone = s_once.erase(e) + s_kept.erase(e);
    if (gone) klog::info("clear", "the acceptance of an unencrypted server taken back");
}

bool allowed(const std::string& url)
{
    const std::string e = endpoint(url);
    if (e.empty()) return false;
    const std::lock_guard hold(s_lock);
    const bool            yes = s_kept.contains(e) || s_once.contains(e);
    klog::verbose("clear", "a plain address asked: {}", yes ? "accepted" : "not accepted");
    return yes;
}

bool once_only(const std::string& url)
{
    const std::string     e = endpoint(url);
    const std::lock_guard hold(s_lock);
    return s_once.contains(e) && !s_kept.contains(e);
}

}   // namespace clear_link
