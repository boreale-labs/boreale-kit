// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#if __has_include(<lantern/client.hpp>)   // an app without the SDK compiles this file to nothing

#include "lantern_kit/companions.hpp"

#include <algorithm>
#include <string_view>
#include <utility>

#include <lantern/companions.hpp>
#include <lantern/sha256.hpp>

#include <aurore/cadran/util/safe_text.hpp>

#include "util/json_util.hpp"
#include "util/klog.hpp"
#include "util/paths.hpp"
#include "util/shared_json.hpp"
#include "util/server_address.hpp"

namespace lantern_kit::companions
{
namespace
{
using json = nlohmann::json;

constexpr int POLLS = 12;   // an invitation is accepted at once: a server that is slow, no more

json read_file(bool* newer)
{
    std::string text;
    json        root;
    *newer = false;
    if (!paths::read_file(file(), text)) return json::object();
    if (!json_util::parse(text, &root) || !root.is_object()) {
        klog::warn("lantern", "companions.json is not a JSON object, read as empty");
        return json::object();
    }
    *newer = json_util::newer_schema(root, SCHEMA);
    if (!*newer) return root;
    klog::warn("lantern", "companions.json is of a newer version, left alone");
    return json::object();
}

json array_at(const json& root, const char* key)
{
    const auto it = root.find(key);
    return it != root.end() && it->is_array() ? *it : json::array();
}

lantern::Companion companion_of(const Named& n)
{
    lantern::Companion c;
    c.uid  = n.uid;
    c.name = n.name;
    for (const std::string& url : n.urls) c.urls.emplace_back(url);
    c.spki = lantern::digest_from_hex(n.spki);
    return c;
}

std::optional<Named> named_of(const json& j)
{
    if (!j.is_object()) return std::nullopt;
    Named n;
    n.uid  = json_util::string_at(j, "uid");
    n.name = safe_text::clean(json_util::string_at(j, "name"), 128, false);
    n.spki = json_util::string_at(j, "spki");
    for (const json& url : array_at(j, "urls"))
        if (url.is_string() && n.urls.size() < lantern::companion_urls_limit && lantern::is_companion_url(url.get<std::string>())) n.urls.push_back(url.get<std::string>());
    // A key that cannot be read is not "no key": that one is not offered.
    if (n.uid.empty() || n.name.empty() || n.urls.empty() || (!n.spki.empty() && !lantern::digest_from_hex(n.spki))) return std::nullopt;
    return n;
}

const Server* of_uid(const std::vector<Server>& servers, const std::string& uid)
{
    const auto it = std::ranges::find(servers, uid, &Server::uid);
    return uid.empty() || it == servers.end() ? nullptr : &*it;
}

bool refuses(const Book& book, const std::string& uid) { return std::ranges::contains(book.refused, uid, &Refused::uid); }

// Those named and not among `servers`, each once: `refused` those the user said no to, else the others.
std::vector<Offer> pick(const Book& book, const std::vector<Server>& servers, bool refused)
{
    std::vector<std::string_view> known;
    for (const Server& s : servers)
        if (!s.uid.empty()) known.push_back(s.uid);
    std::vector<Offer> out;
    for (const Server& by : servers) {
        if (by.uid.empty()) continue;
        const auto list = std::ranges::find(book.lists, by.uid, &List::by);
        if (list == book.lists.end()) continue;
        for (const Named& n : list->items) {
            if (!lantern::may_offer(companion_of(n), { .known = known, .refused = {}, .by_companion = !by.named_by.empty() })) continue;
            if (refuses(book, n.uid) != refused || std::ranges::contains(out, n.uid, [](const Offer& o) -> const std::string& { return o.there.uid; })) continue;
            out.push_back({ n, by });
        }
    }
    return out;
}

// Its addresses as servers.json has them: the first of each kind.
void address(Server& s, const Named& n)
{
    std::string lan, wan;
    for (const std::string& url : n.urls) {
        const server_address::Address read = server_address::read(url);
        if (read.plain) continue;   // plain HTTP takes what the person typed alone (L-2.6-8)
        std::string& of_kind = read.lan ? lan : wan;
        if (of_kind.empty()) of_kind = url;
    }
    // One it does not say is another matter: the one known stays.
    if (!lan.empty()) s.lan_url = lan;
    if (!wan.empty()) s.wan_url = wan;
}
}   // namespace

std::string file() { return shared_json::path("companions"); }

Book load()
{
    bool       newer = false;
    const json root  = read_file(&newer);
    Book       book;
    for (const json& j : array_at(root, "lists")) {
        if (!j.is_object() || book.lists.size() >= MAX_SERVERS) continue;
        List list{ json_util::string_at(j, "by"), json_util::integer_or(j, "at"), {} };
        if (list.by.empty()) continue;
        for (const json& item : array_at(j, "items"))
            if (auto n = named_of(item); n && list.items.size() < lantern::companions_limit) list.items.push_back(std::move(*n));
        book.lists.push_back(std::move(list));
    }
    for (const json& j : array_at(root, "refused")) {
        if (!j.is_object() || book.refused.size() >= MAX_REFUSED) continue;
        Refused r{ json_util::string_at(j, "uid"), json_util::string_at(j, "name") };
        if (!r.uid.empty()) book.refused.push_back(std::move(r));
    }
    klog::verbose("lantern", "companions: {} list(s) and {} refused read", book.lists.size(), book.refused.size());
    return book;
}

bool save(const Book& book, std::string* why)
{
    bool newer = false;
    json root  = read_file(&newer);
    if (newer) {
        *why = "companions.json is of a newer version";
        return false;
    }
    json lists = json::array(), refused = json::array();
    for (const List& list : book.lists) {
        json items = json::array();
        for (const Named& n : list.items) {
            json j = { { "uid", n.uid }, { "name", n.name }, { "urls", n.urls } };
            if (!n.spki.empty()) j["spki"] = n.spki;
            items.push_back(std::move(j));
        }
        lists.push_back({ { "by", list.by }, { "at", list.at }, { "items", std::move(items) } });
    }
    for (const Refused& r : book.refused) refused.push_back({ { "uid", r.uid }, { "name", r.name } });
    root["schema"]  = SCHEMA;
    root["lists"]   = std::move(lists);
    root["refused"] = std::move(refused);
    if (!paths::ensure_dir(file().substr(0, file().rfind('/')))) {
        *why = "cannot create the data folder";
        return false;
    }
    if (!paths::atomic_write(file(), root.dump(2, ' ', false, json::error_handler_t::replace) + "\n", why)) {
        klog::warn("lantern", "companions.json not written: {}", *why);
        return false;
    }
    klog::debug("lantern", "companions: {} list(s) and {} refused kept", book.lists.size(), book.refused.size());
    return true;
}

bool due(const Book& book, const Server& server, int64_t now)
{
    if (server.uid.empty() || !server.named_by.empty()) return false;
    const auto list = std::ranges::find(book.lists, server.uid, &List::by);
    // A clock set back: read again, rather than not for months.
    return list == book.lists.end() || now - list->at >= EVERY || now < list->at;
}

void keep(Book& book, List list, const std::vector<Server>& servers)
{
    std::erase_if(book.lists, [&](const List& l) { return l.by == list.by || !of_uid(servers, l.by); });
    if (of_uid(servers, list.by)) book.lists.push_back(std::move(list));
}

void refuse(Book& book, const std::string& uid, const std::string& name)
{
    if (uid.empty()) return;
    allow(book, uid);
    if (book.refused.size() >= MAX_REFUSED) book.refused.erase(book.refused.begin());
    book.refused.push_back({ uid, name });
}

void allow(Book& book, const std::string& uid)
{
    std::erase_if(book.refused, [&](const Refused& r) { return r.uid == uid; });
}

std::vector<Offer> offers(const Book& book, const std::vector<Server>& servers)
{
    return servers.size() < MAX_SERVERS ? pick(book, servers, false) : std::vector<Offer>{};
}

std::vector<Offer> said_no(const Book& book, const std::vector<Server>& servers)
{
    return servers.size() < MAX_SERVERS ? pick(book, servers, true) : std::vector<Offer>{};
}

std::string host(const Named& there)
{
    const std::string& url = there.urls.front();   // named_of(), read(): one at least
    return url.substr(url.find("//") + 2);
}

Server entry(const Offer& offer)
{
    Server s;
    s.id       = new_server_id();
    s.name     = offer.there.name;
    s.named_by = offer.by.uid;
    address(s, offer.there);
    return s;
}

std::optional<List> read(const Server& by, Env& env, lantern::CredentialStore& store, int64_t now, std::string* why)
{
    Connected c = connect(by, env, store);
    if (c.status != Status::Ok) {
        *why = c.why;
        return std::nullopt;
    }
    List out{ by.uid, now, {} };
    if (!c.client->server()->features.companions) {
        klog::verbose("lantern", "companions: the server has no such list");
        return out;
    }
    const auto list = c.client->companions();
    if (!list) {
        // An account without any: some servers say that they do not know the page.
        if (list.error().effective_code() == lantern::Code::not_found) return out;
        *why = plain(list.error());
        return std::nullopt;
    }
    if (!*list) {
        *why = "a newer version of the list than this one reads";
        return std::nullopt;
    }
    for (const lantern::Companion& there : (**list).items) {
        Named n;
        n.uid  = std::string(there.uid);
        n.name = safe_text::clean(std::string(there.name), 128, false);
        for (const auto& url : there.urls) n.urls.emplace_back(url);
        if (there.spki) {
            const auto hex = lantern::to_hex(*there.spki);
            n.spki.assign(hex.data(), hex.size());
        }
        if (!n.name.empty() && !n.urls.empty() && out.items.size() < lantern::companions_limit) out.items.push_back(std::move(n));
    }
    klog::info("lantern", "companions: {} named", out.items.size());
    return out;
}

Joined join(const Offer& offer, const std::string& device, const std::function<SignInWorld()>& make_world, const std::function<bool(int)>& wait)
{
    Joined            out;
    const SignInWorld world = make_world();
    if (!world.problem.empty()) {
        out.why = world.problem;
        return out;
    }
    Connected c = connect(offer.by, *world.env, *world.store);
    if (c.status != Status::Ok) {
        out.how = c.silent || c.closed ? How::AWAY : How::FAILED;
        out.why = c.why;
        return out;
    }
    const auto invited = c.client->companion_invitation(offer.there.uid);
    if (!invited || !*invited) {
        out.how = !invited && (no_answer(invited.error()) || invited.error().effective_code() == lantern::Code::unavailable) ? How::AWAY : How::FAILED;
        out.why = invited ? "a newer version of an invitation than this one reads" : plain(invited.error());
        klog::warn("lantern", "companions: no invitation: {}", out.why);
        return out;
    }
    auto       attempts = std::make_shared<SignIn>(entry(offer), make_world, companion_of(offer.there));
    const auto started  = attempts->start({ device, std::string((**invited).code) });
    auto       reply    = started.reply;
    for (int asked = 0; reply.outcome == sign_in::Outcome::PENDING || reply.outcome == sign_in::Outcome::SLOW_DOWN; asked++) {
        if (asked && (asked == POLLS || !wait(std::max(started.offer.interval, reply.wait)))) break;
        reply = started.ask();
    }
    out.why = reply.detail;
    switch (reply.outcome) {
        case sign_in::Outcome::APPROVED:
            out.how  = How::ADDED;
            out.keep = [attempts, keep = started.keep](std::string* why) { return keep(why); };
            break;
        case sign_in::Outcome::UNREACHABLE:
        case sign_in::Outcome::MAINTENANCE: out.how = How::AWAY; break;
        case sign_in::Outcome::INSECURE:
        case sign_in::Outcome::KEY_CHANGED: out.how = How::OTHER_SERVER; break;
        default: break;
    }
    if (out.how != How::ADDED) klog::warn("lantern", "companions: not added: {}", out.why.empty() ? "refused or not answered in time" : out.why);
    return out;
}

std::vector<Moved> moved(const List& list, const std::vector<Server>& servers, Env& env, lantern::CredentialStore& store)
{
    std::vector<Moved> out;
    const Server*      by = of_uid(servers, list.by);
    for (const Named& n : list.items) {
        const Server* known = of_uid(servers, n.uid);
        if (!by || !known) continue;
        Moved m{ *known, by->name, false };
        address(m.server, n);
        if (m.server.lan_url == known->lan_url && m.server.wan_url == known->wan_url) continue;
        if (const Connected now = reach(*known, env, store); now.status == Status::Ok || !now.silent) continue;
        klog::debug("lantern", "companions: a silent server has another address, looked at");
        // Its key and its uid are looked at before anything of it is sent.
        const Connected there = reach(m.server, env, store);
        if (there.status != Status::Ok) {
            klog::info("lantern", "companions: a server that moved was not found there: {}", there.why);
            continue;
        }
        const auto kept = store.load(known->uid, {});
        const auto pin  = kept && *kept ? (*kept)->spki : std::nullopt;
        const auto what = lantern::at_new_address(pin, known->uid, there.uid, env.trust.seen(), !pin);
        if (what == lantern::MovedServer::stop) continue;
        m.ask = what == lantern::MovedServer::ask;
        out.push_back(std::move(m));
    }
    return out;
}

}   // namespace lantern_kit::companions

#endif   // the Lantern SDK
