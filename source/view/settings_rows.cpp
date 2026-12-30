// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "view/settings_rows.hpp"

#include <aurore/cadran/ui/cadran_list.hpp>
#include <aurore/cadran/ui/ui.hpp>

#include "util/klog.hpp"
#include "view/setting_help.hpp"

using settings_lines::Kind;

namespace settings_rows
{

Rows::Rows(aurore::Box* column, settings_lines::Lines lines)
{
    this->rows.reserve(lines.size());
    for (settings_lines::Line& line : lines) this->rows.push_back({ std::move(line), nullptr });
    for (size_t i = 0; i < this->rows.size(); i++) {
        this->rows[i].cell = this->make(i);
        column->addView(this->rows[i].cell);
        const settings_lines::Line& line = this->rows[i].line;
        if (!line.help.empty()) setting_help::attach(this->rows[i].cell, line.help, line.help_title, line.help_arg);
    }
    this->refresh();
}

aurore::DetailCell* Rows::make(size_t index)
{
    const settings_lines::Line& line = this->rows[index].line;
    if (line.kind == Kind::TOGGLE) {
        auto* cell = new aurore::BooleanCell();
        cell->setId(line.id);
        cell->init(line.title, line.on && line.on(), [this, index](bool now) {
            const settings_lines::Line& l = this->rows[index].line;
            klog::info("prefs", "{}: {}", l.id, now);
            if (l.set) l.set(now);
            this->refresh();   // back as it was when the change was refused; the lines that depend on it
        });
        return cell;
    }
    auto* cell = new aurore::DetailCell();
    cell->setId(line.id);
    cell->setText(line.title);
    cell->setOpens(line.kind == Kind::OPENS);
    cell->registerClickAction([this, index](aurore::View*) {
        const settings_lines::Line& l = this->rows[index].line;
        klog::debug("prefs", "A: {}", l.id);
        if (l.act) l.act(ui::guarded(this->alive, [this]() {
            this->refresh();
            if (this->on_change) this->on_change();
        }));
        return true;
    });
    return cell;
}

std::vector<std::pair<const char*, const char*>> Rows::icons() const
{
    std::vector<std::pair<const char*, const char*>> out;
    for (const Row& r : this->rows) out.emplace_back(r.line.id.c_str(), r.line.icon.c_str());
    return out;
}

aurore::DetailCell* Rows::cell(const std::string& id) const
{
    for (const Row& r : this->rows)
        if (r.line.id == id) return r.cell;
    return nullptr;
}

void Rows::refresh()
{
    bool focus_lost = false;
    for (const Row& r : this->rows) {
        const bool shown = settings_lines::applies(r.line);
        const auto wanted = shown ? aurore::Visibility::VISIBLE : aurore::Visibility::GONE;
        if (r.cell->getVisibility() != wanted) {
            klog::debug("prefs", "{} {}", r.line.id, shown ? "applies: shown" : "does not apply: hidden");
            focus_lost |= !shown && aurore::Application::getCurrentFocus() == r.cell;
            r.cell->setVisibility(wanted);
            // Dressed, the line is in a card, gone with its last line.
            if (auto* card = dynamic_cast<cadran::Card*>(r.cell->getParent())) card->follow_rows();
        }
        if (!shown) continue;
        if (r.line.named) r.cell->setText(r.line.named());
        if (r.line.kind == Kind::TOGGLE) {
            auto*      cell = static_cast<aurore::BooleanCell*>(r.cell);
            const bool on   = r.line.on && r.line.on();
            if (cell->isOn() != on) cell->setOn(on, false);
        }
        else if (r.line.value) r.cell->setDetailText(r.line.value());
        // Only on the lines that ask: a screen may colour the others itself.
        if (r.line.todo || r.line.greyed)
            ui::show_writable(r.cell, !(r.line.greyed && r.line.greyed()), "cadran/text", r.line.todo && r.line.todo() ? "cadran/amber" : "cadran/text2");
    }
    if (!focus_lost) return;
    if (aurore::DetailCell* first = this->first_shown()) aurore::Application::giveFocus(first);
}

aurore::DetailCell* Rows::first_shown() const
{
    for (const Row& r : this->rows)
        if (r.cell->getVisibility() == aurore::Visibility::VISIBLE) return r.cell;
    return nullptr;
}

}   // namespace settings_rows
