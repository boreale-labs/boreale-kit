// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "view/message_banner.hpp"

#include <aurore/cadran/ui/cadran_kit.hpp>
#include <aurore/cadran/ui/guarded.hpp>

#include "kit_text.hpp"
#include "view/server_card.hpp"

namespace message_banner
{

namespace
{
constexpr float RADIUS = 18, PAD = 18, IMAGE = 72, TITLE = 25, LINE = 21;
}   // namespace

Banner of(const server_space::Server& server, const message_view::Host& host, const server_space::Message& m)
{
    const auto        blocks = rich_message::blocks_of(m.parts, m.body);
    const std::string rest = rich_message::rest_of(blocks);
    Banner b{ rich_message::first_line(blocks), rest.empty() ? server.name : server.name + " · " + rest, m.important, host, {}, nullptr, nullptr };
    if (message_view::has_picture(host, m)) b.image = m.parts.image;
    return b;
}

aurore::Box* make(const Banner& what, const std::shared_ptr<bool>& alive)
{
    aurore::Box* card = cadran::kit::card(false, false);
    card->setAxis(aurore::Axis::ROW);
    card->setAlignItems(aurore::AlignItems::CENTER);
    card->setPadding(PAD);
    card->setCornerRadius(cadran::kit::corner(RADIUS));
    card->setThemeColor("borderColor", what.important ? "cadran/amber" : "cadran/teal");
    if (what.image) {
        auto* held = new aurore::Box(aurore::Axis::ROW);
        held->setShrink(0);
        held->setMarginRight(18);
        held->addView(message_view::picture(what.host, *what.image, IMAGE, IMAGE, 12, ui::guarded(std::weak_ptr<bool>(alive), [held]() {
            held->setVisibility(aurore::Visibility::GONE);
        })));
        card->addView(held);
    }
    auto* said = new aurore::Box(aurore::Axis::COLUMN);
    said->setAlignItems(aurore::AlignItems::STRETCH);
    said->setWidth(0);
    said->setGrow(1);
    aurore::Label* title = cadran::kit::display(what.title, TITLE);
    title->setSingleLine(true);
    said->addView(title);
    server_card::add_label(said, what.line, LINE, "cadran/text2", 4)->setSingleLine(true);
    card->addView(said);
    for (const auto& [key, run] : { std::pair{ "messages/see", what.see }, std::pair{ "messages/close", what.close } }) {
        aurore::Box* pad = message_view::pad(kit_text::str(key), 50, LINE, 22, alive, run);
        pad->setMarginLeft(14);
        pad->setShrink(0);
        card->addView(pad);
    }
    return card;
}

}   // namespace message_banner
