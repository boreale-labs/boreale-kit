// ui — result texts, background tasks, the SD card's writes, config.json and
// the main screen's state (Aurore's Cadran has the toasts and dialogs). The other ui/*.cpp hold the rest of ui.hpp by concern.
// Copyright (C) 2026 JigSawFr, (C) 2026 Taylor.  GPLv3-or-later (see LICENSE).
#include "ui/ui.hpp"
#include "kit_text.hpp"

#include <aurore/cadran/ui/cadran_modal.hpp>
#include <aurore/cadran/ui/cadran_text.hpp>
#include <aurore/cadran/ui/effects.hpp>
#include <aurore/cadran/ui/hooks.hpp>

#include "action/error_hint_logic.hpp"
#include "action/write_queue_logic.hpp"
#include "ui/app_hooks.hpp"
#include "kit_settings.hpp"
#include "util/paths.hpp"
#include "util/klog.hpp"
#include "util/worker_threads.hpp"

#include <atomic>
#include <chrono>
#include <format>

using namespace aurore::literals;

namespace ui
{

static std::string hint_for(Result rc)
{
    const std::string key = error_hint_logic::hint_key(rc);
    // The app may have another reason for a result (read-only for a firmware
    // not checked yet: its firmware screen turns it off, not the developer switch).
    if (const auto& other = app_hooks::get().error_key) {
        const std::string replaced = other(key);
        if (!replaced.empty()) return kit_text::str("error/" + replaced);
    }
    return key.empty() ? std::string() : kit_text::str("error/" + key);
}

std::string rc_text(Result rc, bool next_step)
{
    std::string hint = hint_for(rc);
    klog::verbose("error", "0x{:08X}: {}", (unsigned)rc, hint.empty() ? "no hint, code alone" : "hint found");
    if (NXM_IS_APP_RESULT(rc) && !hint.empty()) {
        if (hint[0] >= 'a' && hint[0] <= 'z') hint[0] = (char)(hint[0] - 'a' + 'A');
        return hint;
    }
    std::string code = std::format("0x{:08X}", (unsigned)rc);
    std::string text = hint.empty() ? kit_text::str("error/code", code)
                                    : kit_text::str("error/code_hint", code, hint);
    // A system code alone leaves the parent stuck: say what to do next. App
    // results already explain themselves.
    if (next_step && !NXM_IS_APP_RESULT(rc)) text += "\n\n" + kit_text::str("error/next_step");
    return text;
}

namespace
{
std::atomic<bool> s_quitting{ false };
write_queue_logic::Queue s_writes;
std::atomic<bool> s_config_saved{ true };   // the last config.json write went through

// The threads of in_background, each joined once its task is over
// (util/worker_threads.hpp: the console cannot detach a thread). Never
// destroyed: a task still running when the app exits (finish_background gave
// up waiting for it) would be waited for by the destructor, at exit, with no
// screen to say why.
WorkerThreads& workers()
{
    static WorkerThreads* const instance = []() {
        auto* threads = new WorkerThreads(
            [](const std::string& what) { aurore::Logger::error("background task threw: {}", what); });
        // Work Aurore cannot see: while a task runs, the screen has not
        // settled (Application::isSettled(), which the smoke test waits on
        // through AURORE_SETTLE_FILE), its result still to show.
        aurore::Application::setBusyCheck([threads]() { return threads->running() > 0; });
        return threads;
    }();
    return *instance;
}
}   // namespace

// `trace` false: no line for this task. The journal's own flush runs every
// half second, and its lines would be written by the very flush they come
// from, an endless loop that drowns the Journal screen at Verbose.
static void run_background(const char* what, std::function<void()> task, bool trace)
{
    std::string why;
    // Timed only while the journal wants it: the task is wrapped once per start.
    if (trace && klog::enabled(session_log::DEBUG)) {
        klog::verbose("task", "{}: starts ({} running)", what, workers().running());
        task = [what, task = std::move(task)]() {
            const auto began = std::chrono::steady_clock::now();
            task();
            const long long ms =
                std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - began).count();
            // A task that took half a second or more is worth a Debug line.
            if (ms >= 500) klog::debug("task", "{}: done in {} ms", what, ms);
            else klog::verbose("task", "{}: done in {} ms", what, ms);
        };
    }
    if (workers().start(task, &why)) return;
    klog::debug("task", "{}: no thread ({})", what, why);
    aurore::Logger::warning("{}: no thread ({}), queued instead", what, why);
    aurore::async(task);
}

void in_background(const char* what, std::function<void()> task)
{
    run_background(what, std::move(task), true);
}

bool quitting()
{
    return s_quitting;
}

bool claim_start_screen(const char* what)
{
    static const char* s_claimed = nullptr;
    if (s_claimed) {
        aurore::Logger::info("start-up: {} waits for the next start ({} was shown)", what, s_claimed);
        return false;
    }
    s_claimed = what;
    return true;
}

bool finish_background(std::chrono::milliseconds max)
{
    s_quitting = true;
    klog::info("quit", "waiting up to {} ms for {} background task(s)", (long long)max.count(), workers().running());
    const auto until = std::chrono::steady_clock::now() + max;
    // The SD-card writes first: what the parent changed last is not lost.
    if (!s_writes.flush(max)) aurore::Logger::warning("quitting with SD-card writes still running");
    // The rest of `max`, the writes' share taken off.
    const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(until - std::chrono::steady_clock::now());
    const bool done = workers().wait_all(left > std::chrono::milliseconds(0) ? left : std::chrono::milliseconds(0));
    if (!done) aurore::Logger::warning("quitting with {} background task(s) still running", workers().running());
    klog::debug("quit", "background tasks {}", done ? "all done" : "left running");
    return done;
}

using Write = write_queue_logic::Queue::Write;

static uint64_t push_write(const char* what, std::function<void()> job, const std::string& key,
                           Write write = Write::Whole, bool first = false)
{
    bool start = false;
    const uint64_t ticket = s_writes.push(key, std::move(job), &start, write, first);
    // The journal's own flush (UNTRACED_WRITE_KEY) leaves no line: see run_background().
    const bool trace = key != UNTRACED_WRITE_KEY;
    if (trace)
        klog::verbose("write", "{}: queued under '{}' (ticket {}, {}, runner started {})", what, key, ticket,
                      write == Write::Append ? "append" : "whole", start);
    if (start) run_background(what, []() { s_writes.run(); }, trace);
    return ticket;
}

void write_later(const char* what, std::function<void()> job, const std::string& key)
{
    push_write(what, std::move(job), key);
}

void save_later(const char* what, const std::string& path, std::string text)
{
    // The toast's text read here, on the UI thread (see refuse below).
    const std::string failed = kit_text::str("toast/save_err");
    push_write(what, [what, path, text = std::move(text), failed]() {
        std::string why = "cannot make its folder";
        const size_t slash = path.rfind('/');
        const auto began = std::chrono::steady_clock::now();
        if ((slash == std::string::npos || paths::ensure_dir(path.substr(0, slash))) && paths::atomic_write(path, text, &why)) {
            klog::debug("write", "{}: {} saved, {} B in {} ms", what, path, text.size(),
                        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - began).count());
            return;
        }
        aurore::Logger::error("{}: {} not saved: {}", what, path, why);
        notify(failed, Toast::Refused);
    }, path);
}

void keep_copy(const char* what, const std::string& path, const std::string& text)
{
    std::string why;
    if (!paths::atomic_write(path, text, &why)) aurore::Logger::warning("{}: {} not kept: {}", what, path, why);
    else klog::verbose("write", "{}: copy kept at {} ({} B)", what, path, text.size());
}

void append_later(const char* what, const std::string& key, std::function<void()> job)
{
    push_write(what, std::move(job), key, Write::Append);
}

void settle_writes()
{
    klog::debug("write", "settling every queued write");
    s_writes.settle();
}

void settle_writes(const std::string& key)
{
    if (key != UNTRACED_WRITE_KEY) klog::verbose("write", "settling '{}'", key);
    s_writes.settle(key);
}

// A refusal: the line that asked shakes its head (its focus ring, as the
// console does at the end of a list), with the toast that says why.
static void shake_focus()
{
    if (!effects::motion()) return;
    if (aurore::View* focus = aurore::Application::getCurrentFocus()) focus->shakeHighlight(aurore::FocusDirection::LEFT);
}

// The texts of a result are read on the UI thread, in the sync: a language
// loaded while the app runs replaces the translations there, which a worker
// thread must not read meanwhile.

void refuse(Result rc)
{
    aurore::sync([rc]() {
        const std::string text = rc_text(rc);
        aurore::Logger::info("toast: {}", text);
        shake_focus();
        aurore::Application::notify(text, cadran::toast_icon(false));
    });
}

static void show_error(const std::string& text)
{
    aurore::Logger::info("error: {}", text);
    cadran_text::Failure f;
    f.reason = text;
    show_failure(f);
}

void error(const std::string& what, Result rc, const std::string& before)
{
    aurore::sync([what, rc, before]() {
        // Logged as the text the dialog says, for the smoke test.
        aurore::Logger::info("error: {}{}", before.empty() ? "" : before + " / ",
                           what.empty() ? rc_text(rc) : what + " \u2014 " + rc_text(rc));
        cadran_text::Failure f = cadran_text::failure(what, hint_for(rc), (uint32_t)rc, NXM_IS_APP_RESULT(rc));
        if (!before.empty()) f.reason = f.reason.empty() ? before : before + "\n\n" + f.reason;
        show_failure(f);
    });
}

// config.json and state.json as they are now, queued (*ticket to wait for). False when it
// cannot be saved at all.
static bool queue_config(const std::string& saved_text, const std::string& failed_text, uint64_t* ticket)
{
    const std::string failed = failed_text.empty() ? kit_text::str("toast/config_err") : failed_text;
    const std::function<bool()> write = kit_settings::snapshot();
    klog::verbose("config", "save requested (snapshot {}, toast '{}')", write ? "taken" : "refused", saved_text);
    if (!write) {
        klog::warn("config", "cannot be saved at all: no snapshot");
        notify(failed, Toast::Refused);
        return false;
    }
    // Ahead of the writes still waiting (an export, the history): what the
    // parent just set is what a crash must not lose, and save_config_now()
    // waits for it.
    *ticket = push_write("config", [write, saved_text, failed]() {
        const auto began = std::chrono::steady_clock::now();
        const bool saved = write();
        klog::debug("config", "config and state {} in {} ms", saved ? "saved" : "NOT saved",
                    std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - began).count());
        s_config_saved = saved;
        aurore::sync([saved]() {
            if (app_hooks::get().note_write) app_hooks::get().note_write("config", saved);
        });
        if (!saved) notify(failed, Toast::Refused);
        else if (!saved_text.empty()) notify(saved_text, Toast::Done);
    }, "config", Write::Whole, true);
    return true;
}

bool save_config(const std::string& saved_text, const std::string& failed_text)
{
    uint64_t ticket;
    return queue_config(saved_text, failed_text, &ticket);
}

bool save_config_now()
{
    uint64_t ticket;
    if (!queue_config("", "", &ticket)) return false;
    klog::debug("config", "saving now, waiting for ticket {}", ticket);
    s_writes.wait(ticket);
    return s_config_saved;
}

void notify_result(Result rc, const std::string& ok_text, const std::string& error_prefix)
{
    klog::debug("result", "{}: rc 0x{:08X}", ok_text.empty() ? error_prefix : ok_text, (unsigned)rc);
    if (R_SUCCEEDED(rc)) notify(ok_text, Toast::Done);
    else aurore::sync([rc, error_prefix]() { show_error(error_prefix + " — " + rc_text(rc)); });
}

// The app's name and its icons, on the main screen.
void refresh_title()
{
    aurore::Activity* main = main_screen();
    if (main && hooks::get().update_title) hooks::get().update_title(main);
}

void on_mode_changed()
{
    klog::info("mode", "developer mode changed");
    // The frame statistics only run in developer mode.
    if (app_hooks::get().mode_changed) app_hooks::get().mode_changed();
    refresh_title();
    refresh_shown_tab();
}

}   // namespace ui
