// What action/companion_flow takes from Aurore, run at once by the suite.
#pragma once
#include <functional>

namespace aurore
{
inline void sync(const std::function<void()>& fn) { fn(); }
}   // namespace aurore
