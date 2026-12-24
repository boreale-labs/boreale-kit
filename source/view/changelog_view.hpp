// changelog_view — a release's changes (util/changelog_digest.hpp) as a screen
// to read: how many of each kind, what to know before updating, then a card a
// part of the app, a row of chips over them to go straight to one. What no one
// sees in the app (site, tests, build) is folded at the end. A mark before each
// change says its kind, by its shape as by its colour; the pull request's
// number stays at the end of the line, in the quiet ink.
//
// A long changelog is not built in one go: the first cards at once, then a few
// lines a frame, and what is off the screen is not walked to be drawn.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <aurore.hpp>
#include <aurore/cadran/ui/cadran_list.hpp>

#include "util/changelog_digest.hpp"

namespace changelog_view
{

// A card to jump to (ZL / ZR, the chips); not drawn while off the screen.
class Section : public cadran::Card
{
  public:
    Section();
    void draw(NVGcontext* vg, float x, float y, float width, float height, aurore::Style style, aurore::FrameContext* ctx) override;
};

// The release's version and date over the count of each kind of change; the
// counts alone when it has no version of its own.
aurore::View* head(const changelog::Digest& digest);

// Everything but the head and the summary.
class Changes : public aurore::Box
{
  public:
    explicit Changes(changelog::Digest digest);

    // How many cards it has once built whole.
    size_t card_count() const { return digest.parts.size() + (digest.notice.empty() ? 0 : 1) + (digest.behind.empty() ? 0 : 1); }

  private:
    void build(size_t changes);   // that many more changes; stops the timer after the last one
    void open_behind();
    void jump(size_t part);

    changelog::Digest     digest;
    std::vector<Section*> cards;            // one a part built so far, then one a part of `behind`
    size_t                part = 0, change = 0;   // the next one to build
    bool                  behind_open = false;
    aurore::Box*          parts_box  = nullptr;
    aurore::Box*          behind_box = nullptr;
    CadranIcon*           chevron    = nullptr;
    aurore::RepeatingTimer timer;
};

// A text of the changelog, its emoji drawn as pictures.
aurore::Label* words(const std::string& text, float size, const char* color);

// ZL and ZR go from card to card on the screen `box` is in, when it holds
// enough of them; called again each time the box is filled.
void install_jumps(aurore::Box* box);

}   // namespace changelog_view
