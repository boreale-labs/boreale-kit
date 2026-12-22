// NoticeBell — the notification bell at the right of the main screen's
// header, the same in every app: a bell drawn with nanovg, with the number of
// entries listed on a disc: amber while one is to do, grey for information
// alone. Not focusable: Y opens the list (action/notices), and so does a tap
// on it. Only on the main screen, in the header's row at the right
// (VersionBadge::header_tools; the title and the version badge stay at the
// left).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <aurore.hpp>

class NoticeBell : public aurore::View
{
  public:
    NoticeBell();
    ~NoticeBell() override;

    // Puts the bell in the main screen's header, when it first takes the
    // focus. Called once, at start-up.
    static void install();
    // The main screen's side of it, from its onContentAvailable(): Y opens the
    // list, the footer says the bell's number, and each tab of
    // notices::Setup::tabs shows its own on a badge. `content` is the
    // screen's content view; the id returned goes to notices::unlisten() in
    // the screen's destructor.
    static int attach(aurore::View* content);

    void draw(NVGcontext* vg, float x, float y, float width, float height, aurore::Style style,
              aurore::FrameContext* ctx) override;
    // Touched although it is not focusable.
    aurore::View* hitTest(aurore::Point point) override;

  private:
    int listener = 0;
    int actions  = 0;            // of which to do (amber disc)
    int total    = 0;            // everything listed: the number on the disc
    bool counted = false;        // update() ran once: a change after that moves
    char label[3] = {};          // the number on the disc, written by update(), not at each frame
    aurore::Time swing_since = 0;  // a new entry to do: the bell swings (µs; 0 at rest)
    aurore::Time pop_since   = 0;  // the number changed: its disc pops

    void update();
};
