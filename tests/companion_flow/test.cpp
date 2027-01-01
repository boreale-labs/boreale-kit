// source/action/companion_flow.cpp with no screen and no server: the app's
// gate (servers_flow::allowed, a parent's code) stands before a companion is
// added and before a new address is taken, from the bell and after a sign-in.
// Refused, nothing changes and it is still offered; a no needs no code.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include <cstdio>
#include <map>
#include <string>
#include <vector>

#include "action/companion_flow.hpp"
#include "action/notices.hpp"
#include "action/servers_flow.hpp"
#include "check.h"
#include "core/local_time.h"
#include "kit_app.hpp"
#include "lantern_kit/companions.hpp"
#include "lantern_kit/platform.hpp"
#include "temp_dir.hpp"
#include "util/services.hpp"
#include "ui/ui.hpp"

using lantern_kit::Server;
namespace companions = lantern_kit::companions;

namespace
{
bool                                         s_allowed = true;
int                                          s_asked, s_joined, s_saved, s_done, s_refused;
bool                                         s_offer = false, s_has_moved = false;
ui::Dialog                                   s_dialog;
std::function<void()>                        s_confirm;
std::map<std::string, std::function<void()>> s_bell;

Server main_server()
{
    Server s;
    s.id      = "main";
    s.uid     = "uid-main";
    s.name    = "Main";
    s.wan_url = "https://main.example.org";
    return s;
}

std::vector<Server> s_servers{ main_server() };

void press(const char* label)
{
    for (const auto& [name, act] : s_dialog.buttons)
        if (name == label) return act();
    CHECK(!"no such button");
}

void reset(bool allowed)
{
    s_allowed = allowed;
    s_asked = s_joined = s_saved = s_done = s_refused = 0;
    s_dialog.buttons.clear();
    s_confirm = nullptr;
}
}   // namespace

// ---- what the app and the console answer
namespace servers_flow
{
bool allowed()
{
    s_asked++;
    return s_allowed;
}
}   // namespace servers_flow
namespace app
{
bool read_only() { return false; }
}
extern "C" bool time_local_now(u64* posix, LocalTime*)
{
    *posix = 1'800'000'000;
    return true;
}
namespace ui
{
Dialog* dialog(const std::string&)
{
    s_dialog.buttons.clear();
    return &s_dialog;
}
void confirm(const std::string&, const std::string&, std::function<void()> yes) { s_confirm = std::move(yes); }
}   // namespace ui
namespace notices
{
void set(const std::string& id, Level, const std::string&, const std::string&, const std::string&, std::function<void()> act,
         const std::string&)
{
    s_bell[id] = std::move(act);
}
void resolved(const std::string& id) { s_bell.erase(id); }
}   // namespace notices

// ---- the servers and what they name
namespace lantern_kit
{
std::vector<Server> load_servers() { return s_servers; }
bool                save_servers(const std::vector<Server>& servers, std::string*)
{
    s_servers = servers;
    s_saved++;
    return true;
}
std::string load_device_name() { return "Console"; }
// Passed on to the fakes, never looked into.
SignInWorld make_world()
{
    alignas(std::max_align_t) static unsigned char unused[sizeof(void*)];
    SignInWorld world;
    world.env   = reinterpret_cast<Env*>(unused);
    world.store = reinterpret_cast<lantern::CredentialStore*>(unused);
    return world;
}
}   // namespace lantern_kit

namespace lantern_kit::companions
{
Book load() { return {}; }
bool save(const Book&, std::string*) { return true; }
bool due(const Book&, const Server&, int64_t) { return false; }
void keep(Book&, List, const std::vector<Server>&) {}
void refuse(Book&, const std::string&, const std::string&) { s_refused++; }
void allow(Book&, const std::string&) {}
std::vector<Offer> offers(const Book&, const std::vector<Server>&)
{
    if (!s_offer) return {};
    Offer o;
    o.there.uid  = "uid-holiday";
    o.there.name = "Holiday house";
    o.by         = main_server();
    return { o };
}
std::vector<Offer> said_no(const Book&, const std::vector<Server>&) { return {}; }
std::string        host(const Named&) { return "holidays.example.org"; }
std::optional<List> read(const Server& by, Env&, lantern::CredentialStore&, int64_t, std::string*)
{
    List list;
    list.by = by.uid;
    return list;
}
Joined join(const Offer&, const std::string&, const std::function<SignInWorld()>&, const std::function<bool(int)>&)
{
    s_joined++;
    Joined j;
    j.how  = How::ADDED;
    j.keep = [](std::string*) { return true; };
    return j;
}
std::vector<Moved> moved(const List&, const std::vector<Server>&, Env&, lantern::CredentialStore&)
{
    if (!s_has_moved) return {};
    Moved m{ main_server(), "Holiday house", true };
    m.server.wan_url = "https://main-new.example.org";
    return { m };
}
}   // namespace lantern_kit::companions

static void test_add_from_the_bell()
{
    s_offer = true;
    companion_flow::start({});
    const std::string id = std::string(companion_flow::NOTICE) + "uid-holiday";
    CHECK(s_bell.contains(id));

    reset(false);
    s_bell[id]();
    CHECK(s_asked == 0);   // the question itself needs no code
    press("companion/add");
    CHECK(s_asked == 1);
    CHECK(s_joined == 0);
    CHECK(s_bell.contains(id));   // still offered

    reset(true);
    s_bell[id]();
    press("companion/add");
    CHECK(s_asked == 1);
    CHECK(s_joined == 1);
}

static void test_refusing_needs_no_code()
{
    s_offer = true;
    companion_flow::say_again();
    reset(false);
    s_bell[std::string(companion_flow::NOTICE) + "uid-holiday"]();
    press("companion/no");
    CHECK(s_asked == 0);
    CHECK(s_refused == 1);
}

static void test_add_after_a_sign_in()
{
    s_offer = true;
    reset(false);
    companion_flow::ask(main_server(), []() { s_done++; });
    press("companion/add");
    CHECK(s_joined == 0);
    CHECK(s_done == 1);   // the sign-in goes on

    reset(true);
    companion_flow::ask(main_server(), []() { s_done++; });
    press("companion/add");
    CHECK(s_joined == 1);
    CHECK(s_done == 1);
}

static void test_new_address()
{
    s_offer     = false;
    s_has_moved = true;
    reset(false);
    companion_flow::ask(main_server(), nullptr);
    const std::string id = std::string(companion_flow::NOTICE_MOVED) + "uid-main";
    REQUIRE(s_bell.contains(id));
    s_bell[id]();
    REQUIRE(s_confirm != nullptr);
    s_confirm();
    CHECK(s_asked == 1);
    CHECK(s_saved == 0);
    CHECK(s_bell.contains(id));

    reset(true);
    s_bell[id]();
    s_confirm();
    CHECK(s_saved == 1);
    CHECK(s_servers.front().wan_url == "https://main-new.example.org");
    CHECK(!s_bell.contains(id));
}

// Companions turned off for the server that names them (§ 5.12): nothing is read
// of its list or offered from it; on again, it is.
static void test_switched_off()
{
    std::string why;
    CHECK(services::turn("uid-main", services::Extra::COMPANIONS, false, &why));
    s_offer     = true;
    s_has_moved = false;
    reset(true);
    companion_flow::say_again();
    CHECK(!s_bell.contains(std::string(companion_flow::NOTICE) + "uid-holiday"));
    companion_flow::ask(main_server(), []() { s_done++; });
    CHECK(s_done == 1 && s_dialog.buttons.empty());

    CHECK(services::turn("uid-main", services::Extra::COMPANIONS, true, &why));
    companion_flow::say_again();
    CHECK(s_bell.contains(std::string(companion_flow::NOTICE) + "uid-holiday"));
}

int main()
{
    TempDir tmp("companion_flow", TempDir::Enter);
    test_add_from_the_bell();
    test_refusing_needs_no_code();
    test_add_after_a_sign_in();
    test_new_address();
    test_switched_off();
    return CHECK_DONE("companion_flow: all tests passed");
}
