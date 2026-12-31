// Host tests for source/util/server_address.cpp: an address typed by hand made
// whole, on the home network or not, and out of a report. Every name here is
// made up.
#include "check.h"
#include "temp_dir.hpp"

#include "util/outgoing.hpp"
#include "util/paths.hpp"
#include "util/server_address.hpp"

using server_address::read;

static void test_read()
{
    CHECK(read("shelf.example.org").url == "https://shelf.example.org" && !read("shelf.example.org").lan);
    CHECK(read(" HTTPS://Shelf.Example.org:8443/Games/ ").url == "https://shelf.example.org:8443/Games");
    for (const char* home : { "192.168.1.20:8443", "10.0.0.4", "172.20.1.1", "nas", "nas:8443", "shelf.local", "https://shelf.home.arpa", "[fd00::12]:8443" })
        if (!CHECK(read(home).lan && !read(home).url.empty())) std::fprintf(stderr, "  %s\n", home);
    for (const char* away : { "172.32.1.1", "203.0.113.9", "192.168.1.20.example.org", "local.example.org", "[2001:db8::1]" })
        if (!CHECK(!read(away).lan && !read(away).url.empty())) std::fprintf(stderr, "  %s\n", away);
    // Plain HTTP when typed: on the local network only, and never to a public number.
    CHECK(read("HTTP://Nas:8080/").url == "http://nas:8080" && read("http://nas:8080").plain && !read("nas").plain);
    CHECK(read("http://shelf.example.org").plain && !read("http://shelf.example.org").public_plain);
    CHECK(read("http://203.0.113.9").public_plain && !read("http://192.168.1.20").public_plain);
    // No password in the address, and nothing but http and https.
    for (const char* bad : { "", "   ", "https://", "http://", "http://:80", "http://shelf.example.org:x", "ftp://shelf.example.org", "lea:secret@shelf.example.org", "https:///games" })
        if (!CHECK(read(bad).url.empty())) std::fprintf(stderr, "  %s\n", bad);
}

static void test_report()
{
    TempDir tmp("server_address", TempDir::Enter);
    REQUIRE(paths::atomic_write("servers.json", R"({"schema":2,"servers":[{"id":"0123456789abcdef","name":"Shelf","lan_url":"https://nas:8443",
        "wan_url":"https://shelf.example.org:8443/games","uid":"5b1d7c3e-2f4a-4c86-9e0b-7a6d5c4b3a29"}]})"));
    server_address::install("servers.json");
    CHECK(outgoing::clean("asked Shelf.Example.org, the nas next") == "asked <server>, the nas next");
    CHECK(outgoing::clean("server 5b1d7c3e-2f4a-4c86-9e0b-7a6d5c4b3a29 found") == "server <id> found");
    CHECK(server_address::words("").empty() && server_address::words("[]").empty() && server_address::words(R"({"servers":[1,{"uid":2}]})").empty());
}

int main()
{
    test_read();
    test_report();
    return CHECK_DONE("server_address tests passed");
}
