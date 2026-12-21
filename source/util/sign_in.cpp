// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/sign_in.hpp"

#include <algorithm>

#include <aurore/cadran/util/safe_text.hpp>
#include <aurore/cadran/util/text.hpp>
#include <aurore/cadran/util/utf8.hpp>

#include "util/klog.hpp"

namespace sign_in
{

namespace
{
constexpr size_t MAX_URL = 512;   // a QR code still read from a sofa
constexpr const char* ALPHABET = "23456789ABCDEFGHJKLMNPQRSTUVWXYZ";

bool is_https(const std::string& url)
{
    return url.size() > 8 && url.size() <= MAX_URL && url.starts_with("https://") &&
           std::all_of(url.begin(), url.end(), [](unsigned char c) { return c > 0x20 && c < 0x7F; });
}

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
        case Outcome::INSECURE:    return Phase::INSECURE;
        case Outcome::KEY_CHANGED: return Phase::KEY_CHANGED;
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
        case Phase::INSECURE:            return "insecure";
        case Phase::KEY_CHANGED:         return "key changed";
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
        else if (phase == Phase::KEY_CHANGED) klog::error("sign-in", "the server's key is not the one kept");
        else klog::warn("sign-in", "ended: {}{}{}", name(phase), state.detail.empty() ? "" : ": ", state.detail);
        if (phase == Phase::APPROVED) state.keep = started.keep;
        say(phase);
        return state;
    };

    klog::info("sign-in", "attempt started{}", invited ? " with an invitation" : "");
    say(invited ? Phase::CHECKING_INVITATION : Phase::CONNECTING);
    started = start(request);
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
        if (reply.outcome == Outcome::UNREACHABLE && ++silent < MAX_SILENT) {
            klog::warn("sign-in", "no answer ({} of {}): {}", silent, MAX_SILENT, reply.detail);
            if (!state.retrying) {
                state.retrying = true;
                say(state.phase);
            }
            wait = interval;
            continue;
        }
        if (reply.outcome != Outcome::PENDING && reply.outcome != Outcome::SLOW_DOWN) return settle(reply);
        silent = 0;
        if (reply.outcome == Outcome::SLOW_DOWN && reply.wait <= 0) interval = std::min(interval + 5, 60);
        wait = reply.wait > 0 ? std::min(reply.wait, 60) : interval;
        // Still open with an invitation: this server wants an approval all the same.
        const bool back = state.retrying;
        state.retrying  = false;
        if (reply.outcome == Outcome::PENDING) invited = false;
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
    if (offer->code.empty() || !is_https(offer->address)) return false;
    if (!is_https(offer->qr)) offer->qr = offer->address;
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

std::string initial(const std::string& name)
{
    const std::string clean = text::trim_space(safe_text::clean(name, 128, false));
    if (clean.empty()) return "?";
    uint32_t     cp = 0;
    const size_t n = utf8::decode(clean, 0, &cp);
    return text::capitalise_ascii(clean.substr(0, n));
}

int minutes_left(int64_t deadline, int64_t now)
{
    const int64_t left = deadline - now;
    return left < 60 ? 0 : (int)((left + 59) / 60);
}

}   // namespace sign_in
