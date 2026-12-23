// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/rich_message.hpp"

#include <algorithm>
#include <cctype>
#include <set>
#include <string_view>
#include <utility>

#include <aurore/cadran/util/safe_text.hpp>
#include <aurore/cadran/util/text.hpp>
#include <aurore/cadran/util/utf8.hpp>

#include "util/https_url.hpp"

namespace rich_message
{

namespace
{
constexpr size_t MAX_TEXT = 4096;   // a message's, whatever the server allows
constexpr int    TITLE_COLUMNS = 72;   // three lines of a poster's title

std::string line(const std::string& text, size_t bytes)
{
    return text::trim_space(safe_text::clean(text::trim_space(text), bytes, false));
}

bool all_of(const std::string& s, size_t max, bool (*ok)(unsigned char))
{
    return !s.empty() && s.size() <= max && std::all_of(s.begin(), s.end(), [ok](char c) { return ok((unsigned char)c); });
}

bool is_title_id(const std::string& s)
{
    return s.size() == 16 && all_of(s, 16, [](unsigned char c) { return std::isxdigit(c) != 0; });
}

bool is_name(const std::string& s, size_t max)
{
    return all_of(s, max, [](unsigned char c) { return std::isalnum(c) || c == '_' || c == '-' || c == '.'; });
}

bool is_choice(const std::string& s)
{
    return all_of(s, 32, [](unsigned char c) { return std::islower(c) || std::isdigit(c) || c == '_' || c == '-'; });
}

// The text alone, to tell whether two say the same whatever their spaces.
std::string squeezed(const std::string& text)
{
    std::string out;
    for (char c : text)
        if (c != ' ' && c != '\n') out += c;
    return out;
}

std::string text_of(const Runs& runs)
{
    std::string out;
    for (const Run& r : runs) out += r.text;
    return out;
}

// False: not of its form, and the message is then shown by its body.
bool clean(Block* b)
{
    if (b->lines.empty() || (b->kind == Block::Kind::LIST ? b->lines.size() > MAX_ITEMS : b->lines.size() > 1)) return false;
    for (Runs& runs : b->lines) {
        if (runs.size() > MAX_RUNS) return false;
        Runs kept;
        for (Run& r : runs) {
            r.text = safe_text::clean(r.text, MAX_TEXT, b->kind == Block::Kind::PARAGRAPH);
            if (r.text.empty()) continue;
            if (!kept.empty() && kept.back().bold == r.bold) kept.back().text += r.text;
            else kept.push_back(std::move(r));
        }
        if (text::trim_space(text_of(kept)).empty()) return false;
        runs = std::move(kept);
    }
    return true;
}

bool clean(Button* b)
{
    using Kind = Button::Kind;
    b->name = line(b->name, MAX_NAME);
    b->label = b->kind == Kind::LINK ? line(b->label, MAX_LABEL) : "";
    if (b->kind != Kind::ANSWER) {
        b->choices.clear();
        b->chosen.clear();
    }
    b->host = b->kind == Kind::LINK ? host_of(b->url) : "";
    if (b->kind != Kind::LINK) b->url.clear();
    switch (b->kind) {
        case Kind::OPEN_TITLE: return is_name(b->platform, 32) && is_title_id(b->target);
        case Kind::GET_TITLE:  return is_name(b->platform, 32) && is_title_id(b->target) && (b->part.empty() || is_title_id(b->part));
        case Kind::OPEN_HOMEBREW: return is_name(b->platform, 32) && is_name(b->target, 128);
        case Kind::OPEN_SCREEN: return true;
        case Kind::LINK: return !b->host.empty();
        case Kind::ANSWER: break;
    }
    if (b->choices.size() < 2 || b->choices.size() > MAX_CHOICES) return false;
    std::set<std::string> ids;
    for (Choice& c : b->choices) {
        c.label = line(c.label, MAX_LABEL);
        if (c.label.empty() || !is_choice(c.id) || !ids.insert(c.id).second) return false;
    }
    if (!ids.contains(b->chosen)) b->chosen.clear();
    return true;
}

// Of Chinese, Japanese or Korean, or an emoji: two columns.
bool is_wide(uint32_t cp)
{
    return (cp >= 0x1100 && cp <= 0x115F) || (cp >= 0x2E80 && cp <= 0xA4CF) || (cp >= 0xAC00 && cp <= 0xD7A3) || (cp >= 0xF900 && cp <= 0xFAFF) ||
           (cp >= 0xFE30 && cp <= 0xFE6F) || (cp >= 0xFF00 && cp <= 0xFF60) || (cp >= 0x1F300 && cp <= 0x1FAFF) || (cp >= 0x20000 && cp <= 0x3FFFF);
}

// A line may break on either side of it (Korean breaks at its spaces).
bool breaks_around(uint32_t cp) { return is_wide(cp) && !(cp >= 0x1100 && cp <= 0x115F) && !(cp >= 0xAC00 && cp <= 0xD7A3); }

// Never first on a line: the closing marks of Chinese and Japanese.
bool closes(uint32_t cp)
{
    static constexpr uint32_t MARKS[] = { 0x3001, 0x3002, 0x300B, 0x300D, 0x300F, 0x3011, 0x3015, 0x30FB, 0x30FC,
                                          0xFF01, 0xFF09, 0xFF0C, 0xFF0E, 0xFF1A, 0xFF1B, 0xFF1F, 0xFF3D };
    return std::ranges::find(MARKS, cp) != std::end(MARKS);
}
// Never last on one.
bool opens(uint32_t cp)
{
    static constexpr uint32_t MARKS[] = { 0x300A, 0x300C, 0x300E, 0x3010, 0x3014, 0xFF08, 0xFF3B };
    return std::ranges::find(MARKS, cp) != std::end(MARKS);
}

template <typename Fn>
void each_letter(const std::string& text, Fn fn)
{
    for (size_t at = 0; at < text.size();) {
        uint32_t     cp = 0;
        const size_t n = std::max<size_t>(1, utf8::decode(text, at, &cp));
        if (!fn(at, n, cp)) return;
        at += n;
    }
}

// How many lines of `width` columns `text` takes.
int lines_of(const std::string& text, int width)
{
    int    lines = 0;
    size_t from = 0;
    while (from <= text.size()) {
        const size_t end = std::min(text.find('\n', from), text.size());
        const int    cols = columns(text.substr(from, end - from));
        lines += std::max(1, (cols + width - 1) / width);
        from = end + 1;
    }
    return lines;
}

// `runs` up to `max` lines, then "…".
Runs shortened(const Runs& runs, int max, int width)
{
    Runs out;
    int  left = std::max(1, max * width - 1);
    int  used = 0;
    for (const Run& r : runs) {
        size_t end = 0;
        each_letter(r.text, [&](size_t at, size_t n, uint32_t cp) {
            used += cp == '\n' ? width - used % width : is_wide(cp) ? 2 : 1;
            if (used > left) return false;
            end = at + n;
            return true;
        });
        if (end > 0) out.push_back({ r.text.substr(0, end), r.bold });
        if (end < r.text.size()) break;
    }
    if (out.empty()) out.push_back({});
    out.back().text = text::trim_space_end(out.back().text) + "…";
    return out;
}
}   // namespace

const char* name(Display display)
{
    switch (display) {
        case Display::LIST:   return "list";
        case Display::BRIEF:  return "brief";
        case Display::BANNER: return "banner";
        case Display::POSTER: break;
    }
    return "poster";
}

std::optional<Display> display_of(const std::string& text)
{
    for (Display d : { Display::LIST, Display::BRIEF, Display::BANNER, Display::POSTER })
        if (text == name(d)) return d;
    return std::nullopt;
}

void sanitize(Parts* p, const std::string& body)
{
    const bool whole = p->blocks.size() <= MAX_BLOCKS && std::all_of(p->blocks.begin(), p->blocks.end(), [](Block& b) { return clean(&b); });
    // Never another thing than what an older app shows.
    if (!whole || squeezed(plain(p->blocks)) != squeezed(body)) p->blocks.clear();
    if (p->image) {
        const Image& i = *p->image;
        if (!is_name(i.id, 128) || i.width < IMAGE_MIN || i.width > IMAGE_MAX_WIDTH || i.height < IMAGE_MIN || i.height > IMAGE_MAX_HEIGHT)
            p->image.reset();
    }
    std::vector<Button> kept;
    bool                asks = false;
    for (Button& b : p->buttons) {
        if (kept.size() == MAX_BUTTONS) break;
        const bool answer = b.kind == Button::Kind::ANSWER;
        if ((answer && asks) || !clean(&b)) continue;
        asks = asks || answer;
        kept.push_back(std::move(b));
    }
    p->buttons = std::move(kept);
    p->expires = std::max<int64_t>(p->expires, 0);
    if (p->level == Level::QUIET) p->display = Display::LIST;
    // What stays on the screen has an end.
    if (p->expires == 0) p->display = std::min(p->display, Display::BRIEF);
}

std::string plain(const std::vector<Block>& blocks)
{
    std::string out;
    for (const Block& b : blocks) {
        if (!out.empty()) out += "\n\n";
        for (size_t i = 0; i < b.lines.size(); i++) {
            if (i > 0) out += '\n';
            if (b.kind == Block::Kind::LIST) out += "- ";
            out += text_of(b.lines[i]);
        }
    }
    return out;
}

std::vector<Block> blocks_of(const Parts& parts, const std::string& body)
{
    if (!parts.blocks.empty()) return parts.blocks;
    return { Block{ Block::Kind::PARAGRAPH, { { Run{ body, false } } } } };
}

std::string title_of(const std::vector<Block>& blocks)
{
    if (blocks.empty() || blocks.front().kind != Block::Kind::HEADING) return "";
    const std::string title = text::trim_space(text_of(blocks.front().lines.front()));
    return columns(title) <= TITLE_COLUMNS ? title : "";
}

// The lines, without what marks an item.
static std::string lines_of(const std::vector<Block>& blocks)
{
    std::string out;
    for (const Block& b : blocks)
        for (const Runs& l : b.lines) out += text_of(l) + '\n';
    return text::trim_space(out);
}

std::string first_line(const std::vector<Block>& blocks)
{
    const std::string all = lines_of(blocks);
    return text::trim_space_end(all.substr(0, all.find('\n')));
}

std::string rest_of(const std::vector<Block>& blocks)
{
    const std::string all = lines_of(blocks);
    const size_t      end = all.find('\n');
    if (end == std::string::npos) return "";
    std::string out;
    for (char c : line(all.substr(end), 400))
        if (c != ' ' || !out.ends_with(' ')) out += c;
    return out;
}

std::string host_of(const std::string& url)
{
    if (!https_url::is(url) || url.find('\\') != std::string::npos) return "";
    std::string host = url.substr(8, url.find_first_of("/?#", 8) - 8);
    for (char& c : host) c = (char)std::tolower((unsigned char)c);
    std::string_view name = host;
    if (name.starts_with('[')) {   // an IPv6 address
        const size_t end = name.find(']');
        if (end == std::string_view::npos || end < 3) return "";
        if (name.substr(1, end - 1).find_first_not_of("0123456789abcdef:.") != std::string_view::npos) return "";
        if (end + 1 < name.size() && name[end + 1] != ':') return "";
        name = end + 1 < name.size() ? name.substr(end + 1) : std::string_view("a");
    }
    if (const size_t colon = name.find(':'); colon != std::string_view::npos) {
        const std::string_view port = name.substr(colon + 1);
        if (port.empty() || port.size() > 5 || port.find_first_not_of("0123456789") != std::string_view::npos) return "";
        if (colon == 0) return host;   // the address's own port
        name = name.substr(0, colon);
    }
    char before = '.';
    for (char c : name) {
        if (c == '.' ? before == '.' : !std::isalnum((unsigned char)c) && c != '-') return "";
        before = c;
    }
    return before == '.' ? "" : host;
}

int columns(const std::string& text)
{
    int n = 0;
    each_letter(text, [&n](size_t, size_t, uint32_t cp) {
        n += is_wide(cp) ? 2 : 1;
        return true;
    });
    return n;
}

std::vector<Block> excerpt(const std::vector<Block>& blocks, int lines, int width, bool* cut)
{
    std::vector<Block> out;
    *cut = false;
    for (const Block& b : blocks) {
        Block kept{ b.kind, {} };
        for (const Runs& runs : b.lines) {
            if (lines <= 0) *cut = true;
            if (*cut) break;
            const int needed = lines_of(text_of(runs), width);
            kept.lines.push_back(needed > lines ? shortened(runs, lines, width) : runs);
            if (needed > lines) *cut = true;
            lines -= needed;
        }
        if (!kept.lines.empty()) out.push_back(std::move(kept));
        if (*cut) break;
    }
    return out;
}

std::vector<Piece> lay_out(const Runs& runs, float width, const Measure& measure, int* lines)
{
    std::vector<Piece> out;
    int                at_line = 0;
    float              x = 0;      // the end of what the line holds
    float              gap = 0;    // the spaces after it
    Runs               spaces;
    Runs               word;

    const auto put = [&out, &at_line](const std::string& text, bool bold) {
        if (!out.empty() && out.back().line == at_line && out.back().bold == bold) out.back().text += text;
        else out.push_back({ text, bold, at_line, 0 });
    };
    const auto feed = [&]() {
        at_line++;
        x = gap = 0;
        spaces.clear();
    };
    const auto add = [](Runs& to, const std::string& text, bool bold) {
        if (!to.empty() && to.back().bold == bold) to.back().text += text;
        else to.push_back({ text, bold });
    };
    const auto width_of = [&measure](const Runs& all) {
        float sum = 0;
        for (const Run& r : all) sum += measure(r.text, r.bold);
        return sum;
    };
    const auto place = [&]() {
        if (word.empty()) return;
        const float w = width_of(word);
        if (x > 0 && x + gap + w > width) feed();
        for (const Run& s : spaces) put(s.text, s.bold);
        x += gap;
        gap = 0;
        spaces.clear();
        if (x + w <= width) {
            for (const Run& r : word) put(r.text, r.bold);
            x += w;
        } else {   // wider than a line on its own
            for (const Run& r : word)
                each_letter(r.text, [&](size_t at, size_t n, uint32_t) {
                    const std::string letter = r.text.substr(at, n);
                    const float       one = measure(letter, r.bold);
                    if (x > 0 && x + one > width) feed();
                    put(letter, r.bold);
                    x += one;
                    return true;
                });
        }
        word.clear();
    };

    uint32_t before = 0;
    for (const Run& r : runs)
        each_letter(r.text, [&](size_t at, size_t n, uint32_t cp) {
            const std::string letter = r.text.substr(at, n);
            if (cp == '\n') {
                place();
                feed();
            } else if (cp == ' ') {
                place();
                add(spaces, letter, r.bold);
                gap += measure(letter, r.bold);
            } else {
                if ((breaks_around(cp) || breaks_around(before)) && !closes(cp) && !opens(before)) place();
                add(word, letter, r.bold);
            }
            before = cp;
            return true;
        });
    place();

    // Each piece after the one before it on its line.
    float end = 0;
    for (size_t i = 0; i < out.size(); i++) {
        if (i > 0 && out[i].line != out[i - 1].line) end = 0;
        out[i].x = end;
        end += measure(out[i].text, out[i].bold);
    }
    *lines = at_line + 1;
    return out;
}

}   // namespace rich_message
