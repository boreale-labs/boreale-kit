// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "action/link_conf_logic.hpp"

#include <cctype>
#include <cstdlib>
#include <cstring>

#include "util/paths.hpp"
#include "util/secret_box.hpp"

namespace link_conf_logic
{

std::string file(const std::string& sd_root)
{
    std::string root = sd_root;
    if (root.empty() || root.back() != '/') root += '/';
    return root + BL_LINK_CONF_FILE;
}

namespace
{
bool into(const std::optional<std::string>& value, char* out, size_t cap)
{
    if (!value || value->size() >= cap) return false;
    std::memcpy(out, value->c_str(), value->size() + 1);
    return true;
}

bool seal_password(void*, const char* clear, char* box, size_t cap) { return into(secret_box::seal_shared(clear), box, cap); }
bool open_password(void*, const char* box, char* clear, size_t cap) { return into(secret_box::open_shared(box), clear, cap); }
}   // namespace

const BlLinkKey* key()
{
    static const BlLinkKey k = { seal_password, open_password, nullptr };
    return &k;
}

Loaded load(const std::string& sd_root)
{
    Loaded l;
    bl_link_conf_defaults(&l.conf);
    std::string text;
    l.found = paths::read_file(file(sd_root), text);
    if (l.found) bl_link_conf_parse(&l.conf, text.data(), text.size());
    bl_link_conf_unlock(&l.conf, key());
    l.newer = l.found && !bl_link_conf_may_write(&l.conf);
    return l;
}

bool save(const std::string& sd_root, const BlLinkConf& conf, std::string* error)
{
    if (!bl_link_conf_may_write(&conf)) {
        if (error) *error = "link.conf left as it is: written by a newer version";
        return false;
    }
    std::string text(4096, '\0');
    const size_t n = bl_link_conf_write(&conf, &text[0], text.size());
    if (n == 0) {
        if (error) *error = "the settings do not fit";
        return false;
    }
    text.resize(n);
    const std::string path = file(sd_root);
    paths::ensure_dir(path.substr(0, path.rfind('/')));
    return paths::atomic_write(path, text, error);
}

Verdict judge(const Readers& r)
{
    if (r.switch2) return Verdict::Keep;
    if (r.deaf || r.agent == Agent::Older) return Verdict::Clear;
    if (!r.listed || r.agent == Agent::Stopped || r.agent == Agent::NoAnswer) return Verdict::Keep;
    return Verdict::Seal;
}

Settled settle(const std::string& sd_root, Verdict verdict, std::string* error)
{
    if (verdict == Verdict::Keep) return Settled::Nothing;
    Loaded l = load(sd_root);
    if (!l.found || l.newer) return Settled::Nothing;
    const BlLinkPassword state = bl_link_conf_password(&l.conf);
    if (verdict == Verdict::Seal) {
        if (state != BlLinkPassword_Clear) return Settled::Nothing;
        if (!bl_link_conf_seal(&l.conf, key())) {
            if (error) *error = "the password could not be sealed";
            return Settled::Failed;
        }
        return save(sd_root, l.conf, error) ? Settled::Sealed : Settled::Failed;
    }
    if (state != BlLinkPassword_Sealed) return Settled::Nothing;
    const std::string clear = l.conf.password;   // set_password() cannot take its own buffer
    bl_link_conf_set_password(&l.conf, clear.c_str());
    return save(sd_root, l.conf, error) ? Settled::Cleared : Settled::Failed;
}

namespace
{
bool plain(const std::string& s)
{
    for (unsigned char c : s)
        if (c <= ' ' || c == 0x7f) return false;
    return true;
}
}   // namespace

std::string check_host(const std::string& host)
{
    if (host.empty()) return "host_empty";
    if (host.size() >= BL_LINK_HOST_MAX) return "host_long";
    if (!plain(host)) return "host_space";
    return "";
}

std::string check_port(const std::string& text, int* port)
{
    if (text.empty() || text.size() > 5) return "port";
    for (unsigned char c : text)
        if (!std::isdigit(c)) return "port";
    const int value = std::atoi(text.c_str());
    if (value < 1 || value > 65535) return "port";
    if (port) *port = value;
    return "";
}

void apply_port(BlLinkConf& conf, int port)
{
    if (port == 8883 && conf.port != 8883) conf.tls = true;
    conf.port = (uint16_t)port;
}

std::string check_prefix(const std::string& prefix)
{
    if (prefix.empty()) return "prefix_empty";
    if (prefix.size() >= BL_LINK_PREFIX_MAX) return "prefix_long";
    if (!plain(prefix) || prefix.find_first_of("#+") != std::string::npos || prefix.front() == '/' || prefix.back() == '/')
        return "prefix";
    return "";
}

std::string check_name(const std::string& name)
{
    if (name.size() >= BL_LINK_NAME_MAX) return "name_long";
    return "";
}

Summary summarize(const BlLinkConf& conf)
{
    if (!conf.enabled) return { "link/summary/off", "" };
    if (!conf.host[0]) return { "link/summary/not_set", "" };
    if (bl_link_conf_password(&conf) == BlLinkPassword_Locked) return { "link/summary/password", "" };
    return { "link/summary/on", std::string(conf.host) + ":" + std::to_string(conf.port), !conf.tls };
}

}   // namespace link_conf_logic
