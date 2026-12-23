// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "action/message_flow.hpp"

#include <algorithm>
#include <memory>
#include <optional>
#include <utility>

#include <aurore/cadran/ui/guarded.hpp>

#include "activity/message_poster_activity.hpp"
#include "core/local_time.h"
#include "kit_text.hpp"
#include "ui/haptics.hpp"
#include "ui/ui.hpp"
#include "util/date.hpp"
#include "util/klog.hpp"
#include "view/message_banner.hpp"
#include "view/server_card.hpp"

namespace message_flow
{

namespace
{
namespace ms = message_settings;
using server_space::Message;

constexpr long    IMAGE_WAIT_MS = 4000;   // then the poster is shown without it
constexpr int64_t BRIEF_EVERY = 60;       // seconds between two toasts
constexpr int     EXPIRY_MS = 30000;

struct Shown
{
    message_banner::Banner banner;
    int64_t                expires = 0;
};
class Slot;

std::optional<ms::Settings> s_settings;
bool                        s_newer = false;
std::optional<Shown>        s_banner;
Slot*                       s_slot = nullptr;
int64_t                     s_last_brief = 0;
bool                        s_poster = false;    // on the screen, or its image on its way
size_t                      s_again = 0;         // the show() that waits (a delay's id, 0: none)

int64_t posix()
{
    u64 now = 0;
    time_local_now(&now, nullptr);
    return (int64_t)now;
}

ms::Now now_of(bool opening, bool playing)
{
    ms::Now         n;
    const LocalTime t = ui::local_now();
    n.time = posix();
    n.minute = t.hour * 60 + t.minute;
    date::day_number(ui::today_date(), &n.day);
    n.opening = opening;
    n.playing = playing;
    return n;
}

ms::Waiting waiting_of(const Source& s, const Message& m)
{
    return { s.host.server, m.id, m.parts.level, m.mine ? rich_message::Display::LIST : m.parts.display, m.when, m.parts.expires, m.unread };
}

// The main screen's: empty until there is a banner.
class Slot : public aurore::Box
{
  public:
    Slot() : aurore::Box(aurore::Axis::COLUMN)
    {
        this->setAlignItems(aurore::AlignItems::STRETCH);
        this->fill();
        timer.setCallback([]() {
            if (!s_banner || s_banner->expires == 0 || s_banner->expires > posix()) return;
            klog::debug("messages", "the banner is over");
            s_banner.reset();
            if (s_slot) s_slot->fill();
        });
        timer.start(EXPIRY_MS);
        s_slot = this;
    }
    ~Slot() override
    {
        timer.stop();
        if (s_slot == this) s_slot = nullptr;
    }
    void fill()
    {
        // The focus goes to the rest of the screen when its button goes.
        bool within = false;
        for (aurore::View* v = aurore::Application::getCurrentFocus(); v; v = v->getParent()) within = within || v == this;
        this->clearViews(true);
        if (s_banner) this->addView(message_banner::make(s_banner->banner, alive));
        this->setVisibility(s_banner ? aurore::Visibility::VISIBLE : aurore::Visibility::GONE);
        if (!within) return;
        aurore::View* to = this->getDefaultFocus();
        for (aurore::View* v = this->getParent(); v && !to; v = v->getParent()) to = v->getDefaultFocus();
        if (to) aurore::Application::giveFocus(to);
    }

  private:
    ui::Alive              alive = ui::make_alive();
    aurore::RepeatingTimer timer;
};

void put_banner(std::optional<Shown> what)
{
    if (!what && !s_banner) return;
    s_banner = std::move(what);
    if (s_slot) s_slot->fill();
    else if (s_banner) klog::debug("messages", "a banner waits for the main screen");
}

void told(const std::vector<std::pair<std::string, std::string>>& messages)
{
    change([messages](ms::Settings& s) {
        for (const auto& [server, id] : messages) ms::tell(s, server, id);
    });
}

void sound(const Source& s)
{
    if (!settings().of(s.host.server).sound) return;
    aurore::Application::getAudioPlayer()->play(aurore::SOUND_CLICK);
    ui::haptic(haptics::Event::DONE);
}

void banner(const Source& s, const Message& m)
{
    klog::info("messages", "a banner for a message");
    message_banner::Banner b = message_banner::of(s.server, s.host, m);
    const std::pair<std::string, std::string> id{ s.host.server, m.id };
    b.see = [open = s.open, id]() {
        told({ id });
        put_banner(std::nullopt);
        if (open) open();
    };
    b.close = [id]() {
        told({ id });
        put_banner(std::nullopt);
    };
    put_banner(Shown{ std::move(b), m.parts.expires });
}

void brief(const std::vector<const Source*>& from, const std::vector<const Message*>& messages)
{
    std::string names;
    for (size_t i = 0; i < from.size(); i++)
        if (std::find(from.begin(), from.begin() + (std::ptrdiff_t)i, from[i]) == from.begin() + (std::ptrdiff_t)i)
            names += (names.empty() ? "" : ", ") + from[i]->server.name;
    const std::string text = messages.size() == 1 ? rich_message::first_line(rich_message::blocks_of(messages[0]->parts, messages[0]->body))
                                                  : kit_text::str("messages/new_count", (int)messages.size());
    bool cut = false;
    klog::info("messages", "a toast for {} message(s)", messages.size());
    aurore::Box* logo = server_card::logo(from[0]->server.logo, from[0]->server.name, 32);
    logo->setMarginRight(12);
    aurore::Application::notify(names + "\n" + server_space::preview(text, 2, 120, &cut), logo);
    sound(*from[0]);
}

// Nothing else came over the screen meanwhile.
void open_poster(const Source& s, const Message& m, aurore::Activity* over, std::function<void()> then)
{
    const auto stack = aurore::Application::getActivitiesStack();
    if (stack.empty() || stack.back() != over) {
        klog::info("messages", "a poster is not shown: another screen opened first");
        s_poster = false;
        banner(s, m);
        return then();
    }
    told({ { s.host.server, m.id } });
    klog::info("messages", "a poster for a message");
    sound(s);
    aurore::Application::pushActivity(new MessagePosterActivity({ s.server, s.host, m, [then]() {
        s_poster = false;
        then();
    }, nullptr }));
}

void poster(const Source& s, const Message& m, std::function<void()> then)
{
    const auto stack = aurore::Application::getActivitiesStack();
    if (stack.empty()) return then();
    s_poster = true;
    const auto once = std::make_shared<bool>(false);
    const auto open = [once, s, m, over = stack.back(), then](bool pictured) {
        if (std::exchange(*once, true)) return;
        Message shown = m;
        if (!pictured) shown.parts.image.reset();
        open_poster(s, shown, over, then);
    };
    if (!message_view::has_picture(s.host, m)) return open(false);
    message_view::prepare(s.host, *m.parts.image, open);
    aurore::delay(IMAGE_WAIT_MS, [once, open]() {
        if (!*once) klog::info("messages", "a poster's image is late: shown without it");
        open(false);
    });
}

void summary(const std::vector<Source>& sources, const std::vector<ms::Waiting>& all, const std::vector<std::pair<size_t, size_t>>& at, const ms::Now& now)
{
    std::vector<std::pair<std::string, std::string>> ids;
    std::string names;
    std::vector<size_t> from;
    for (size_t i = 0; i < all.size(); i++) {
        const ms::Server server = settings().of(all[i].server);
        if (all[i].level == rich_message::Level::IMPORTANT && server.important) continue;
        if (ms::was_told(server, all[i].id) || ms::shown_as(all[i], settings(), now) == rich_message::Display::LIST) continue;
        ids.emplace_back(all[i].server, all[i].id);
        if (std::ranges::find(from, at[i].first) != from.end()) continue;
        from.push_back(at[i].first);
        names += (names.empty() ? "" : ", ") + sources[at[i].first].server.name;
    }
    klog::info("messages", "the day's summary: {} message(s) of {} server(s)", ids.size(), from.size());
    change([ids, day = now.day](ms::Settings& s) {
        s.summary_day = day;
        for (const auto& [server, id] : ids) ms::tell(s, server, id);
    });
    message_banner::Banner b;
    b.title = kit_text::str("messages/new_count", (int)ids.size());
    b.line = names;
    b.close = []() { put_banner(std::nullopt); };
    std::vector<std::string>           labels;
    std::vector<std::function<void()>> opens;
    for (size_t i : from) {
        labels.push_back(sources[i].server.name);
        opens.push_back(sources[i].open);
    }
    b.see = [labels, opens]() {
        if (opens.size() > 1)
            return ui::pick(kit_text::str("messages/title"), labels, 0, [opens](int i) {
                if (opens[(size_t)i]) opens[(size_t)i]();
            }, false);
        put_banner(std::nullopt);
        if (opens[0]) opens[0]();
    };
    put_banner(Shown{ std::move(b), 0 });
}
}   // namespace

const ms::Settings& settings()
{
    if (!s_settings) s_settings = ms::read(ms::file(), &s_newer);
    return *s_settings;
}

bool change(std::function<void(ms::Settings&)> how)
{
    settings();
    if (s_newer) return false;
    how(*s_settings);
    ui::write_later("Message settings", [how = std::move(how)]() {
        std::string why;
        if (!ms::update(ms::file(), how, &why)) klog::error("messages", "settings not kept: {}", why);
    });
    return true;
}

aurore::Box* slot() { return new Slot(); }

int counted(const Source& s)
{
    const ms::Now now = now_of(false, false);
    return (int)std::ranges::count_if(s.messages, [&](const Message& m) { return !m.mine && ms::counted(waiting_of(s, m), settings(), now); });
}

void show(std::vector<Source> given, bool opening, bool playing)
{
    if (s_again) aurore::cancelDelay(std::exchange(s_again, 0));   // planned again below
    const auto sources = std::make_shared<const std::vector<Source>>(std::move(given));
    std::vector<ms::Waiting>               all;
    std::vector<std::pair<size_t, size_t>> at;   // each one's server and place
    for (size_t s = 0; s < sources->size(); s++)
        for (size_t m = 0; m < (*sources)[s].messages.size(); m++) {
            if ((*sources)[s].messages[m].mine) continue;
            all.push_back(waiting_of((*sources)[s], (*sources)[s].messages[m]));
            at.emplace_back(s, m);
        }
    const ms::Now  now = now_of(opening, playing);
    const ms::Plan p = ms::plan(all, settings(), now);
    klog::debug("messages", "{} message(s): poster {}, banner {}, {} brief, {} in the summary", all.size(), p.poster.has_value(),
                p.banner.has_value(), p.brief.size(), p.summary);
    const auto source = [&](size_t i) -> const Source& { return (*sources)[at[i].first]; };
    const auto message = [&](size_t i) -> const Message& { return source(i).messages[at[i].second]; };

    // Before the poster, which closes over it.
    if (p.summary > 0) summary(*sources, all, at, now);
    else if (p.banner) banner(source(*p.banner), message(*p.banner));
    else if (!s_poster && s_banner && s_banner->expires > 0) put_banner(std::nullopt);   // read elsewhere, or withdrawn

    const auto toast = [sources, playing, at, list = p.brief]() {
        if (list.empty()) return;
        const int64_t wait = s_last_brief + BRIEF_EVERY - posix();
        if (wait > 0 && wait <= BRIEF_EVERY) {   // one at a time; a clock put back does not hold them
            if (!s_again) s_again = aurore::delay((long)wait * 1000, [sources, playing]() {
                s_again = 0;
                show(*sources, false, playing);
            });
            return;
        }
        s_last_brief = posix();
        std::vector<const Source*>  from;
        std::vector<const Message*> what;
        std::vector<std::pair<std::string, std::string>> ids;
        for (size_t i : list) {
            const Source& s = (*sources)[at[i].first];
            from.push_back(&s);
            what.push_back(&s.messages[at[i].second]);
            ids.emplace_back(s.host.server, what.back()->id);
        }
        told(ids);
        brief(from, what);
    };
    if (p.poster && !s_poster) poster(source(*p.poster), message(*p.poster), toast);
    else toast();
}

}   // namespace message_flow
