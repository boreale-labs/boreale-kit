// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "activity/dev_build_activity.hpp"

#include <algorithm>

#include <aurore/cadran/ui/cadran_modal.hpp>
#include <aurore/cadran/view/emoji_label.hpp>

#include "action/update_flow.hpp"
#include "kit_app.hpp"
#include "kit_text.hpp"
#include "ui/ui.hpp"
#include "util/klog.hpp"
#include "view/build_cell.hpp"
#include "view/download_progress.hpp"
#include "view/fact_rows.hpp"
#include "view/release_notes.hpp"

namespace
{
DevBuildActivity* s_open = nullptr;   // the page, while it is open
}   // namespace

void DevBuildActivity::show(const dev_builds::Build& build, bool newer)
{
    aurore::Application::pushActivity(new DevBuildActivity(build, newer));
}

void DevBuildActivity::refused(const dev_builds::Build& build, const component::Manifest& manifest)
{
    const auto& say = dev_build_flow::target().refusal;
    if (!s_open || !say || s_open->build.url != build.url) return;
    klog::debug("dev-builds", "{} refused: contract {}", build.commit.empty() ? build.version : build.commit, manifest.protocol);
    s_open->refusal = say(build, manifest);
    s_open->fill();
}

DevBuildActivity::DevBuildActivity(const dev_builds::Build& shown, bool after_running) : build(shown), newer(after_running)
{
    s_open = this;
}

DevBuildActivity::~DevBuildActivity()
{
    if (s_open == this) s_open = nullptr;
}

std::string DevBuildActivity::page() const
{
    const dev_builds::Build& b = this->build;
    if (!b.page.empty()) return b.page;
    const std::string& own = dev_build_flow::target().component.repo;
    const std::string repo = own.empty() ? std::string(app::repo_url()) : "https://github.com/" + own;
    switch (b.kind) {
        case dev_builds::Kind::Release: return repo + "/releases/tag/v" + b.version;   // a version: safe_text::is_version
        case dev_builds::Kind::PullRequest: return repo + "/pull/" + std::to_string(b.pr);
        case dev_builds::Kind::Main:
        case dev_builds::Kind::Commit: return b.commit.empty() ? "" : repo + "/commit/" + b.commit;   // 7 hex digits
    }
    return "";
}

void DevBuildActivity::show_page()
{
    const std::string url = this->page();
    if (!url.empty()) ui::qr_dialog(kit_text::str("dev_build/open_github_body"), url);
}

void DevBuildActivity::onContentAvailable()
{
    // The app's layout has a plain label there: one that draws the emoji of a title takes its place.
    aurore::Box* column = headline->getParent();
    const auto   at     = std::ranges::find(column->getChildren(), static_cast<aurore::View*>(headline.getView()));
    title = new emoji_label::EmojiLabel();
    title->setFontSize(headline->getFontSize());
    title->setMarginBottom(16);   // as the layouts have it
    title->setSingleLine(false);
    column->addView(title, static_cast<size_t>(at - column->getChildren().begin()));
    ui::set_visible(headline, false);
    warning->setSingleLine(false);
    // The facts as a card of the boards, the buttons as their pills.
    fact_rows::style(facts);
    cadran::style_button(install.getView(), cadran::Emphasis::PRIMARY);
    cadran::style_button(github.getView());
    auto* frame = dynamic_cast<aurore::AppletFrame*>(this->getContentView());
    if (const std::string& name = dev_build_flow::target().name; frame && !name.empty()) frame->setTitle(name);
    install->registerClickAction([this](aurore::View*) {
        if (this->refusal) update_flow::check_now();
        else dev_build_flow::install_shown(this->build);
        return true;
    });
    github->registerClickAction([this](aurore::View*) {
        this->show_page();
        return true;
    });
    this->fill();
    const bool offered = install->getVisibility() == aurore::Visibility::VISIBLE;
    aurore::Application::giveFocus(offered ? install.getView() : github.getView());
}

void DevBuildActivity::fill()
{
    const dev_builds::Build& b = this->build;
    tags->clearViews(true);
    facts->clearViews(true);

    // Tags: its kind, then the list's (kind of change, scope, pull request,
    // checks, pre-release, installed or new).
    if (this->refusal) tags->addView(tag_view({ kit_text::str("component/tag_incompatible"), "cadran/coral" }, 18));
    const char* kind_color = "cadran/teal";
    switch (b.kind) {
        case dev_builds::Kind::Release: tags->addView(tag_view({ kit_text::str("dev_build/kind_release"), kind_color }, 18)); break;
        case dev_builds::Kind::Main: tags->addView(tag_view({ "main", kind_color }, 18)); break;
        case dev_builds::Kind::PullRequest: break;   // its number leads the tags already
        case dev_builds::Kind::Commit: tags->addView(tag_view({ kit_text::str("dev_build/kind_commit"), kind_color }, 18)); break;
    }
    for (const BuildTag& t : build_tags(b, this->newer)) tags->addView(tag_view(t, 18));
    title->setText(this->refusal ? this->refusal->title : build_title(b));

    // The facts.
    if (this->refusal) {
        for (const auto& f : this->refusal->facts) fact_rows::add(facts, f.name, f.value, f.color);
    } else {
        std::string built = dev_builds::short_date(b.date);
        const std::string age = dev_build_flow::age_text(b.date);
        if (!age.empty()) built += " · " + age;
        fact_rows::add(facts, kit_text::str("dev_build/fact_built"), built);
        fact_rows::add(facts, kit_text::str("dev_build/fact_size"), kit_text::str("dev_build/size_mb", DownloadProgress::mb_text(b.size)));
        if (!b.commit.empty()) fact_rows::add(facts, kit_text::str("dev_build/fact_commit"), b.commit);
        if (b.kind == dev_builds::Kind::Commit && !b.branch.empty())
            fact_rows::add(facts, kit_text::str("dev_build/fact_branch"), b.branch);
        if (b.sha256.empty()) fact_rows::add(facts, kit_text::str("dev_build/fact_checksum"), kit_text::str("dev_build/no_digest"), "cadran/amber");
        else fact_rows::add(facts, kit_text::str("dev_build/fact_checksum"), b.sha256.substr(0, 16) + "…");
        if (!b.expires.empty()) {
            const int days = std::max(0, dev_builds::days_left(b.expires, dev_build_flow::now()));
            fact_rows::add(facts, kit_text::str("dev_build/fact_expires"), kit_text::str("dev_build/expires_in", days),
                           days < 7 ? "cadran/amber" : "cadran/text");
        }
    }

    const auto& replaces = dev_build_flow::target().replaces;
    std::string note = this->refusal ? this->refusal->text : replaces ? replaces(b) : "";
    if (!this->refusal) {
        if (b.kind != dev_builds::Kind::Release) note += " " + kit_text::str("dev_build/untested");
        // Built, but its tests and checks have not finished: they may still fail.
        if (b.ci == dev_builds::Ci::Running) note += "\n\n" + kit_text::str("dev_build/ci_running_note");
    }
    warning->setText(note);

    if (this->refusal) install->setText(kit_text::str("component/update_app"));
    ui::set_visible(github.getView(), !this->page().empty());
    // No checksum: it cannot be installed (the facts say why), so Install is
    // not offered, and See on GitHub takes the focus. Kept when there is no
    // page either, to hold the focus: it says why then.
    // Nor is updating the app, when that would not make this build usable.
    const bool of_use = this->refusal ? this->refusal->app_first : !b.sha256.empty();
    const bool offered = of_use || this->page().empty();
    if (!offered && aurore::Application::getCurrentFocus() == install.getView()) aurore::Application::giveFocus(github.getView());
    ui::set_visible(install.getView(), offered);

    release_notes::fill_build(notes_header.getView(), notes, b);
}
