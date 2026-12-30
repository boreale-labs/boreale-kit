// The bell of the suite: what was told, to be pressed by the test.
#pragma once
#include <functional>
#include <string>

namespace notices
{
enum class Level { Info };
void set(const std::string& id, Level level, const std::string& title, const std::string& text, const std::string& label,
         std::function<void()> act, const std::string& print);
void resolved(const std::string& id);
}   // namespace notices
