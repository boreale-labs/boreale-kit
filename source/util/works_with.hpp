// works_with — what works with the app: companions, compatible apps and
// integrations, ours and other authors', as boreale-site lists them
// (works-with.json, `schema` 1, its docs/reference.md). The app carries the
// file of its build; the one published is kept beside every Boréale app's
// settings (config/boreale/works-with.json) once it has been read. And what on
// this console shows that an entry is there: its .nro, its link's agreement,
// the integration's message. Nothing shown says nothing: an entry is never
// "absent". Plain C++ so the host tests can run it (tests/works_with).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace works_with
{

constexpr int SCHEMA = 1;
// Where boreale.dev publishes the list.
constexpr const char* URL = "https://boreale.dev/works-with.json";
// How long a copy read from there is trusted before it is asked again.
constexpr int64_t EVERY = 24 * 60 * 60;

enum class Kind
{
    COMPANION,
    APP,
    INTEGRATION,
};

struct Entry
{
    std::string key;        // "ask-for-time"
    std::string name;       // "Ask for Time"
    Kind        kind = Kind::COMPANION;
    std::string by;         // who made it
    bool        ours = false;
    std::string url;        // its page, https
    std::string about;      // what it does, in the language asked; may be empty
    // What shows it is there (each may be empty).
    std::vector<std::string> nro;   // from the SD card's root
    std::string              module;        // its bl:link module
    bool                     integration = false;   // the Home Assistant integration's message

    bool operator==(const Entry&) const = default;
};

// The entries of `text` that go with the app `app` on a Switch 1 or 2, worded
// in `lang` ("fr"), else English. `*readable` false when the text is no such
// file or one of another `schema`: the list is then not to be used, which an
// empty list does not say. An entry of an unknown `kind`, without a name or an
// https address is left out.
std::vector<Entry> read(const std::string& text, const std::string& lang, const std::string& app, bool switch2,
                        bool* readable = nullptr);

// The copy every app shares, under `sd_root`.
std::string copy_file(const std::string& sd_root);

// The list to show: the copy's when it can be read, else `embedded`'s.
std::vector<Entry> load(const std::string& sd_root, const std::string& embedded, const std::string& lang,
                        const std::string& app, bool switch2);

// Whether the published list is to be asked again at `now`: no copy this
// build reads, or one read EVERY ago or more (or "later than now").
bool due(const std::string& sd_root, int64_t now);

// Keeps `text`, read from URL at `now`, as the copy. False, with why, when it
// is no list this build reads, when the copy there is of a newer `schema`
// (left as it is) or when the card refuses it.
bool keep(const std::string& sd_root, const std::string& text, int64_t now, std::string* why);

enum class State
{
    NONE,      // nothing shows it
    PRESENT,   // on the SD card, or its link asked for
    LINKED,    // allowed to use the link, or the integration set up
};

// What the console shows of `entry`. `integration`: the app has read the
// integration's retained message.
State state(const Entry& entry, const std::string& sd_root, bool integration);

}   // namespace works_with
