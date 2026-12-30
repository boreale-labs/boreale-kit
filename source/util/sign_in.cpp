// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/sign_in.hpp"

#include <algorithm>

#include <aurore/cadran/util/safe_text.hpp>
#include <aurore/cadran/util/text.hpp>

#include "util/https_url.hpp"
#include "util/klog.hpp"

namespace sign_in
{

namespace
{
constexpr const char* ALPHABET = "23456789ABCDEFGHJKLMNPQRSTUVWXYZ";

// The phase an answer leads to; `early`: the code had time left.
Phase phase_of(Outcome outcome, bool invited, bool early)
{
    switch (outcome) {
        case Outcome::PENDING:
        case Outcome::SLOW_DOWN:   return Phase::WAITING;
        case Outcome::APPROVED:    return Phase::APPROVED;
        case Outcome::DENIED:      return invited ? Phase::INVITATION_REFUSED : Phase::DENIED;
        case Outcome::EXPIRED:     return invited ? Phase::INVITATION_REFUSED : Phase::EXPIRED;
        case Outcome::GONE:        return invited ? Phase::INVITATION_REFUSED : early ? Phase::DENIED : Phase::EXPIRED;
        case Outcome::UNREACHABLE: return Phase::UNREACHABLE;
        case Outcome::MAINTENANCE: return Phase::MAINTENANCE;
        case Outcome::INSECURE:    return Phase::INSECURE;
        case Outcome::INSECURE_PAGE: return Phase::INSECURE_PAGE;
        case Outcome::KEY_CHANGED: return Phase::KEY_CHANGED;
        case Outcome::AGREEMENT:   return Phase::AGREEMENT;
        case Outcome::OUTDATED:    return Phase::OUTDATED;
        case Outcome::FAILED:      break;
    }
    return Phase::FAILED;
}
}   // namespace

const char* name(Phase phase)
{
    switch (phase) {
        case Phase::CONNECTING:          return "connecting";
        case Phase::CHECKING_INVITATION: return "checking the invitation";
        case Phase::WAITING:             return "waiting";
        case Phase::APPROVED:            return "approved";
        case Phase::DENIED:              return "denied";
        case Phase::EXPIRED:             return "expired";
        case Phase::INVITATION_REFUSED:  return "invitation refused";
        case Phase::UNREACHABLE:         return "unreachable";
        case Phase::MAINTENANCE:         return "server in maintenance";
        case Phase::INSECURE:            return "insecure";
        case Phase::INSECURE_PAGE:       return "approval page not https";
        case Phase::KEY_CHANGED:         return "key changed";
        case Phase::AGREEMENT:           return "terms to answer";
        case Phase::NOT_AGREED:          return "terms refused";
        case Phase::OUTDATED:            return "app too old for the terms";
        case Phase::FAILED:              break;
    }
    return "failed";
}

bool settled(Phase phase)
{
    return phase != Phase::CONNECTING && phase != Phase::CHECKING_INVITATION && phase != Phase::WAITING;
}

State run(const std::function<Started(const Request&)>& start, const Request& request, const Clock& clock,
          const std::function<void(const State&)>& publish)
{
    bool  invited = !request.invitation.empty();
    State state;
    const auto say = [&](Phase phase) {
        if (phase != state.phase) klog::debug("sign-in", "{} -> {}", name(state.phase), name(phase));
        state.phase = phase;
        publish(state);
    };
    Started    started;
    const auto settle = [&](const Reply& reply) {
        const bool early = clock.now() < state.deadline;
        state.retrying  = false;
        state.detail    = safe_text::clean(reply.detail, 200, false);
        state.known_key = safe_text::clean(reply.known_key, 40, false);
        state.seen_key  = safe_text::clean(reply.seen_key, 40, false);
        const Phase phase = phase_of(reply.outcome, invited, early);
        if (phase == Phase::APPROVED) klog::info("sign-in", "approved");
        else if (phase == Phase::AGREEMENT) klog::info("sign-in", "the server asks for an agreement first: no code yet");
        else if (phase == Phase::KEY_CHANGED) klog::error("sign-in", "the server's key is not the one kept");
        else klog::warn("sign-in", "ended: {}{}{}", name(phase), state.detail.empty() ? "" : ": ", state.detail);
        if (phase == Phase::APPROVED) state.keep = started.keep;
        say(phase);
        return state;
    };

    klog::info("sign-in", "attempt started{}", invited ? " with an invitation" : "");
    say(invited ? Phase::CHECKING_INVITATION : Phase::CONNECTING);
    started = start(request);
    if (started.reply.outcome == Outcome::AGREEMENT) {
        if (!started.terms || started.terms->ask.empty()) {
            Reply bad;
            bad.detail = "terms without a line";
            return settle(bad);
        }
        state.terms = std::move(started.terms);
        klog::debug("sign-in", "terms: required [{}], proposed [{}], not read [{}]", sharing::names(state.terms->required),
                    sharing::names(state.terms->proposed), sharing::names(state.terms->unread));
    }
    if (started.reply.outcome != Outcome::PENDING) return settle(started.reply);
    if (!started.ask || !started.keep || !sanitize(&started.offer)) {
        Reply bad;
        bad.detail = "unexpected answer";
        return settle(bad);
    }
    state.offer    = started.offer;
    state.deadline = clock.now() + state.offer.expires_in;
    int interval   = state.offer.interval;
    klog::debug("sign-in", "code obtained: asked about every {} s for {} s, key to compare {}", interval,
                state.offer.expires_in, !state.offer.fingerprint.empty());

    // An invitation is accepted at the first question: no code to show, no wait.
    int wait = invited ? 0 : interval;
    if (!invited) say(Phase::WAITING);
    int silent = 0;
    for (int asked = 1;; asked++) {
        const int64_t left = state.deadline - clock.now();
        if (left <= 0) return settle({ .outcome = Outcome::EXPIRED });
        if (wait > 0 && !clock.sleep((int)std::min<int64_t>(wait, left))) {
            klog::info("sign-in", "given up while {}", name(state.phase));
            return state;
        }
        const Reply reply = started.ask();
        klog::verbose("sign-in", "question {}: outcome {}", asked, (int)reply.outcome);
        const bool closed = reply.outcome == Outcome::MAINTENANCE;   // the code still counts, as long as it lasts
        if (closed || (reply.outcome == Outcome::UNREACHABLE && ++silent < MAX_SILENT)) {
            if (closed) klog::info("sign-in", "the server is in maintenance: asked again in {} s", MAINTENANCE_EVERY);
            else klog::warn("sign-in", "no answer ({} of {}): {}", silent, MAX_SILENT, reply.detail);
            if (!state.retrying) {
                state.retrying = true;
                say(state.phase);
            }
            wait = closed ? MAINTENANCE_EVERY : interval;
            continue;
        }
        if (reply.outcome != Outcome::PENDING && reply.outcome != Outcome::SLOW_DOWN) return settle(reply);
        silent = 0;
        if (reply.outcome == Outcome::SLOW_DOWN && reply.wait <= 0) interval = std::min(interval + 5, 60);
        wait = reply.wait > 0 ? std::min(reply.wait, 60) : interval;
        // Still open with an invitation: this server wants an approval all the same.
        bool back      = state.retrying;
        state.retrying = false;
        if (reply.outcome == Outcome::PENDING) {
            invited = false;
            // The server's own word on its code: the count starts again from it.
            if (reply.left >= 0) {
                const int64_t deadline = clock.now() + std::min(reply.left, 3600);
                if (!state.counted || deadline != state.deadline) klog::verbose("sign-in", "the server leaves the code {} s", reply.left);
                back           = back || !state.counted || deadline + 2 < state.deadline || deadline > state.deadline + 2;
                state.counted  = true;
                state.deadline = deadline;
            }
            if (reply.seen != state.seen) {
                klog::info("sign-in", "{}", reply.seen ? "the code was given on the server's side: to be approved there" : "the code is waited for again");
                state.seen = reply.seen;
                back       = true;
            }
        }
        const Phase phase = invited ? Phase::CHECKING_INVITATION : Phase::WAITING;
        if (back || phase != state.phase) say(phase);
    }
}

bool sanitize(Offer* offer)
{
    offer->code        = safe_text::clean(offer->code, 48, false);
    offer->fingerprint = safe_text::clean(offer->fingerprint, 40, false);
    offer->interval    = std::clamp(offer->interval, 1, 60);
    offer->expires_in  = std::clamp(offer->expires_in, 1, 3600);
    if (offer->code.empty() || !https_url::is(offer->address)) return false;
    if (!https_url::is(offer->qr)) offer->qr = offer->address;
    return true;
}

std::string invitation_code(const std::string& typed)
{
    std::string symbols;
    for (char c : typed) {
        if (c == ' ' || c == '-') continue;
        if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
        if (std::string(ALPHABET).find(c) == std::string::npos) return "";
        symbols += c;
    }
    if (symbols.size() < 16 || symbols.size() > 32) return "";
    std::string out;
    for (size_t i = 0; i < symbols.size(); i++) {
        if (i && i % 4 == 0) out += '-';
        out += symbols[i];
    }
    return out;
}

std::string device_name(const std::string& typed)
{
    return text::trim_space(safe_text::clean(text::trim_space(typed), DEVICE_MAX, false));
}

std::string clock_left(int64_t deadline, int64_t now)
{
    const int64_t left = std::max<int64_t>(deadline - now, 0);
    const int64_t s = left % 60;
    return std::to_string(left / 60) + (s < 10 ? ":0" : ":") + std::to_string(s);
}

float share_left(int64_t deadline, int64_t now, int expires_in)
{
    if (expires_in <= 0) return 0;
    return std::clamp((float)(deadline - now) / (float)expires_in, 0.0f, 1.0f);
}

}   // namespace sign_in
