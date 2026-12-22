// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "activity/recovery_phrase_activity.hpp"

#include <algorithm>
#include <random>
#include <utility>

#include <aurore/cadran/ui/cadran_kit.hpp>

#include "kit_text.hpp"
#include "ui/haptics.hpp"
#include "ui/ui.hpp"
#include "util/klog.hpp"
#include "view/server_card.hpp"

using recovery_phrase::Answer;
using recovery_phrase::Entry;

namespace
{
constexpr size_t CHECKED_GROUPS = 3;
constexpr int    MAX_TYPED = 90;   // a whole phrase with its dashes, and room

// The 14 groups with their numbers, four to a row, read across.
aurore::Box* sheet(const std::vector<std::string>& groups)
{
    aurore::Box* card = cadran::kit::top_card(false);
    card->setAlignItems(aurore::AlignItems::STRETCH);
    for (size_t at = 0; at < groups.size(); at += recovery_phrase::ROW) {
        auto* row = new aurore::Box(aurore::Axis::ROW);
        row->setMarginTop(at ? 16 : 0);
        for (size_t i = at; i < at + recovery_phrase::ROW; i++) {
            auto* cell = new aurore::Box(aurore::Axis::ROW);
            cell->setWidth(0);
            cell->setGrow(1);
            cell->setAlignItems(aurore::AlignItems::BASELINE);
            if (i < groups.size()) {
                aurore::Label* number = cadran::kit::label(std::to_string(i + 1), cadran::kit::TEXT_META, "cadran/text3");
                number->setWidth(28);
                number->setShrink(0);
                cell->addView(number);
                aurore::Label* text = cadran::kit::display(groups[i], 27, "cadran/teal");
                text->setSingleLine(true);
                text->setFontScaleMax(1.15f);   // four to a row whatever the text size
                cell->addView(text);
            }
            row->addView(cell);
        }
        card->addView(row);
    }
    return card;
}

std::string row_name(const char* key, size_t row)
{
    const size_t first = row * recovery_phrase::ROW + 1;
    return kit_text::str(key, first, first + recovery_phrase::row_size(row) / recovery_phrase::GROUP - 1);
}
}   // namespace

RecoveryPhraseActivity::RecoveryPhraseActivity(Service s) : service(std::move(s)) {}

void RecoveryPhraseActivity::onContentAvailable()
{
    klog::info("backup", "recovery phrase screen opened: {}",
               service.mode == Mode::ENTER ? "to enter" : service.mode == Mode::SHOW ? "to show" : "to write down");
    if (service.mode == Mode::WRITE_DOWN) {
        std::random_device    rd;
        std::vector<uint32_t> random(CHECKED_GROUPS);
        for (uint32_t& r : random) r = rd();
        asked = recovery_phrase::to_check(CHECKED_GROUPS, random);
        right.assign(asked.size(), false);
    }
    this->fill();
}

void RecoveryPhraseActivity::fill()
{
    ui::batch_layout(main, [this]() {
        main->clearViews(true);
        side->clearViews(true);
        if (service.mode == Mode::ENTER) this->fill_entry();
        else if (this->checking) this->fill_check();
        else this->fill_phrase();
    });
}

void RecoveryPhraseActivity::add_action(const char* icon, const std::string& title, const std::string& text, std::function<void()> run)
{
    side->addView(server_card::action({ icon, title, text, std::move(run) }, this->alive));
}

void RecoveryPhraseActivity::fill_phrase()
{
    main->addView(sheet(recovery_phrase::groups(service.phrase)));
    server_card::add_label(main, kit_text::str("phrase/warn"), cadran::kit::TEXT_BODY, "cadran/text", 18)->setMarginLeft(4);
    server_card::add_label(main, kit_text::str("phrase/private"), cadran::kit::TEXT_NOTE, "cadran/text2", 20)->setMarginLeft(4);
    if (service.mode == Mode::WRITE_DOWN)
        this->add_action("check", kit_text::str("phrase/written"), kit_text::str("phrase/written_text", asked.size()), [this]() {
            this->checking = true;
            this->fill();
        });
    else this->add_action(nullptr, kit_text::str("signin/back"), "", [this]() { this->close(nullptr); });
    server_card::add_label(side, kit_text::str("phrase/one_for_all"), cadran::kit::TEXT_META, "cadran/text3", 6)->setMarginLeft(4);
    aurore::Application::giveFocus(side->getChildren()[0]);
}

void RecoveryPhraseActivity::fill_check()
{
    server_card::add_label(main, kit_text::str("phrase/check_title"), cadran::kit::TEXT_TITLE, "cadran/text")->setMarginLeft(4);
    aurore::Label* text = server_card::add_label(main, kit_text::str("phrase/check_text"), cadran::kit::TEXT_BODY, "cadran/text2", 8);
    text->setMarginLeft(4);
    text->setMarginBottom(18);
    const size_t before = main->getChildren().size();
    for (size_t i = 0; i < asked.size(); i++)
        main->addView(server_card::action({ right[i] ? "check" : "pencil", kit_text::str("phrase/group", asked[i] + 1),
                                            kit_text::str(right[i] ? "phrase/group_right" : "phrase/row_empty"), [this, i]() { this->ask_group(i); } },
                                          this->alive));
    this->add_action("eye", kit_text::str("phrase/see_again"), "", [this]() {
        this->checking = false;
        this->fill();
    });
    const size_t next = (size_t)(std::ranges::find(right, false) - right.begin());
    aurore::Application::giveFocus(main->getChildren()[before + std::min(next, asked.size() - 1)]);
}

void RecoveryPhraseActivity::ask_group(size_t at)
{
    if (right[at]) return;
    ui::prompt_text(kit_text::str("phrase/check_prompt", asked[at] + 1), "", 8, ui::guarded(this->alive, [this, at](const std::string& typed) {
                        if (!recovery_phrase::matches(service.phrase, asked[at], typed)) {
                            klog::debug("backup", "a group typed back was wrong");
                            ui::haptic(haptics::Event::ERROR);
                            return ui::error(kit_text::str("phrase/check_bad", asked[at] + 1));
                        }
                        right[at] = true;
                        if (std::ranges::find(right, false) != right.end()) return this->fill();
                        std::string why;
                        if (service.checked && !service.checked(&why)) {
                            right[at] = false;
                            return ui::error(kit_text::str("phrase/not_kept"), why);
                        }
                        klog::info("backup", "recovery phrase checked");
                        ui::haptic(haptics::Event::DONE);
                        ui::notify(kit_text::str("phrase/checked"), ui::Toast::Done);
                        this->close(service.done);
                    }));
}

void RecoveryPhraseActivity::fill_entry()
{
    server_card::add_label(main, kit_text::str("phrase/enter_why"), cadran::kit::TEXT_BODY, "cadran/text2")->setMarginLeft(4);
    if (!problem.empty()) {
        server_card::add_label(main, problem, cadran::kit::TEXT_LEAD, "cadran/coral", 12)->setMarginLeft(4);
        server_card::add_label(main, problem_text, cadran::kit::TEXT_NOTE, "cadran/text2", 4)->setMarginLeft(4);
    }
    main->getChildren().back()->setMarginBottom(18);
    const size_t before = main->getChildren().size();
    for (size_t r = 0; r < recovery_phrase::ROWS; r++) {
        const std::string typed = entry.row(r);
        main->addView(server_card::action({ typed.empty() ? "pencil" : "check", typed.empty() ? kit_text::str("phrase/row_empty") : typed,
                                            row_name("phrase/groups", r), [this, r]() { this->ask_row(r); } },
                                          this->alive));
    }
    if (entry.complete()) this->add_action("key", kit_text::str("phrase/use"), "", [this]() { this->use(); });
    if (service.lost)
        this->add_action("info", kit_text::str("phrase/lost"), "", [this]() {
            ui::confirm_danger(kit_text::str("phrase/lost_ask") + "\n\n" + kit_text::str("phrase/lost_text"), kit_text::str("phrase/lost_yes"),
                               ui::guarded(this->alive, [this]() {
                                   klog::info("backup", "the person no longer has the phrase");
                                   this->close(service.lost);
                               }));
        });
    if (side->getChildren().empty()) this->add_action(nullptr, kit_text::str("signin/back"), "", [this]() { this->close(nullptr); });
    server_card::add_label(side, kit_text::str("phrase/one_for_all"), cadran::kit::TEXT_META, "cadran/text3", 6)->setMarginLeft(4);
    aurore::Application::giveFocus(entry.complete() ? side->getChildren()[0] : main->getChildren()[before + entry.next()]);
}

void RecoveryPhraseActivity::ask_row(size_t row)
{
    ui::prompt_text(row_name("phrase/row_prompt", row), entry.row(row), MAX_TYPED, ui::guarded(this->alive, [this, row](const std::string& typed) {
                        switch (entry.put(row, typed)) {
                            case Entry::Took::BAD_SYMBOL: return ui::error(kit_text::str("phrase/bad_symbol"));
                            case Entry::Took::BAD_LENGTH: return ui::error(kit_text::str("phrase/bad_length", recovery_phrase::row_size(row)));
                            default: break;
                        }
                        problem.clear();
                        this->fill();
                    }));
}

void RecoveryPhraseActivity::use()
{
    std::string  why;
    const Answer answer = service.take ? service.take(entry.phrase(), &why) : Answer::FAILED;
    switch (answer) {
        case Answer::OK:
            klog::info("backup", "recovery phrase taken");
            ui::haptic(haptics::Event::DONE);
            return this->close(service.done);
        case Answer::WRONG:
            problem      = kit_text::str("phrase/wrong");
            problem_text = kit_text::str("phrase/wrong_text");
            break;
        case Answer::OTHER_KEY:
            problem      = kit_text::str("phrase/other");
            problem_text = kit_text::str("phrase/other_text");
            break;
        case Answer::FAILED:
            klog::error("backup", "recovery phrase not kept: {}", why);
            return ui::error(kit_text::str("phrase/not_kept"), why);
    }
    ui::haptic(haptics::Event::ERROR);
    this->fill();
}

void RecoveryPhraseActivity::close(std::function<void()> then)
{
    aurore::Application::popActivity(aurore::TransitionAnimation::FADE, [then = std::move(then)]() {
        if (then) then();
    });
}
