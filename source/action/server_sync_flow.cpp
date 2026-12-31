// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "action/server_sync_flow.hpp"

#if __has_include(<lantern/client.hpp>)

#include <utility>

#include <aurore.hpp>

#include "action/server_messages_flow.hpp"
#include "action/servers_flow.hpp"
#include "action/sharing_flow.hpp"
#include "lantern_kit/sharing.hpp"
#include "ui/ui.hpp"
#include "util/klog.hpp"

namespace server_sync_flow
{

namespace
{
// What is due to the server, off the UI thread. Nothing due is not a failure.
void send_due(const lantern_kit::Server& server, const App& app, std::optional<sharing_flow::App> sharing, bool read,
              std::function<void(bool)> done)
{
    ui::in_background("Synchronise", [server, backups = app.backups, sharing = std::move(sharing), read, done = std::move(done)]() {
        bool ok = read;
        if (sharing && sharing_flow::send_if_due(server, *sharing) == lantern_kit::SharingSent::FAILED) ok = false;
        if (backups) {
            const auto sent = app_backup_flow::send_if_due(server, *backups);
            if (sent && *sent != app_backup::Sent::OK) ok = false;
        }
        klog::info("servers", "synchronised: app's part {}, all {}", read, ok);
        aurore::sync([done, ok]() { done(ok); });
    });
}
}   // namespace

std::function<void(std::function<void(bool)>)> of(const lantern_kit::Server& server, App app)
{
    return [server, app = std::move(app)](std::function<void(bool)> done) {
        klog::debug("servers", "synchronising");
        servers_flow::ask_again(server.id);
        servers_flow::look();
        // The app's part first: what is shared is filled from what it read.
        const auto then = [server, app, done = std::move(done)](bool read) {
            server_messages_flow::refresh(server, [server, app, read, done]() {
                const sharing_flow::App*         mine = sharing_flow::app();
                std::optional<sharing_flow::App> sharing;
                if (mine) sharing = *mine;
                send_due(server, app, std::move(sharing), read, done);
            });
        };
        if (app.read) return app.read(server, then);
        then(true);
    };
}

}   // namespace server_sync_flow

#endif   // the Lantern SDK
