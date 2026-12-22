// source/util/recovery_phrase.cpp: a phrase shown in groups, typed back a row
// at a time or whole, and the groups asked for to check it was written down.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include <algorithm>
#include <set>

#include "check.h"
#include "util/recovery_phrase.hpp"

using namespace recovery_phrase;

namespace
{
// Only its shape counts here: the phrase's own check is the Lantern client's.
const std::string PHRASE = "2345-6789-ABCD-EFGH-JKLM-NPQR-STUV-WXYZ-2222-3333-4444-5555-6666-7777";

void test_groups()
{
    const auto all = groups(PHRASE);
    CHECK(all.size() == GROUPS && all.front() == "2345" && all[7] == "WXYZ" && all.back() == "7777");
    CHECK(groups("2345-6789").empty() && groups("").empty() && groups(PHRASE + "2").empty());
    std::string s;
    CHECK(symbols(" ab-cd\n23 ", &s) && s == "ABCD23");
    // The letters a phrase leaves out, for they read as digits, and the rest.
    for (const char* bad : { "O", "0", "1", "I", "l0", "é", "A.B" }) CHECK(!symbols(bad, &s));
}

void test_entry()
{
    Entry e;
    CHECK(!e.complete() && e.next() == 0 && e.phrase().empty() && e.row(0).empty());
    CHECK(row_size(0) == 16 && row_size(3) == 8 && row_size(ROWS) == 0);
    CHECK(e.put(1, "jklm npqr stuv wxyz") == Entry::Took::TAKEN);
    CHECK(e.row(1) == "JKLM NPQR STUV WXYZ" && e.next() == 0);
    CHECK(e.put(0, "2345 6789") == Entry::Took::BAD_LENGTH && e.put(0, "2345-6789-ABCD-EFG0") == Entry::Took::BAD_SYMBOL);
    CHECK(e.put(0, "2345-6789-ABCD-EFGH") == Entry::Took::TAKEN && e.next() == 2);
    CHECK(e.put(2, "2222333344445555") == Entry::Took::TAKEN && e.next() == 3 && !e.complete());
    CHECK(e.put(3, "6666 7777") == Entry::Took::TAKEN && e.complete() && e.next() == ROWS);
    CHECK(groups(e.phrase()) == groups(PHRASE));
    // One row typed again leaves the others.
    CHECK(e.put(3, "6666 7778") == Entry::Took::TAKEN && groups(e.phrase()).back() == "7778" && e.row(0) == "2345 6789 ABCD EFGH");
    CHECK(e.put(ROWS, "6666 7777") == Entry::Took::BAD_LENGTH && e.row(ROWS).empty());

    // A whole phrase typed in any row fills them all.
    Entry whole;
    CHECK(whole.put(2, PHRASE) == Entry::Took::WHOLE && whole.complete() && groups(whole.phrase()) == groups(PHRASE));
}

void test_check()
{
    const auto asked = to_check(3, { 0, 0, 4'000'000'000u });
    CHECK(asked.size() == 3 && std::ranges::is_sorted(asked) && std::set<size_t>(asked.begin(), asked.end()).size() == 3);
    CHECK(asked.back() < GROUPS);
    CHECK(to_check(3, { 5 }).size() == 1);   // no more than it was given numbers for
    CHECK(to_check(20, std::vector<uint32_t>(20, 7)).size() == GROUPS);

    CHECK(matches(PHRASE, 0, "2345") && matches(PHRASE, 2, "ab cd") && !matches(PHRASE, 1, "2345"));
    CHECK(!matches(PHRASE, 0, "") && !matches(PHRASE, 0, "234") && !matches(PHRASE, GROUPS, "7777") && !matches("", 0, ""));
}
}   // namespace

int main()
{
    test_groups();
    test_entry();
    test_check();
    return CHECK_DONE("recovery phrase: groups, a row or a whole phrase typed, the groups checked passed");
}
