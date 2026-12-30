// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "action/github_login_flow.hpp"

#include <chrono>
#include <memory>
#include <utility>

#include "activity/sign_in_activity.hpp"
#include "kit_text.hpp"
#include "ui/ui.hpp"
#include "util/github_auth.hpp"
#include "util/klog.hpp"

namespace github_login_flow
{

namespace
{
sign_in::Outcome outcome_of(github_auth::Poll result)
{
    switch (result) {
        case github_auth::Poll::Token:    return sign_in::Outcome::APPROVED;
        case github_auth::Poll::Pending:  return sign_in::Outcome::PENDING;
        case github_auth::Poll::SlowDown: return sign_in::Outcome::SLOW_DOWN;
        case github_auth::Poll::Expired:  return sign_in::Outcome::EXPIRED;
        case github_auth::Poll::Denied:   return sign_in::Outcome::DENIED;
        case github_auth::Poll::Offline:  return sign_in::Outcome::UNREACHABLE;
        case github_auth::Poll::Failed:   break;
    }
    return sign_in::Outcome::FAILED;
}

// Asks GitHub for a code, then about it: the token stays with the attempt
// until the screen has it kept.
sign_in::Started start(const sign_in::Request&)
{
    sign_in::Started        s;
    github_auth::DeviceCode code;
    s.reply.outcome = outcome_of(github_auth::start(&code, &s.reply.detail));
    s.offer = { .code = code.user_code, .address = code.verification_uri, .interval = code.interval, .expires_in = code.expires_in };
    auto token = std::make_shared<std::string>();
    s.ask = [code, token]() {
        sign_in::Reply reply;
        reply.outcome = outcome_of(github_auth::poll(code, token.get(), &reply.detail));
        return reply;
    };
    s.keep = [token](std::string* why) { return github_auth::save_token(*token, why); };
    return s;
}
}   // namespace

void sign_in(std::function<void()> done)
{
    klog::info("github", "sign-in asked");
    SignInActivity::Service service;
    service.server     = "GitHub";
    service.address    = "github.com";
    service.icon       = "code";
    service.note       = kit_text::str("github/code_note");
    service.code_typed = true;
    service.start      = sign_in::resumable("github", "", start, []() {
        return (int64_t)std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    });
    service.done       = [done = std::move(done)](bool signed_in) {
        if (signed_in && done) done();
    };
    SignInActivity::show(std::move(service));
}

void open(std::function<void()> done)
{
    if (github_auth::token().empty()) {
        sign_in(done);
        return;
    }
    ui::confirm(kit_text::str("github/sign_out_body"), kit_text::str("github/sign_out"), [done]() {
        github_auth::forget_token();
        klog::info("github", "signed out in every Boreale app, token forgotten");
        ui::notify(kit_text::str("github/signed_out"));
        if (done) done();
    }, nullptr, true);
}

}   // namespace github_login_flow
