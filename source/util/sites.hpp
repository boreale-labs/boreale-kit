// sites — Boréale's sites, as an app shows them: the menu boreale-site publishes
// for its simulators (simulator/sites.json, which the app copies to
// resources/boreale/sites.json), its groups, addresses, states and words in the
// 15 languages. No address is written in the kit: a site added there shows up
// with the app's next build. Plain C++ so the host tests can run it (tests/sites).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <string>
#include <vector>

namespace sites
{

struct Site
{
    std::string key;     // "bivouac"
    std::string name;    // "Bivouac"
    std::string url;     // "https://bivouac.boreale.dev/"
    std::string about;   // what it is for, in a sentence; may be empty
    std::string state;   // "Preview", "Draft", "Coming soon"; "" when out
};

struct Group
{
    std::string       title;   // for Boréale itself, the sites' heading ("sites_label")
    std::vector<Site> sites;
};

// The groups of `text`, worded in `lang` ("fr"), English for what it lacks.
// Empty when the text is no such file or one of a newer `schema`. A site
// without a name or an https address is left out.
std::vector<Group> read(const std::string& text, const std::string& lang);

// `url` with what tells the site's counter where the visit came from: an
// app's QR code (`source` is the app's id). Only on boreale.dev and its
// subdomains: any other address is given back as it is.
std::string tracked(const std::string& url, const std::string& source);

}   // namespace sites
