// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#if __has_include(<lantern/client.hpp>)   // an app without the SDK compiles this file to nothing

#include "activity/servers_activity.hpp"

#include <utility>
#include <vector>

#include <aurore/cadran/ui/cadran_kit.hpp>
#include <aurore/cadran/ui/cadran_list.hpp>

#include "action/companion_flow.hpp"
#include "action/servers_flow.hpp"
#include "kit_text.hpp"
#include "lantern_kit/servers.hpp"
#include "ui/ui.hpp"
#include "util/klog.hpp"
#include "view/server_card.hpp"

using lantern_kit::Server;
using server_list::Seen;
using server_list::State;

namespace
{
std::string card_id(const Server& s) { return "sl_" + s.id; }

bool in_use(const Server& s)
{
    const auto& app = servers_flow::app();
    return app.in_use && app.in_use() == s.id;
}

// "Signed in as Sam · shelf.example.org"
std::string who(const Server& s, const Seen& seen)
{
    const std::string where = server_list::addresses(s.lan_url, s.wan_url);
    if (seen.account.empty()) return where;
    return kit_text::str("servers/as", seen.account) + " · " + where;
}

// What is under it: what is shared, then what the app says.
std::string under(const Server& s, const Seen& seen)
{
    std::vector<std::string> parts;
    if (seen.sharing_read && seen.offers_sharing)
        parts.push_back(seen.shared > 0 ? kit_text::str("servers/shared", seen.shared) : kit_text::str("servers/shared_none"));
    const auto& app = servers_flow::app();
    if (app.note)
        if (const std::string note = app.note(s); !note.empty()) parts.push_back(note);
    return settings_lines::summary(parts);
}

aurore::Box* server_row(const Server& s, const std::shared_ptr<bool>& alive)
{
    const Seen  seen = servers_flow::seen(s);
    const State state = servers_flow::state(s);
    const char* ink = server_list::color_key(state);
    const bool  amber = std::string(ink) == "cadran/amber";

    aurore::Box* row = cadran::kit::card(true, false);
    row->setId(card_id(s));
    row->setAxis(aurore::Axis::ROW);
    row->setAlignItems(aurore::AlignItems::CENTER);
    row->setPadding(14, 18, 14, 18);
    row->setMarginBottom(12);
    row->addView(server_card::badge(cadran::kit::icon(server_list::icon(state), 26, ink), 52, 14, amber ? "cadran/amber_surf" : "cadran/teal_soft"));

    auto* words = new aurore::Box(aurore::Axis::COLUMN);
    words->setAlignItems(aurore::AlignItems::STRETCH);
    words->setWidth(0);
    words->setGrow(1);
    words->setMarginLeft(16);
    words->setMarginRight(16);
    server_card::add_label(words, server_list::name_of(s.name, s.lan_url, s.wan_url), cadran::kit::TEXT_LEAD, "cadran/text")->setSingleLine(true);
    server_card::add_label(words, who(s, seen), cadran::kit::TEXT_META, "cadran/text2", 3)->setSingleLine(true);
    if (const std::string more = under(s, seen); !more.empty())
        server_card::add_label(words, more, cadran::kit::TEXT_META, "cadran/text3", 3)->setSingleLine(true);
    row->addView(words);

    auto* marks = new aurore::Box(aurore::Axis::COLUMN);
    marks->setShrink(0);
    marks->setAlignItems(aurore::AlignItems::FLEX_END);
    aurore::Box* pill = cadran::kit::pill(kit_text::str(server_list::text_key(state)), ink);
    pill->setMarginBottom(0);
    marks->addView(pill);
    if (!lantern_kit::plain_url(s).empty()) {
        aurore::Box* open = server_card::clear_pill();
        open->setMarginTop(6);
        marks->addView(open);
    }
    if (in_use(s)) {
        aurore::Box* used = cadran::kit::pill(kit_text::str("servers/in_use"), "cadran/teal");
        used->setMarginTop(6);
        used->setMarginBottom(0);
        marks->addView(used);
    }
    row->addView(marks);

    row->registerClickAction([id = s.id, alive = std::weak_ptr<bool>(alive)](aurore::View*) {
        aurore::sync(ui::guarded(alive, [id]() { servers_flow::open_server(id); }));
        return true;
    });
    row->addGestureRecognizer(new aurore::TapGestureRecognizer(row));
    return row;
}
}   // namespace

ServersActivity::~ServersActivity()
{
    this->timer.stop();
    if (this->listener) servers_flow::unlisten(this->listener);
}

void ServersActivity::onContentAvailable()
{
    klog::info("servers", "list opened: {} server(s)", lantern_kit::load_servers().size());
    // What changed while it is up: an answer, a sign-in, an added or removed server.
    this->listener = servers_flow::listen(ui::guarded(this->alive, [this]() { this->refresh(); }));
    this->timer.setCallback([this]() {
        servers_flow::look();
        this->refresh();
    });
    this->timer.start(3000);
    servers_flow::look();
    this->refresh();
}

void ServersActivity::onResume()
{
    aurore::Activity::onResume();
    servers_flow::look();
    this->refresh();
    ui::keep_focus(this);   // after a dialog whose opener went (ui.hpp)
}

std::string ServersActivity::say() const
{
    std::string all;
    for (const Server& s : lantern_kit::load_servers()) {
        const Seen seen = servers_flow::seen(s);
        all += card_id(s) + "|" + server_list::name_of(s.name, s.lan_url, s.wan_url) + "|" + server_list::name(servers_flow::state(s)) + "|" + who(s, seen)
               + "|" + under(s, seen) + "|" + (in_use(s) ? "used" : "") + "|" + lantern_kit::plain_url(s) + "\n";
    }
    const settings_lines::Line named = companion_flow::line();
    return all + (settings_lines::applies(named) ? "named" : "");
}

void ServersActivity::refresh()
{
    const std::string now = this->say();
    if (now == this->shown && !this->root->getChildren().empty()) {
        if (this->others) this->others->refresh();
        return;
    }
    this->shown = now;
    this->fill();
}

void ServersActivity::fill()
{
    // The focus stays on the line it was on, by its id.
    aurore::View*     focused = aurore::Application::getCurrentFocus();
    const std::string had = focused && ui::on_top(this) ? focused->describe() : "";
    std::string       keep;
    for (aurore::View* v = focused; v; v = v->getParent())
        if (v == this->root.getView()) keep = focused->getId();
    this->others.reset();
    aurore::Application::giveFocus(nullptr);
    this->root->clearViews();

    const std::vector<Server> all = lantern_kit::load_servers();
    if (all.empty())
        this->root->addView(server_card::outcome({ "server", "cadran/teal", "cadran/teal_soft", kit_text::str("servers/empty_title"), kit_text::str("servers/empty_text"), "" }, 200));
    for (const Server& s : all) this->root->addView(server_row(s, this->alive));

    aurore::Label* kicker = new aurore::Label();
    cadran::kit::set_kicker(kicker, kit_text::str("servers/add"));
    kicker->setMarginTop(all.empty() ? 18 : 6);
    kicker->setMarginBottom(8);
    this->root->addView(kicker);
    aurore::Box* found = server_card::action({ "search", kit_text::str("servers/find"), kit_text::str("servers/find_text"),
                                               []() { servers_flow::add_found(); } }, this->alive);
    found->setId("sl_find");
    this->root->addView(found);
    aurore::Box* typed = server_card::action({ "pencil", kit_text::str("servers/type"), "", []() { servers_flow::add_typed(); } }, this->alive);
    typed->setId("sl_type");
    this->root->addView(typed);

    const settings_lines::Line named = companion_flow::line();
    if (settings_lines::applies(named)) {
        this->others = std::make_unique<settings_rows::Rows>(this->root.getView(), settings_lines::Lines{ named });
        cadran::List(this->root, this->root).apply(this->others->icons());
    }

    if (!ui::on_top(this)) return;
    aurore::View* next = keep.empty() ? nullptr : this->root->getView(keep);
    if (!next) next = this->root->getDefaultFocus();
    if (next) aurore::Application::giveFocus(next);
    klog::verbose("servers", "list drawn again (focus was on {})", had);
}

#endif   // the Lantern SDK
