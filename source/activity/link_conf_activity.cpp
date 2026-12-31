// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "activity/link_conf_activity.hpp"

#include <cstdio>
#include <cstring>
#include <iterator>
#include <utility>
#include <vector>

#include <aurore/cadran/ui/cadran_list.hpp>

#include "action/clear_warning.hpp"
#include "action/link_conf_logic.hpp"
#include "action/link_seal_flow.hpp"
#include "activity/settings_activity.hpp"
#include "bl_net.h"
#include "kit_text.hpp"
#include "ui/ui.hpp"
#include "util/klog.hpp"
#include "util/paths.hpp"

using settings_lines::Line;
using settings_lines::Lines;

namespace
{
using After = std::function<void()>;

const BlLinkMqtt VERSIONS[] = { BlLinkMqtt_Auto, BlLinkMqtt_V5, BlLinkMqtt_V311 };

// The file as last read or saved: what every line shows, on this screen and on
// the advanced one over it. UI thread.
link_conf_logic::Loaded s_file;

void read_file() { s_file = link_conf_logic::load(paths::sd_root()); }

template <size_t N>
void set_text(char (&out)[N], const std::string& text)
{
    std::snprintf(out, N, "%s", text.c_str());
}

std::string version_text(BlLinkMqtt v)
{
    return kit_text::str(v == BlLinkMqtt_V5 ? "link/mqtt_v5" : v == BlLinkMqtt_V311 ? "link/mqtt_v311" : "link/mqtt_auto");
}

std::string shown(const char* value, const char* when_empty)
{
    return value[0] ? std::string(value) : kit_text::str(when_empty);
}

// Whether this change makes the console talk to a broker without TLS that was not accepted: the switch, the
// address, the port or TLS changed. A setting already in place is never asked about on its own.
bool asks_clear(const BlLinkConf& now, const BlLinkConf& next)
{
    if (!next.enabled || next.tls || !next.host[0] || bl_link_conf_clear_accepted(&next)) return false;
    return now.enabled != next.enabled || now.tls != next.tls || now.port != next.port || std::strcmp(now.host, next.host) != 0;
}

void save(const BlLinkConf& next, const After& after)
{
    std::string error;
    if (!link_conf_logic::save(paths::sd_root(), next, &error)) {
        klog::error("link", "the broker's settings not saved: {}", error);
        return ui::error(kit_text::str("link/error"), error);
    }
    klog::info("link", "the broker's settings saved (link {}, {})", next.enabled ? "on" : "off", next.tls ? "TLS" : "no TLS");
    link_seal_flow::settle();
    read_file();
    if (LinkConfActivity::hooks().changed) LinkConfActivity::hooks().changed();
    if (after) after();
}

// Saves what `apply` makes of the settings, once allowed, and calls `after`.
// Refused or not saved, they are as they were.
void change(const std::function<void(BlLinkConf&)>& apply, const After& after = {})
{
    if (s_file.newer) return ui::info(kit_text::str("link/newer", link_conf_logic::file(paths::sd_root())));
    const auto& hooks = LinkConfActivity::hooks();
    if (hooks.allowed && !hooks.allowed()) return klog::info("link", "a change of the broker's settings refused by the app");
    BlLinkConf next = s_file.conf;
    apply(next);
    if (!asks_clear(s_file.conf, next)) return save(next, after);
    clear_warning::broker(next.host, [next, after]() {
        BlLinkConf accepted = next;
        bl_link_conf_accept_clear(&accepted);
        save(accepted, after);
    });
}

// A text, kept when it passes `check` (a catalog key under "link/invalid/" says why not).
void ask(const char* title_key, const std::string& current, int max_len, std::function<std::string(const std::string&)> check,
         std::function<void(BlLinkConf&, const std::string&)> apply, After after)
{
    ui::prompt_text(kit_text::str(title_key), current, max_len,
                    [check = std::move(check), apply = std::move(apply), after = std::move(after)](const std::string& text) {
                        if (const std::string why = check(text); !why.empty()) return ui::error(kit_text::str("link/invalid/" + why));
                        change([&](BlLinkConf& next) { apply(next, text); }, after);
                    });
}

// The screen on top drawn again once a change that was asked about is saved.
std::function<void()> s_refresh;
void                  refresh_screen()
{
    if (s_refresh) s_refresh();
}

Line toggle(const char* id, const char* icon, const char* title, bool BlLinkConf::*field)
{
    return settings_lines::toggle(id, icon, kit_text::str(title), [field]() { return s_file.conf.*field; },
                                  [field](bool on) { change([&](BlLinkConf& next) { next.*field = on; }, refresh_screen); });
}

void choose_user(After after)
{
    const std::vector<std::string> options = { kit_text::str("link/user_enter"), kit_text::str("link/user_anonymous") };
    ui::pick(kit_text::str("link/user"), options, 0, [after = std::move(after)](int index) {
        if (index == 1) {
            change([](BlLinkConf& next) {
                next.username[0]     = '\0';
                bl_link_conf_set_password(&next, "");
                next.allow_anonymous = true;
            });
            return after();
        }
        ask("link/user_prompt", s_file.conf.username, BL_LINK_USER_MAX - 1,
            [](const std::string& t) { return t.empty() ? std::string("user_empty") : std::string(); },
            [](BlLinkConf& next, const std::string& t) {
                set_text(next.username, t);
                next.allow_anonymous = false;
            }, after);
    });
}

void choose_password(After after)
{
    const std::vector<std::string> options = { kit_text::str("link/password_enter"), kit_text::str("link/password_none") };
    ui::pick(kit_text::str("link/password"), options, 0, [after = std::move(after)](int index) {
        if (index == 1) {
            change([](BlLinkConf& next) { bl_link_conf_set_password(&next, ""); });
            return after();
        }
        ask("link/password_prompt", "", BL_LINK_PASS_MAX - 1, [](const std::string&) { return std::string(); },
            [](BlLinkConf& next, const std::string& t) { bl_link_conf_set_password(&next, t.c_str()); }, after);
    });
}

Lines main_lines()
{
    Line on = toggle("lc_enabled", "bolt", "link/enabled", &BlLinkConf::enabled);
    on.help     = "kit/setting_help/link";
    on.help_arg = link_conf_logic::file(paths::sd_root());

    Line host = settings_lines::value("lc_host", "server", kit_text::str("link/host"), []() { return shown(s_file.conf.host, "link/none"); }, [](After after) {
        ask("link/host_prompt", s_file.conf.host, BL_LINK_HOST_MAX - 1, link_conf_logic::check_host,
            [](BlLinkConf& next, const std::string& t) { set_text(next.host, t); }, std::move(after));
    });
    Line port = settings_lines::value("lc_port", "chip", kit_text::str("link/port"), []() { return std::to_string(s_file.conf.port); }, [](After after) {
        ask("link/port_prompt", std::to_string(s_file.conf.port), 5, [](const std::string& t) { return link_conf_logic::check_port(t, nullptr); },
            [](BlLinkConf& next, const std::string& t) {
                int to = next.port;
                link_conf_logic::check_port(t, &to);
                link_conf_logic::apply_port(next, to);
            }, std::move(after));
    });
    Line user = settings_lines::value("lc_user", "user", kit_text::str("link/user"), []() {
        const BlLinkConf& c = s_file.conf;
        return c.allow_anonymous && !c.username[0] ? kit_text::str("link/anonymous") : shown(c.username, "link/none");
    }, choose_user);
    Line password = settings_lines::value("lc_password", "key", kit_text::str("link/password"), []() {
        const BlLinkPassword state = bl_link_conf_password(&s_file.conf);
        return kit_text::str(state == BlLinkPassword_Locked ? "link/password_retype"
                             : state == BlLinkPassword_None ? "link/none" : "link/password_set");
    }, choose_password);
    Line name = settings_lines::value("lc_name", "pencil", kit_text::str("link/console_name"), []() { return shown(s_file.conf.console_name, "link/console_default"); }, [](After after) {
        ask("link/console_name_prompt", s_file.conf.console_name, BL_LINK_NAME_MAX - 1, link_conf_logic::check_name,
            [](BlLinkConf& next, const std::string& t) { set_text(next.console_name, t); }, std::move(after));
    });
    Line advanced = settings_lines::opens("lc_advanced", "settings", kit_text::str("link/advanced"), {}, []() {
        SettingsActivity::open({ .id = "link_advanced", .title = kit_text::str("link/advanced"), .lines = LinkConfActivity::advanced_lines() });
    });
    advanced.applies = []() { return !LinkConfActivity::hooks().advanced_elsewhere; };
    // Without TLS: said, with the way to accept it or to take that back.
    Line clear = settings_lines::value("lc_clear", "shield", kit_text::str("clear/line"), []() {
        return kit_text::str(bl_link_conf_clear_accepted(&s_file.conf) ? "clear/accepted" : "clear/not_accepted");
    }, [](After after) {
        if (s_file.newer) return ui::info(kit_text::str("link/newer", link_conf_logic::file(paths::sd_root())));
        if (bl_link_conf_clear_accepted(&s_file.conf)) {
            // Taken back, the link goes off: nothing more is sent in clear.
            ui::confirm_danger(kit_text::str("clear/broker_withdraw_ask"), kit_text::str("clear/withdraw"), [after]() {
                change([](BlLinkConf& next) {
                    bl_link_conf_forget_clear(&next);
                    klog::info("link", "the acceptance of a broker without TLS taken back, the link off");
                    next.enabled = false;
                }, after);
            });
            return;
        }
        if (LinkConfActivity::hooks().allowed && !LinkConfActivity::hooks().allowed()) return;
        clear_warning::broker(s_file.conf.host, [after]() {
            BlLinkConf next = s_file.conf;
            bl_link_conf_accept_clear(&next);
            save(next, after);
        });
    });
    clear.applies = []() { return s_file.conf.enabled && !s_file.conf.tls && s_file.conf.host[0]; };
    return { on, host, port, toggle("lc_tls", "lock", "link/tls", &BlLinkConf::tls), clear, user, password, name, advanced };
}
}   // namespace

LinkConfActivity::Hooks& LinkConfActivity::hooks()
{
    static Hooks h;
    return h;
}

std::string LinkConfActivity::summary(const char** color)
{
    const auto s = link_conf_logic::summarize(link_conf_logic::load(paths::sd_root()).conf);
    if (color) *color = s.key == "link/summary/on" ? "cadran/teal" : "cadran/text2";
    std::string said = s.arg.empty() ? kit_text::str(s.key) : kit_text::str(s.key, s.arg);
    if (s.clear) {
        if (color) *color = "cadran/amber";
        said += " · " + kit_text::str("clear/pill");
    }
    return said;
}

Lines LinkConfActivity::advanced_lines()
{
    read_file();
    Line version = settings_lines::value("lc_mqtt", "chip", kit_text::str("link/mqtt_version"), []() { return version_text(s_file.conf.mqtt_version); }, [](After after) {
        std::vector<std::string> labels;
        int selected = 0;
        for (size_t i = 0; i < std::size(VERSIONS); i++) {
            labels.push_back(version_text(VERSIONS[i]));
            if (VERSIONS[i] == s_file.conf.mqtt_version) selected = (int)i;
        }
        ui::pick(kit_text::str("link/mqtt_version"), labels, selected, [after = std::move(after)](int index) {
            change([index](BlLinkConf& next) { next.mqtt_version = VERSIONS[index]; });
            after();
        });
    });
    Line topics = settings_lines::value("lc_topic_prefix", "upload", kit_text::str("link/topic_prefix"), []() { return std::string(s_file.conf.topic_prefix); }, [](After after) {
        ask("link/topic_prefix_prompt", s_file.conf.topic_prefix, BL_LINK_PREFIX_MAX - 1, link_conf_logic::check_prefix,
            [](BlLinkConf& next, const std::string& t) { set_text(next.topic_prefix, t); }, std::move(after));
    });
    Line discovery = settings_lines::value("lc_discovery_prefix", "search", kit_text::str("link/discovery_prefix"), []() { return std::string(s_file.conf.discovery_prefix); }, [](After after) {
        ask("link/discovery_prefix_prompt", s_file.conf.discovery_prefix, BL_LINK_PREFIX_MAX - 1, link_conf_logic::check_prefix,
            [](BlLinkConf& next, const std::string& t) { set_text(next.discovery_prefix, t); }, std::move(after));
    });
    return { version, topics, discovery };
}

void LinkConfActivity::onContentAvailable()
{
    read_file();
    klog::info("link", "broker's settings opened (link {}, file {})", s_file.conf.enabled ? "on" : "off",
               s_file.newer ? "of a newer version" : s_file.found ? "read" : "not there yet");
    if (auto* frame = dynamic_cast<aurore::AppletFrame*>(this->getContentView())) frame->setTitle(kit_text::str("link/title"));
    // What needs saying above the lines: a newer file, or a sealed password
    // this console cannot open (to type again on its line).
    const auto warn = [this](const std::string& text) {
        auto* label = new aurore::Label();
        label->setText(text);
        label->setSingleLine(false);
        label->setFontSize(18);
        label->setMarginBottom(16);
        label->setThemeColor("textColor", "cadran/amber");
        this->list->addView(label);
    };
    if (s_file.newer) warn(kit_text::str("link/newer", link_conf_logic::file(paths::sd_root())));
    else if (bl_link_conf_password(&s_file.conf) == BlLinkPassword_Locked) {
        klog::warn("link", "the broker's password is sealed and cannot be opened on this console: to type again");
        warn(kit_text::str("link/password_locked"));
    }
    // Not encrypted: said above the lines too, and why linked consoles stop on a public broker.
    this->clear_note = new aurore::Label();
    this->clear_note->setSingleLine(false);
    this->clear_note->setFontSize(18);
    this->clear_note->setMarginBottom(16);
    this->clear_note->setThemeColor("textColor", "cadran/amber");
    this->list->addView(this->clear_note);
    this->rows = std::make_unique<settings_rows::Rows>(this->list.getView(), main_lines());
    this->rows->set_on_change([this]() { this->say_clear(); });
    s_refresh = ui::guarded(this->alive, [this]() {
        this->rows->refresh();
        this->say_clear();
    });
    this->say_clear();
    cadran::List(this->list, this->list).apply(this->rows->icons());
    if (aurore::View* first = this->rows->cell("lc_enabled")) aurore::Application::giveFocus(first);
}

void LinkConfActivity::onResume()
{
    aurore::Activity::onResume();
    if (this->rows) this->rows->refresh();
    this->say_clear();
}

void LinkConfActivity::say_clear()
{
    if (!this->clear_note) return;
    const BlLinkConf& c = s_file.conf;
    const bool        clear = c.enabled && !c.tls && c.host[0];
    this->clear_note->setVisibility(clear ? aurore::Visibility::VISIBLE : aurore::Visibility::GONE);
    if (!clear) return;
    this->clear_note->setText(kit_text::str("clear/broker_sentence"));
    // Whether it is on the Internet takes the resolver: asked off the UI thread, said once known.
    ui::in_background("Broker address", [this, host = std::string(c.host), alive = std::weak_ptr<bool>(this->alive)]() {
        if (bl_net_host_local(host.c_str()) != 0 || ui::quitting()) return;
        aurore::sync(ui::guarded(alive, [this]() {
            if (this->clear_note) this->clear_note->setText(kit_text::str("clear/broker_sentence") + " " + kit_text::str("clear/sync_stopped"));
        }));
    });
}
