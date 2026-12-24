// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "activity/notices_activity.hpp"

#include <algorithm>
#include <ctime>
#include <string>
#include <vector>

#include <aurore/cadran/ui/cadran_frame.hpp>
#include <aurore/cadran/ui/cadran_kit.hpp>
#include <aurore/cadran/ui/cadran_list.hpp>

#include "action/notices.hpp"
#include "action/notice_logic.hpp"
#include "kit_settings.hpp"
#include "kit_text.hpp"
#include "ui/ui.hpp"
#include "util/date.hpp"
#include "util/launcher.hpp"
#include "util/paths.hpp"
#include "util/perf.hpp"
#include "util/klog.hpp"

namespace
{
// The other Boréale homebrews' notices shown now.
std::vector<shared_bell_logic::Other> others()
{
    if (!kit_settings::get().notices_others) return {};
    return shared_bell_logic::others(paths::sd_root(), aurore::Application::getLocale(), (int64_t)std::time(nullptr));
}

// The count over the list, in the quiet ink.
aurore::Label* summary_label(const std::string& words)
{
    aurore::Label* text = cadran::kit::label(words, 18, "cadran/text2");
    text->setMarginBottom(aurore::dp(18));
    return text;
}

// What an entry says, under its title and in its row (after List::apply): one
// thing to read, and the ring goes round all of it.
void add_detail(aurore::DetailCell* cell, const std::string& words)
{
    const auto&  children = cell->getChildren();
    aurore::View* title = cell->title.getView();
    const auto   at = std::ranges::find(children, title);
    if (at == children.end()) return;
    const size_t place = (size_t)(at - children.begin());
    auto*        column = new aurore::Box(aurore::Axis::COLUMN);
    column->setAlignItems(aurore::AlignItems::STRETCH);
    column->setGrow(1);
    column->setShrink(1);
    column->setWidth(0);   // the room left, not its text's on one line
    column->setMarginRight(aurore::dp(20));
    cell->removeView(title, false);
    cell->title->setGrow(0);
    cell->title->setMarginRight(0);
    cell->title->setSingleLine(false);
    column->addView(title);
    aurore::Label* text = cadran::kit::label(words, 18, "cadran/text2");
    text->setMarginTop(aurore::dp(6));
    column->addView(text);
    cell->addView(column, place);
    cell->setMinHeight(aurore::dp(60));
    cell->setHeight(aurore::View::AUTO);
    cell->setPaddingTop(aurore::dp(16));
    cell->setPaddingBottom(aurore::dp(16));
}
}   // namespace

NoticesActivity::~NoticesActivity()
{
    *this->alive = false;
    notices::unlisten(this->listener);
}

void NoticesActivity::open()
{
    const size_t from_others = others().size();
    klog::info("notices", "{} to do, {} for information, {} about the console to do, {} other homebrews",
                       notices::action_count(), notices::info_count(), notices::console_count(), from_others);
    if (notices::list().empty() && notices::ignored().empty() && !from_others && notices::recent().empty()) {
        ui::notify(kit_text::str("notices/none"));
        return;
    }
    aurore::Application::pushActivity(new NoticesActivity());
}

void NoticesActivity::onContentAvailable()
{
    klog::debug("notices", "NoticesActivity: opened");
    // Every entry for information put away at once.
    this->getContentView()->registerAction(kit_text::str("notices/read_all"), aurore::BUTTON_Y, [](aurore::View*) {
        notices::dismiss_all();
        return true;
    });
    // A screen's margins, as the other screens have.
    root->setPadding(24, 72, 32, 72);
    this->rebuild();
    // A change while the list is open (a source cleared what it fixed):
    // rebuilt on the next frame, outside the source's own call.
    // `alive`: the screen can be gone by then.
    // Under a dialog (an upload's link, an error): rebuilt once back on top,
    // as the dialog gives the focus back to a cell a rebuild deletes, and
    // closing would close the dialog instead.
    this->listener = notices::listen([this]() {
        aurore::sync(ui::guarded(this->alive, [this]() {
            if (this->closing) return;
            if (ui::has_focus(this)) this->rebuild();
            else this->stale = true;
        }));
    });
}

void NoticesActivity::onResume()
{
    klog::verbose("notices", "NoticesActivity: resumed");
    if (!this->stale) return;
    this->stale = false;
    // Next frame: Aurore first gives the focus back to the cell that
    // opened the dialog, which rebuild() then moves away before deleting it.
    aurore::sync(ui::guarded(this->alive, [this]() { if (!this->closing) this->rebuild(); }));
}

// The console's entries folded into one line, with their count: A opens them.
aurore::DetailCell* NoticesActivity::console_line(const std::vector<notices::Entry>& all)
{
    int count = 0, todos = 0;
    for (const notices::Entry& c : all)
        if (c.item.group == notice_logic::Group::Console) count++, todos += c.item.level == notices::Level::Action;
    auto* more = new aurore::DetailCell();
    more->setText(kit_text::str("notices/console_count", count));
    if (todos) more->title->setThemeColor("textColor", "cadran/amber");
    more->setDetailText(ui::opens(kit_text::str("notices/console_show")));
    more->registerClickAction([this](aurore::View*) {
        klog::debug("notices", "A: the console's entries shown");
        // Next frame: the rebuild deletes this cell.
        this->console_open = true;
        aurore::sync(ui::guarded(this->alive, [this]() { if (!this->closing) this->rebuild(); }));
        return true;
    });
    return more;
}

// An entry: its title (amber when it is to do), and A for what fixes it, or
// to mark it read. X marks one for information read, or ignores one to do
// that can be ignored (after a confirmation, and the app's own gate).
aurore::DetailCell* NoticesActivity::entry_cell(const notices::Entry& e, bool todo)
{
    auto* cell = new aurore::DetailCell();
    cell->setText(e.item.title);
    if (todo) cell->title->setThemeColor("textColor", "cadran/amber");
    cell->detail->setThemeColor("textColor", "cadran/text2");
    const bool has_action = !e.action_label.empty() && e.action;
    // To do with nothing the app can do (fixed on the SD card, from a
    // computer): no button text, as it goes only once fixed.
    cell->setDetailText(has_action ? e.action_label + "  ›" : todo ? "" : kit_text::str("notices/seen"));
    const std::string id = e.item.id;
    const auto action = e.action;
    cell->registerClickAction([this, id, todo, has_action, action](aurore::View*) {
        klog::debug("notices", "A on {}: {}", id, has_action ? "its action" : todo ? "nothing to run" : "read");
        if (!has_action) {
            if (!todo) notices::dismiss(id);
            return true;
        }
        // Information acted on is read.
        if (!todo) notices::dismiss(id);
        this->closing = true;
        aurore::Application::popActivity(aurore::TransitionAnimation::FADE, [action]() { action(); });
        return true;
    });
    if (!todo) {
        cell->registerAction(kit_text::str("notices/seen"), aurore::BUTTON_X, [id](aurore::View*) {
            notices::dismiss(id);
            return true;
        });
    } else if (notices::can_ignore(id)) {
        const std::string title = e.item.title;
        cell->registerAction(kit_text::str("notices/ignore"), aurore::BUTTON_X, [id, title](aurore::View*) {
            const std::string body = kit_text::str(kit_settings::get().notices_ack_remind ? "notices/ignore_confirm" : "notices/ignore_confirm_kept",
                                                   title);
            ui::confirm(body, kit_text::str("notices/ignore"), [id]() {
                if (notices::may_ignore()) notices::acknowledge(id);   // the app's own gate (a PIN)
            });
            return true;
        });
    }
    return cell;
}

// An entry ignored: its title (not amber: no longer counted), and A to
// count it again.
aurore::DetailCell* NoticesActivity::ignored_cell(const notices::Entry& e)
{
    auto* cell = new aurore::DetailCell();
    cell->setText(e.item.title);
    cell->detail->setThemeColor("textColor", "cadran/text2");
    cell->setDetailText(kit_text::str("notices/reactivate"));
    const std::string id = e.item.id;
    cell->registerClickAction([id](aurore::View*) {
        klog::debug("notices", "A on {}: counted again", id);
        notices::reactivate(id);
        return true;
    });
    return cell;
}

// Another homebrew's notice: its title (amber when it is to do or failed),
// and A to start that homebrew at the screen it names once the app exits.
aurore::DetailCell* NoticesActivity::other_cell(const shared_bell_logic::Other& o, const shared_bell_logic::Notice& n)
{
    auto* cell = new aurore::DetailCell();
    cell->setText(n.title);
    if (n.attention) cell->title->setThemeColor("textColor", "cadran/amber");
    cell->detail->setThemeColor("textColor", "cadran/text2");
    cell->setDetailText(kit_text::str("notices/open_in", o.name) + "  ›");
    const std::string name = o.name, nro = o.nro, route = n.route, id = o.module + "/" + n.id;
    cell->registerClickAction([this, name, nro, route, id](aurore::View*) {
        if (launcher::can_launch() && !nro.empty() && launcher::launch_nro(nro, route)) {
            klog::info("notices", "{} opens {} at '{}'", id, nro, route);
            this->closing = true;
            aurore::Application::quit();   // hbloader starts it as soon as the app exits
            return true;
        }
        klog::warn("notices", "{} cannot be opened from here (launcher {}, nro '{}')", id, launcher::can_launch(), nro);
        ui::info(kit_text::str("notices/open_manual", name));
        return true;
    });
    return cell;
}

// The toasts gone by, each with its time: only to read again.
void NoticesActivity::add_recent(aurore::Box* box, aurore::View*& first)
{
    const auto recent = notices::recent();
    if (recent.empty()) return;
    auto* h = new aurore::Header();
    h->setTitle(kit_text::str("notices/section_recent"));
    h->setMarginTop(first ? 24 : 0);
    h->setMarginBottom(8);
    box->addView(h);
    for (const notice_logic::Past& past : recent) {
        auto* cell = new aurore::DetailCell();
        cell->setText(past.text);
        cell->detail->setThemeColor("textColor", "cadran/text3");
        cell->setDetailText(date::local_time((std::time_t)past.when, "%H:%M"));
        cell->registerClickAction([text = past.text](aurore::View*) {
            ui::info(text);
            return true;
        });
        box->addView(cell);
        if (!first) first = cell;
    }
}

void NoticesActivity::rebuild()
{
    perf::Timed timed("Notices list");   // the diagnostic report's timings
    const auto all = notices::list();
    const auto ignored = notices::ignored();
    const auto from_others = others();
    klog::verbose("notices", "list built: {} entry(ies), {} ignored, {} other homebrew(s)", all.size(), ignored.size(), from_others.size());
    const bool nothing = all.empty() && ignored.empty() && from_others.empty();
    this->had_entries |= !nothing;
    if (nothing && (this->had_entries || notices::recent().empty())) {
        // Nothing left: back to the main screen, once.
        this->closing = true;
        aurore::Application::popActivity();
        ui::notify(kit_text::str("notices/none"));
        return;
    }

    // New cells in a new box, the focus moved to it, then the old box
    // removed: Aurore would keep a pointer to a deleted focused cell.
    auto* box = new aurore::Box(aurore::Axis::COLUMN);
    box->setAlignItems(aurore::AlignItems::STRETCH);
    aurore::View* first = nullptr;
    aurore::View* focus = nullptr;
    bool main = false;
    // The bell's number is not the sum of the tabs' badges (information and
    // the other homebrews' notices have none): said once at the top, when
    // there are badges to compare it with.
    const int listed = notices::bell_count(), tabbed = notices::tabbed_count();
    if (tabbed > 0 && listed > tabbed) box->addView(summary_label(kit_text::str("notices/summary", listed, tabbed)));
    for (const notices::Entry& e : all) main |= e.item.group == notice_logic::Group::Main;
    // The console's entries: on one line until opened, unless they are all
    // there is.
    const bool console_shown = this->console_open || !main;
    enum Section { None, Todo, Info, Console } section = None;
    // Each entry's icon, a warning for what is to
    // do (amber), an "i" for what is only said, so the colour is not alone.
    std::vector<std::string> ids;
    std::vector<aurore::DetailCell*> todos;
    std::vector<const char*> marks;   // each one's icon
    std::vector<std::pair<aurore::DetailCell*, std::string>> details;
    const auto mark = [&ids, &marks](aurore::DetailCell* cell, const char* icon) {
        ids.push_back("notice_line_" + std::to_string(ids.size()));
        cell->setId(ids.back());
        marks.push_back(icon);
    };
    const auto header = [&](const std::string& title) {
        auto* h = new aurore::Header();
        h->setTitle(title);
        h->setMarginTop(first ? 24 : 0);
        h->setMarginBottom(8);
        box->addView(h);
    };
    for (const notices::Entry& e : all) {
        const bool todo = e.item.level == notices::Level::Action;
        const bool console = e.item.group == notice_logic::Group::Console;
        const Section here = console ? Console : todo ? Todo : Info;
        if (here != section) {
            section = here;
            header(here == Todo ? kit_text::str("notices/section_todo")
                   : here == Info ? kit_text::str("notices/section_info")
                                  : kit_text::str("notices/section_console"));
            if (console && !console_shown) {
                aurore::DetailCell* more = this->console_line(all);
                mark(more, "gamepad");
                box->addView(more);
                if (!first) first = more;
                break;
            }
        }

        aurore::DetailCell* cell = this->entry_cell(e, todo);
        mark(cell, todo ? "alert" : "info");
        if (todo) todos.push_back(cell);
        box->addView(cell);
        if (!first) first = cell;
        // Just opened: the focus on the console's first entry.
        if (console && this->console_open && !focus) focus = cell;

        if (!e.item.detail.empty()) details.emplace_back(cell, e.item.detail);
    }

    // The other Boréale homebrews', each under its name.
    for (const shared_bell_logic::Other& o : from_others) {
        header(o.name);
        // Its newer release, found by the update check made for all: Ⓐ opens
        // it on its About, where it updates.
        if (!o.update.empty()) {
            shared_bell_logic::Notice update;
            update.id = "update";
            update.title = kit_text::str("notices/update_available", o.name, o.update);
            update.route = "about";
            aurore::DetailCell* cell = this->other_cell(o, update);
            mark(cell, "download");
            box->addView(cell);
            if (!first) first = cell;
        }
        for (const shared_bell_logic::Notice& n : o.notices) {
            aurore::DetailCell* cell = this->other_cell(o, n);
            mark(cell, n.attention ? "alert" : "info");
            if (n.attention) todos.push_back(cell);
            box->addView(cell);
            if (!first) first = cell;
            if (!n.detail.empty()) details.emplace_back(cell, n.detail);
        }
    }

    // Last, what the user chose to ignore.
    if (!ignored.empty()) {
        header(kit_text::str("notices/section_ignored"));
        for (const notices::Entry& e : ignored) {
            aurore::DetailCell* cell = this->ignored_cell(e);
            mark(cell, "check");
            box->addView(cell);
            if (!first) first = cell;
            const std::string until = notices::ignored_until(e.item.id);
            details.emplace_back(cell, until.empty() ? kit_text::str("notices/ignored_kept")
                                                     : kit_text::str("notices/ignored_until", ui::day_text(until)));
        }
    }

    this->add_recent(box, first);

    // The entries in cards, before they are shown.
    std::vector<std::pair<const char*, const char*>> icons;
    for (size_t i = 0; i < ids.size(); i++) icons.push_back({ ids[i].c_str(), marks[i] });
    cadran::List(box, box).apply(icons);   // the icons found in the box, not on screen yet
    for (aurore::DetailCell* cell : todos) cadran::List::recolor_icon(cell, nullptr, "cadran/amber", "cadran/amber_surf");
    for (const auto& [cell, words] : details) add_detail(cell, words);
    root->addView(box);
    aurore::Application::giveFocus(focus ? focus : first);
    if (this->content) root->removeView(this->content);
    this->content = box;
}
