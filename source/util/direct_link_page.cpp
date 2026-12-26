// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/direct_link_page.hpp"

#include <cctype>

namespace direct_link_page
{

using direct_link::End;
using direct_link::Network;
using direct_link::Phase;

Page page(bool asked, End refused, const direct_link::Status& status)
{
    if (!asked) return Page::Choose;
    if (refused != End::None) return Page::Over;
    switch (status.phase) {
        case Phase::Waiting: return Page::Waiting;
        case Phase::Linked: return Page::Linked;
        case Phase::Returning: return Page::Returning;
        case Phase::Idle: break;
    }
    return status.end == End::None ? Page::Starting : Page::Over;
}

std::string code(const std::string& token)
{
    if (token.size() < 8) return "";
    std::string out;
    for (size_t i = 0; i < 8; i++) {
        if (i == 4) out += ' ';
        out += (char)std::toupper((unsigned char)token[i]);
    }
    return out;
}

std::string end_key(End end)
{
    switch (end) {
        case End::Off: return "direct/end_off";
        case End::Busy: return "direct/end_busy";
        case End::Restricted: return "direct/end_restricted";
        case End::Unread: return "direct/end_unread";
        case End::Airplane: return "direct/end_airplane";
        case End::NoRadio: return "direct/end_noradio";
        case End::Failed: return "direct/end_failed";
        case End::Nobody: return "direct/end_nobody";
        case End::Lost: return "direct/end_lost";
        case End::Closed: return "direct/end_closed";
        case End::None:
        case End::AppClosing: break;
    }
    return "";
}

std::string network_key(Network network)
{
    if (network == Network::Back) return "direct/network_back";
    if (network == Network::NotBack) return "direct/network_lost";
    return "";
}

}   // namespace direct_link_page
