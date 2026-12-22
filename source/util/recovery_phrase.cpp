// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/recovery_phrase.hpp"

#include <algorithm>
#include <string_view>

namespace recovery_phrase
{
namespace
{
constexpr std::string_view ALPHABET = "23456789ABCDEFGHJKLMNPQRSTUVWXYZ";
}   // namespace

bool symbols(const std::string& typed, std::string* out)
{
    std::string s;
    for (char c : typed) {
        if (c == ' ' || c == '-' || c == '\n' || c == '\r' || c == '\t') continue;
        if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
        if (ALPHABET.find(c) == std::string_view::npos) return false;
        s += c;
    }
    *out = std::move(s);
    return true;
}

std::vector<std::string> groups(const std::string& phrase)
{
    std::string s;
    if (!symbols(phrase, &s) || s.size() != SYMBOLS) return {};
    std::vector<std::string> out;
    for (size_t i = 0; i < GROUPS; i++) out.push_back(s.substr(i * GROUP, GROUP));
    return out;
}

size_t row_size(size_t row) { return row >= ROWS ? 0 : std::min(ROW, GROUPS - row * ROW) * GROUP; }

Entry::Took Entry::put(size_t row, const std::string& typed)
{
    std::string s;
    if (!symbols(typed, &s)) return Took::BAD_SYMBOL;
    if (s.size() == SYMBOLS) {
        for (size_t i = 0, at = 0; i < ROWS; at += row_size(i), i++) rows_[i] = s.substr(at, row_size(i));
        return Took::WHOLE;
    }
    if (row >= ROWS || s.size() != row_size(row)) return Took::BAD_LENGTH;
    rows_[row] = s;
    return Took::TAKEN;
}

std::string Entry::row(size_t row) const
{
    std::string out;
    if (row >= ROWS) return out;
    for (size_t i = 0; i < rows_[row].size(); i += GROUP) out += (i ? " " : "") + rows_[row].substr(i, GROUP);
    return out;
}

size_t Entry::next() const
{
    return (size_t)(std::ranges::find_if(rows_, [](const std::string& r) { return r.empty(); }) - rows_.begin());
}

bool Entry::complete() const { return this->next() == ROWS; }

std::string Entry::phrase() const
{
    std::string out;
    if (this->complete())
        for (const std::string& r : rows_) out += r;
    return out;
}

std::vector<size_t> to_check(size_t count, const std::vector<uint32_t>& random)
{
    std::vector<size_t> left(GROUPS), out;
    for (size_t i = 0; i < GROUPS; i++) left[i] = i;
    for (size_t i = 0; i < count && i < random.size() && !left.empty(); i++) {
        const auto it = left.begin() + (long)(random[i] % left.size());
        out.push_back(*it);
        left.erase(it);
    }
    std::ranges::sort(out);
    return out;
}

bool matches(const std::string& phrase, size_t group, const std::string& typed)
{
    const auto  all = groups(phrase);
    std::string s;
    return group < all.size() && symbols(typed, &s) && s == all[group];
}

}   // namespace recovery_phrase
