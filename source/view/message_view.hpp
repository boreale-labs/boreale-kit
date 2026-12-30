// message_view — a server's rich message drawn, the same everywhere it shows
// (the conversation, a poster, a banner): its text in blocks, its image, its
// buttons. The sizes are those of the preview the server's administrators
// have, so that they see what a console shows.
//
// The app says what a message may do (Host): nothing here opens, downloads or
// sends anything by itself, and a part the app does not take is not shown. A
// text of a server is only ever put in a label: never in a dialog's own
// layout, which reads titles and tables in it.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <aurore.hpp>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "util/server_space.hpp"

namespace message_view
{

// What the app does for the messages of one server. Any may be unset.
struct Host
{
    // Which server, in this console's settings (util/message_settings): its uid, the same for every app. "": the settings do not apply.
    std::string server{};
    // The image's file (PNG or JPEG), its digest checked; nothing when there is
    // none to have. Off the UI thread. Unset: messages are shown without theirs.
    std::function<std::optional<std::vector<uint8_t>>(const rich_message::Image& image)> image;
    // Whether the app has what a button opens, now: a game's page, a screen.
    // Asked for the OPEN_ and GET_TITLE ones; one it has not is not shown. Unset: none is.
    std::function<bool(const rich_message::Button& button)> can;
    // Opens it: the page or the screen as its user would reach it, with the same
    // checks, and nothing done there without another press.
    std::function<void(const rich_message::Button& button)> press;
    // Sends an answer, once its user confirmed it; false, with why. Off the UI thread. Unset: questions are not shown.
    std::function<bool(const std::string& message, const std::string& choice, std::string* why)> answer;
    // Shows what the server requires, when an answer says it waits for the
    // agreement: it is then sent again. Unset: said.
    server_space::Agreement agreement;
    // Runs `then` once the PIN that protects the app was given. Unset: no PIN.
    std::function<void(std::function<void()> then)> guard;
    // The whole text of a message was on the screen. Said once for each by a
    // screen; the app keeps it or not (its user's agreement is its business).
    std::function<void(const std::string& message)> seen;
    // Where to stop the choosing of messages from what this console shares. Unset: only said.
    std::function<void()> stop_targeting;
    // Opens how this server may show its messages (activity/message_settings_activity). Unset: not offered.
    std::function<void()> settings;
};

struct Style
{
    float text = 20;      // the words
    float width = 640;    // the room they have, to put the buttons in lines
    float pad_height = 46;
    float pad_text = 20;
    float pad_side = 22;
    float ask_height = 46;
    float ask_text = 20;
};
Style poster_style(float width);
Style bubble_style(float width);

// A column of blocks.
aurore::Box* words(const std::vector<rich_message::Block>& blocks, const Style& style);

// The image, cropped to fill `width` x `height` (0: as tall as its parent): room is kept while it comes;
// `gone` runs (on the UI thread) when there is none to show.
aurore::Box* picture(const Host& host, const rich_message::Image& image, float width, float height, float radius, std::function<void()> gone = nullptr);
// Reads and checks the image so that picture() has it at once; `ready` (UI
// thread) tells whether there is one. Off the UI thread in between.
void prepare(const Host& host, const rich_message::Image& image, std::function<void(bool)> ready);
bool has_picture(const Host& host, const server_space::Message& message);

// What a button says: "Get Frostline Tales", "See the updates"; the link's
// label and host.
std::string label_of(const rich_message::Button& button);
bool shown(const Host& host, const rich_message::Button& button);
// The buttons in lines, the answers last; nullptr when there is none to show.
// `answered` runs once the server took an answer, with its choice.
aurore::Box* buttons(const Host& host, const std::string& server_name, const server_space::Message& message, const Style& style,
                     const std::shared_ptr<bool>& alive, std::function<void(const std::string& choice)> answered);
// One of them, for a banner's own.
aurore::Box* pad(const std::string& text, float height, float size, float side, const std::shared_ptr<bool>& alive, std::function<void()> run);

// "Chosen for this console from what it shares", to press when it leads
// somewhere; nullptr for a message that was not.
aurore::Box* why_me(const Host& host, const server_space::Message& message, const std::shared_ptr<bool>& alive);

}   // namespace message_view
