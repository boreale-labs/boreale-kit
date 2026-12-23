// rich_message — what a message of a server's people holds beyond its text: a
// level, how much of the screen it asks for, its text in blocks, an image, up
// to three buttons, an end. Plain data the app fills from its protocol
// (lantern_kit/rich_messages does for Lantern) and what makes it safe to show.
//
// All of it is someone else's: `body` stays the whole text, and a part that is
// not known, not well formed or that says another thing than `body` is left
// out, never the text. A button is one of a closed list; none holds a command,
// a path or an argument, and the screen decides what it does with a press.
//
// Plain C++ for the host tests (tests/rich_message).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace rich_message
{

enum class Level
{
    QUIET,       // in the list alone, counted nowhere
    INFO,
    IMPORTANT,   // first until it is read, with more weight; never a way to hold the screen
};

// How much of the screen, from the least to the most.
enum class Display
{
    LIST,     // the conversation, and nothing else
    BRIEF,    // a toast that goes by itself
    BANNER,   // a card at the top of the main screen, until it is closed
    POSTER,   // the whole screen, once, as the app opens
};
const char* name(Display display);   // "banner": the settings' file and the journal
// The one of that name; nothing for one that is not known.
std::optional<Display> display_of(const std::string& name);

struct Run
{
    std::string text{};
    bool        bold = false;
    bool operator==(const Run&) const = default;
};
using Runs = std::vector<Run>;
struct Block
{
    enum class Kind
    {
        HEADING,     // one line
        PARAGRAPH,   // may hold line feeds
        LIST,        // one line each
    };
    Kind              kind = Kind::PARAGRAPH;
    std::vector<Runs> lines{};   // LIST: its items; else one
    bool operator==(const Block&) const = default;
};

struct Image
{
    std::string id{};   // what the app asks it by (its SHA-256)
    int         width = 0, height = 0;
    bool operator==(const Image&) const = default;
};
constexpr size_t IMAGE_BYTES = 512 * 1024;
constexpr int    IMAGE_MIN = 64;
constexpr int    IMAGE_MAX_WIDTH = 1280;
constexpr int    IMAGE_MAX_HEIGHT = 720;

struct Choice
{
    std::string id{};
    std::string label{};
    bool operator==(const Choice&) const = default;
};
struct Button
{
    enum class Kind
    {
        OPEN_TITLE,      // the page of the game `target`
        OPEN_HOMEBREW,   // the page of the homebrew `target`
        GET_TITLE,       // the page where the app offers to download `target`, or its `part` alone
        OPEN_SCREEN,     // `screen` of the app
        ANSWER,          // one of `choices`, sent once confirmed
        LINK,            // `url`, as a QR code
    };
    enum class Screen
    {
        UPDATES,
        DOWNLOADS,
        REQUESTS,
        ACCOUNT,
        TELEMETRY,
    };
    Kind                kind = Kind::OPEN_SCREEN;
    Screen              screen = Screen::UPDATES;
    std::string         platform{};   // "switch"
    std::string         target{};     // a title id, or a homebrew's name in the server's list
    std::string         part{};       // an update's or an add-on's id, or ""
    std::string         name{};       // of the game or the homebrew, for the button's words
    std::vector<Choice> choices{};
    std::string         chosen{};     // the id of the one the account picked, or ""
    std::string         url{};
    std::string         host{};       // the url's, in lower case: sanitize() reads it from `url`
    std::string         label{};      // of a link; may be empty
    bool operator==(const Button&) const = default;
};

struct Parts
{
    Level                level = Level::INFO;
    Display              display = Display::BRIEF;   // what the server asks at most
    std::vector<Block>   blocks{};                   // empty: the body as it is
    std::optional<Image> image{};
    std::vector<Button>  buttons{};
    bool                 targeted = false;   // chosen from what a console shares
    int64_t              expires = 0;        // POSIX, 0: no end
    bool operator==(const Parts&) const = default;
};
constexpr size_t MAX_BLOCKS = 64, MAX_ITEMS = 32, MAX_RUNS = 64;
constexpr size_t MAX_BUTTONS = 3, MAX_CHOICES = 4, MAX_LABEL = 80, MAX_NAME = 128;

// Texts cleaned, what is past the limits or not well formed left out. The
// blocks go when they do not say what `body` (cleaned already) does.
void sanitize(Parts* parts, const std::string& body);

// The blocks' plain text: an empty line between two, "- " before an item.
std::string plain(const std::vector<Block>& blocks);

// What is shown of a message: its blocks, or its body as one paragraph.
std::vector<Block> blocks_of(const Parts& parts, const std::string& body);

// A first heading short enough for the large letters of a poster or a banner is its title; "" else.
std::string title_of(const std::vector<Block>& blocks);
// The first line of the text, for a banner or a toast, and what follows it on one line.
std::string first_line(const std::vector<Block>& blocks);
std::string rest_of(const std::vector<Block>& blocks);

// The host of an https:// address, in lower case and with its port, as it is
// shown before anything opens; "" for an address no button is made of: not
// https, not plain ASCII, with a user or a password, over 512 bytes.
std::string host_of(const std::string& url);

// How many letters of the usual width `text` takes: 2 for one of Chinese, Japanese or Korean.
int columns(const std::string& text);

// The first blocks that fit in `lines` lines of `width` columns, the last one
// cut with "…"; `cut`: there is more.
std::vector<Block> excerpt(const std::vector<Block>& blocks, int lines, int width, bool* cut);

// ------------------------------------------------------ a line of two weights
// A paragraph with words in bold cut into lines: a label has one weight only.
struct Piece
{
    std::string text{};
    bool        bold = false;
    int         line = 0;
    float       x = 0;
};
using Measure = std::function<float(const std::string& text, bool bold)>;
// A line breaks at a space, or between two letters of Chinese or Japanese; a word wider than
// `width` is cut. `lines`: how many there are.
std::vector<Piece> lay_out(const Runs& runs, float width, const Measure& measure, int* lines);

}   // namespace rich_message
