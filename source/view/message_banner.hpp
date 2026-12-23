// message_banner — the card a message may have at the top of an app's main
// screen: its image, its first line, who it is from, "See" and "Close". It
// stays until it is closed, seen or over, and holds nothing back: the focus
// goes past it. action/message_flow fills it.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <aurore.hpp>
#include <functional>
#include <memory>
#include <string>

#include "view/message_view.hpp"

namespace message_banner
{

struct Banner
{
    std::string title;
    std::string line;
    bool        important = false;
    message_view::Host host{};
    std::optional<rich_message::Image> image{};
    std::function<void()> see;
    std::function<void()> close;
};
Banner of(const server_space::Server& server, const message_view::Host& host, const server_space::Message& message);
aurore::Box* make(const Banner& what, const std::shared_ptr<bool>& alive);

}   // namespace message_banner
