// The screens of the suite: nothing drawn, the buttons kept for the test.
#pragma once
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace ui
{
enum class Toast { Info, Done };
enum class Check { Ok, Warn };

struct Dialog
{
    std::vector<std::pair<std::string, std::function<void()>>> buttons;
    void addButton(const std::string& label, std::function<void()> act) { buttons.emplace_back(label, std::move(act)); }
    void open() {}
};

Dialog* dialog(const std::string& text);
void    confirm(const std::string& text, const std::string& label, std::function<void()> yes);
inline void on_cancel(Dialog*, std::function<void()>) {}
inline void notify(const std::string&, Toast = Toast::Info) {}
inline void notice(const char*, Check, const std::string&, const std::string&) {}
inline void error(const std::string&, const std::string& = "") {}
inline bool refuse_read_only() { return false; }
inline bool quitting() { return false; }
inline void in_background(const char*, const std::function<void()>& work) { work(); }
inline void pick(const std::string&, const std::vector<std::string>&, int, const std::function<void(int)>&, bool,
                 const std::vector<std::string>&) {}
}   // namespace ui
