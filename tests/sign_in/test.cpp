// Host tests for source/util/sign_in.cpp: one attempt from start to end
// against a scripted server and a clock that only moves when waited on, what
// each answer leads to, and the texts typed or received.
#include "check.h"

#include <string>
#include <vector>

#include "util/klog.hpp"
#include "util/sign_in.hpp"

using namespace sign_in;

static std::string g_log;
static void sink(char level, const char*, const std::string& text, std::time_t, int) { g_log += level + text + "\n"; }

namespace
{
const Offer OFFER{ .code = "KQ4M-7TXD", .address = "https://shelf.example.org/pair",
                   .qr = "https://shelf.example.org/pair?code=KQ4M-7TXD", .fingerprint = "3F9A 1C07 B2E4 55D0",
                   .interval = 5, .expires_in = 600 };

struct Run
{
    State              end;
    std::vector<Phase> phases;     // as published, repeats kept
    std::vector<int>   waits;
    int                asked = 0;
    bool               retried = false;
};

// `answers` in order, then PENDING for ever; given up after `max_waits`.
Run play(std::vector<Reply> answers, const std::string& invitation = "", Reply first = { .outcome = Outcome::PENDING },
         const Offer& offer = OFFER, size_t max_waits = 1000)
{
    Run     r;
    int64_t now = 1000;
    Clock   clock{ [&]() { return now; },
                 [&](int s) {
                     r.waits.push_back(s);
                     now += s;
                     return r.waits.size() <= max_waits;
                 } };
    r.end = run(
        [&](const Request& request) {
            CHECK(request.invitation == invitation && request.device == "Salon");
            return Started{ first, offer, [&]() -> Reply {
                               const size_t i = (size_t)r.asked++;
                               return i < answers.size() ? answers[i] : Reply{ .outcome = Outcome::PENDING };
                           },
                           [](std::string*) { return true; } };
        },
        { "Salon", invitation }, clock,
        [&](const State& s) {
            r.phases.push_back(s.phase);
            r.retried = r.retried || s.retrying;
        });
    return r;
}

Phase after(Outcome o, const std::string& invitation = "")
{
    return play({ { .outcome = o } }, invitation).end.phase;
}
const std::string INVITATION = "MZ7Q-4KHP-XW2N-8TRD";
}   // namespace

int main()
{
    klog::install(sink, 4);

    // Approved after two questions, 5 s apart; the code shown meanwhile.
    Run r = play({ { .outcome = Outcome::PENDING }, { .outcome = Outcome::APPROVED } });
    CHECK((r.phases == std::vector<Phase>{ Phase::CONNECTING, Phase::WAITING, Phase::APPROVED }));
    CHECK((r.waits == std::vector<int>{ 5, 5 }));
    CHECK(r.end.offer.code == "KQ4M-7TXD" && r.end.deadline == 1600);
    CHECK(r.end.keep && !play({ { .outcome = Outcome::DENIED } }).end.keep);   // only an approved one is kept

    // What each answer leads to.
    CHECK(after(Outcome::DENIED) == Phase::DENIED);
    CHECK(after(Outcome::EXPIRED) == Phase::EXPIRED);
    CHECK(after(Outcome::GONE) == Phase::DENIED);   // the code had time left
    CHECK(after(Outcome::INSECURE) == Phase::INSECURE);
    CHECK(after(Outcome::INSECURE_PAGE) == Phase::INSECURE_PAGE);
    CHECK(after(Outcome::FAILED) == Phase::FAILED);
    r = play({ { .outcome = Outcome::KEY_CHANGED, .known_key = "3F9A 1C07 B2E4 55D0", .seen_key = "90AB 11C2 7D3E 0F44" } });
    CHECK(r.end.phase == Phase::KEY_CHANGED && r.end.known_key == "3F9A 1C07 B2E4 55D0" && r.end.seen_key == "90AB 11C2 7D3E 0F44");

    // The same at the start, before any code: nothing is asked.
    for (Outcome o : { Outcome::UNREACHABLE, Outcome::INSECURE, Outcome::INSECURE_PAGE, Outcome::KEY_CHANGED, Outcome::FAILED }) {
        r = play({}, "", { .outcome = o, .detail = "why\nnot" });
        CHECK(settled(r.end.phase) && r.asked == 0 && r.waits.empty() && r.end.detail == "why not");
    }

    // Never answered: ends with the code, the last wait cut to it, and is not asked past it.
    Offer brief = OFFER;
    brief.expires_in = 12;
    r = play({}, "", { .outcome = Outcome::PENDING }, brief);
    CHECK(r.end.phase == Phase::EXPIRED && (r.waits == std::vector<int>{ 5, 5, 2 }));
    // A server that only says the code is gone, at its end: it expired.
    r = play({ { .outcome = Outcome::PENDING }, { .outcome = Outcome::PENDING }, { .outcome = Outcome::GONE } }, "",
             { .outcome = Outcome::PENDING }, brief);
    CHECK(r.end.phase == Phase::EXPIRED);

    // Asked too often: 5 s more each time, or what the server says, once.
    r = play({ { .outcome = Outcome::SLOW_DOWN }, { .outcome = Outcome::SLOW_DOWN, .wait = 30 }, { .outcome = Outcome::PENDING },
               { .outcome = Outcome::APPROVED } });
    CHECK((r.waits == std::vector<int>{ 5, 10, 30, 10 }) && r.end.phase == Phase::APPROVED);

    // A network that drops for a moment does not lose the code; one that stays down does.
    const Reply silent{ .outcome = Outcome::UNREACHABLE, .detail = "timeout" };
    r = play({ silent, silent, { .outcome = Outcome::PENDING }, silent, silent, { .outcome = Outcome::APPROVED } });
    CHECK(r.end.phase == Phase::APPROVED && r.retried && !r.end.retrying);
    r = play({ silent, silent, silent });
    CHECK(r.end.phase == Phase::UNREACHABLE && r.end.detail == "timeout" && !r.end.retrying && r.asked == MAX_SILENT);

    // A server in maintenance is waited for as long as the code lasts, and said when it is there from the start.
    const Reply closed{ .outcome = Outcome::MAINTENANCE, .detail = "A larger disk" };
    r = play({ closed, closed, closed, closed, { .outcome = Outcome::APPROVED } });
    CHECK((r.waits == std::vector<int>{ 5, 30, 30, 30, 30 }) && r.end.phase == Phase::APPROVED && r.retried);
    r = play({}, "", closed);
    CHECK(r.end.phase == Phase::MAINTENANCE && settled(r.end.phase) && r.end.detail == "A larger disk" && r.asked == 0);

    // An invitation: asked about at once, no code shown.
    r = play({ { .outcome = Outcome::APPROVED } }, INVITATION);
    CHECK((r.phases == std::vector<Phase>{ Phase::CHECKING_INVITATION, Phase::APPROVED }) && r.waits.empty());
    for (Outcome o : { Outcome::GONE, Outcome::DENIED, Outcome::EXPIRED })
        CHECK(after(o, INVITATION) == Phase::INVITATION_REFUSED);
    CHECK(after(Outcome::KEY_CHANGED, INVITATION) == Phase::KEY_CHANGED);
    CHECK(play({}, INVITATION, { .outcome = Outcome::GONE }).end.phase == Phase::INVITATION_REFUSED);
    // Slowed down it is still the invitation; left open, the code is shown and a refusal is the person's.
    r = play({ { .outcome = Outcome::SLOW_DOWN }, { .outcome = Outcome::PENDING }, { .outcome = Outcome::DENIED } }, INVITATION);
    CHECK((r.phases == std::vector<Phase>{ Phase::CHECKING_INVITATION, Phase::WAITING, Phase::DENIED }));

    // The screen closed during a wait: no question after it.
    r = play({}, "", { .outcome = Outcome::PENDING }, OFFER, 1);
    CHECK(r.end.phase == Phase::WAITING && r.asked == 1);

    // An offer that cannot be shown.
    Offer bad = OFFER;
    bad.address = "http://shelf.example.org/pair";
    CHECK(play({}, "", { .outcome = Outcome::PENDING }, bad).end.phase == Phase::FAILED);
    bad = OFFER;
    bad.code = "\n\x01";
    bad.code.erase(0, 1);
    CHECK(!sanitize(&bad));
    bad = OFFER;
    bad.qr = "javascript:alert(1)";
    bad.interval = 0;
    bad.expires_in = 1 << 30;
    CHECK(sanitize(&bad) && bad.qr == bad.address && bad.interval == 1 && bad.expires_in == 3600);
    bad.address = "https://shelf.example.org/" + std::string(600, 'a');
    CHECK(!sanitize(&bad));

    // An invitation as typed.
    CHECK(invitation_code("mz7q 4khp-xw2n8trd") == INVITATION);
    CHECK(invitation_code("MZ7Q-4KHP-XW2N-8TR").empty());    // 15
    CHECK(invitation_code("MZ7Q-4KHP-XW2N-8TR0").empty());   // no zero
    CHECK(invitation_code("").empty() && invitation_code(std::string(33, 'A')).empty());
    CHECK(invitation_code(std::string(32, 'a')).size() == (size_t)INVITATION_MAX_TYPED);

    // The console's name, the time left.
    CHECK(device_name("  Salon \n") == "Salon" && device_name(" \t ").empty());
    CHECK(device_name(std::string(31, 'a') + "é") == std::string(31, 'a'));
    CHECK(clock_left(1545, 1000) == "9:05" && clock_left(1059, 1000) == "0:59" && clock_left(1000, 1000) == "0:00");
    CHECK(clock_left(900, 1000) == "0:00" && clock_left(4600, 1000) == "60:00");
    CHECK(share_left(1600, 1000, 600) == 1.0f && share_left(1300, 1000, 600) == 0.5f);
    CHECK(share_left(900, 1000, 600) == 0.0f && share_left(1600, 1000, 0) == 0.0f && share_left(2000, 1000, 600) == 1.0f);

    // Where a pairing stands by the server's word: the code was given on its
    // side, published once, and the time it leaves replaces the console's count.
    {
        Run seen = play({ { .outcome = Outcome::PENDING, .left = 590 }, { .outcome = Outcome::PENDING, .seen = true, .left = 300 },
                          { .outcome = Outcome::PENDING, .seen = true, .left = 295 }, { .outcome = Outcome::APPROVED } });
        CHECK((seen.phases == std::vector<Phase>{ Phase::CONNECTING, Phase::WAITING, Phase::WAITING, Phase::WAITING, Phase::APPROVED }));
        CHECK(seen.end.seen && seen.end.counted);
        // Told 300 s at the second question, 10 s in: the code ends then, not at 600 s.
        CHECK(seen.end.deadline == 1010 + 300);
        CHECK(g_log.contains("to be approved there"));
    }
    // A server of before says nothing: the console counts alone, nothing is "seen".
    {
        Run old = play({ { .outcome = Outcome::PENDING }, { .outcome = Outcome::APPROVED } });
        CHECK(!old.end.seen && !old.end.counted && old.end.deadline == 1600);
    }
    // The server's count ends before the console's own: expired at its word.
    {
        Run r2 = play({ { .outcome = Outcome::PENDING, .left = 4 } });
        CHECK(r2.end.phase == Phase::EXPIRED && r2.waits.back() == 4);
    }
    // Refused and expired, said by the server rather than guessed from the time.
    CHECK(after(Outcome::DENIED) == Phase::DENIED && after(Outcome::EXPIRED) == Phase::EXPIRED);

    // A server that requires choices: its terms come first, no code is shown,
    // nothing is asked about; without a line there is nothing to show.
    {
        sharing::State terms;
        terms.required = { sharing::Item::SYSTEM, sharing::Item::VIEW };
        terms.proposed = { sharing::Item::PLAY };
        terms.ask      = terms.required | terms.proposed | sharing::Items{ sharing::Item::GAMES };
        int   asked = 0;
        State last;
        Clock clock{ []() { return (int64_t)1000; }, [](int) { return true; } };
        const auto begin = [&](std::optional<sharing::State> with) {
            return run(
                [&](const Request& request) {
                    CHECK(!request.agreed);
                    Started s;
                    s.reply.outcome = Outcome::AGREEMENT;
                    s.terms         = with;
                    s.ask           = [&]() { return asked++, Reply{}; };
                    return s;
                },
                { "Salon", "" }, clock, [&](const State& s) { last = s; });
        };
        State end = begin(terms);
        CHECK(end.phase == Phase::AGREEMENT && settled(end.phase) && asked == 0 && last.phase == Phase::AGREEMENT);
        CHECK(end.terms && end.terms->required == terms.required && end.offer.code.empty());
        CHECK(sharing::first_choices(*end.terms) == (terms.required | terms.proposed));
        end = begin(std::nullopt);
        CHECK(end.phase == Phase::FAILED && !end.terms);
        end = begin(sharing::State{});
        CHECK(end.phase == Phase::FAILED);
        CHECK(after(Outcome::OUTDATED) == Phase::OUTDATED && settled(Phase::NOT_AGREED));
        CHECK(std::string(name(Phase::AGREEMENT)) != name(Phase::NOT_AGREED) && std::string(name(Phase::OUTDATED)) != "failed");
    }

    // The code is kept while it lives: the screen opened again shows the same one.
    {
        int64_t now = 1000;
        int     asked_for = 0, kept = 0;
        Reply   next{ .outcome = Outcome::PENDING };
        const auto time = [&]() { return now; };
        const std::function<Started(const Request&)> server = [&](const Request&) {
            const int n = ++asked_for;
            Offer     offer = OFFER;
            offer.code      = "CODE-000" + std::to_string(n);
            return Started{ { .outcome = Outcome::PENDING }, offer, [&]() { return next; }, [&](std::string*) { return ++kept, true; } };
        };
        const auto open = [&](const std::string& device = "Salon", const std::string& invitation = "", const std::string& mark = "a") {
            return resumable("k", mark, server, time)({ device, invitation });
        };
        CHECK(open().offer.code == "CODE-0001" && keeps_code("k", "a", now));
        now += 100;
        Started again = open();
        CHECK(again.offer.code == "CODE-0001" && again.offer.left == 500 && asked_for == 1);
        // An invitation asks the server, and leaves the code as it was.
        CHECK(open("Salon", "MZ7Q-4KHP-XW2N-8TRD").offer.code == "CODE-0002" && open().offer.code == "CODE-0001");
        // Another name, another address, a code that ran out: another one.
        CHECK(open("Chambre").offer.code == "CODE-0003");
        CHECK(open("Chambre", "", "b").offer.code == "CODE-0004");
        now += 600;
        CHECK(!keeps_code("k", "b", now) && open("Chambre", "", "b").offer.code == "CODE-0005");
        // Refused: not shown again.
        again = open("Chambre", "", "b");
        next  = { .outcome = Outcome::DENIED };
        CHECK(again.ask().outcome == Outcome::DENIED && !keeps_code("k", "b", now));
        CHECK(open("Chambre", "", "b").offer.code == "CODE-0006");
        // Approved while nobody looked: the token, given once, is not lost.
        again = open("Chambre", "", "b");
        next  = { .outcome = Outcome::APPROVED };
        CHECK(again.ask().outcome == Outcome::APPROVED);
        next  = { .outcome = Outcome::GONE };
        now += 700;
        again = open("Chambre", "", "b");
        CHECK(again.offer.code == "CODE-0006" && again.ask().outcome == Outcome::APPROVED);
        std::string why;
        CHECK(again.keep(&why) && kept == 1 && !keeps_code("k", "b", now));
        // No answer is no end.
        next  = { .outcome = Outcome::UNREACHABLE };
        again = open();
        CHECK(again.ask().outcome == Outcome::UNREACHABLE && keeps_code("k", "a", now));
        forget_code("k");
        CHECK(!keeps_code("k", "a", now));
        // A resumed code counts from what it has left.
        Offer resumed = OFFER;
        resumed.left  = 40;
        const Run counted = play({}, "", { .outcome = Outcome::PENDING }, resumed);
        CHECK(counted.end.phase == Phase::EXPIRED && counted.end.deadline == 1040);
    }

    // Nothing to redeem or to type in the journal; every level used.
    CHECK(!g_log.contains("KQ4M") && !g_log.contains("MZ7Q") && !g_log.contains("example.org"));
    for (char level : { 'V', 'D', 'I', 'W', 'E' })
        CHECK(g_log.contains(std::string("\n") + level) || g_log.starts_with(level));
    return CHECK_DONE("sign_in assertions passed");
}
