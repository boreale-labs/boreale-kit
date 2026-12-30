// The texts of the suite are their keys.
#pragma once
#include <string>

namespace kit_text
{
template <typename... Args>
std::string str(const char* key, Args&&...) { return key; }
}   // namespace kit_text
