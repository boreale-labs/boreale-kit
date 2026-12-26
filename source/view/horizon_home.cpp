// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#if __has_include(<aurore/cadran/ui/horizon.hpp>)   // an app on an older Aurore, without this look, compiles this file to nothing

#include "view/horizon_home.hpp"

#include <algorithm>
#include <utility>

#include <aurore/views/bottom_bar.hpp>

#include "action/notices.hpp"
#include "ui/ui.hpp"
#include "util/klog.hpp"
#include "view/horizon_parts.hpp"
#include "view/notice_bell.hpp"

namespace horizon = cadran::horizon;
namespace scene   = horizon_scene;

namespace horizon_home
{

namespace
{
constexpr int   REFRESH_MS = 30000;
}   // namespace

HorizonHome::HorizonHome(Setup what) : aurore::Box(aurore::Axis::COLUMN), setup(std::move(what))
{
    this->setAlignItems(aurore::AlignItems::STRETCH);
    this->setGrow(1);
    this->landscape = new scene::Scene();
    this->addView(this->landscape);
    this->onThemeChanged();

    const auto first = std::ranges::find(this->setup.places, this->setup.first, &Place::id);
    this->addView(this->make_bar(first == this->setup.places.end() ? 0 : static_cast<int>(first - this->setup.places.begin())));
    this->canvas = new scene::Canvas(aurore::dp(scene::BAR));
    this->addView(this->canvas);
    this->addView(new aurore::BottomBar());
    this->fill();

    this->bell = notices::listen([this]() { this->refresh(); });
    this->timer.setPeriod(REFRESH_MS);
    this->timer.setCallback([this]() {
        if (ui::on_top(this->getParentActivity())) this->refresh();
    });
    this->timer.start();
    klog::info("home", "horizon: {} places, '{}' first", this->setup.places.size(), this->place_shown());
}

HorizonHome::~HorizonHome()
{
    klog::debug("home", "horizon: closed, {} KB of pictures freed", this->landscape->bytes() / 1024);
    this->timer.stop();
    notices::unlisten(this->bell);
}

void HorizonHome::onThemeChanged()
{
    aurore::Box::onThemeChanged();
    this->setThemeColor("backgroundColor", scene::behind_landscape());
}

aurore::View* HorizonHome::make_bar(int selected)
{
    std::vector<std::string> names;
    for (const Place& place : this->setup.places) names.push_back(place.name);
    this->tabs = horizon::places(names, selected);
    this->tabs->wraps = true;   // R on the last place is the first again (ui/keys)
    this->tabs->bind(this);
    this->tabs->on_change = [this](int) {
        klog::info("home", "place '{}'", this->place_shown());
        this->fill();
        aurore::Application::giveFocus(this->canvas);
    };

    this->bar = horizon::top_bar(scene::brand(), this->tabs, new NoticeBell());
    this->bar->setMargins(0, aurore::dp(scene::SIDES), 0, aurore::dp(scene::SIDES));
    return this->bar;
}

void HorizonHome::fill()
{
    this->canvas->clearViews();
    if (this->setup.places.empty()) return;
    const Place& place  = this->setup.places[static_cast<size_t>(this->tabs->selected())];
    const int    before = this->landscape->changes();
    if (place.make) place.make(*this->canvas, *this->landscape);
    if (this->landscape->changes() == before) this->landscape->show_landscape();
    this->dress_bar();
}

void HorizonHome::dress_bar()
{
    // The place's name just took its own colours: said again even when nothing else changed
    horizon_parts::wear_night(this->bar, this->landscape->night());
}

bool HorizonHome::show_place(const std::string& which)
{
    const auto found = std::ranges::find(this->setup.places, which, &Place::id);
    if (found == this->setup.places.end()) {
        klog::debug("home", "no place '{}' to show", which);
        return false;
    }
    const int at = static_cast<int>(found - this->setup.places.begin());
    if (at == this->tabs->selected()) aurore::Application::giveFocus(this->canvas);
    else this->tabs->select(at);
    return true;
}

const std::string& HorizonHome::place_shown() const
{
    static const std::string none;
    return this->setup.places.empty() ? none : this->setup.places[static_cast<size_t>(this->tabs->selected())].id;
}

void HorizonHome::refresh()
{
    if (this->setup.places.empty()) return;
    const Place& place = this->setup.places[static_cast<size_t>(this->tabs->selected())];
    klog::verbose("home", "place '{}' reads what it says again", place.id);
    if (place.refresh) place.refresh();
}

}   // namespace horizon_home

#endif   // Aurore's horizon
