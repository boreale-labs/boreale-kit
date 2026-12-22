// ComponentActivity — one component's page: tags (its state, whether it runs),
// its name and the version in question, a card of facts (installed, to be had,
// whether it fits the app, the one kept from before…), what the main button does
// in a sentence, that button (Install, Update, Restart the console, Update the
// app or Check now) and See on GitHub, then what else can be done: go back to the
// version kept, back to the releases, choose another version (developer mode),
// start or stop, remove, start with the console, which console it is for; then
// its releases and whether this app can use each, and last what is new in the
// version offered. What is said and offered is
// action/component_logic's.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <aurore.hpp>
#include <string>

#include "action/component_flow.hpp"

class ComponentActivity : public aurore::Activity
{
  public:
    CONTENT_FROM_XML_RES("activity/component.xml");

    explicit ComponentActivity(const std::string& component_id) : id(component_id) {}
    ~ComponentActivity() override;
    void onContentAvailable() override;
    void onResume() override;

  private:
    void fill();
    void fill_tags(const component_flow::Entry& e, const component_logic::Facts& f, const component_logic::View& v);
    void fill_facts(const component_flow::Entry& e, const component_logic::Facts& f, const component_logic::View& v);
    void fill_releases(const component_logic::Facts& f);
    void fill_rows(const component_flow::Entry& e, const component_logic::Facts& f, const component_logic::View& v);
    std::string hint_text(const component_flow::Entry& e, const component_logic::Facts& f, const component_logic::View& v) const;
    void act();   // the main button
    void show_page();

    const std::string     id;
    int                   listening = 0;   // component_flow::changes()
    component_logic::Main main_action = component_logic::Main::Check;

    AURORE_BIND(aurore::Box,    tags,         "cp_tags");
    AURORE_BIND(aurore::Label,  headline,     "cp_headline");
    AURORE_BIND(aurore::Box,    card,         "cp_facts");
    AURORE_BIND(aurore::Label,  hint,         "cp_hint");
    AURORE_BIND(aurore::Button, main_button,  "cp_main");
    AURORE_BIND(aurore::Button, github,       "cp_github");
    AURORE_BIND(aurore::Box,    rows,         "cp_rows");
    AURORE_BIND(aurore::Header, releases_header, "cp_releases_header");
    AURORE_BIND(aurore::Box,    releases,     "cp_releases_card");
    AURORE_BIND(aurore::Header, notes_header, "cp_notes_header");
    AURORE_BIND(aurore::Box,    notes,        "cp_notes");
};
