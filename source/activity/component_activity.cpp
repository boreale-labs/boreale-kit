// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "activity/component_activity.hpp"

#include <utility>
#include <vector>

#include <aurore/cadran/ui/cadran_kit.hpp>
#include <aurore/cadran/ui/cadran_list.hpp>
#include <aurore/cadran/ui/cadran_modal.hpp>

#include "action/dev_build_flow.hpp"
#include "action/update_flow.hpp"
#include "kit_app.hpp"
#include "kit_text.hpp"
#include "ui/ui.hpp"
#include "util/klog.hpp"
#include "view/build_cell.hpp"
#include "view/download_progress.hpp"
#include "view/fact_rows.hpp"
#include "view/release_notes.hpp"

using component_flow::Entry;
using component_logic::Facts;
using component_logic::From;
using component_logic::Main;
using component_logic::Status;
using component_logic::View;

namespace
{
constexpr float  TAG = 18;
constexpr size_t RELEASES_SHOWN = 5;

bool resident(const Facts& f)
{
    return f.component.place == component::Place::Module && f.component.module.resident;
}

std::string previous_text(const Entry& e, const Facts& f)
{
    const std::string label = component_flow::told_apart(e, f)[2];
    return label.empty() ? kit_text::str("component/unknown_version") : label;
}
}   // namespace

ComponentActivity::~ComponentActivity()
{
    if (listening) component_flow::changes().unlisten(listening);
}

void ComponentActivity::onContentAvailable()
{
    klog::info("component", "{}: page opened", id);
    headline->setSingleLine(false);
    hint->setSingleLine(false);
    fact_rows::style(card);
    fact_rows::style(releases);
    releases->setFocusable(true);   // below the last button: a controller has to be able to go down to it
    releases->setHideHighlightBackground(true);
    cadran::style_button(main_button.getView(), cadran::Emphasis::PRIMARY);
    cadran::style_button(github.getView());
    main_button->registerClickAction([this](aurore::View*) {
        this->act();
        return true;
    });
    github->registerClickAction([this](aurore::View*) {
        this->show_page();
        return true;
    });
    listening = component_flow::changes().listen([this]() { this->fill(); });
    this->fill();
    aurore::Application::giveFocus(main_button.getView());
}

// Back from the list of its builds, a dialog or the console's sleep.
void ComponentActivity::onResume()
{
    this->fill();
}

void ComponentActivity::act()
{
    klog::debug("component", "{}: main button ({})", id, std::to_underlying(main_action));
    switch (main_action) {
        case Main::Check: component_flow::check(false); break;
        case Main::Install:
        case Main::Update: component_flow::install(id); break;
        case Main::Restart: component_flow::restart_console(); break;
        case Main::UpdateApp: update_flow::check_now(); break;
    }
}

void ComponentActivity::show_page()
{
    const Entry* e = component_flow::find(id);
    if (!e) return;
    const Facts f = component_flow::facts(*e);
    std::string url = f.known.detailed ? f.known.build.page : "";
    if (url.empty()) url = (f.component.repo.empty() ? std::string(app::repo_url()) : "https://github.com/" + f.component.repo) + "/releases";
    ui::qr_dialog(kit_text::str("dev_build/open_github_body"), url);
}

void ComponentActivity::fill()
{
    const Entry* e = component_flow::find(id);
    if (!e) return;
    const Facts f = component_flow::facts(*e);
    const View  v = component_logic::view(f);
    klog::debug("component", "{}: status {}, button {}, offered \"{}\", set aside {}", id, std::to_underlying(v.status), std::to_underlying(v.main),
                v.version, v.set_aside);
    if (auto* frame = dynamic_cast<aurore::AppletFrame*>(this->getContentView())) frame->setTitle(e->title);

    // The version in question: the one offered, else the one there.
    std::string version = v.version;
    // One held back is no reason to name it first: the one there still works.
    const bool held_only = v.status == Status::Incompatible && !v.held_installed && f.installed.installed;
    if (version.empty() || v.to_releases || v.status == Status::Restart || held_only) version = f.installed.installed ? component_flow::version_text(f.installed) : "";
    // Unknown: its name alone, the fact below says it.
    if (version == kit_text::str("component/unknown_version")) version.clear();
    headline->setText(version.empty() ? e->title : e->title + " " + version);
    this->fill_tags(*e, f, v);
    this->fill_facts(*e, f, v);
    hint->setText(this->hint_text(*e, f, v));

    main_action = v.main;
    static const char* const LABELS[] = { "component/check_now", "component/install", "component/update", "component/restart", "component/update_app" };
    main_button->setText(kit_text::str(LABELS[std::to_underlying(v.main)]));
    this->fill_rows(*e, f, v);
    this->fill_releases(f);

    // What is new: of the release offered, or of the one there when it is the latest.
    const bool about_it = f.known.detailed && ((v.from == From::Release && v.release.sha256 == f.known.release.sha256) || v.status == Status::Incompatible || f.known.release.sha256 == f.installed.sha256);
    release_notes::fill_build(notes_header.getView(), notes, about_it ? f.known.build : dev_builds::Build{});
}

void ComponentActivity::fill_tags(const Entry& e, const Facts& f, const View& v)
{
    tags->clearViews(true);
    const auto tag = [this](const char* key, const char* color, const char* icon = nullptr) {
        tags->addView(tag_view({ kit_text::str(key), color, icon }, TAG));
    };
    if (f.component.developer_only) tag("component/tag_developer", "cadran/amber");
    switch (v.status) {
        case Status::NotInstalled:
            tags->addView(tag_view({ e.not_installed.empty() ? kit_text::str("component/not_installed") : e.not_installed, "cadran/text3" }, TAG));
            break;
        case Status::Installed: tag("component/tag_installed", "cadran/text3"); break;
        case Status::UpToDate: tag("component/tag_current", "cadran/teal", "check"); break;
        case Status::Update: tag("component/tag_update", v.set_aside ? "cadran/text3" : "cadran/amber"); break;
        case Status::TestBuild: tag("component/tag_test", "cadran/violet"); break;
        case Status::Restart: tag("component/tag_restart", "cadran/amber"); break;
        case Status::Incompatible:
            // The one there goes on working: what is to be done, if anything, not an alarm.
            if (v.held_installed || !f.installed.installed) tag("component/tag_incompatible", "cadran/coral");
            else if (v.main == Main::UpdateApp) tag("component/update_app", "cadran/amber");
            else tag("component/tag_installed", "cadran/text3");
            break;
    }
    if (f.installed.installed && resident(f)) tag(f.running ? "component/tag_running" : "component/tag_stopped", f.running ? "cadran/teal" : "cadran/text3");
}

void ComponentActivity::fill_facts(const Entry& e, const Facts& f, const View& v)
{
    card->clearViews(true);
    const auto fact = [this](const char* key, const std::string& value, const char* color = "cadran/text") {
        fact_rows::add(card, kit_text::str(key), value, color);
    };
    const sysmodule::State&        s = f.installed;
    const std::vector<std::string> told = component_flow::told_apart(e, f);
    if (s.installed) {
        std::string text = told[0].empty() ? component_flow::version_text(s) : told[0];
        if (sysmodule::is_release(s.channel) && !s.version.empty()) text += " · " + kit_text::str("component/release");
        fact(v.status == Status::Restart ? "component/fact_on_card" : "component/fact_installed", text);
    }
    if (v.status == Status::Restart) {
        const std::string active = told[1];
        fact("component/fact_active", active.empty() ? kit_text::str("component/active_before") : kit_text::str("component/active_until", active),
             "cadran/amber");
    }
    const bool offers = v.from != From::None && v.status != Status::Restart;
    if (offers) {
        std::string text = v.version;
        uint64_t    size = 0;
        if (v.from == From::Carried) {
            text += " · " + kit_text::str("component/carried");
        } else {
            const bool detailed = f.known.detailed && f.known.build.sha256 == v.release.sha256;
            size = v.release.size ? v.release.size : detailed ? f.known.build.size : 0;
            const std::string age = detailed ? dev_build_flow::age_text(f.known.build.date) : "";
            if (!age.empty()) text += " · " + age;
        }
        if (size) text += " · " + kit_text::str("dev_build/size_mb", DownloadProgress::mb_text(size));
        fact("component/fact_available", text);
    }
    // Of the one offered, else of the one there. In the app's own words for its own module.
    compat::Answer answer;
    if (v.status == Status::Incompatible && !v.held_installed && !e.contract.name.empty()) {
        for (const auto& c : component_flow::contract_facts(e, f.known.release)) fact_rows::add(card, c.name, c.value, c.color);
    } else if (f.component.contract > 0 && (offers || component_logic::installed_answer(f, &answer))) {
        if (offers) answer = component_logic::offered_answer(f, v);
        const char*       color = nullptr;
        const std::string text = component_flow::answer_text(answer, &color);
        fact("component/fact_fits", text, color);
    }
    if (!v.held.version.empty() && !v.held_installed && v.status != Status::Restart && e.contract.name.empty()) {
        const char*       color = nullptr;
        const std::string text = component_flow::answer_text(v.held.why, &color);
        fact("component/fact_latest", v.held.version + " · " + text, color);
    }
    if (f.previous.present) fact("component/fact_kept", previous_text(e, f));
    if (!e.variants.empty()) {
        for (const component_flow::Variant& one : e.variants)
            if (one.component.platform == f.component.platform)
                fact("component/fact_console",
                     one.component.platform == e.component.platform ? kit_text::str("component/console_detected", one.name) : one.name,
                     one.component.platform == e.component.platform ? "cadran/teal" : "cadran/amber");
    }
    if (f.component.place == component::Place::File) {
        fact("component/fact_path", "/" + f.component.sd_file);
        const std::string sha256 = v.from == From::Release ? v.release.sha256 : s.sha256;
        if (!sha256.empty()) fact("dev_build/fact_checksum", sha256.substr(0, 16) + "…");
    }
    // Nothing known of it at all (never checked, nothing on the card).
    if (card->getChildren().empty())
        fact("component/fact_available", kit_text::str(f.known.none ? "component/none_published" : "component/not_checked"), "cadran/text2");
}

std::string ComponentActivity::hint_text(const Entry& e, const Facts& f, const View& v) const
{
    const std::string last = component_flow::last_checked();
    const std::string checked = last.empty() ? kit_text::str("component/note_never") : kit_text::str("component/note_last", ui::day_text(last));
    switch (v.status) {
        case Status::NotInstalled: return v.from == From::None && !e.about.empty() ? e.about + " " + checked : e.about.empty() ? checked : e.about;
        case Status::Installed:
        case Status::UpToDate: return checked;
        case Status::Update: {
            const std::string installed = component_flow::version_text(f.installed);
            const std::string note = e.update_note ? e.update_note(installed)
                                                   : kit_text::str(f.component.place == component::Place::Module ? "component/note_update" : "component/note_update_file", installed);
            const std::string held = component_flow::why_held(e, v.held.version, v.held.why);
            return (v.set_aside ? kit_text::str("component/note_set_aside", v.version) + " " : "") + note + (held.empty() || v.held_installed ? "" : " " + held);
        }
        case Status::TestBuild: return kit_text::str("component/note_test");
        case Status::Restart: return e.restart_note.empty() ? kit_text::str("component/note_restart") : e.restart_note;
        case Status::Incompatible: return component_flow::why_held(e, v.held.version, v.held.why);
    }
    return "";
}

void ComponentActivity::fill_releases(const Facts& f)
{
    const std::vector<component_logic::Release> all = component_logic::releases(f, RELEASES_SHOWN);
    const auto shown = all.empty() ? aurore::Visibility::GONE : aurore::Visibility::VISIBLE;
    releases_header->setVisibility(shown);
    releases->setVisibility(shown);
    releases->clearViews(true);
    for (const component_logic::Release& r : all) {
        const char*       color = nullptr;
        const std::string text = component_flow::answer_text(r.answer, &color);
        fact_rows::add(releases, r.version, r.installed ? text + " · " + kit_text::str("dev_build/installed") : text, color);
    }
}

void ComponentActivity::fill_rows(const Entry& e, const Facts& f, const View& v)
{
    // The lines are built again: the focus stays on the one it was on.
    std::string   focus;
    aurore::View* focused = aurore::Application::getCurrentFocus();
    bool          on_rows = false;
    for (aurore::View* p = focused; p; p = p->getParent()) {
        if (focus.empty()) focus = p->getId();
        if (p == rows.getView()) on_rows = true;
    }

    auto* column = new aurore::Box(aurore::Axis::COLUMN);
    column->setAlignItems(aurore::AlignItems::STRETCH);
    std::vector<std::pair<const char*, const char*>> icons;
    const auto row = [&](const char* row_id, const char* icon, const std::string& title, const std::string& value, bool opens,
                         std::function<void()> act_on) {
        auto* cell = new aurore::DetailCell();
        cell->setId(row_id);
        cell->setText(title);
        cell->setDetailText(value);
        if (opens) cell->setOpens(true);
        cell->registerClickAction([act_on = std::move(act_on)](aurore::View*) {
            act_on();
            return true;
        });
        column->addView(cell);
        icons.emplace_back(row_id, icon);
    };
    const bool installed = f.installed.installed;
    if (e.variants.size() > 1) {
        std::vector<std::string> names;
        int                      at = 0;
        for (size_t i = 0; i < e.variants.size(); i++) {
            names.push_back(e.variants[i].name);
            if (e.variants[i].component.platform == f.component.platform) at = (int)i;
        }
        row("cp_variant", "gamepad", kit_text::str("component/variant"), names[(size_t)at], true, [which = id, names, at]() {
            ui::pick(kit_text::str("component/variant"), names, at, [which](int i) { component_flow::choose_variant(which, (size_t)i); });
        });
    }
    if (installed && f.previous.present)
        row("cp_back", "history", kit_text::str("component/back"), previous_text(e, f), false, [which = id]() { component_flow::go_back(which); });
    // Another is offered meanwhile: the way to the latest is a line of its own.
    if (v.main != Main::UpdateApp && !v.held_installed && compat::app_first(v.held.why.word) && !v.held.version.empty())
        row("cp_app", "refresh", kit_text::str("component/update_app"), v.held.why.app, false, []() { update_flow::check_now(); });
    if (v.to_releases)
        row("cp_releases", "flag", kit_text::str("component/to_releases"), v.version, false, [which = id]() { component_flow::install(which); });
    if (app::dev_mode())
        row("cp_choose", "code", kit_text::str("component/choose"),
            kit_text::str(component::channel_open(f.component, component::Channel::Main, true) ? "component/channels_all" : "component/channels_releases"),
            true, [which = id]() { component_flow::choose_version(which); });
    if (installed && resident(f))
        row("cp_run", f.running ? "stop" : "timer", kit_text::str(f.running ? "agent/stop" : "agent/start"), "", false,
            [which = id]() { component_flow::start_or_stop(which); });
    if (installed)
        row("cp_remove", "trash", kit_text::str("agent/remove"), "", false, [which = id]() { component_flow::remove(which); });
    if (installed && resident(f)) {
        auto* boot = new aurore::BooleanCell();
        boot->setId("cp_boot");
        boot->init(kit_text::str("agent/at_boot"), f.installed.at_boot, [which = id](bool on) { component_flow::set_at_boot(which, on); });
        column->addView(boot);
        icons.emplace_back("cp_boot", "bolt");
    }

    ui::batch_layout(rows, [&]() {
        rows->clearViews(true);
        rows->addView(column);
        cadran::List list(this->getContentView(), column);
        list.apply(icons);
        list.sync();
    });
    if (!on_rows) return;
    aurore::View* back = focus.empty() ? nullptr : column->getView(focus);
    aurore::Application::giveFocus(back ? back : main_button.getView());
}
