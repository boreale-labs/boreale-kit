// log_logic — the journal screen (Accès à distance › Journal and the Journal
// of the app) without any UI: the lines of the agent's journal or of this
// run's session file ("HH:MM:SS.mmm L module text", boreale-link's bl_log
// format, an older "HH:MM:SS text" still reads as an Info line), split into
// their time, level, module and text, cut out of a file's end, and the
// screen's filters: the level shown (a threshold), a module, a search.
// Host-tested (tests/log_logic).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace log_logic
{

// bl_log's levels: Error < Warn < Info < Debug < Verbose.
enum Level
{
    ERROR = 0,
    WARN = 1,
    INFO = 2,
    DEBUG = 3,
    VERBOSE = 4,
};

struct Line
{
    std::string time;     // "HH:MM:SS.mmm", "HH:MM:SS" (older format), or {} when the line carries none
    int         level = INFO;
    std::string module;   // {} for a line of the older format or with none
    std::string text;
    bool        alert = false;   // an error, or the agent's loop stopped: shown apart
    char        origin = 0;      // 'A' the agent, 'P' the app, in a merged view; 0 when one source
};

Line parse(std::string_view raw);

// A file's or a ring's text as lines, oldest first: a continuation (a line
// that is not a record: the next ones of a message of several lines, indented
// by four spaces) is joined to the line before it with " ⏎ ". Blank lines go.
std::vector<Line> parse_text(std::string_view text);

// The last `max_lines` lines of `text` (whole lines), as text.
std::string last_lines(std::string_view text, size_t max_lines);

// What is shown: lines up to `max_level`, of `module` ("" for all), whose
// module or text holds `search` (case-insensitive, "" for all).
struct Filter
{
    int         max_level = INFO;
    std::string module;
    std::string search;
};
bool matches(const Line& l, const Filter& f);

// The lines `f` keeps, as the journal writes them, one per line: what a share
// or an export of the whole file sends (not only the lines the screen holds).
// *kept gets how many lines were kept.
std::string render_lines(const std::vector<Line>& lines, const Filter& f, size_t* kept = nullptr);

// The level the journal screen opens on (and its export keeps): every level the
// screen offers, so what the files hold is shown, not only what is recorded now
// (the level may have been raised for a while and set back since: those Debug
// and Verbose lines are still in the file).
int default_view_level(bool developer);

// The same lines with the texts of `rendered`: their render() one per line,
// changed since in the text only (cleaned, util/outgoing). A line whose start
// is not the same any more takes what is left of it, whole.
std::vector<Line> with_texts(std::vector<Line> lines, std::string_view rendered);

// Two sources on one timeline: `a` then `b`, ordered by their time (a line with
// none follows the one before it), the order of each kept for equal times.
// `origin_a` and `origin_b` tag the lines.
std::vector<Line> merge(std::vector<Line> a, char origin_a, std::vector<Line> b, char origin_b);

// A session marker (the app started, the agent restarted, the console slept or
// woke): a line of the module "session", shown apart.
bool is_marker(const Line& l);

// The modules of `lines`, sorted, without repeats.
std::vector<std::string> modules(const std::vector<Line>& lines);

// The line as written to a journal ("12:00:05.042 D net took 12 ms"), for the
// export, a copy and the detail of a line.
std::string render(const Line& l);

// Where a line of the app's own logging (aurore::Logger) goes in the journal:
// its level letter, its module and its text. A prefix the app writes in
// several words ("session pause: …") becomes one module word, from the table
// the app registers with set_prefixes; the focus lines ("focus: <the cell>",
// one per move of the cursor) are Verbose. With no known prefix the module is
// {}: the journal takes the text's own "<word>: ".
struct Prefix
{
    const char* from;   // as the app writes it, with its ": " (a label) or without (kept whole)
    const char* module; // one word of 11 characters at most
};
// The table must outlive the program (a static array); set once at start-up.
void set_prefixes(const Prefix* table, size_t count);

struct Routed
{
    char        level;
    std::string module;
    std::string text;
};
Routed route(char level, const std::string& text);

// A line from the logger's sink (Logger::addSink), which has no "module: " of
// the app's own: Aurore hands over the module it found (a single word before
// ": ") and the whole line. With a module, the line loses its "module: "; with
// none (a multi-word prefix, "session pause: …"), the line goes through route,
// so the journal gets the module the app registered. Still {} when none fits.
Routed from_sink(char level, const std::string& module, const std::string& line);

char        level_char(int level);    // 'E', 'W', 'I', 'D', 'V'
const char* level_name(int level);    // "error", "warn", "info", "debug", "verbose"

}   // namespace log_logic
