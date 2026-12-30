// settings_rows — the cells of a screen's settings_lines (util/settings_lines):
// built once in a column, then read again by refresh() (their values, and
// which of them apply). The column's screen dresses them with
// cadran::List::apply(icons()), beside lines of its own if it has any.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <aurore.hpp>
#include <aurore/cadran/ui/guarded.hpp>
#include <functional>
#include <utility>
#include <vector>

#include "util/settings_lines.hpp"

namespace settings_rows
{

class Rows
{
  public:
    // One cell a line, added to `column`; the screen may then move them (a
    // card, another box). Held by the screen that holds the cells: what a
    // picker answers once it is gone is dropped.
    Rows(aurore::Box* column, settings_lines::Lines lines);
    Rows(const Rows&) = delete;
    Rows& operator=(const Rows&) = delete;

    // cell id -> icon, for cadran::List::apply(). Valid as long as this.
    std::vector<std::pair<const char*, const char*>> icons() const;
    // Every line read again: its value, and shown only while it applies. The
    // focus on a line that goes moves to the first one left.
    void refresh();
    // The first line that applies; nullptr when none does.
    aurore::DetailCell* first_shown() const;
    // The cell of a line; nullptr when it is not one of these.
    aurore::DetailCell* cell(const std::string& id) const;
    // After a picker changed something, once the lines are read again (a
    // switch only reads them again).
    void set_on_change(std::function<void()> then) { this->on_change = std::move(then); }

  private:
    struct Row
    {
        settings_lines::Line line;
        aurore::DetailCell*  cell;
    };
    aurore::DetailCell* make(size_t index);

    std::vector<Row>      rows;
    std::function<void()> on_change;
    ui::Alive             alive = ui::make_alive();
};

}   // namespace settings_rows
