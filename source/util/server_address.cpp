// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/server_address.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <string_view>
#include <utility>

#include <aurore/extern/nlohmann/json.hpp>

#include "util/clear_link.hpp"
#include "util/outgoing.hpp"
#include "util/paths.hpp"

namespace server_address
{

namespace
{
constexpr std::string_view HTTPS = "https://";

// The host of "https://host:port/path", without the brackets of an IPv6 one.
std::string host_of(const std::string& url)
{
    const size_t skip = url.starts_with(HTTPS) ? HTTPS.size() : clear_link::is_plain(url) ? 7 : 0;
    if (!skip) return "";
    std::string rest = url.substr(skip);
    rest = rest.substr(0, rest.find_first_of("/?#"));
    if (rest.starts_with("[")) return rest.substr(1, rest.find(']') - 1);
    return rest.substr(0, rest.find(':'));
}

bool local(const std::string& host)
{
    unsigned a = 0, b = 0, c = 0, d = 0;
    char     more = 0;
    if (std::sscanf(host.c_str(), "%3u.%3u.%3u.%3u%c", &a, &b, &c, &d, &more) == 4)
        return a == 10 || a == 127 || (a == 172 && b >= 16 && b < 32) || (a == 192 && b == 168) || (a == 169 && b == 254);
    if (host.find(':') != std::string::npos) return host.starts_with("fe80:") || host.starts_with("fc") || host.starts_with("fd");
    if (host.find('.') == std::string::npos) return true;   // a name only a home router knows
    return std::ranges::any_of(std::initializer_list<std::string_view>{ ".local", ".lan", ".home", ".internal", ".home.arpa" },
                               [&](std::string_view end) { return host.ends_with(end); });
}
}   // namespace

Address read(const std::string& typed)
{
    std::string text;
    for (const char c : typed)
        if (!std::isspace((unsigned char)c)) text += c;
    const size_t scheme = text.find("://");
    if (scheme == std::string::npos) text.insert(0, HTTPS);
    // The scheme and the host say the same in any case; what follows may not.
    const size_t start = text.find("://") + 3;
    const size_t end   = std::min(text.find_first_of("/?#", start), text.size());
    std::transform(text.begin(), text.begin() + (long)end, text.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    while (text.size() > start && text.back() == '/') text.pop_back();
    // A name and a password in an address would go wherever it is shown.
    const std::string host = host_of(text);
    if (host.empty() || text.substr(start, end - start).find('@') != std::string::npos) return {};
    Address out{ text, local(host) };
    out.plain = clear_link::is_plain(text);
    if (out.plain) {
        if (clear_link::endpoint(text).empty()) return {};
        out.public_plain = clear_link::public_number(text);
        out.lan          = true;   // the one place it may be
    }
    return out;
}

std::vector<privacy::Word> words(const std::string& servers)
{
    const nlohmann::json root = nlohmann::json::parse(servers, nullptr, false);
    if (!root.is_object()) return {};
    const auto list = root.find("servers");
    if (list == root.end() || !list->is_array()) return {};
    std::vector<privacy::Word> out;
    for (const nlohmann::json& s : *list) {
        if (!s.is_object()) continue;
        const auto text = [&](const char* key) {
            const auto it = s.find(key);
            return it != s.end() && it->is_string() ? it->get<std::string>() : std::string();
        };
        for (const char* key : { "lan_url", "wan_url" })
            // A name of one word could be any word of the report: left alone.
            if (const std::string host = host_of(text(key)); host.find_first_of(".:") != std::string::npos) out.push_back({ host, "<server>" });
        if (const std::string uid = text("uid"); uid.size() >= 8) out.push_back({ uid, "<id>" });
    }
    return out;
}

void install(std::string servers_file)
{
    // From the card: asked from a worker too.
    outgoing::add_words([file = std::move(servers_file)]() {
        std::string text;
        return paths::read_file(file, text) ? words(text) : std::vector<privacy::Word>{};
    });
}

}   // namespace server_address
