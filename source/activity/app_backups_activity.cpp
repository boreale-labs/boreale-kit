// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "activity/app_backups_activity.hpp"

#include <algorithm>
#include <format>
#include <memory>
#include <utility>

#include <aurore/cadran/ui/cadran_kit.hpp>
#include <aurore/cadran/ui/cadran_list.hpp>

#include "kit_text.hpp"
#include "ui/haptics.hpp"
#include "ui/ui.hpp"
#include "util/diagnostics_logic.hpp"
#include "util/klog.hpp"
#include "view/fact_rows.hpp"
#include "view/server_card.hpp"
#include "view/sharing_lines.hpp"

using namespace aurore::literals;

using app_backup::First;
using app_backup::Key;
using app_backup::Offer;
using app_backup::Step;
using app_backup::Opened;
using app_backup::Sent;
using server_space::Got;

namespace
{
std::string words_of(Sent how, const std::string& server, const std::string& why)
{
    switch (how) {
        case Sent::UNREACHABLE: return kit_text::str("backup/unreachable", server);
        case Sent::MAINTENANCE: return server_card::in_maintenance(server, why) + "\n\n" + kit_text::str("maintenance/backup");
        case Sent::TOO_LARGE:   return kit_text::str("backup/too_large");
        case Sent::FULL:        return kit_text::str("backup/full");
        case Sent::CLOSED:      return kit_text::str("backup/closed");
        case Sent::SIGNED_OUT:  return kit_text::str("account/closed");
        case Sent::NOT_ALLOWED: return kit_text::str("account/not_allowed");
        case Sent::TERMS:       return kit_text::str("terms/held");
        case Sent::SUSPENDED:   return kit_text::str("account/suspended_text", server);
        case Sent::NOT_MADE:    return kit_text::str("backup/not_read") + (why.empty() ? "" : "\n\n" + why);
        case Sent::PARTS_ASK:   return kit_text::str("backup/parts_ask", server);
        case Sent::PARTS_REQUIRED: return kit_text::str("backup/parts_required", server);
        default:                return why;
    }
}

std::string words_of(Got got, const std::string& server, const std::string& why)
{
    switch (got) {
        case Got::UNREACHABLE: return kit_text::str("signin/unreachable", server);
        case Got::MAINTENANCE: return server_card::in_maintenance(server, why);
        case Got::SIGNED_OUT:  return kit_text::str("account/closed");
        case Got::NOT_ALLOWED: return kit_text::str("account/not_allowed");
        case Got::TERMS_HELD: return kit_text::str("terms/held");
        case Got::TERMS_REFUSED: return kit_text::str("terms/use_refused");
        case Got::SUSPENDED:   return kit_text::str("account/suspended");
        default:               return why;
    }
}

std::string words_of(Opened how, const std::string& server, const std::string& why)
{
    switch (how) {
        case Opened::UNREACHABLE: return kit_text::str("signin/unreachable", server);
        case Opened::MAINTENANCE: return server_card::in_maintenance(server, why);
        case Opened::OTHER_KEY:   return kit_text::str("phrase/other_text");
        case Opened::DAMAGED:     return kit_text::str("backup/damaged");
        case Opened::GONE:        return kit_text::str("backup/gone");
        case Opened::SIGNED_OUT:  return kit_text::str("account/closed");
        case Opened::TERMS:       return kit_text::str("terms/held");
        case Opened::SUSPENDED:   return kit_text::str("account/suspended");
        default:                  return why;
    }
}

std::string date_of(const app_backup::Entry& e)
{
    const std::string when = server_card::clock(e.created);
    return when.empty() ? kit_text::str("backup/no_date") : when;
}
}   // namespace

AppBackupsActivity::AppBackupsActivity(Service s) : service(std::move(s)) { server_space::sanitize(&service.server); }

void AppBackupsActivity::onContentAvailable()
{
    klog::info("backup", "backups screen opened");
    server_card::fill_head(head, service.server);
    this->fill();
    this->load();
    this->look_again();
    timer.setCallback([this]() { this->watch(); });
    timer.start(150);
}

std::optional<app_backup::Progress> AppBackupsActivity::on_its_way() const
{
    std::optional<app_backup::Progress> progress;
    if (service.underway) progress = service.underway();
    // Asked for here, its thread not begun yet.
    if (!progress && send_asked) progress.emplace();
    return progress;
}

void AppBackupsActivity::watch()
{
    const auto progress = this->on_its_way();
    if (!progress) {
        // One this screen only watched is over: what is listed changed.
        if (watching) {
            watching = false;
            this->load();
            this->fill();
        }
        return;
    }
    if (!watching || progress->step != step_shown || progress->items.size() != items_shown) return this->fill();
    this->show_bytes(*progress);
}

// A suspension is lifted on the server's side: seen without the person asking.
void AppBackupsActivity::look_again()
{
    aurore::delay(server_card::SUSPENDED_LOOK_MS, ui::guarded(this->alive, [this]() {
        if (this->loaded && this->state.got == Got::SUSPENDED && ui::has_focus(this)) this->load(true);
        this->look_again();
    }));
}

void AppBackupsActivity::load(bool quiet)
{
    if (!working.empty()) return;
    klog::debug("backup", "asking for the backups");
    if (!quiet) this->busy("backup/loading");
    ui::in_background("Backups", [this, weak = ui::Weak(alive), load = service.load]() {
        app_backup::State answer = load();
        app_backup::sanitize(&answer);
        aurore::sync(ui::guarded(weak, [this, answer = std::move(answer)]() {
            if (answer.got == Got::OK) klog::debug("backup", "read: {}, {} backup(s)", app_backup::name(answer.offer), answer.entries.size());
            else klog::warn("backup", "not read: {}", server_space::name(answer.got));
            this->state  = answer;
            this->loaded = true;
            this->busy("");
            // A read that waits for nothing lets the next action lead again.
            if (this->lead.open(server_space::owes(answer.got) && service.agreement)) this->agree([this]() { this->load(); });
        }));
    });
}

void AppBackupsActivity::agree(std::function<void()> then)
{
    if (!service.agreement) return;
    klog::info("backup", "the server waits for an agreement: what it requires is shown");
    service.agreement(ui::guarded(this->alive, std::move(then)));
}

bool AppBackupsActivity::led_to_agree(bool owed, std::function<void()> retry)
{
    if (!owed || !this->lead.open(service.agreement != nullptr)) return false;
    this->busy("");
    this->load();   // says it behind the screen, and stays said when B leaves it
    this->agree(std::move(retry));
    return true;
}

void AppBackupsActivity::busy(const char* text)
{
    this->working = *text ? kit_text::str(text) : "";
    this->fill();
}

void AppBackupsActivity::fill()
{
    size_t focus = 0;
    for (size_t i = 0; i < side->getChildren().size(); i++)
        if (side->getChildren()[i] == aurore::Application::getCurrentFocus()) focus = i;
    ui::batch_layout(main, [this]() {
        main->clearViews(true);
        this->fill_main();
    });
    this->fill_side();
    if (ui::has_focus(this) || !aurore::Application::getCurrentFocus())
        aurore::Application::giveFocus(side->getChildren()[std::min(focus, side->getChildren().size() - 1)]);
}

void AppBackupsActivity::fill_main()
{
    const std::string& name = service.server.name;
    bar     = nullptr;
    percent = amount = nullptr;
    if (const auto progress = this->on_its_way()) return this->fill_progress(*progress);
    if (!working.empty() || !loaded)
        return main->addView(server_card::outcome({ .title = working.empty() ? kit_text::str("backup/loading") : working, .text = "", .detail = "" }));
    if (state.got != Got::OK) return main->addView(server_card::outcome(server_card::outcome_of(state.got, name, state.detail, state.suspension)));
    switch (state.offer) {
        case Offer::NONE:
            return main->addView(server_card::outcome(
                { "info", "cadran/text2", "cadran/surf2", kit_text::str("backup/none"), kit_text::str("backup/none_text"), "" }));
        case Offer::PAIR_AGAIN:
            return main->addView(server_card::outcome(
                { "key", "cadran/teal", "cadran/teal_soft", kit_text::str("backup/again"), kit_text::str("backup/again_text", name), "" }));
        case Offer::OLD_ACCESS:
            return main->addView(server_card::outcome(
                { "key", "cadran/amber", "cadran/amber_surf", kit_text::str("backup/old"), kit_text::str("backup/old_text", name), "" }));
        default: break;
    }

    aurore::Box* card = cadran::kit::top_card(false);
    card->setAlignItems(aurore::AlignItems::STRETCH);
    // The newest from here: the server's word, else what this console noted.
    int64_t last = state.last;
    for (const app_backup::Entry& e : state.entries)
        if (e.here) last = std::max(last, e.created);
    server_card::add_label(card, last > 0 ? kit_text::str("backup/last", server_card::ago(last)) : kit_text::str("backup/never"),
                           cadran::kit::TEXT_TITLE, "cadran/text");
    server_card::add_label(card, kit_text::str("backup/about", this->what(), name), cadran::kit::TEXT_BODY, "cadran/text2", 10);
    if (const std::string line = this->parts_line(); !line.empty())
        server_card::add_label(card, line, cadran::kit::TEXT_NOTE,
                               app_backup::question_of(state.asks, state.answered, state.tell, !service.parts.empty()) == app_backup::Question::NONE
                                   ? "cadran/text2" : "cadran/amber", 12);
    if (state.waiting > 0)
        server_card::add_label(card, kit_text::str("backup/waiting", server_card::ago(state.waiting)), cadran::kit::TEXT_NOTE,
                               "cadran/amber", 12);
    std::string limits;
    if (state.max_size) limits = kit_text::str("backup/limit_size", diagnostic::bytes(state.max_size));
    if (state.kept) limits += (limits.empty() ? "" : " · ") + kit_text::str("backup/limit_kept", std::to_string(state.kept));
    if (!limits.empty()) server_card::add_label(card, limits, cadran::kit::TEXT_META, "cadran/text3", 12);
    if (state.offer == Offer::CLOSED) server_card::add_label(card, kit_text::str("backup/closed"), cadran::kit::TEXT_NOTE, "cadran/amber", 12);
    if (state.key == Key::NEWER) server_card::add_label(card, kit_text::str("backup/newer"), cadran::kit::TEXT_NOTE, "cadran/amber", 12);
    // A console that holds nothing yet: restoring comes before its first backup.
    if (!state.entries.empty() && !state.agreed && last <= 0)
        server_card::add_label(card, kit_text::str("backup/restore_first"), cadran::kit::TEXT_NOTE, "cadran/amber", 12);
    main->addView(card);
    this->add_entries();
}

// The backup on its way: how much is sent, the step it is at, and what it holds.
void AppBackupsActivity::fill_progress(const app_backup::Progress& progress)
{
    watching    = true;
    step_shown  = progress.step;
    items_shown = progress.items.size();

    aurore::Box* card = cadran::kit::top_card(false);
    card->setAlignItems(aurore::AlignItems::STRETCH);
    auto* kicker = new aurore::Label();
    cadran::kit::set_kicker(kicker, kit_text::str("backup/underway"));
    card->addView(kicker);

    auto* row = new aurore::Box(aurore::Axis::ROW);
    row->setAlignItems(aurore::AlignItems::FLEX_END);
    row->setJustifyContent(aurore::JustifyContent::SPACE_BETWEEN);
    row->setMarginTop(14);
    percent = cadran::kit::label("", cadran::kit::TEXT_TITLE, "cadran/text");
    amount  = cadran::kit::label("", cadran::kit::TEXT_NOTE, "cadran/text2");
    row->addView(percent);
    row->addView(amount);
    card->addView(row);
    bar = new cadran::kit::Bar();
    bar->setMarginTop(10);
    card->addView(bar);

    auto* steps = new aurore::Box(aurore::Axis::ROW);
    steps->setMarginTop(18);
    const std::pair<Step, const char*> all[] = { { Step::PREPARE, "backup/step_prepare" },
                                                 { Step::ENCRYPT, "backup/step_encrypt" },
                                                 { Step::SEND, "backup/step_send" },
                                                 { Step::CONFIRM, "backup/step_confirm" } };
    for (const auto& [step, key] : all) {
        const bool done = step < progress.step, now = step == progress.step;
        auto* one = new aurore::Box(aurore::Axis::ROW);
        one->setAlignItems(aurore::AlignItems::CENTER);
        one->setGrow(1.0f);
        one->setShrink(1.0f);
        if (done || now) {
            auto* icon = cadran::kit::icon(done ? "check" : "upload", 16, "cadran/teal");
            icon->setMarginRight(6);
            one->addView(icon);
        }
        one->addView(cadran::kit::label(kit_text::str(key), cadran::kit::TEXT_META, now ? "cadran/text" : done ? "cadran/text2" : "cadran/text3"));
        steps->addView(one);
    }
    card->addView(steps);
    server_card::add_label(card, kit_text::str(progress.handed ? "backup/stay_agent" : "backup/stay"), cadran::kit::TEXT_NOTE, "cadran/text2", 18);
    if (state.max_size)
        server_card::add_label(card, kit_text::str("backup/limit_size", diagnostic::bytes(state.max_size)), cadran::kit::TEXT_META, "cadran/text3", 6);
    main->addView(card);
    this->show_bytes(progress);
}

void AppBackupsActivity::show_bytes(const app_backup::Progress& progress)
{
    if (!bar) return;
    // What has left this console: nothing while it is prepared and encrypted.
    const uint64_t sent = progress.step >= Step::SEND ? std::min(progress.done, progress.total) : 0;
    const float    part = progress.total ? (float)sent / (float)progress.total : 0.0f;
    bar->set(part);
    percent->setText(std::format("{} %", (int)(part * 100)));
    amount->setText(progress.total ? kit_text::str("backup/sent_of", diagnostic::bytes(sent), diagnostic::bytes(progress.total)) : "");
}

void AppBackupsActivity::add_contents(aurore::Box* card, const std::vector<app_backup::Item>& items)
{
    auto* kicker = new aurore::Label();
    cadran::kit::set_kicker(kicker, kit_text::str("backup/contents"));
    kicker->setMarginBottom(8);
    card->addView(kicker);
    // Compact: the whole of it stays on screen, nothing here takes the focus to scroll to it.
    for (const app_backup::Item& item : items) {
        auto* row = new aurore::Box(aurore::Axis::ROW);
        row->setAlignItems(aurore::AlignItems::FLEX_START);
        row->setPadding(7, 0, 7, 0);
        row->setLineTop(1);
        row->setThemeColor("lineColor", "cadran/line");
        aurore::Label* name = cadran::kit::label(app_backup::label_of(item.name), cadran::kit::TEXT_NOTE, "cadran/text");
        name->setGrow(1.0f);
        name->setShrink(1.0f);
        name->setMarginRight(12);
        aurore::Label* size = cadran::kit::label(diagnostic::bytes(item.size), cadran::kit::TEXT_NOTE, "cadran/text2");
        size->setShrink(0.0f);
        row->addView(name);
        row->addView(size);
        card->addView(row);
    }
}

void AppBackupsActivity::see_contents(const app_backup::Entry& e)
{
    if (!working.empty() || !service.contents) return;
    this->busy("backup/reading");
    ui::in_background("Backup contents", [this, id = e.id, when = date_of(e), weak = ui::Weak(alive), read = service.contents, server = service.server.name]() {
        auto         items = std::make_shared<std::vector<app_backup::Item>>();
        std::string  why;
        const Opened how = read(id, items.get(), &why);
        aurore::sync(ui::guarded(weak, [this, items, how, why, when, server]() {
            this->busy("");
            if (how != Opened::OK) return ui::error(kit_text::str("backup/read_failed"), words_of(how, server, why));
            auto* box = new aurore::Box(aurore::Axis::COLUMN);
            box->setPadding(28, 36, 20, 36);
            box->addView(cadran::kit::label(when, cadran::kit::TEXT_TITLE, "cadran/text"));
            auto* rows = new aurore::Box(aurore::Axis::COLUMN);
            rows->setAlignItems(aurore::AlignItems::STRETCH);
            rows->setMarginTop(18);
            this->add_contents(rows, *items);
            box->addView(rows);
            auto* dialog = new aurore::Dialog(box);
            dialog->addButton("hints/ok"_i18n, []() {});
            dialog->open();
        }));
    });
}

void AppBackupsActivity::add_entries()
{
    const std::string* device = nullptr;
    for (const app_backup::Entry& e : state.entries) {
        if (!device || *device != e.device_id) {
            auto*       label = new aurore::Label();
            std::string who = e.device.empty() ? kit_text::str("account/device_unnamed") : e.device;
            if (e.here) who += " · " + kit_text::str("account/this_console");
            cadran::kit::set_kicker(label, who);
            label->setMarginTop(22);
            label->setMarginBottom(14);
            label->setMarginLeft(4);
            main->addView(label);
            device = &e.device_id;
        }
        std::string text = diagnostic::bytes(e.size);
        if (!e.readable) text += " · " + kit_text::str("backup/other_key");
        main->addView(server_card::action({ e.readable ? "save" : "lock", date_of(e), text, [this, e]() { this->open_entry(e); } }, this->alive));
    }
    if (state.more) server_card::add_label(main, kit_text::str("backup/more"), cadran::kit::TEXT_META, "cadran/text3", 6)->setMarginLeft(4);
}

void AppBackupsActivity::add_action(const char* icon, const std::string& title, const std::string& text, std::function<void()> run, bool danger)
{
    side->addView(server_card::action({ icon, title, text, std::move(run), danger }, this->alive));
}

void AppBackupsActivity::fill_side()
{
    side->clearViews(true);
    // While one is on its way, nothing here would not disturb it: Back only.
    if (working.empty() && loaded && !this->on_its_way()) {
        const bool ok = state.got == Got::OK;
        const bool on = ok && (state.offer == Offer::OPEN || state.offer == Offer::CLOSED);
        if (server_space::may_pass(state.got) || state.got == Got::SUSPENDED)
            this->add_action("refresh", kit_text::str("signin/retry"), "", [this]() { this->load(); });
        if (ok && state.offer == Offer::OPEN && state.waiting > 0 && service.send_waiting)
            this->add_action("upload", kit_text::str("backup/send_waiting"), "", [this]() { this->send(true); });
        if (ok && state.offer == Offer::OPEN && state.key != Key::NEWER)
            this->add_action("upload", kit_text::str("backup/now"), "", [this]() { this->back_up(); });
        if (ok && state.offer == Offer::OPEN && !service.parts.empty())
            this->add_action("list", kit_text::str("backup/parts_title"), "", [this]() { this->choose_parts(false); });
        const bool again = state.got == Got::SIGNED_OUT || state.got == Got::NOT_ALLOWED || (ok && (state.offer == Offer::PAIR_AGAIN || state.offer == Offer::OLD_ACCESS));
        if (again && service.sign_in_again)
            this->add_action("key", kit_text::str("account/again"), "",
                             [this]() { aurore::Application::popActivity(aurore::TransitionAnimation::FADE, service.sign_in_again); });
        if (server_space::owes(state.got) && service.agreement)
            this->add_action("shield", kit_text::str("terms/see"), "", [this]() { this->agree([this]() { this->load(); }); });
        if (on && (state.key == Key::READY || state.key == Key::UNCHECKED))
            this->add_action("eye", kit_text::str("backup/show_phrase"), "", [this]() { this->show_phrase(); });
        const bool closed_ones = std::ranges::any_of(state.entries, [](const app_backup::Entry& e) { return !e.readable; });
        if (on && state.key != Key::NEWER && (state.key == Key::UNREADABLE || closed_ones))
            this->add_action("pencil", kit_text::str("backup/enter_phrase"), "", [this]() { this->enter("", [this]() { this->load(); }); });
        const app_backup::End end = on ? app_backup::end_of(state) : app_backup::End::NOTHING;
        if (end == app_backup::End::STOP)
            this->add_action("stop", kit_text::str("backup/stop"), "", [this]() { this->ask_stop(); }, true);
        else if (end == app_backup::End::ERASE)
            this->add_action("trash", kit_text::str("backup/erase_all"), "", [this]() { this->ask_erase_all(); }, true);
    }
    if (side->getChildren().empty())   // the focus needs one
        this->add_action(nullptr, kit_text::str("signin/back"), "", []() { aurore::Application::popActivity(); });
    // Beside the backup on its way, what it holds.
    if (const auto progress = this->on_its_way(); progress && !progress->items.empty()) {
        aurore::Box* holds = cadran::kit::top_card(false);
        holds->setAlignItems(aurore::AlignItems::STRETCH);
        holds->setMarginTop(16);
        this->add_contents(holds, progress->items);
        side->addView(holds);
    }
}

// ------------------------------------------------------------ the first backup
void AppBackupsActivity::back_up()
{
    if (ui::refuse_read_only()) return;
    if (state.agreed) return this->after_key();
    ui::confirm(kit_text::str("backup/ask", service.server.name) + "\n\n" + kit_text::str("backup/about", this->what(), service.server.name),
                kit_text::str("backup/ask_yes"), ui::guarded(this->alive, [this]() {
                    std::string why;
                    if (!service.agree(&why)) return ui::error(kit_text::str("backup/not_sent"), why);
                    klog::info("backup", "the person agreed");
                    state.agreed = true;
                    this->after_key();
                }));
}

// Sends once a key whose phrase was checked is here.
void AppBackupsActivity::after_key()
{
    const auto make = [this]() {
        std::string why;
        if (!service.make_key(&why)) return ui::error(kit_text::str("phrase/not_kept"), why);
        state.key = Key::UNCHECKED;
        this->write_down();
    };
    const First step = app_backup::first_step(state);
    klog::debug("backup", "before a backup: step {}", (int)step);
    switch (step) {
        case First::NOTHING: return this->send();
        case First::CHECK:   return this->write_down();
        case First::NEW_KEY: return make();
        case First::PHRASE:  return this->enter("", [this]() { this->send(); }, make);
        case First::STOP:    return;
    }
}

void AppBackupsActivity::write_down()
{
    RecoveryPhraseActivity::Service s;
    s.mode    = RecoveryPhraseActivity::Mode::WRITE_DOWN;
    s.phrase  = service.phrase();
    s.checked = service.checked;
    s.done    = ui::guarded(this->alive, [this]() {
        state.key = Key::READY;
        this->send();
    });
    aurore::Application::pushActivity(new RecoveryPhraseActivity(std::move(s)));
}

void AppBackupsActivity::enter(const std::string& key_id, std::function<void()> then, std::function<void()> lost)
{
    if (ui::refuse_read_only()) return;
    RecoveryPhraseActivity::Service s;
    s.mode = RecoveryPhraseActivity::Mode::ENTER;
    s.take = [take = service.take_phrase, key_id](const std::string& phrase, std::string* why) { return take(phrase, key_id, why); };
    s.done = ui::guarded(this->alive, std::move(then));
    if (lost) s.lost = ui::guarded(this->alive, std::move(lost));
    aurore::Application::pushActivity(new RecoveryPhraseActivity(std::move(s)));
}

void AppBackupsActivity::send(bool waiting)
{
    if (!working.empty() || this->on_its_way()) return;
    if (waiting && ui::refuse_read_only()) return;
    // Before the first one where the server asks, and again once it asks more.
    if (!service.parts.empty() && state.asks != app_backup::Asks::NONE &&
        (state.answered == app_backup::Asks::NONE ||
         app_backup::question_of(state.asks, state.answered, state.tell, true) != app_backup::Question::NONE))
        return this->choose_parts(true, [this, waiting]() { this->send(waiting); });
    klog::info("backup", "backing up");
    send_asked = true;
    this->busy("backup/sending");
    ui::in_background("Backup", [this, weak = ui::Weak(alive), waiting, send = waiting ? service.send_waiting : service.send, server = service.server.name]() {
        std::string why;
        const Sent  how = send(&why);
        aurore::sync([this, weak, how, why, server, waiting]() {
            if (!weak.expired()) send_asked = false;
            if (how == Sent::TERMS && !weak.expired() && this->led_to_agree(true, [this, waiting]() { this->send(waiting); })) return;
            if (how == Sent::OK) {
                ui::haptic(haptics::Event::DONE);
                ui::notify(kit_text::str("backup/sent"), ui::Toast::Done);
            } else {
                klog::warn("backup", "not sent: {}", app_backup::name(how));
                ui::haptic(haptics::Event::ERROR);
                ui::error(kit_text::str("backup/not_sent"), words_of(how, server, why));
            }
            if (weak.expired()) return;
            this->busy("");
            this->load();
        });
    });
}

// --------------------------------------------------------------- one backup
void AppBackupsActivity::open_entry(const app_backup::Entry& e)
{
    using Tone = ui::Choice::Tone;
    std::vector<ui::Choice> choices;
    choices.emplace_back(kit_text::str("backup/restore"), ui::guarded(this->alive, [this, e]() { this->restore(e); }), "restore");
    if (service.contents && e.readable)
        choices.emplace_back(kit_text::str("backup/see_contents"), ui::guarded(this->alive, [this, e]() { this->see_contents(e); }), "eye");
    choices.emplace_back(kit_text::str("backup/erase"), ui::guarded(this->alive, [this, e]() { this->erase(e); }), "trash", "", "", Tone::DANGER);
    ui::pick_actions(date_of(e), choices, e.device);
}

void AppBackupsActivity::restore(const app_backup::Entry& e)
{
    if (ui::refuse_read_only()) return;
    if (e.readable) return this->choose_restored(e);
    this->enter(e.key_id, [this, e]() {
        for (app_backup::Entry& one : state.entries)
            if (one.key_id == e.key_id) one.readable = true;
        this->fill();
        this->choose_restored(e);
    });
}

void AppBackupsActivity::choose_restored(const app_backup::Entry& e)
{
    if (!service.held) return this->ask_restore(e);
    if (!working.empty()) return;
    this->busy("backup/looking");
    ui::in_background("Backup parts", [this, e, weak = ui::Weak(alive), read = service.held, server = service.server.name]() {
        std::string                   why;
        std::vector<app_backup::Held> held;
        const Opened                  how = read(e.id, &held, &why);
        aurore::sync([this, e, weak, how, why, held, server]() {
            if (weak.expired()) return;
            this->busy("");
            if (how == Opened::TERMS && this->led_to_agree(true, [this, e]() { this->choose_restored(e); })) return;
            if (how != Opened::OK) {
                klog::error("backup", "not looked into: {}", app_backup::name(how));
                return ui::error(kit_text::str("backup/restore_failed"), words_of(how, server, why));
            }
            // Nothing to choose from.
            if (held.size() < 2) return this->ask_restore(e);
            BackupPartsActivity::Ask a;
            a.server    = service.server;
            a.restoring = date_of(e);
            a.held      = held;
            for (const app_backup::Held& one : held)
                for (const app_backup::Part& part : service.parts)
                    if (part.id == one.id) a.parts.push_back(part);
            a.effect = kit_text::str("backup/restore_parts_text", service.what);
            a.done   = [this, weak, id = e.id](const std::vector<std::string>& left_out, std::optional<bool>) {
                if (!weak.expired()) this->restore_id(id, left_out);
            };
            aurore::Application::pushActivity(new BackupPartsActivity(std::move(a)));
        });
    });
}

void AppBackupsActivity::ask_restore(const app_backup::Entry& e)
{
    ui::confirm_danger(
        kit_text::str("backup/restore_ask", date_of(e)) + "\n\n" + kit_text::str(service.parts.empty() ? "backup/restore_text" : "backup/restore_parts_text", service.what), kit_text::str("backup/restore_yes"),
        ui::guarded(this->alive, [this, id = e.id]() { this->restore_id(id); }));
}

void AppBackupsActivity::restore_id(const std::string& id, const std::vector<std::string>& left_out)
{
            if (!working.empty()) return;
            this->busy("backup/restoring");
            ui::in_background("Restore", [this, id, left_out, weak = ui::Weak(alive), restore = service.restore, after = service.restored, server = service.server.name]() {
                std::string  why;
                const Opened how = restore(id, left_out, &why);
                aurore::sync([this, id, left_out, weak, how, why, after, server]() {
                    if (how == Opened::TERMS && !weak.expired() && this->led_to_agree(true, [this, id, left_out]() { this->restore_id(id, left_out); })) return;
                    if (how == Opened::OK) {
                        klog::info("backup", "restored");
                        ui::haptic(haptics::Event::DONE);
                        ui::notify(kit_text::str("backup/restored"), ui::Toast::Done);
                    } else {
                        klog::error("backup", "not restored: {}", app_backup::name(how));
                        ui::haptic(haptics::Event::ERROR);
                        ui::error(kit_text::str("backup/restore_failed"), words_of(how, server, why));
                    }
                    if (!weak.expired()) {
                        this->busy("");
                        this->load();
                    }
                    if (how == Opened::OK && after) after();
                });
            });
}

void AppBackupsActivity::erase(const app_backup::Entry& e)
{
    if (ui::refuse_read_only()) return;
    ui::confirm_danger(kit_text::str("backup/erase_ask", date_of(e)) + "\n\n" + kit_text::str("backup/erase_text"), kit_text::str("backup/erase_yes"),
                       ui::guarded(this->alive, [this, id = e.id]() { this->erase_id(id); }));
}

void AppBackupsActivity::erase_id(const std::string& id)
{
                           if (!working.empty()) return;
                           this->busy("backup/erasing");
                           ui::in_background("Erase a backup", [this, id, weak = ui::Weak(alive), erase = service.erase, server = service.server.name]() {
                               std::string why;
                               const Got   got = erase(id, &why);
                               aurore::sync([this, id, weak, got, why, server]() {
                                   if (server_space::owes(got) && !weak.expired() && this->led_to_agree(true, [this, id]() { this->erase_id(id); })) return;
                                   if (got == Got::OK) ui::notify(kit_text::str("backup/erased"), ui::Toast::Done);
                                   else ui::error(kit_text::str("backup/erase_failed"), words_of(got, server, why));
                                   if (weak.expired()) return;
                                   this->busy("");
                                   this->load();
                               });
                           });
}

// ---------------------------------------------------------- the phrase, the end
void AppBackupsActivity::show_phrase()
{
    ui::confirm(kit_text::str("backup/show_ask"), kit_text::str("backup/show_yes"), ui::guarded(this->alive, [this]() {
                    RecoveryPhraseActivity::Service s;
                    s.phrase = service.phrase();
                    if (s.phrase.empty()) return ui::error(kit_text::str("backup/no_phrase"));
                    aurore::Application::pushActivity(new RecoveryPhraseActivity(std::move(s)));
                }));
}

void AppBackupsActivity::ask_stop()
{
    if (ui::refuse_read_only()) return;
    // Said first where turning them off leaves the server.
    const std::string warning = service.stop_warning ? service.stop_warning(state.required) : "";
    if (!warning.empty()) {
        klog::info("backup", "required by the server: warned before they are turned off");
        ui::confirm_danger(warning, kit_text::str("services/stop_required_yes"), ui::guarded(this->alive, [this]() { this->choose_stop(true); }));
        return;
    }
    this->choose_stop(false);
}

void AppBackupsActivity::choose_stop(bool required)
{
    this->leaving = required;
    using Tone = ui::Choice::Tone;
    std::vector<ui::Choice> choices;
    choices.emplace_back(kit_text::str("backup/stop_keep"), ui::guarded(this->alive, [this]() { this->stop(false); }), "pause");
    if (!state.entries.empty())
        choices.emplace_back(kit_text::str("backup/stop_erase"), ui::guarded(this->alive, [this]() {
                                 ui::confirm_danger(kit_text::str("backup/stop_ask", service.server.name) + "\n\n" + kit_text::str("backup/stop_text"),
                                                    kit_text::str("backup/stop_erase"), ui::guarded(this->alive, [this]() { this->stop(true); }));
                             }),
                             "trash", "", "", Tone::DANGER);
    ui::pick_actions(kit_text::str("backup/stop"), choices, service.server.name);
}

// Once stopped, the same call only erases: said so, without "stop".
void AppBackupsActivity::ask_erase_all()
{
    if (ui::refuse_read_only()) return;
    ui::confirm_danger(kit_text::str("backup/stop_ask", service.server.name) + "\n\n" + kit_text::str("backup/stop_text"),
                       kit_text::str("backup/erase_all_yes"), ui::guarded(this->alive, [this]() { this->stop(true); }));
}

void AppBackupsActivity::stop(bool erase)
{
    if (!working.empty()) return;
    const bool sending = state.agreed;   // else they were stopped before: it only erases
    klog::info("backup", "{}, erase {}", sending ? "stopping" : "stopped before", erase);
    this->busy(sending ? "backup/stopping" : "backup/erasing");
    ui::in_background("Stop the backups", [this, erase, sending, weak = ui::Weak(alive), stop = service.stop, server = service.server.name]() {
        std::string why;
        const Got   got = stop(erase, &why);
        aurore::sync([this, weak, erase, sending, got, why, server]() {
            if (server_space::owes(got) && !weak.expired() && this->led_to_agree(true, [this, erase]() { this->stop(erase); })) return;
            const char* failed = !sending ? "backup/erase_all_failed" : erase ? "backup/stop_not_erased" : "backup/stop_failed";
            if (got == Got::OK) ui::notify(kit_text::str(sending ? "backup/stopped" : "backup/erased_all"), ui::Toast::Done);
            else ui::error(kit_text::str(failed), words_of(got, server, why));
            // The server is called no more, once they are off: this screen has nothing left to read.
            const bool gone = !weak.expired() && this->leaving && got != Got::FAILED && service.left;
            if (gone) service.left();
            if (weak.expired()) return;
            if (gone) return (void)aurore::Application::popActivity();
            this->busy("");
            this->load();
        });
    });
}

// ----------------------------------------------------------- what they hold
std::string AppBackupsActivity::what() const
{
    if (service.parts.empty()) return service.what;
    return app_backup::names_of(service.parts, app_backup::chosen(service.parts, state.left_out), kit_text::str("backup/list_sep"));
}

// What this server is told of them, "" where it asks nothing or was not yet agreed to.
std::string AppBackupsActivity::parts_line() const
{
    const std::string& name = service.server.name;
    switch (app_backup::question_of(state.asks, state.answered, state.tell, !service.parts.empty())) {
        case app_backup::Question::REFUSED: return kit_text::str("backup/parts_required", name);
        case app_backup::Question::ASK:     return state.agreed ? kit_text::str("backup/parts_ask", name) : "";
        case app_backup::Question::NONE:    break;
    }
    if (service.parts.empty() || state.asks == app_backup::Asks::NONE || state.answered == app_backup::Asks::NONE) return "";
    return kit_text::str(state.tell ? "backup/told" : "backup/not_told", name);
}

void AppBackupsActivity::choose_parts(bool asking, std::function<void()> then)
{
    if (!service.choose || ui::refuse_read_only()) return;
    BackupPartsActivity::Ask a;
    a.server   = service.server;
    a.parts    = service.parts;
    a.left_out = state.left_out;
    // Its box only once the person agreed to send to this server.
    a.asks   = state.agreed ? state.asks : app_backup::Asks::NONE;
    a.tell   = state.answered != app_backup::Asks::NONE ? state.tell : state.asks >= app_backup::Asks::PROPOSED;
    a.asking = asking;
    a.kept   = state.kept;
    a.choose = service.choose;
    a.done   = [this, weak = ui::Weak(alive), then](const std::vector<std::string>& left_out, std::optional<bool> tell) {
        if (weak.expired()) return;
        state.left_out = left_out;
        if (tell) {
            state.answered = state.asks;
            state.tell     = *tell;
        }
        this->fill();
        if (!then) return ui::notify(kit_text::str("backup/parts_saved"), ui::Toast::Done);
        if (tell && !*tell && state.asks == app_backup::Asks::REQUIRED)
            return ui::error(kit_text::str("backup/not_sent"), kit_text::str("backup/parts_required", service.server.name));
        then();
    };
    aurore::Application::pushActivity(new BackupPartsActivity(std::move(a)));
}

BackupPartsActivity::BackupPartsActivity(Ask a) : ask(std::move(a)), left_out(ask.left_out), tell(ask.tell)
{
    server_space::sanitize(&ask.server);
}

void BackupPartsActivity::onContentAvailable()
{
    klog::info("backup", "parts of a backup shown ({})", !ask.restoring.empty() ? "a restore" : ask.asking ? "a question" : "the setting");
    server_card::fill_head(head, ask.server);
    this->fill();
}

std::vector<std::string> BackupPartsActivity::ticked() const { return app_backup::chosen(ask.parts, left_out); }

void BackupPartsActivity::fill()
{
    auto* kicker = new aurore::Label();
    const bool restoring = !ask.restoring.empty();
    cadran::kit::set_kicker(kicker, restoring ? kit_text::str("backup/restore_ask", ask.restoring) : kit_text::str("backup/parts_title"));
    kicker->setMarginBottom(14);
    kicker->setMarginLeft(4);
    main->addView(kicker);
    auto*         card = new cadran::Card();
    aurore::View* top  = nullptr;
    for (const app_backup::Part& part : ask.parts) {
        const bool on = std::ranges::find(left_out, part.id) == left_out.end();
        auto*      cell = new aurore::BooleanCell();
        // The app names its parts as a sentence lists them; a line of its own takes a capital.
        std::string title = app_backup::label_of(part.name);
        for (const app_backup::Held& one : ask.held)
            if (one.id == part.id) title += " · " + diagnostic::bytes(one.bytes);
        cell->init(title, on, [this, id = part.id, cell](bool yes) {
            if (yes) std::erase(left_out, id);
            else if (this->ticked().size() > 1) left_out.push_back(id);
            else {   // a backup of nothing is none
                cell->setOn(true);
                return ui::notify(kit_text::str(ask.restoring.empty() ? "backup/part_last" : "backup/restore_last"));
            }
            klog::debug("backup", "part {}: {}", id, yes);
            this->fill_note();
        });
        cadran::List::row(cell, part.icon.empty() ? "file" : part.icon.c_str());
        card->addView(cell);
        if (!top) top = cell;
    }
    main->addView(card);
    // What the restore does, where the backups' choice says what leaving one out does.
    if (restoring) {
        aurore::Label* effect = server_card::add_label(side, ask.effect, cadran::kit::TEXT_NOTE, "cadran/text2", 0);
        effect->setMarginLeft(4);
        effect->setMarginBottom(16);
    }
    // Beside the boxes: under them it would be below the screen, with nothing there to scroll to it.
    // First of the column: it comes as a box is unticked, and nothing under it hides it.
    note = server_card::add_label(side, "", cadran::kit::TEXT_NOTE, "cadran/amber", 0);
    note->setMarginLeft(4);
    note->setMarginBottom(16);
    // Their agreement, beside the boxes and over the button that answers: under the boxes it would
    // be below the screen.
    if (ask.asks != app_backup::Asks::NONE) {
        const char* asked = ask.asks == app_backup::Asks::REQUIRED ? "backup/tell_required"
                            : ask.asks == app_backup::Asks::PROPOSED ? "backup/tell_proposed" : "backup/tell_optional";
        auto* server = new cadran::Card();
        server->setMarginBottom(16);
        aurore::BooleanCell* box = sharing_lines::choice(
            "server", kit_text::str("backup/tell", ask.server.name),
            kit_text::str("backup/tell_text") + " " + kit_text::str(asked), tell, [this](bool on) {
                tell = on;
                klog::debug("backup", "tell what they hold: {}", on);
            });
        // In this column its title takes two or three lines: room under them, and above.
        box->title->setMarginBottom(8);
        box->setPaddingTop(16);
        box->setPaddingBottom(16);
        server->addView(box);
        side->addView(server);
    }
    const char*   answered = restoring ? "backup/restore_yes" : ask.asking ? "backup/parts_continue" : "backup/parts_save";
    aurore::View* answer   = server_card::action({ "check", kit_text::str(answered), "", [this]() { this->confirm(); } }, alive);
    side->addView(answer);
    this->fill_note();
    // A restore replaces what is here: A does not start it before the boxes were seen.
    aurore::Application::giveFocus(restoring && top ? top : answer);
}

// Said when something is left out: the server drops the older ones, which held it.
void BackupPartsActivity::fill_note()
{
    if (!note) return;
    const bool fewer = ask.kept > 0 && this->ticked().size() < ask.parts.size();
    note->setText(fewer ? kit_text::str("backup/parts_fewer", std::to_string(ask.kept)) : "");
    note->setVisibility(fewer ? aurore::Visibility::VISIBLE : aurore::Visibility::GONE);
}

void BackupPartsActivity::confirm()
{
    // Those of parts a later version of the app knows are kept as they were.
    const std::optional<bool> answer = ask.asks != app_backup::Asks::NONE ? std::optional<bool>(tell) : std::nullopt;
    std::string               why;
    if (ask.restoring.empty() && !ask.choose(left_out, answer, &why)) return ui::error(kit_text::str("backup/parts_not_saved"), why);
    aurore::Application::popActivity(aurore::TransitionAnimation::FADE,
                                     [done = ask.done, left = left_out, answer]() { if (done) done(left, answer); });
}

