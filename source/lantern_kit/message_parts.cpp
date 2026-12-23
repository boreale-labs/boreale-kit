// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#if __has_include(<lantern/rich_messages.hpp>)   // an app without it compiles this file to nothing
#include "lantern_kit/message_parts.hpp"

#include <algorithm>
#include <utility>

#include <lantern/sha256.hpp>

#include "util/date.hpp"
#include "util/klog.hpp"

namespace lantern_kit
{

namespace
{
using rich_message::Block;
using rich_message::Button;
using rich_message::Display;
using rich_message::Level;

constexpr size_t IMAGES_KEPT = 500;   // as many as the messages of a conversation

std::string text(const lantern::String& s) { return std::string(s.data(), s.size()); }

std::string id_of(const lantern::MessageImage& image)
{
    const auto hex = lantern::to_hex(image.sha256);
    return std::string(hex.data(), hex.size());
}

rich_message::Runs runs_of(const lantern::Vector<lantern::MessageRun>& runs)
{
    rich_message::Runs out;
    for (const lantern::MessageRun& r : runs) out.push_back({ text(r.text), r.bold.value_or(false) });
    return out;
}

std::vector<Block> blocks_of(const lantern::Vector<lantern::MessageBlock>& rich)
{
    std::vector<Block> out;
    if (rich.empty() || !lantern::plain_rich(rich)) return out;   // a kind to come, or not well formed: the body
    for (const lantern::MessageBlock& b : rich) {
        Block block;
        if (b.kind == "list") {
            block.kind = Block::Kind::LIST;
            for (const auto& item : b.items) block.lines.push_back(runs_of(item.runs));
        } else {
            block.kind = b.kind == "heading" ? Block::Kind::HEADING : Block::Kind::PARAGRAPH;
            block.lines.push_back(runs_of(b.runs));
        }
        out.push_back(std::move(block));
    }
    return out;
}

std::optional<Button> button_of(const lantern::MessageAction& a)
{
    static constexpr std::pair<std::string_view, Button::Kind> KINDS[] = {
        { "open_title", Button::Kind::OPEN_TITLE }, { "open_homebrew", Button::Kind::OPEN_HOMEBREW }, { "get_title", Button::Kind::GET_TITLE },
        { "open_screen", Button::Kind::OPEN_SCREEN }, { "answer", Button::Kind::ANSWER }, { "link", Button::Kind::LINK },
    };
    static constexpr std::pair<std::string_view, Button::Screen> SCREENS[] = {
        { "updates", Button::Screen::UPDATES }, { "downloads", Button::Screen::DOWNLOADS }, { "requests", Button::Screen::REQUESTS },
        { "account", Button::Screen::ACCOUNT }, { "telemetry", Button::Screen::TELEMETRY },
    };
    const auto kind = std::ranges::find_if(KINDS, [&a](const auto& k) { return a.kind == k.first; });
    if (kind == std::end(KINDS)) return std::nullopt;
    Button b;
    b.kind     = kind->second;
    b.platform = text(a.platform);
    b.target   = text(b.kind == Button::Kind::OPEN_HOMEBREW ? a.homebrew : a.title_id);
    b.part     = text(a.app_id);
    b.name     = text(a.name);
    b.chosen   = text(a.chosen);
    b.url      = text(a.url);
    b.label    = text(a.label);
    for (const auto& c : a.choices) b.choices.push_back({ text(c.id), text(c.label) });
    if (b.kind == Button::Kind::OPEN_SCREEN) {
        const auto screen = std::ranges::find_if(SCREENS, [&a](const auto& s) { return a.screen == s.first; });
        if (screen == std::end(SCREENS)) return std::nullopt;
        b.screen = screen->second;
    }
    return b;
}
}   // namespace

rich_message::Parts parts_of(const lantern::Message& m)
{
    rich_message::Parts out;
    out.level   = m.level == "quiet" ? Level::QUIET : m.level == "important" ? Level::IMPORTANT : Level::INFO;
    out.display = rich_message::display_of(text(m.display)).value_or(Display::BRIEF);
    out.blocks  = blocks_of(m.rich);
    if (!m.rich.empty() && out.blocks.empty()) klog::debug("lantern", "messages: blocks that are not known, the text is shown");
    if (m.image) {
        const auto side = [](uint64_t n) { return (int)std::min<uint64_t>(n, 1 << 20); };
        out.image = rich_message::Image{ id_of(*m.image), side(m.image->width), side(m.image->height) };
    }
    for (const lantern::MessageAction& a : m.actions) {
        if (auto b = button_of(a)) out.buttons.push_back(std::move(*b));
        else klog::debug("lantern", "messages: a button that is not known is left out");
    }
    out.targeted = m.targeted.value_or(false);
    if (!m.expires.empty() && !date::iso_seconds(text(m.expires), &out.expires)) out.expires = 0;
    return out;
}

std::optional<bool> views_of(const lantern::AccountDetails& account) { return account.views; }

void MessageImages::keep(const lantern::Message& m)
{
    if (!m.image) return;
    const std::scoped_lock lock(lock_);
    if (images_.size() >= IMAGES_KEPT) images_.clear();   // those of the messages on the screen come again with them
    images_.insert_or_assign(id_of(*m.image), *m.image);
}

std::optional<std::vector<uint8_t>> MessageImages::read(lantern::Client& client, const rich_message::Image& image) const
{
    std::optional<lantern::MessageImage> what;
    {
        const std::scoped_lock lock(lock_);
        if (const auto it = images_.find(image.id); it != images_.end()) what = it->second;
    }
    if (!what) return std::nullopt;
    const auto bytes = client.message_image(*what);
    if (!bytes) {
        klog::info("lantern", "messages: an image is not to be had");
        return std::nullopt;
    }
    const auto* data = reinterpret_cast<const uint8_t*>(bytes->data());
    return std::vector<uint8_t>(data, data + bytes->size());
}

}   // namespace lantern_kit

#endif   // the Lantern SDK's rich messages
