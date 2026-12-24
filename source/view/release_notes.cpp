// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "view/release_notes.hpp"

#include <algorithm>

#include "kit_app.hpp"
#include "kit_text.hpp"
#include <aurore/cadran/ui/cadran_kit.hpp>
#include <aurore/cadran/ui/cadran_list.hpp>
#include <aurore/cadran/ui/live_prefs.hpp>
#include <aurore/cadran/util/emoji.hpp>
#include <aurore/cadran/util/markdown.hpp>
#include <aurore/cadran/util/text.hpp>
#include <aurore/cadran/view/emoji_label.hpp>
#include <aurore/cadran/view/markdown_view.hpp>

#include "ui/ui.hpp"
#include "util/changelog_digest.hpp"
#include "util/paths.hpp"
#include "view/changelog_view.hpp"

namespace release_notes
{
namespace
{
// The emoji `name` ("1f680", util/emoji.hpp) as an image `size` pixels wide;
// nullptr when it has no picture.
aurore::Image* icon(const std::string& name, float size)
{
    const std::string path = emoji_label::picture(name);
    if (path.empty()) return nullptr;
    auto* image = new aurore::Image();
    image->setScalingType(aurore::ImageScalingType::FIT);
    image->setImageFromRes(path);
    image->setWidth(size);
    image->setHeight(size);
    return image;
}

namespace kit = cadran::kit;

// "🚀 Features": its icon and its title in the display face, a card of its
// items to follow.
aurore::View* section(const changelog::Line& l, bool first)
{
    auto* row = new aurore::Box(aurore::Axis::ROW);
    row->setAlignItems(aurore::AlignItems::CENTER);
    row->setMarginTop(first ? 0 : 26);
    row->setMarginBottom(10);
    if (aurore::Image* image = icon(l.icon, 24)) {
        image->setMarginRight(10);
        row->addView(image);
    }
    row->addView(kit::display(emoji::drop(l.text), 20));
    return row;
}

// "activity" before an item of the full list: a small pill, as the boards'.
aurore::View* tag(const std::string& text)
{
    auto* box = new aurore::Box(aurore::Axis::ROW);
    box->setAlignItems(aurore::AlignItems::CENTER);
    box->setThemeColor("backgroundColor", "cadran/surf2");
    box->setThemeColor("borderColor", "cadran/line");
    box->setBorderThickness(1);
    box->setHeight(24);
    box->setCornerRadius(12);
    box->setPadding(0, 10, 0, 10);
    box->setMarginRight(10);
    box->setShrink(0.0f);
    aurore::Label* label = kit::label(emoji::drop(text), kit::TEXT_META, "cadran/text2");
    label->setSingleLine(true);
    box->addView(label);
    return box;
}

// One highlight: a card of the boards, its icon on the left (a teal bar
// when it has none), its title over its text; in half the row (`left`: the
// first half), the gap between the two split over both.
aurore::Box* card(const changelog::Line& l, const std::vector<std::string>& nested, bool left)
{
    auto* half = new aurore::Box(aurore::Axis::ROW);
    half->setWidthPercentage(50);
    half->setAlignItems(aurore::AlignItems::STRETCH);
    if (left) half->setPaddingRight(6);
    else half->setPaddingLeft(6);
    aurore::Box* box = kit::card(false, true);
    box->setAxis(aurore::Axis::ROW);
    box->setAlignItems(aurore::AlignItems::FLEX_START);
    box->setPadding(16, 20, 16, 18);
    if (aurore::Image* image = icon(l.icon, 36)) {
        image->setMarginRight(14);
        box->addView(image);
    } else {
        box->setAlignItems(aurore::AlignItems::STRETCH);
        auto* bar = new aurore::Rectangle();
        bar->setThemeColor("color", "cadran/teal");
        bar->setWidth(4);
        bar->setCornerRadius(2);
        bar->setMarginRight(14);
        box->addView(bar);
    }
    auto* body = new aurore::Box(aurore::Axis::COLUMN);
    body->setGrow(1.0f);
    body->setShrink(1.0f);
    if (l.title.empty()) {
        body->addView(changelog_view::words(l.text, kit::TEXT_LEAD, "cadran/text"));   // no lead-in: the line is the title
    } else {
        aurore::Label* title = kit::display(emoji::drop(l.title), kit::TEXT_LEAD);
        title->setMarginBottom(4);
        body->addView(title);
        body->addView(changelog_view::words(text::capitalise_ascii(l.text), kit::TEXT_BODY, "cadran/text2"));
    }
    for (const std::string& line : nested) {
        aurore::Label* under = changelog_view::words("– " + line, kit::TEXT_BODY, "cadran/text2");
        under->setMarginTop(4);
        body->addView(under);
    }
    box->addView(body);
    half->addView(box);
    return half;
}

// Lines that are no release's lists, as they are written.
void fill_plain(aurore::Box* box, const std::vector<changelog::Line>& lines)
{
    bool first = box->getChildren().empty();
    aurore::Box* items = nullptr;   // the card the next items join, as a list's rows
    for (const changelog::Line& l : lines) {
        aurore::View* view = nullptr;
        switch (l.kind) {
            case changelog::Line::Release:   // not under one version's heading
            case changelog::Line::Section:
                view = section(l, first);
                items = nullptr;
                break;
            case changelog::Line::Item: {
                auto* row = new aurore::Box(aurore::Axis::ROW);
                row->setAlignItems(aurore::AlignItems::FLEX_START);   // bullet and tag on the first line
                row->setPadding(12, 22, 12, 20 + 24 * l.depth);
                aurore::View* bullet = icon(l.icon, 20);
                if (!bullet) {
                    bullet = kit::label(l.depth ? "–" : "•", 19, "cadran/teal");
                    bullet->setWidth(20);
                }
                bullet->setMarginRight(10);
                bullet->setShrink(0.0f);
                row->addView(bullet);
                if (!l.title.empty()) row->addView(tag(l.title));
                aurore::Label* text = changelog_view::words(text::capitalise_ascii(l.text), 18, "cadran/text");
                text->setGrow(1.0f);
                text->setShrink(1.0f);
                row->addView(text);
                if (!items) {
                    items = new cadran::Card();
                    box->addView(items);
                }
                items->addView(row);
                first = false;
                continue;
            }
            case changelog::Line::Text:
                view = changelog_view::words(l.text, kit::TEXT_NOTE, "cadran/text3");
                view->setMarginTop(8);
                items = nullptr;
                break;
        }
        box->addView(view);
        first = false;
    }
}

// Each release of `lines`: its head, its summary, its lists. False (nothing
// added) when none of them has lists.
bool fill_digests(aurore::Box* box, const std::vector<changelog::Line>& lines)
{
    std::vector<changelog::Digest> all = changelog::digests(lines);
    if (std::ranges::none_of(all, &changelog::Digest::any)) return false;
    for (changelog::Digest& d : all) {
        const bool named = !d.version.empty();
        if (named) {
            aurore::View* head = changelog_view::head(d);
            if (!box->getChildren().empty()) head->setMarginTop(28);   // an older release, under a newer one
            box->addView(head);
        }
        if (!d.summary.empty()) {
            // A box of its own: its first card starts a row.
            auto* summary = new aurore::Box(aurore::Axis::COLUMN);
            summary->setAlignItems(aurore::AlignItems::STRETCH);
            summary->setMarginBottom(28);
            fill_highlights(summary, d.summary);
            box->addView(summary);
        }
        if (!d.any()) continue;
        if (!named) box->addView(changelog_view::head(d));
        box->addView(new changelog_view::Changes(std::move(d)));
    }
    return true;
}
}   // namespace

std::vector<changelog::Line> current(std::string* date)
{
    std::string md;
    paths::read_file(AURORE_ASSET("CHANGELOG.md"), md);
    return changelog::release_notes(md, app::version(), date);
}

std::vector<changelog::Line> highlights()
{
    std::string md;
    if (!paths::read_file(std::string(AURORE_ASSET("release-notes/")) + app::version() + ".md", md)) return {};
    return changelog::parse(md, 0);
}

std::vector<changelog::Line> bundled()
{
    std::vector<changelog::Line> lines = highlights();
    for (changelog::Line& l : current()) lines.push_back(std::move(l));
    return lines;
}

void fill(aurore::Box* box, const std::vector<changelog::Line>& lines)
{
    if (!fill_digests(box, lines)) fill_plain(box, lines);
    changelog_view::install_jumps(box);
}

void say_english(aurore::Box* box)
{
    if (box->getChildren().empty() || text::starts_with(live_prefs::locale(), "en")) return;
    aurore::Label* note = kit::label(kit_text::str("changes/english"), kit::TEXT_NOTE, "cadran/text3");
    note->setMarginTop(8);
    box->addView(note);
}

void take_focus(aurore::Box* box)
{
    if (box->getDefaultFocus()) return;
    box->setFocusable(true);
    box->setHideHighlight(true);
}

void fill_highlights(aurore::Box* box, const std::vector<changelog::Line>& lines)
{
    bool       after_items = false;
    aurore::Box* row         = nullptr;   // the row with room for one more card
    for (size_t i = 0; i < lines.size(); i++) {
        const changelog::Line& l = lines[i];
        if (l.kind == changelog::Line::Item) {
            std::vector<std::string> nested;
            while (i + 1 < lines.size() && lines[i + 1].kind == changelog::Line::Item && lines[i + 1].depth > 0) nested.push_back(lines[++i].text);
            if (!row) {
                row = new aurore::Box(aurore::Axis::ROW);
                row->setAlignItems(aurore::AlignItems::STRETCH);
                row->setMarginTop(12);
                box->addView(row);
                row->addView(card(l, nested, true));
            } else {
                row->addView(card(l, nested, false));
                row = nullptr;
            }
            after_items = true;
            continue;
        }
        aurore::View* view = nullptr;
        if (l.kind == changelog::Line::Text) {
            view = after_items ? changelog_view::words(l.text, kit::TEXT_NOTE, "cadran/text3") : changelog_view::words(l.text, kit::TEXT_LEAD, "cadran/text2");
            view->setMarginTop(after_items ? 16 : 2);
        } else {
            view = section(l, box->getChildren().empty());
        }
        box->addView(view);
        row = nullptr;
    }
}

void fill_release(aurore::Box* box, const std::vector<changelog::Line>& lines)
{
    if (!fill_digests(box, lines)) fill_highlights(box, lines);
    changelog_view::install_jumps(box);
}

void fill_build(aurore::Header* header, aurore::Box* box, const dev_builds::Build& b)
{
    box->clearViews(true);
    const bool release = b.kind == dev_builds::Kind::Release;
    std::vector<changelog::Line> lines;
    changelog::ReleaseText       around;
    if (release) lines = changelog::release_notes(b.notes, b.version);
    else if (changelog::split_release(b.notes, &around)) lines = changelog::parse(around.changelog, 0);

    if (!lines.empty()) {
        // The pull request that prepares a release: what is written around its
        // changelog stays, before and after it.
        markdown_view::fill(box, markdown::parse(around.before));
        fill(box, lines);
        markdown_view::fill(box, markdown::parse(around.after));
    } else {
        markdown_view::fill(box, markdown::parse(b.notes));
        changelog_view::install_jumps(box);
    }
    if (!lines.empty()) say_english(box);
    if (dev_builds::notes_were_cut(b.notes)) box->addView(kit::label(kit_text::str("changes/cut"), kit::TEXT_NOTE, "cadran/text3"));

    const bool any = !box->getChildren().empty();
    header->setTitle(release ? kit_text::str("dev_build/notes_release", b.version) : kit_text::str("dev_build/notes_pr"));
    // A changelog under its own version needs no "Description" over it.
    const bool titled = release || lines.empty() || !around.before.empty();
    ui::set_visible(header, any && titled);
    box->setMarginTop(titled ? 0 : 22);   // the header's own space, without it
    ui::set_visible(box, any);
}

}   // namespace release_notes
