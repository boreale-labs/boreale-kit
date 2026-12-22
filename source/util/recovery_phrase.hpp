// recovery_phrase — the 14 groups of 4 symbols that give back the key of the
// encrypted backups, as the screens handle them: cut into groups, typed a row
// of groups at a time or pasted whole, and a few groups asked for to check
// that it was written down. What a phrase means, and whether its own check
// matches, is the Lantern SDK's business (lantern_kit/key_vault).
//
// A phrase is a secret: nothing here logs one. Plain C++ for the host tests.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace recovery_phrase
{

constexpr size_t GROUPS = 14;
constexpr size_t GROUP = 4;        // symbols in one
constexpr size_t ROW = 4;          // groups typed at a time; the last row has two
constexpr size_t ROWS = (GROUPS + ROW - 1) / ROW;
constexpr size_t SYMBOLS = GROUPS * GROUP;

// As typed: the letters in capitals, the spaces and dashes left out. False,
// and `out` untouched, with a character no phrase has (0, 1, I and O are
// left out of them, to be mistaken for nothing).
bool symbols(const std::string& typed, std::string* out);

// "96PA-S67D-…" cut into its groups; empty when it is not a whole phrase.
std::vector<std::string> groups(const std::string& phrase);

// A phrase being typed.
class Entry
{
  public:
    enum class Took
    {
        TAKEN,        // the row's groups
        WHOLE,        // a whole phrase, whatever the row
        BAD_SYMBOL,   // a character no phrase has
        BAD_LENGTH,   // neither the row's groups nor a whole phrase
    };
    // `typed` for `row`; nothing changes when it is not taken.
    Took        put(size_t row, const std::string& typed);
    std::string row(size_t row) const;   // "96PA S67D 2KQM H4TX", "" when not typed yet
    bool        complete() const;
    std::string phrase() const;          // its 56 symbols once complete, else ""
    // The first row without its groups, ROWS when complete.
    size_t      next() const;

  private:
    std::array<std::string, ROWS> rows_;
};
size_t row_size(size_t row);   // its symbols

// What came of a phrase handed over.
enum class Answer
{
    OK,
    WRONG,       // not a recovery phrase, or mistyped: its own check says so
    OTHER_KEY,   // a phrase, but not the one asked for: not kept
    FAILED,      // the SD card
};

// Which groups to ask for: `count` of them, all different, in order, from
// random numbers.
std::vector<size_t> to_check(size_t count, const std::vector<uint32_t>& random);
bool                matches(const std::string& phrase, size_t group, const std::string& typed);

}   // namespace recovery_phrase
