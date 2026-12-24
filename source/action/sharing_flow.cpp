// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "action/sharing_flow.hpp"

#if __has_include(<lantern/client.hpp>)   // an app without the SDK compiles this file to nothing

#include <chrono>
#include <ctime>
#include <memory>
#include <utility>

#include <aurore.hpp>
#include <aurore/cadran/util/text.hpp>

#include "action/lantern_sign_in_flow.hpp"
#include "activity/sharing_ask_activity.hpp"
#include "activity/sharing_choices_activity.hpp"
#include "app_id.h"
#include "core/local_time.h"
#include "kit_app.hpp"
#include "lantern_kit/platform.hpp"
#include "lantern_kit/sharing.hpp"
#include "ui/ui.hpp"
#include "util/klog.hpp"

namespace sharing_flow
{
namespace
{
using lantern_kit::Sharing;
using lantern_kit::SharingSent;
using sharing::Items;
using sharing::State;

// The console's date; UTC's when it cannot tell its time zone.
std::chrono::year_month_day today()
{
    using namespace std::chrono;
    u64       now = 0;
    LocalTime l = {};
    if (time_local_now(&now, &l)) return year(l.year) / month(l.month) / day(l.day);
    return floor<days>(sys_seconds(seconds(now)));
}

std::shared_ptr<Sharing> desk(const lantern_kit::Server& server, const App& app)
{
    return std::make_shared<Sharing>(server, app.homebrew, app.reads, lantern_kit::make_world, today);
}

server_space::Server shown_as(const lantern_kit::Server& server)
{
    server_space::Server s;
    s.address = text::short_url(server.wan_url.empty() ? server.lan_url : server.wan_url);
    s.name    = server.name.empty() ? s.address : server.name;
    return s;
}

// A yes, or a stop, is worth a document at once.
void send_soon(const lantern_kit::Server& server, const App& app)
{
    ui::in_background("Sharing", [server, app]() { (void)send_if_due(server, app); });
}

// `free`: whether the question may come up now.
void ask_when(const lantern_kit::Server& server, App app, std::function<bool()> free, std::function<void()> done)
{
    const auto over = [done = std::move(done)]() {
        if (done) done();
    };
    if (app::read_only() || server.uid.empty()) return over();
    auto sharing = desk(server, app);
    ui::in_background("Sharing", [server, app = std::move(app), free = std::move(free), over, sharing]() {
        const State state = sharing->load();
        const bool  asks = state.got == server_space::Got::OK && !state.ask.empty() && sharing->may_show(sharing::print_of(state));
        if (ui::quitting()) return;
        aurore::sync([server, app, free, over, sharing, state, asks]() {
            if (!asks || !free()) {
                klog::debug("sharing", "no question: {}", asks ? "not the time" : "nothing new to ask");
                return over();
            }
            SharingAskActivity::Service s;
            s.server  = shown_as(server);
            s.state   = state;
            s.allowed = app.allowed;
            s.answer  = [sharing](const State& shown, Items yes) { return sharing->answer(shown, yes); };
            s.done    = [server, app, over](bool answered) {
                if (answered) send_soon(server, app);
                over();
            };
            sharing->shown(sharing::print_of(state));
            aurore::Application::pushActivity(new SharingAskActivity(std::move(s)));
        });
    });
}
}   // namespace

void ask(const lantern_kit::Server& server, App app, std::function<void()> done)
{
    ask_when(server, std::move(app), []() { return true; }, std::move(done));
}

void ask_at_start(const lantern_kit::Server& server, App app, aurore::Activity* main)
{
    ask_when(server, std::move(app), [main]() { return ui::on_top(main) && ui::claim_start_screen("what a server asks"); }, nullptr);
}

void open(const lantern_kit::Server& server, App app)
{
    klog::info("sharing", "the setting asked for");
    auto sharing = desk(server, app);
    SharingChoicesActivity::Service s;
    s.server        = shown_as(server);
    s.load          = [sharing]() { return sharing->load(); };
    s.change        = [sharing](const State& shown, Items yes) { return sharing->change(shown, yes); };
    s.changed       = [server, app]() { send_soon(server, app); };
    s.allowed       = app.allowed;
    s.sign_in_again = [server, app]() {
        lantern_sign_in_flow::start(server, [app, id = server.id](bool signed_in) {
            if (!signed_in) return;
            // As it is now: its uid may be new.
            const auto all = lantern_kit::load_servers();
            if (const auto* fresh = lantern_kit::find_server(all, id)) open(*fresh, app);
        });
    };
    aurore::Application::pushActivity(new SharingChoicesActivity(std::move(s)));
}

sharing::Offer offer(const lantern_kit::Server& server, const App& app)
{
    if (server.uid.empty()) return sharing::Offer::NONE;
    const State state = desk(server, app)->load();
    // Something is on still: there is a setting to stop it.
    return state.on.empty() ? state.offer : sharing::Offer::ASKS;
}

void measured(const lantern_kit::Server& server, const App& app, const lantern::MeasuredDownload& download)
{
    if (app::read_only() || server.uid.empty()) return;
    (void)desk(server, app)->measured(download);
}

SharingSent send_if_due(const lantern_kit::Server& server, const App& app)
{
    const auto sharing = desk(server, app);
    if (app::read_only() || !sharing->due((int64_t)std::time(nullptr))) {
        klog::verbose("sharing", "nothing is due");
        return SharingSent::NOTHING;
    }
    if (app.ready && !app.ready()) {
        klog::debug("sharing", "due, but the app has not read what it sends yet");
        return SharingSent::NOTHING;
    }
    const SharingSent how = sharing->send(APP_NAME, app::version(), app.fill);
    klog::debug("sharing", "of the day: {}", lantern_kit::name(how));
    return how;
}

}   // namespace sharing_flow

#endif   // the Lantern SDK
