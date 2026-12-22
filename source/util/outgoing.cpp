// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/outgoing.hpp"

#include <utility>

#include "bl_link_conf.h"
#include "util/paths.hpp"

namespace outgoing
{

namespace
{
std::vector<std::function<std::vector<privacy::Word>()>> s_words;
std::vector<std::function<std::string(const std::string&)>> s_rules;

std::vector<privacy::Word> known()
{
    std::vector<privacy::Word> out;
    std::string text;
    if (paths::read_file(paths::sd_root() + "/" BL_LINK_CONF_FILE, text)) {
        BlLinkConf conf;
        bl_link_conf_defaults(&conf);
        bl_link_conf_parse(&conf, text.data(), text.size());
        out.push_back({ conf.host, "<broker>" });
        out.push_back({ conf.console_id, "<id>" });
    }
    for (const auto& words : s_words)
        for (privacy::Word& w : words()) out.push_back(std::move(w));
    return out;
}

std::string clean_with(const std::string& text, const std::vector<privacy::Word>& words)
{
    std::string out = privacy::hide(text, words);
    for (const auto& rule : s_rules) out = rule(out);
    return out;
}
}   // namespace

std::string clean(const std::string& text) { return clean_with(text, known()); }

void clean(std::vector<log_upload::Part>& parts)
{
    const std::vector<privacy::Word> words = known();
    for (log_upload::Part& p : parts) p.content = clean_with(p.content, words);
}

void add_words(std::function<std::vector<privacy::Word>()> words) { s_words.push_back(std::move(words)); }
void add_rule(std::function<std::string(const std::string& text)> rule) { s_rules.push_back(std::move(rule)); }

}   // namespace outgoing
