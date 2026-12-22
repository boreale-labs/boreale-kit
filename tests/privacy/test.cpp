// Host tests for source/util/privacy.cpp: what a text that leaves the console
// must not say, and what a report is read for, which stays.
// Every identifier, address and secret here is made up.
#include "check.h"
#include <string>

#include "util/privacy.hpp"

using privacy::hide;

static void same(const std::string& text)
{
    if (!CHECK(hide(text) == text)) fprintf(stderr, "  became: %s\n", hide(text).c_str());
}

static void becomes(const std::string& text, const std::string& wanted)
{
    if (!CHECK(hide(text) == wanted)) fprintf(stderr, "  became: %s\n", hide(text).c_str());
    CHECK(hide(wanted) == wanted);   // a text already cleaned stays as it is
}

static void test_serial()
{
    becomes("W prodinfo atmosphere/automatic_backups/XAW10012345678_PRODINFO.bin could not be read (errno 5)\n",
            "W prodinfo atmosphere/automatic_backups/<serial>_PRODINFO.bin could not be read (errno 5)\n");
    becomes("XKW10012345678_PRODINFO_A1B2C3D4.bin", "<serial>_PRODINFO_A1B2C3D4.bin");
    becomes("XAW10012345678_BISKEYS.bin and XAW70000000007", "<serial>_BISKEYS.bin and <serial>");
    becomes("AB12_PRODINFO.bin", "<serial>_PRODINFO.bin");   // another form of serial
    becomes("one\nXAW10012345678\r\nlast", "one\n<serial>\r\nlast");
    // Nobody's: the blanked serial, the blanked and invalid backups.
    same("XAW00000000000 XAW00000000000_PRODINFO.bin");
    same("BLANK_PRODINFO_01020304.bin INVALID_PRODINFO.bin PRODINFO.bin");
}

static void test_ids()
{
    // The console id, an account's uid, a report's link, on the lines that say them.
    becomes("V sync console id 0a1b2c3d (nand), former 'deadbeef'", "V sync console id <id> (nand), former '<id>'");
    becomes("I id link.conf says '0a1b2c3d', the NAND says 1a2b3c4d", "I id link.conf says '<id>', the NAND says <id>");
    becomes("publish for boreale/0a1b2c3d/state", "publish for boreale/<id>/state");
    becomes("D link engine: base home/0a1b2c3d, client agent, certificate console store, user set",
            "D link engine: base home/<id>, client agent, certificate console store, user set");
    becomes("I tab activity: start account '00112233445566778899aabbccddeeff' -> choice 1",
            "I tab activity: start account '<id>' -> choice 1");
    // The journal of an agent from before it hid them itself, at the Verbose
    // level: Home Assistant's discovery names the console boreale_<id>
    // (playguard_<id> at first), and the topics' prefix is the user's.
    becomes("10:00:00.000 V mqtt publish homeassistant/device/boreale_0a1b2c3d/config: 9120 B, retained",
            "10:00:00.000 V mqtt publish homeassistant/device/boreale_<id>/config: 9120 B, retained");
    becomes("V mqtt publish homeassistant/device/playguard_0a1b2c3d/config: 0 B, retained",
            "V mqtt publish homeassistant/device/playguard_<id>/config: 0 B, retained");
    becomes("sensor.boreale_0a1b2c3d_playguard_time_left", "sensor.boreale_<id>_playguard_time_left");
    becomes("V mqtt publish home/0a1b2c3d/system: 512 B, retained", "V mqtt publish home/<id>/system: 512 B, retained");
    becomes("D mqtt publish to home_kids/0a1b2c3d/playguard/state not encodable (9 B)",
            "D mqtt publish to home_kids/<id>/playguard/state not encodable (9 B)");
    becomes("V mqtt message in: home/0a1b2c3d/playguard/limit/set, 3 B, qos 1", "V mqtt message in: home/<id>/playguard/limit/set, 3 B, qos 1");
    becomes("V mqtt   filter home/0a1b2c3d/playguard/+/set (qos 1)", "V mqtt   filter home/<id>/playguard/+/set (qos 1)");
    becomes("D link attempt 1: 192.168.1.20:1883, version 5.0, base home/0a1b2c3d",
            "D link attempt 1: <lan-ip>:1883, version 5.0, base home/<id>");
    becomes("I sync remote link: cleared the topics under home/0a1b2c3d/ (before boreale)",
            "I sync remote link: cleared the topics under home/<id>/ (before boreale)");
    becomes("I sync remote link: the broker refused home/0a1b2c3d/playshelf/+/set",
            "I sync remote link: the broker refused home/<id>/playshelf/+/set");
    becomes("filter Boreale/0a1b2c3d/+/set", "filter Boreale/<id>/+/set");
    // The names it signs in to the broker with, and link.conf's own key.
    becomes("client bl-0a1b2c3d-link, before pg-0a1b2c3d-agent", "client bl-<id>-link, before pg-<id>-agent");
    becomes("console_id=0a1b2c3d", "console_id=<id>");
    becomes("{\"former_id\":\"0a1b2c3d\"}", "{\"former_id\":\"<id>\"}");
    // config.json, on one line per key or on a single one.
    becomes("{\n \"activity_account\": \"00112233445566778899AABBCCDDEEFF\",\n \"theme\": \"dark\"\n}",
            "{\n \"activity_account\": \"<id>\",\n \"theme\": \"dark\"\n}");
    becomes("{\"activity_account_last\":\"00112233445566778899AABBCCDDEEFF\",\"week_start\":1}",
            "{\"activity_account_last\":\"<id>\",\"week_start\":1}");
    becomes("D user uid 00112233445566778899aabbccddeeff", "D user uid <id>");
    becomes("device id 0011223344556677 read", "device id <id> read");
    becomes("I upload gist created: gist.github.com/someone/00112233445566778899aabbccddeeff",
            "I upload gist created: gist.github.com/<id>");
    becomes("https://gist.github.com/00112233445566778899aabbccddeeff.", "https://gist.github.com/<id>.");
}

static void test_broker()
{
    // The agent's lines, whatever the address is now.
    becomes("10:00:00.000 I link started (mqtt.example.org:1883, tcp)", "10:00:00.000 I link started (<broker>:1883, tcp)");
    becomes("10:00:00.000 I link started (nas:8883, tls)", "10:00:00.000 I link started (<broker>:8883, tls)");
    becomes("D conf sync.conf 120 B, link.conf 90 B: read, link on, mqtt.example.org:8883 tls, policy 1, poll 30 s",
            "D conf sync.conf 120 B, link.conf 90 B: read, link on, <broker>:8883 tls, policy 1, poll 30 s");
    becomes("W link state 1 -> 2: cannot find mqtt.example.org: no address", "W link state 1 -> 2: cannot find <broker>: no address");
    becomes("W link state 1 -> 2: cannot find a-long-name-cut-sh", "W link state 1 -> 2: cannot find <broker>");
    // A public time server is what the line is read for.
    same("I clock check: cannot find pool.ntp.org: no address (20 ms)");
    same("10:00:00.000 I link started");
    same("D conf sync.conf 0 B, link.conf 0 B: unreadable, link off, :1883 tcp, policy 0");
}

static void test_network()
{
    becomes("connect to 192.168.1.20:1883 failed", "connect to <lan-ip>:1883 failed");
    becomes("10.0.0.4 172.16.3.2 172.32.3.2 169.254.1.1", "<lan-ip> <lan-ip> <ip> <lan-ip>");
    becomes("from 203.0.113.7, (198.51.100.9)", "from <ip>, (<ip>)");
    becomes("Could not resolve host: nas.local", "Could not resolve host: <lan-host>");
    becomes("https://My-Shop.lan:8443/index", "https://<lan-host>:8443/index");
    becomes("box.home.arpa, x.internal", "<lan-host>, <lan-host>");
    becomes("fe80::1a2b:3c4d and [2001:db8::7]:443", "<ip> and [<ip>]:443");
    becomes("2001:db8:0:1:2:3:4:5", "<ip>");
    becomes("mac 02:00:5e:10:00:0a", "mac <mac>");
    // Nobody's address, versions, times, code.
    same("127.0.0.1 *nintendo.com 0.0.0.0 255.255.255.255 ::1");
    same("Atmosphère 1.12.2, firmware 23.6.0, 1.2.3.4.5, v1.2.3.4, 300.1.2.3");
    same("10:00:00.123 I x aes::dec std::format a:b:c 12:30:45");
    same("local api.github.com/repos raw.githubusercontent.com theme.local_file");
}

static void test_secrets()
{
    becomes("GET https://someone:hunter2@shop.example.org/list", "GET https://<login>@shop.example.org/list");
    same("GET https://shop.example.org/@list");
    becomes("write to someone.else+x@example.org now", "write to <email> now");
    same("npm @types/node and a@b");
    becomes("token ghu_0123456789abcdefghijABCDEFGHIJ012345", "token <secret>");
    becomes("github_pat_0123456789abcdefghij_ABCDEFGHIJ", "<secret>");
    becomes("Authorization: Bearer abc.DEF-123_x", "Authorization: Bearer <secret>");
    becomes("{\"password\": \"hunter 2\", \"token\":\"abc\"}", "{\"password\": \"<secret>\", \"token\":\"<secret>\"}");
    becomes("{\"password\": \"a\\\"b\"}", "{\"password\": \"<secret>\"}");
    becomes("list?token=abc123&page=2", "list?token=<secret>&page=2");
    becomes("{\"mqtt_password\": \"hunter2\", \"github-token\":\"abc\"}", "{\"mqtt_password\": \"<secret>\", \"github-token\":\"<secret>\"}");
    becomes("list?page=2&shop_token=abc123", "list?page=2&shop_token=<secret>");
    same("{\"password\": \"\", \"pin_lock\": \"changes\", \"token\": null}");
    same("user=set password=set token=none, token: kept, signed out, token forgotten");
}

static void test_kept()
{
    // What a report is for: codes, title ids, content ids, commits, dates.
    same("");
    same("\n\n");
    same("sync: the author id cannot be read (rc 0x0001088E)");
    same("now playing 0100000000010000, build 57e91190 of 20261222");
    same("I install writing 00112233445566778899aabbccddeeff.nca (12 bytes)");
    same("logs/sessions/session_20261222_101500.txt");
    same("GET https://example.org/tree/57e91190/docs, cache/covers/1a2b3c4d.jpg, playguard-57e91190.nro");
    same("package3 1.12.2 rev 57e91190; publish 57e91190, base 57e91190");
    same("Crashed at 0x7100001234 / é ⏎ …");
}

static void test_words()
{
    const std::vector<privacy::Word> words = { { "mqtt.example.org", "<broker>" }, { "nas", "<broker>" },
                                               { "example.org", "<server>" },      { "", "<never>" },
                                               { "0a1b2c3d", "<id>" } };
    CHECK(hide("to MQTT.Example.org:1883", words) == "to <broker>:1883");   // whatever its case
    CHECK(hide("nas nasty dynas nas-2 nas_x (nas)", words) == "<broker> nasty dynas nas-2 nas_x (<broker>)");
    CHECK(hide("mqtt.example.org example.org", words) == "<broker> <server>");   // the longest first
    CHECK(hide("rc 0a1b2c3d", words) == "rc <id>");
    // An id stands between any two separators, unlike a name.
    CHECK(hide("home_0a1b2c3d_state x-0a1b2c3d-y 0a1b2c3d4e", words) == "home_<id>_state x-<id>-y 0a1b2c3d4e");
    CHECK(hide("nothing here", words) == "nothing here");
}

int main()
{
    test_serial();
    test_ids();
    test_broker();
    test_network();
    test_secrets();
    test_kept();
    test_words();
    return CHECK_DONE("privacy tests passed");
}
