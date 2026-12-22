// RecoveryPhraseActivity — the recovery phrase of the encrypted backups, the
// same screen in every app: shown, with what losing it means; shown then
// checked, a few of its groups typed back from paper; or entered, a row of
// groups at a time, on a console that does not hold its key. It is asked for
// and shown nowhere else.
//
// Nothing of the cryptography is known here (util/recovery_phrase.hpp has the
// groups). The phrase is never logged, and never in a QR code, which a photo
// of the screen would carry away.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <aurore.hpp>
#include <functional>
#include <string>
#include <vector>

#include <aurore/cadran/ui/guarded.hpp>

#include "util/recovery_phrase.hpp"

class RecoveryPhraseActivity : public aurore::Activity
{
  public:
    CONTENT_FROM_XML_RES("activity/recovery_phrase.xml");

    enum class Mode
    {
        SHOW,
        WRITE_DOWN,   // a key just made: shown, then checked
        ENTER,
    };
    struct Service
    {
        Mode        mode = Mode::SHOW;
        std::string phrase{};   // SHOW and WRITE_DOWN
        // WRITE_DOWN: the groups were right. False, with why, when that cannot
        // be kept.
        std::function<bool(std::string* why)> checked{};
        // ENTER: takes a whole phrase.
        std::function<recovery_phrase::Answer(const std::string& phrase, std::string* why)> take{};
        // ENTER: goes on without it, once this screen has closed. Unset: not
        // offered.
        std::function<void()> lost{};
        // Once the screen has closed after the check, or a phrase taken.
        std::function<void()> done{};
    };

    explicit RecoveryPhraseActivity(Service s);
    void onContentAvailable() override;

  private:
    void fill();
    void fill_phrase();
    void fill_check();
    void fill_entry();
    void add_action(const char* icon, const std::string& title, const std::string& text, std::function<void()> run);
    void ask_group(size_t at);
    void ask_row(size_t row);
    void use();
    void close(std::function<void()> then);

    Service                service;
    bool                   checking = false;   // WRITE_DOWN: past the phrase
    std::vector<size_t>    asked;              // the groups to type back
    std::vector<bool>      right;
    recovery_phrase::Entry entry;
    std::string            problem, problem_text;   // ENTER: why the last one was not taken
    ui::Alive              alive = ui::make_alive();

    AURORE_BIND(aurore::Box, main, "rp_main");
    AURORE_BIND(aurore::Box, side, "rp_side");
};
