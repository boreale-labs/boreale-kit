// screen_name_logic — the name a screen goes by in Developer › Frame
// statistics, from the class of the activity on top ("boreale::LogActivity"
// -> "activity/log"), without any UI, so the host tests can run it
// (tests/screen_name_logic). A tab keeps the name of its xml (tab/…).
#pragma once

#include <string>

namespace screen_name_logic {

// The demangled class name of an activity: namespaces and the "Activity"
// suffix dropped, the rest in snake case, behind "activity/".
std::string activity_screen(const std::string& type_name);

}   // namespace screen_name_logic
