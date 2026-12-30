// source/lantern_kit/discovery.cpp over a socket that answers as servers would:
// found once by uid, named safely, the address of the answer.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include <algorithm>
#include <cstring>
#include <deque>

#include "check.h"
#include "lantern_kit/discovery.hpp"

namespace
{
struct Answering final : lantern::UdpSocket
{
    std::deque<std::pair<std::string, std::string>> replies;   // address, JSON
    std::vector<std::string>                        sent;

    lantern::Result<void> send_to(std::string_view address, std::uint16_t port, std::span<const std::byte>) override
    {
        sent.push_back(std::string(address) + ":" + std::to_string(port));
        return {};
    }
    lantern::Result<std::optional<lantern::Datagram>> receive(std::span<std::byte> buffer, std::chrono::milliseconds) override
    {
        if (replies.empty()) return std::optional<lantern::Datagram>{};
        const auto [address, json] = replies.front();
        replies.pop_front();
        std::memcpy(buffer.data(), json.data(), json.size());
        lantern::Datagram d;
        d.size         = json.size();
        d.address_size = address.size();
        std::memcpy(d.address.data(), address.data(), address.size());
        d.port = 47115;
        return std::optional<lantern::Datagram>{d};
    }
};

std::string reply(const char* uid, const char* name, int port)
{
    return std::string(R"({"schema":1,"lantern":"server","uid":")") + uid + R"(","name":")" + name + R"(","port":)" + std::to_string(port)
           + R"(,"base":"/api/lantern","versions":[1]})";
}
}   // namespace

int main()
{
    Answering s;
    s.replies = {
        {"192.168.1.5", reply("6f1c2a8e-4b7d-4e2a-9c31-8d5e2f0a7b14", "Living room", 8443)},
        {"192.168.1.9", reply("11111111-4b7d-4e2a-9c31-8d5e2f0a7b14", "Attic", 9443)},
        {"192.168.1.6", reply("6f1c2a8e-4b7d-4e2a-9c31-8d5e2f0a7b14", "Living room, again", 8443)},
        {"192.168.1.7", "not json"},
    };
    const auto found = lantern_kit::discover(s);
    CHECK(!s.sent.empty() && s.sent[0] == "255.255.255.255:47115");
    CHECK(found.size() == 2);
    if (found.size() == 2) {
        CHECK(found[0].url == "https://192.168.1.5:8443" && found[0].name == "Living room");   // the first answer of a uid
        CHECK(found[1].url == "https://192.168.1.9:9443" && found[1].name == "Attic");
    }

    // The network's own broadcast address is asked when the general one gets no answer, and only then.
    {
        Answering quiet;   // nothing answers
        CHECK(lantern_kit::discover(quiet, "192.168.1.255").empty());
        CHECK(!quiet.sent.empty() && quiet.sent.front() == "255.255.255.255:47115");
        CHECK(std::find(quiet.sent.begin(), quiet.sent.end(), "192.168.1.255:47115") != quiet.sent.end());
        CHECK(std::find(quiet.sent.begin(), quiet.sent.end(), "255.255.255.255:47115") < std::find(quiet.sent.begin(), quiet.sent.end(), "192.168.1.255:47115"));

        Answering heard;   // the general one is answered: the directed one is not asked
        heard.replies = {{"192.168.1.5", reply("6f1c2a8e-4b7d-4e2a-9c31-8d5e2f0a7b14", "Living room", 8443)}};
        CHECK(lantern_kit::discover(heard, "192.168.1.255").size() == 1);
        CHECK(std::find(heard.sent.begin(), heard.sent.end(), "192.168.1.255:47115") == heard.sent.end());

        Answering none;    // no directed address known, or the same as the general one: asked once
        CHECK(lantern_kit::discover(none).empty());
        CHECK(std::count(none.sent.begin(), none.sent.end(), "255.255.255.255:47115") == (long)none.sent.size());
        Answering same;
        CHECK(lantern_kit::discover(same, "255.255.255.255").empty());
        CHECK(std::count(same.sent.begin(), same.sent.end(), "255.255.255.255:47115") == (long)same.sent.size());
    }
    return CHECK_DONE("lantern discovery: servers found once by uid, junk ignored, the network's own broadcast asked after the general one passed");
}
