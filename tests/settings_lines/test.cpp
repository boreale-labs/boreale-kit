// Host tests for source/util/settings_lines.cpp: which lines of a short
// screen apply, what a menu says of the screen (its switches counted, its
// parts joined), and what A does on each kind of line.
#include "check.h"

#include <string>

#include "util/settings_lines.hpp"

using namespace settings_lines;

int main()
{
    // A switch says what is saved, not what was asked: a change refused reads as before.
    bool saved = false, refuse = false;
    const Line sw = toggle("sw", "bolt", "Switch", [&]() { return saved; }, [&](bool on) { if (!refuse) saved = on; });
    CHECK(sw.kind == Kind::SWITCH && sw.id == "sw" && sw.icon == "bolt" && sw.title == "Switch");
    sw.set(true);
    CHECK(sw.on());
    refuse = true;
    sw.set(false);
    CHECK(sw.on());

    // A value: its picker is handed what to call once something changed.
    int told = 0;
    const Line val = value("val", "eye", "Value", []() { return std::string("Large"); }, [](std::function<void()> after) { after(); });
    val.act([&]() { told++; });
    CHECK(val.kind == Kind::VALUE && val.value() == "Large" && told == 1);

    // A line that opens a screen changes nothing by itself.
    int opened = 0;
    const Line door = opens("door", "list", "Door", {}, [&]() { opened++; });
    door.act([&]() { told++; });
    CHECK(door.kind == Kind::OPENS && !door.value && opened == 1 && told == 1);
    opens("none", "", "", {}, {}).act({});   // nothing to open: nothing happens

    // What does not apply is neither shown nor counted, and is back as it was.
    bool sidebar = true;
    Line tab = toggle("tab", "", "Tab", []() { return true; }, {});
    tab.applies = [&]() { return sidebar; };
    const Lines lines = join({ sw, val }, { door, tab });
    CHECK(lines.size() == 4 && lines[0].id == "sw" && lines[3].id == "tab");
    CHECK(shown(lines) == 4 && switches(lines).on == 2 && switches(lines).total == 2);
    sidebar = false;
    CHECK(!applies(lines[3]) && shown(lines) == 3 && switches(lines).on == 1 && switches(lines).total == 1);
    sidebar = true;
    CHECK(shown(lines) == 4);
    saved = false;
    CHECK(switches(lines).on == 1 && switches(lines).total == 2);
    CHECK(shown({}) == 0 && switches({}).total == 0);
    CHECK(switches({ toggle("x", "", "", {}, {}) }).on == 0);   // no reading: off

    // A menu's line: what there is to say, nothing for what is empty.
    CHECK(summary({ "Horizon", "Dark" }) == "Horizon · Dark");
    CHECK(summary({ "", "Dark", "" }) == "Dark");
    CHECK(summary({}).empty() && summary({ "" }).empty());

    return CHECK_DONE("settings_lines: ok");
}
