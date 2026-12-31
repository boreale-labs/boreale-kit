// lantern_kit/servers.cpp: the servers' file written and read back (their
// uid, the connection), what a hand-edited file cannot hold dropped; its
// schema (another one is read as none and never written over) and the keys it
// does not know; then which address of a server is used, and whether two are
// of one origin.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include <algorithm>

#include "app_id.h"
#include "check.h"
#include "fs.hpp"
#include "lantern_kit/servers.hpp"
#include "util/clear_link.hpp"
#include "temp_dir.hpp"

using namespace lantern_kit;

namespace
{
void test_round_trip()
{
    Server a;
    a.id = "a1";
    a.name = "Living room";
    a.lan_url = "https://192.168.1.5:8443";
    a.wan_url = "https://shelf.example.org";
    a.connection = Connection::Lan;
    a.uid = "6f1c2a8e-4b7d-4e2a-9c31-8d5e2f0a7b14";
    a.asked = { "library", "account" };
    Server b;
    b.id = "b2";
    b.wan_url = "https://den.example.org";

    const std::string text = servers_to_json({ a, b });
    const auto        back = servers_from_json(text);
    if (!CHECK(back.size() == 2)) return;
    CHECK(back[0].id == "a1" && back[0].name == "Living room" && back[0].lan_url == a.lan_url && back[0].wan_url == a.wan_url);
    CHECK(back[0].connection == Connection::Lan && back[0].uid == a.uid);
    CHECK(back[0].asked == a.asked && back[0].kept.empty() && back[1].asked.empty());
    CHECK(back[1].uid.empty() && back[1].connection == Connection::Auto);
    CHECK(text.find("\"schema\": 2") != std::string::npos);

    // A hand-edited file: an address that is not https, a server with none left, no id.
    const auto edited = servers_from_json(R"({"schema":2,"servers":[
        {"id":"c3","lan_url":"http://plain.example.org","wan_url":"https://ok.example.org"},
        {"id":"d4","lan_url":"http://only-plain.example.org"},
        {"name":"no id","wan_url":"https://x.example.org"}]})");
    // A plain address beside another goes; alone it stays, to be accepted before anything is sent.
    CHECK(edited.size() == 2 && edited[0].lan_url.empty() && edited[0].wan_url == "https://ok.example.org");
    CHECK(edited.size() == 2 && plain_url(edited[1]) == "http://only-plain.example.org" && edited[1].clear_ok.empty());
    CHECK(servers_from_json("not json").empty());
    CHECK(new_server_id().size() == 16 && new_server_id() != new_server_id());
}

void test_schema()
{
    TempDir tmp("lantern_servers", TempDir::Enter);
    const std::string server = R"({"id":"b2","name":"Den","wan_url":"https://den.example.org")";

    // The first schema, Pulka's from before Lantern: read as none and left
    // alone, for Pulka to carry over.
    const std::string first = R"({"schema":1,"servers":[)" + server + "}]}";
    std::string       why;
    fs::write(servers_file(), first);
    CHECK(servers_foreign(first) && load_servers().empty());
    CHECK(!save_servers({}, &why) && fs::read(servers_file()) == first);

    fs::write(servers_file(), R"({"schema":2,"mirror":{"on":true},"servers":[{"id":"b2","wan_url":"https://den.example.org","shelf":"top"}]})");
    auto list = load_servers();
    if (!CHECK(list.size() == 1)) return;

    // Keys this build does not know, in the file and in a server, are written back.
    list[0].name = "Attic";
    CHECK(save_servers(list, &why));
    const std::string saved = fs::read(servers_file());
    CHECK(saved.find("\"Attic\"") != std::string::npos && saved.find("\"shelf\": \"top\"") != std::string::npos &&
          saved.find("\"mirror\"") != std::string::npos);

    // A newer file: nothing read, the save refused, the file as it was.
    const std::string newer = R"({"schema":3,"servers":[)" + server + "}]}";
    fs::write(servers_file(), newer);
    CHECK(servers_foreign(newer) && !servers_foreign(saved));
    CHECK(load_servers().empty());
    CHECK(!save_servers(list, &why) && !why.empty());
    CHECK(fs::read(servers_file()) == newer);
}

void test_device_name()
{
    TempDir tmp("lantern_servers_device", TempDir::Enter);
    // Made once, and kept before there is any server.
    const std::string made = load_device_name();
    CHECK(made.size() == std::string("Boréale ").size() + 4 && made.starts_with("Boréale ") && load_device_name() == made);
    Server a;
    a.id = "a1";
    a.wan_url = "https://den.example.org";
    std::string why;
    CHECK(save_servers({ a }, &why) && load_device_name() == made);
    CHECK(save_device_name("Den console", &why) && load_device_name() == "Den console");
    CHECK(load_servers().size() == 1 && load_servers()[0].id == "a1");
    // A newer file stays as it is.
    const std::string newer = R"({"schema":3,"device":7,"servers":[]})";
    fs::write(servers_file(), newer);
    CHECK(load_device_name().starts_with("Boréale ") && !save_device_name("x", &why) && fs::read(servers_file()) == newer);
}

// The acceptance: kept with the server, told to util/clear_link, taken back.
void test_clear()
{
    TempDir tmp("lantern_servers_clear", TempDir::Enter);
    Server  s;
    s.id      = "p1";
    s.lan_url = "http://192.168.1.20:8080";
    std::string why;
    CHECK(save_servers({ s }, &why));
    CHECK(!clear_link::allowed(s.lan_url));
    CHECK(keep_clear("p1") && clear_link::allowed(s.lan_url));
    CHECK(load_servers()[0].clear_ok == "192.168.1.20:8080");
    CHECK(fs::read(servers_file()).find("\"clear_ok\": \"192.168.1.20:8080\"") != std::string::npos);
    CHECK(withdraw_clear("p1") && !clear_link::allowed(s.lan_url) && load_servers()[0].clear_ok.empty());
    // Accepted for another address: asked again.
    s.clear_ok = "192.168.1.21:8080";
    CHECK(save_servers({ s }, &why) && !clear_link::allowed(s.lan_url));
    CHECK(!keep_clear("nobody"));
}

void test_find()
{
    Server a;
    a.id = "a1";
    const std::vector<Server> all{ a };
    CHECK(find_server(all, "a1") == &all[0] && !find_server(all, "zz"));
    Server none;
    CHECK(!check_server(none).empty());
    none.wan_url = "ftp://x";
    CHECK(check_server(none) == "https:// addresses only");
    none.wan_url = "http://203.0.113.5";
    CHECK(check_server(none) == "http:// on the local network only");
    none.wan_url = "http://192.168.1.20:8080";
    CHECK(check_server(none).empty());
    none.lan_url = "https://y";
    CHECK(check_server(none) == "an http:// address goes alone");
    none.lan_url.clear();
    none.wan_url = "https://x";
    CHECK(check_server(none).empty());
}

std::string order_of(const std::vector<Server>& servers)
{
    std::string ids;
    for (const Server& s : servers) ids += s.id;
    return ids;
}

// The user's order, kept by the file, and the servers kept apart from the others.
void test_order()
{
    TempDir             tmp("lantern_servers_order", TempDir::Enter);
    std::vector<Server> all;
    for (const char* id : { "a", "b", "c", "d" }) {
        Server s;
        s.id = id;
        s.uid = std::string("uid-") + id;
        s.wan_url = std::string("https://") + id + ".example.org";
        all.push_back(s);
    }
    CHECK(move_server(all, "d", 0) && order_of(all) == "dabc");
    CHECK(move_server(all, "d", 2) && order_of(all) == "abdc");
    CHECK(move_server(all, "a", 99) && order_of(all) == "bdca");
    CHECK(!move_server(all, "a", 3) && !move_server(all, "a", 99) && !move_server(all, "zz", 0) && order_of(all) == "bdca");
    std::vector<Server> none;
    CHECK(!move_server(none, "a", 0));

    std::string why;
    CHECK(save_servers(all, &why) && order_of(load_servers()) == "bdca");
    // On unless turned off, and only then in the file.
    CHECK(fs::read(servers_file()).find("elsewhere") == std::string::npos);
    all[1].elsewhere = false;
    CHECK(save_servers(all, &why));
    auto back = load_servers();
    if (!CHECK(back.size() == 4)) return;
    CHECK(back[0].elsewhere && !back[1].elsewhere && back[1].kept.empty());
    back[1].elsewhere = true;
    CHECK(save_servers(back, &why) && fs::read(servers_file()).find("elsewhere") == std::string::npos);
    const auto odd = servers_from_json(R"({"schema":2,"servers":[{"id":"a","wan_url":"https://a.example.org","elsewhere":"no"}]})");
    CHECK(odd.size() == 1 && odd[0].elsewhere);

    Server a = all[0], b = all[2];
    CHECK(may_help(a, b) && may_help(b, a) && !may_help(a, a));
    a.elsewhere = false;   // kept apart both ways
    CHECK(!may_help(a, b) && !may_help(b, a));
    a.elsewhere = true;
    b.uid = a.uid;         // the same server, added twice
    CHECK(!may_help(a, b));
    b.uid.clear();         // not signed in to
    CHECK(!may_help(a, b) && !may_help(b, a));
}

// Which of a server's addresses is used, and what may be sent its token.
void test_endpoint()
{
    int        asked = 0;
    const auto yes = [&](const std::string&) { return ++asked > 0; };
    const auto no = [&](const std::string&) {
        ++asked;
        return false;
    };
    Endpoints e{"https://192.168.1.20:8443", "https://shelf.example.org", Connection::Auto};
    CHECK(choose_endpoint(e, yes) == e.lan_url);
    CHECK(choose_endpoint(e, no) == e.wan_url);
    e.connection = Connection::Lan;
    asked = 0;
    CHECK(choose_endpoint(e, no) == e.lan_url && asked == 0);
    e.connection = Connection::Wan;
    CHECK(choose_endpoint(e, yes) == e.wan_url && asked == 0);
    CHECK(choose_endpoint(Endpoints{"", "https://w", Connection::Lan}, yes) == "https://w");
    CHECK(choose_endpoint(Endpoints{"https://l", "", Connection::Wan}, yes) == "https://l");
}

void test_same_origin()
{
    CHECK(same_origin("https://shelf.example/api/remote", "https://SHELF.example:443/files/a.nsp"));
    CHECK(same_origin("https://192.168.1.5:8465/", "https://192.168.1.5:8465/files/a.nsp?x=1"));
    CHECK(!same_origin("https://192.168.1.5:8465/", "https://192.168.1.5/files/a.nsp"));
    CHECK(!same_origin("https://shelf.example/", "https://shelf.example.evil/a.nsp"));
    CHECK(!same_origin("https://shelf.example/", "https://evil@other.example/a.nsp"));
    CHECK(same_origin("https://shelf.example/", "https://me@shelf.example/a.nsp"));
    CHECK(!same_origin("https://shelf.example/", "http://shelf.example/a.nsp"));
    CHECK(!same_origin("", ""));
}
}   // namespace

int main()
{
    test_round_trip();
    test_schema();
    test_device_name();
    test_clear();
    test_find();
    test_order();
    test_endpoint();
    test_same_origin();
    return CHECK_DONE("lantern servers: file written and read back, another schema untouched, their order and those kept apart, the address used, one origin passed");
}
