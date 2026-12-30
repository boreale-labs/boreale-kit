// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "action/line_flow.hpp"

#if __has_include(<lantern/client.hpp>)   // an app without the SDK compiles this file to nothing

#include <algorithm>
#include <map>
#include <set>
#include <utility>

#include <aurore.hpp>

#include "kit_text.hpp"
#include "lantern_kit/line.hpp"
#include "lantern_kit/platform.hpp"
#include "lantern_kit/sign_in_attempt.hpp"
#include "ui/ui.hpp"
#include "util/klog.hpp"
#include "util/listeners.hpp"
#include "view/line_text.hpp"

namespace line_flow
{
namespace
{
using lantern_kit::Server;
using lantern_kit::line::Asked;
using waiting_line::Stand;

struct Keeping
{
    int  turn = 0;   // of the last keep(): an older one's timer does nothing
    bool on = false;
};
std::map<std::string, Keeping> s_keeping;   // by uid
std::set<std::string>          s_passing;   // a pass is being used there
Listeners                      s_listeners;

// `call` with a client signed in to `server`, off the UI thread, then `done` on it.
void with(const Server& server, const char* what, std::function<Asked(lantern::Client&, Place*)> call, std::function<void(Asked, Place)> done)
{
    ui::in_background("Line", [server, what, call = std::move(call), done = std::move(done)]() {
        const lantern_kit::SignInWorld world = lantern_kit::make_world();
        Asked                          how = Asked::FAILED;
        Place                          at;
        bool                           frozen = false;
        if (world.problem.empty()) {
            auto to = lantern_kit::connect(server, *world.env, *world.store);
            if (to.status == lantern_kit::Status::Ok) how = call(*to.client, &at);
            else klog::debug("lantern", "line: {}: not connected", what);
            frozen = to.suspended;
        } else klog::warn("lantern", "line: no transport: {}", world.problem);
        if (ui::quitting()) return;
        aurore::sync([server, frozen, how, at, done]() {
            if (frozen) let_go(server);   // no place to keep while the access is suspended
            done(how, at);
            s_listeners.notify();
        });
    });
}

void ask(const Server& server, int turn)
{
    const auto current = [uid = server.uid, turn]() {
        const auto it = s_keeping.find(uid);
        return !ui::quitting() && it != s_keeping.end() && it->second.on && it->second.turn == turn;
    };
    if (!current()) return;
    with(server, "keep", [](lantern::Client& c, Place* at) { return lantern_kit::line::look(c, at); }, [server, turn, current](Asked how, Place at) {
        if (!current()) return;
        if (how == Asked::OK && at.stand != Stand::WAITING) {
            klog::info("lantern", "line: {}", at.stand == Stand::TURN ? "its turn has come" : at.stand == Stand::FREE ? "nothing to wait for any more" : "the place is lost");
            s_keeping[server.uid].on = false;
            return;
        }
        aurore::delay((long)(how == Asked::OK ? waiting_line::ask_again(at) : 60) * 1000, [server, turn]() { ask(server, turn); });
    });
}
}   // namespace

std::optional<Place> place(const Server& server) { return lantern_kit::line::place(server.uid); }

void keep(const Server& server)
{
    Keeping& k = s_keeping[server.uid];
    if (server.uid.empty() || k.on) return;
    k.on = true;
    klog::debug("lantern", "line: the place is kept while something else goes on");
    const auto at = place(server);
    aurore::delay((long)(at ? waiting_line::ask_again(*at) : 1) * 1000, [server, turn = ++k.turn]() { ask(server, turn); });
}

void let_go(const Server& server)
{
    if (const auto it = s_keeping.find(server.uid); it != s_keeping.end()) it->second.on = false;
}

bool kept(const Server& server)
{
    const auto it = s_keeping.find(server.uid);
    return it != s_keeping.end() && it->second.on;
}

void use_pass(const Server& server)
{
    const auto at = place(server);
    if (!at || !waiting_line::can_pass(*at) || s_passing.contains(server.uid)) {
        klog::debug("lantern", "line: no pass to use now");
        return;
    }
    const std::string left = *at->passes == 1 ? kit_text::str("line/pass_last") : kit_text::str("line/pass_left", *at->passes);
    ui::confirm(kit_text::str("line/pass_ask") + "\n\n" + left, kit_text::str("line/pass"), [server]() {
        if (!s_passing.insert(server.uid).second) return;
        with(server, "pass", [](lantern::Client& c, Place* to) { return lantern_kit::line::use_pass(c, to); }, [server](Asked how, Place to) {
            s_passing.erase(server.uid);
            if (how == Asked::OK && kept(server)) {   // asked again at the time that goes with its new place
                let_go(server);
                keep(server);
            }
            if (how == Asked::OK) ui::notify(to.stand == Stand::WAITING ? line_text::phrase(to) : kit_text::str("line/pass_used"), ui::Toast::Done);
            else ui::notify(kit_text::str(how == Asked::NO_PASS ? "line/pass_none" : "line/pass_failed"));
        });
    });
}

void leave(const Server& server)
{
    let_go(server);
    if (server.uid.empty()) return;
    with(server, "leave", [](lantern::Client& c, Place*) { return lantern_kit::line::leave(c) ? Asked::OK : Asked::FAILED; }, [](Asked, Place) {});
}

int  listen(std::function<void()> fn) { return s_listeners.listen(std::move(fn)); }
void unlisten(int id) { s_listeners.unlisten(id); }

}   // namespace line_flow

#endif   // the Lantern SDK
