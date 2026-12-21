// InitErrorActivity — root Activity when what the app needs from the console
// cannot be opened (typically: no custom firmware). One-shot screen; B exits
// the app. It says the result the app gives, the firmware and Atmosphère. An
// app that says it its own way gives "<app id>/kit/init_error/headline" and
// "…/body" (kit_text.hpp).
// Copyright (C) 2026 JigSawFr, (C) 2026 Taylor.  GPLv3-or-later (see LICENSE).
#pragma once

#include <aurore.hpp>

#include "core/nx_types.h"

class InitErrorActivity : public aurore::Activity
{
  public:
    CONTENT_FROM_XML_RES("activity/init_error.xml");

    // `failure`: what the app's start-up probe answered.
    explicit InitErrorActivity(Result failure) : result(failure) {}

    void onContentAvailable() override;

  private:
    AURORE_BIND(aurore::Label, headline,   "error_headline");
    AURORE_BIND(aurore::Label, body,       "error_body");
    AURORE_BIND(aurore::Label, error_code, "error_code");
    AURORE_BIND(aurore::Label, error_fw,   "error_fw");

    Result result;
};
