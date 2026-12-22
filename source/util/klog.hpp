// klog — the kit's own journal lines, for code that is plain C++ (util/) or
// that has no reason to name Aurore's Logger: a line goes straight into the
// session journal (util/session_log) with its module and level.
//
//   klog::debug("net", "GET {} -> {} in {} ms", host, status, ms);
//
// The level is tested first, before the message is formatted: under the
// threshold a call is one atomic load and a comparison (no allocation, no
// lock), so Debug and Verbose lines can be as many as they are useful.
// Never log a secret (a token, a key, a query string, a header), nor an
// identifier or the link of a report sent (util/privacy is only the net under
// that): the host
// and the path of a URL, sizes, counts, durations, codes and states.
// Header only, so a util/ file that logs links nothing more: the line goes to
// the sink the app installed (log_settings_flow::apply() installs the session
// journal's, with the threshold of Aurore's Logger: Info at least, so a crash
// report keeps its context). With no sink (a host test) nothing is formatted.
// Plain C++ (no Aurore): host-tested (tests/klog).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <atomic>
#include <chrono>
#include <ctime>
#include <format>
#include <string>
#include <utility>

#include "util/session_log.hpp"

namespace klog
{

// Where the lines go: (level letter E/W/I/D/V, module, text, time, ms).
using Sink = void (*)(char level, const char* module, const std::string& text, std::time_t t, int ms);

namespace detail
{
inline std::atomic<Sink> g_sink{ nullptr };
inline std::atomic<int>  g_level{ -1 };   // session_log levels; -1: nothing

inline bool on(int level) noexcept
{
    return level <= g_level.load(std::memory_order_relaxed) && g_sink.load(std::memory_order_relaxed) != nullptr;
}
}   // namespace detail

// Installs the sink and the threshold (a session_log level), from any thread;
// a null sink turns the lines off.
inline void install(Sink sink, int level) noexcept
{
    detail::g_level.store(sink ? level : -1, std::memory_order_relaxed);
    detail::g_sink.store(sink, std::memory_order_relaxed);
}

// Writes one line now (the clock read here). `level` is E, W, I, D or V.
inline void emit(char level, const char* module, const std::string& text)
{
    const Sink sink = detail::g_sink.load(std::memory_order_relaxed);
    if (!sink) return;
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch())
                        .count();
    sink(level, module ? module : "app", text, (std::time_t)(ms / 1000), (int)(ms % 1000));
}

// The host and the path of a URL, without its scheme, query or fragment (and
// without any user:password@): what a journal line may say of it.
inline std::string url_label(const std::string& url)
{
    size_t from = url.find("://");
    from = from == std::string::npos ? 0 : from + 3;
    const size_t end = url.find_first_of("?#", from);
    std::string out = url.substr(from, end == std::string::npos ? std::string::npos : end - from);
    const size_t slash = out.find('/');
    const size_t at = out.find('@');
    if (at != std::string::npos && (slash == std::string::npos || at < slash)) out.erase(0, at + 1);
    return out;
}

// Whether a line of this level would be written: for a call that has work to
// do before it can say anything (a size to add up, a list to walk).
inline bool enabled(int level) noexcept
{
    return detail::on(level);
}

template <class... Args> void error(const char* module, std::format_string<Args...> f, Args&&... args)
{
    if (detail::on(session_log::ERROR)) emit('E', module, std::format(f, std::forward<Args>(args)...));
}
template <class... Args> void warn(const char* module, std::format_string<Args...> f, Args&&... args)
{
    if (detail::on(session_log::WARN)) emit('W', module, std::format(f, std::forward<Args>(args)...));
}
template <class... Args> void info(const char* module, std::format_string<Args...> f, Args&&... args)
{
    if (detail::on(session_log::INFO)) emit('I', module, std::format(f, std::forward<Args>(args)...));
}
template <class... Args> void debug(const char* module, std::format_string<Args...> f, Args&&... args)
{
    if (detail::on(session_log::DEBUG)) emit('D', module, std::format(f, std::forward<Args>(args)...));
}
template <class... Args> void verbose(const char* module, std::format_string<Args...> f, Args&&... args)
{
    if (detail::on(session_log::VERBOSE)) emit('V', module, std::format(f, std::forward<Args>(args)...));
}

}   // namespace klog
