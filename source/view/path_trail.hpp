// path_trail — where one is in a short run of screens: a mark and a name for
// each, on one line, a check on those behind (action/start_path). Never
// focused; said as one text ("Look, 2 of 3").
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <aurore.hpp>
#include <string>
#include <vector>

namespace path_trail
{

aurore::View* make(const std::vector<std::string>& labels, size_t at);

}   // namespace path_trail
