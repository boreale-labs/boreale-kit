// Host tests for source/util/outgoing.cpp: the one way out for a report, a
// journal or a list: the common rules, link.conf's own values, then the
// app's words and rules. Every value here is made up.
#include "check.h"
#include "temp_dir.hpp"
#include <string>

#include "util/log_upload.hpp"
#include "util/outgoing.hpp"
#include "util/paths.hpp"

int main()
{
    TempDir tmp("outgoing", TempDir::Enter);

    // No link.conf: the common rules alone.
    CHECK(outgoing::clean("XAW10012345678 at relay.example.org") == "<serial> at relay.example.org");

    const std::string conf = paths::sd_root() + "/config/boreale/link.conf";
    CHECK(paths::ensure_dir(paths::sd_root() + "/config/boreale"));
    CHECK(paths::atomic_write(conf, "schema=1\nhost=relay.example.org\nport=8883\nusername=mqtt\npassword=playguard\n"
                                    "console_id=0a1b2c3d\n"));
    // The broker and the console id wherever they are. The user name and the
    // password are never logged: hiding a common word would tell it.
    CHECK(outgoing::clean("lost relay.example.org, retained 0a1b2c3d, mqtt=5.0 playguard") ==
          "lost <broker>, retained <id>, mqtt=5.0 playguard");

    // What the app adds: values asked for at each text, and a rule of its own.
    std::string shop = "shop.example.org";
    outgoing::add_words([&shop]() { return std::vector<privacy::Word>{ { shop, "<server>" } }; });
    outgoing::add_rule([](const std::string& text) {
        std::string out = text;
        const size_t at = out.find("Alex");
        return at == std::string::npos ? out : out.replace(at, 4, "<name>");
    });
    CHECK(outgoing::clean("Alex: shop.example.org, relay.example.org") == "<name>: <server>, <broker>");
    shop = "other.example.org";
    CHECK(outgoing::clean("other.example.org shop.example.org") == "<server> shop.example.org");

    // Every file of a report, its name left alone; what debug_files() reads included.
    CHECK(paths::atomic_write(paths::config_file(),
                              "{\n \"activity_account\": \"00112233445566778899AABBCCDDEEFF\",\n \"theme\": \"dark\"\n}\n"));
    std::vector<log_upload::Part> parts = log_upload::debug_files();
    parts.push_back({ "logs/sessions/session_20261222_101500.txt", "relay.example.org\nXAW10012345678\n" });
    outgoing::clean(parts);
    REQUIRE(parts.size() == 2);
    CHECK(parts[0].name == "config.json" &&
          parts[0].content == "{\n \"activity_account\": \"<id>\",\n \"theme\": \"dark\"\n}\n");
    CHECK(parts[1].name == "logs/sessions/session_20261222_101500.txt" && parts[1].content == "<broker>\n<serial>\n");

    return CHECK_DONE("outgoing tests passed");
}
