// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "../check.h"
#include "util/shown_kinds.hpp"

using namespace shown_kinds;

int main()
{
    CHECK(of_word("games") == Kinds::Games && of_word("homebrews") == Kinds::Homebrews && of_word("both") == Kinds::Both);
    CHECK(of_word("") == Kinds::Games && of_word("demos") == Kinds::Games);
    for (const Kinds k : { Kinds::Games, Kinds::Homebrews, Kinds::Both }) CHECK(of_word(word(k)) == k);
    const uint64_t game = 0x0100000000010000ull, forwarder = 0x051EC3EBE3A5C000ull;
    CHECK(keeps(Kinds::Games, game) && !keeps(Kinds::Games, forwarder));
    CHECK(!keeps(Kinds::Homebrews, game) && keeps(Kinds::Homebrews, forwarder));
    CHECK(keeps(Kinds::Both, game) && keeps(Kinds::Both, forwarder));
    return CHECK_DONE("shown_kinds: all tests passed");
}
