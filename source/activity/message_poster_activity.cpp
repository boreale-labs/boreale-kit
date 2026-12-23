// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "activity/message_poster_activity.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

#include <aurore/cadran/ui/cadran_kit.hpp>
#include <aurore/cadran/view/scroll_view.hpp>

#include "kit_text.hpp"
#include "ui/ui.hpp"
#include "util/klog.hpp"
#include "view/server_card.hpp"

using namespace aurore::literals;

namespace
{
constexpr float WIDTH = 1280;
constexpr float IMAGE = 560;
constexpr float START = 46, SIDE = 54;   // beside the image
constexpr float ALONE = 200;             // both sides, without one
constexpr float TOP = 34, GAP = 26;
constexpr float FROM = 22, TITLE = 42;
constexpr float LEAST = 100;   // the words keep that much, or all scrolls
constexpr float RING = 6;       // around a button, at the edge of what scrolls
constexpr int   LOOK_MS = 500;

// Tells when it was laid out: how tall the words may be depends on the rest.
class Column : public aurore::Box
{
  public:
    explicit Column(std::function<void()> fn) : aurore::Box(aurore::Axis::COLUMN), laid(std::move(fn)) {}
    void onLayout() override
    {
        aurore::Box::onLayout();
        laid();
    }

  private:
    std::function<void()> laid;
};
}   // namespace

MessagePosterActivity::MessagePosterActivity(Service s) : service(std::move(s)), pictured(message_view::has_picture(service.host, service.message))
{
    server_space::sanitize(&service.server);
}

MessagePosterActivity::~MessagePosterActivity()
{
    timer.stop();
    if (service.closed) aurore::sync(service.closed);
}

void MessagePosterActivity::onContentAvailable()
{
    klog::info("messages", "a message on the whole screen: image {}, {} button(s)", this->pictured, service.message.parts.buttons.size());
    const auto close = [](aurore::View*) {
        aurore::Application::popActivity();
        return true;
    };
    this->registerAction(kit_text::str("messages/close"), aurore::BUTTON_B, close);
    if (service.host.settings)
        this->registerAction(kit_text::str("messages/reduce"), aurore::BUTTON_Y, [this](aurore::View*) {
            service.host.settings();
            return true;
        });
    this->build();
    timer.setCallback([this]() { this->look(); });
    timer.start(LOOK_MS);
}

void MessagePosterActivity::build()
{
    const server_space::Message& m = service.message;
    ui::batch_layout(root, [this, &m]() {
        root->clearViews(true);
        if (this->pictured)
            root->addView(message_view::picture(service.host, *m.parts.image, IMAGE, 0, 0, ui::guarded(this->alive, [this]() {
                this->pictured = false;   // as if it had none
                this->cramped = false;
                this->build();
            })));

        const float start = this->pictured ? START : ALONE;
        const float side = this->pictured ? SIDE : ALONE;
        const float width = WIDTH - (this->pictured ? IMAGE : 0) - start - side;
        const message_view::Style style = message_view::poster_style(this->cramped ? width - 2 * RING : width);

        this->column = new Column([this]() { aurore::sync(ui::guarded(this->alive, [this]() { this->fit(); })); });
        column->setId("cadran_list");   // laid out here: not a list in cards, with their margins
        column->setAlignItems(aurore::AlignItems::STRETCH);
        column->setJustifyContent(aurore::JustifyContent::CENTER);
        column->setWidth(0);
        column->setGrow(1);
        column->setPadding(TOP, side, TOP, start);

        auto* from = new aurore::Box(aurore::Axis::ROW);
        from->setAlignItems(aurore::AlignItems::CENTER);
        from->addView(server_card::logo(service.server.logo, service.server.name, 32));
        aurore::Label* who = server_card::add_label(from, m.author.empty() ? service.server.name : service.server.name + " · " + m.author, FROM, "cadran/text2");
        who->setMarginLeft(10);
        who->setSingleLine(true);
        who->setShrink(1);
        column->addView(from);

        // Too little room left for the words: all of it scrolls, buttons too.
        aurore::Box* rest = column;
        if (this->cramped) {
            rest = new aurore::Box(aurore::Axis::COLUMN);
            rest->setAlignItems(aurore::AlignItems::STRETCH);
            rest->setPadding(0, RING, RING, RING);
        }

        std::vector<rich_message::Block> blocks = rich_message::blocks_of(m.parts, m.body);
        const std::string title = rich_message::title_of(blocks);
        aurore::Label*    l = nullptr;
        if (!title.empty()) {
            l = cadran::kit::display(title, TITLE);
            l->setLineHeight(1.15f);
            if (!this->cramped) {
                l->setMarginTop(GAP);
                column->addView(l);
            }
            blocks.erase(blocks.begin());
        }

        this->frame = nullptr;
        this->words = nullptr;
        if (!blocks.empty()) {
            this->words = message_view::words(blocks, style);
            words->setHideHighlight(true);
            if (this->cramped) {
                if (l) {   // read from the title on
                    if (!words->getChildren().empty()) words->getChildren().front()->setMarginTop(GAP);
                    words->addView(l, 0);
                }
                rest->addView(words);
            }
        }
        if (words) {
            this->frame = new ScrollView();
            frame->setMarginTop(GAP);
            frame->setHeight(100);   // fit()
            frame->setContentView(this->cramped ? rest : words);
            column->addView(frame);
        }

        if (aurore::Box* why = message_view::why_me(service.host, m, this->alive)) {
            why->setMarginTop(GAP);
            rest->addView(why);
        }
        this->pads = message_view::buttons(service.host, service.server.name, m, style, this->alive, [this](const std::string& choice) {
            for (rich_message::Button& b : service.message.parts.buttons)
                if (b.kind == rich_message::Button::Kind::ANSWER) b.chosen = choice;
            if (service.answered) service.answered(choice);
            this->build();
        });
        if (pads) {
            pads->setMarginTop(GAP);
            rest->addView(pads);
        } else {   // nothing to choose: A closes it too
            column->setFocusable(true);
            column->setHideHighlight(true);
            column->registerAction("hints/ok"_i18n, aurore::BUTTON_A, [](aurore::View*) {
                aurore::Application::popActivity();
                return true;
            });
        }
        // Only the words give way: fit() counts on the whole height of the rest.
        for (aurore::View* v : column->getChildren()) v->setShrink(0);
        root->addView(column);
        if (pads) aurore::sync(ui::guarded(this->alive, [this]() {
            if (pads && ui::has_focus(this) && pads->getDefaultFocus() && !(words && words->isFocusable())) aurore::Application::giveFocus(pads->getDefaultFocus());
        }));
        else aurore::Application::giveFocus(column);
    });
}

// The words take what the title and the buttons leave, and scroll past that.
void MessagePosterActivity::fit()
{
    if (!this->frame || !this->words) return;
    float room = column->getHeight() - 2 * TOP;
    if (room <= 0) return;
    for (aurore::View* v : column->getChildren()) room -= v == frame ? GAP : v->getHeight() + (v == column->getChildren().front() ? 0 : GAP);
    aurore::View* held = this->cramped ? words->getParent() : words;
    const float   needed = std::ceil(held->getHeight());
    if (!this->cramped && needed > 0 && room < std::min(needed, LEAST)) {
        klog::debug("messages", "{} px left for the words: the whole message scrolls", (int)room);
        this->cramped = true;
        aurore::sync(ui::guarded(this->alive, [this]() { this->build(); }));
        return;
    }
    const float height = std::max(60.0f, std::min(needed, room));
    if (needed > 0 && std::fabs(frame->getHeight() - height) >= 1) {
        klog::verbose("messages", "words {} px, room {} px", (int)needed, (int)room);
        frame->setHeight(height);
    }
    const bool scrolls = needed > height + 1;
    // Nothing to scroll: the frame would take the focus going up from the
    // buttons, and show nothing of it.
    if (frame->isFocusable() != scrolls) frame->setFocusable(scrolls);
    if (words->isFocusable() == scrolls) return;
    words->setFocusable(scrolls);
    // Read from its start: the words first, then the buttons.
    if (scrolls && ui::has_focus(this)) aurore::Application::giveFocus(words);
}

void MessagePosterActivity::look()
{
    if (this->said || !ui::has_focus(this)) return;
    const bool end = !frame || !words || words->getY() + words->getHeight() <= frame->getY() + frame->getHeight() + 2;
    this->whole_for = end ? this->whole_for + 1 : 0;
    if (this->whole_for < 2) return;
    this->said = true;
    timer.stop();
    klog::debug("messages", "a message was shown whole");
    if (service.host.seen) service.host.seen(service.message.id);
}
