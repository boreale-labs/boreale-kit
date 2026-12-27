// Copyright (C) 2026 JigSawFr, (C) 2026 Taylor.  GPLv3-or-later (see LICENSE).
#include "core/sys_platform.h"
#include "activity/init_error_activity.hpp"

#include <format>

#include "app_id.h"
#include "core/sysinfo.h"
#include "kit_text.hpp"
#include "ui/ui.hpp"
#include "util/klog.hpp"

using namespace aurore::literals;

void InitErrorActivity::onContentAvailable()
{
    klog::error("init_error", "shown: the start-up probe answered 0x{:08X}", (unsigned)this->result);
    if (auto* frame = dynamic_cast<aurore::AppletFrame*>(this->getContentView())) frame->setTitle(APP_NAME);
    this->headline->setText(kit_text::str("init_error/headline"));
    this->body->setText(kit_text::str("init_error/body"));
    // No Help & diagnostics here to send a report from.
    this->error_code->setText(ui::rc_text(this->result, false));

    SysInfo si;
    sysinfo_get(&si);
    const std::string fw = ui::hos_text(si.hos_version);
    std::string ams = si.ams_valid ? std::format("{}.{}.{}", si.ams_major, si.ams_minor, si.ams_micro)
                                   : "cadran/common/unavailable"_i18n;
    this->error_fw->setText(sys_platform_get_is_switch2() ? ui::fw_text(si)
                                                          : kit_text::str("init_error/firmware", fw, ams, ui::storage_short(si)));
    klog::debug("init_error", "firmware {}, Atmosphère {}", fw, ams);

    this->getContentView()->registerAction("hints/exit"_i18n, aurore::BUTTON_B, [](aurore::View*) {
        klog::info("init_error", "B: quitting");
        aurore::Application::quit();
        return true;
    });
}
