#include "action/screen_name_logic.hpp"

#include <cctype>

namespace screen_name_logic {

std::string activity_screen(const std::string& type_name)
{
    std::string name = type_name;
    if (const size_t colons = name.rfind("::"); colons != std::string::npos) name.erase(0, colons + 2);
    constexpr const char* SUFFIX = "Activity";
    if (name.size() > 8 && name.ends_with(SUFFIX)) name.resize(name.size() - 8);
    std::string out = "activity/";
    for (size_t i = 0; i < name.size(); ++i) {
        const unsigned char c = name[i];
        const bool upper = std::isupper(c) != 0;
        // A new word starts at a capital after a lower case letter or a digit,
        // or at the last capital of a run followed by a lower case letter.
        if (upper && i > 0 && out.back() != '/') {
            const unsigned char prev = name[i - 1];
            const bool next_lower = i + 1 < name.size() && std::islower(static_cast<unsigned char>(name[i + 1]));
            if (std::islower(prev) || std::isdigit(prev) || (std::isupper(prev) && next_lower)) out += '_';
        }
        out += static_cast<char>(std::tolower(c));
    }
    return out;
}

}   // namespace screen_name_logic
