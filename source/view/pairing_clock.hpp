// PairingClock — where a pairing stands, drawn: a ring that empties with the
// time left to the code, a dot that goes round it while the code is waited
// for, and a calm filled mark once someone gave the code on the server's side
// and it only has to be approved there. The words and the time are beside it,
// in the screen's own labels (activity/sign_in_activity).
//
// The ring follows what it is told without jumping: a server's own word on the
// time left may come a little off the console's count.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <aurore.hpp>

class PairingClock : public aurore::View
{
  public:
    enum class Mood
    {
        WAITING,   // the code is waited for on the server's page
        SEEN,      // it was given there: to be approved
        TROUBLE,   // no answer to the last question: asking again
    };

    explicit PairingClock(float side);

    // `share`: the part of the code's life that is left, 1 to 0.
    void set(float share, Mood mood);
    // One frame as the smoke test wants it: nothing moves.
    void setStill() { still = true; }

    void draw(NVGcontext* vg, float x, float y, float width, float height, aurore::Style style, aurore::FrameContext* ctx) override;

  private:
    float  target = 1.0f;
    float  shown = 1.0f;
    Mood   mood = Mood::WAITING;
    bool   still = false;
    bool   first = true;
    double last = 0;   // the last frame, in seconds
};
