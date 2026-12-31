// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "check.h"

#include "util/clear_link.hpp"

int main()
{
    using namespace clear_link;

    CHECK(is_plain("http://192.168.1.20:8080"));
    CHECK(!is_plain("https://192.168.1.20"));
    CHECK(!is_plain("http://"));

    CHECK(endpoint("http://Shelf.Lan") == "shelf.lan:80");
    CHECK(endpoint("http://192.168.1.20:8080/x?y") == "192.168.1.20:8080");
    CHECK(endpoint("http://[fe80::1]:81") == "[fe80::1]:81");
    CHECK(endpoint("http://[fd00::1]") == "[fd00::1]:80");
    CHECK(endpoint("http://user@host") == "");
    CHECK(endpoint("http://host:abc") == "");
    CHECK(endpoint("http://host:") == "");
    CHECK(endpoint("https://host") == "");

    CHECK(public_number("http://203.0.113.5"));
    CHECK(public_number("http://[2001:db8::1]"));
    CHECK(!public_number("http://192.168.1.20"));
    CHECK(!public_number("http://100.64.0.1"));
    CHECK(!public_number("http://127.0.0.1:9"));
    CHECK(!public_number("http://shelf.example.org"));   // a name: judged once resolved

    // Nothing is allowed until it is accepted, and only for that endpoint.
    CHECK(!allowed("http://192.168.1.20:8080"));
    set_kept({ "192.168.1.20:8080", "" });
    CHECK(allowed("http://192.168.1.20:8080/catalogue"));
    CHECK(!allowed("http://192.168.1.20:8081"));
    CHECK(!allowed("http://192.168.1.20"));
    CHECK(!allowed("https://192.168.1.20:8080"));
    CHECK(!once_only("http://192.168.1.20:8080"));

    accept_once("http://nas.lan");
    CHECK(allowed("http://nas.lan:80/x"));
    CHECK(once_only("http://nas.lan"));
    set_kept({});   // the file read again keeps "this time"
    CHECK(allowed("http://nas.lan"));
    CHECK(!allowed("http://192.168.1.20:8080"));
    withdraw("http://nas.lan");
    CHECK(!allowed("http://nas.lan"));

    return CHECK_DONE("clear_link");
}
