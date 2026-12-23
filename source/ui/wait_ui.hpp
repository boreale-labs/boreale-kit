// ui::from_ui, ui::from_queue — a worker's question to the UI thread, or to
// the queue an app reads its console on (aurore::async), answered
// before the worker goes on. Nothing when the app quits meanwhile: neither
// runs a task any more by then, and the exit waits for the worker.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <aurore.hpp>

#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <optional>
#include <utility>

#include "ui/ui.hpp"

namespace ui
{

template <typename T, typename Queue>
std::optional<T> answer_of(Queue queue, std::function<T()> ask)
{
    struct Desk
    {
        std::mutex              lock;
        std::condition_variable said;
        std::optional<T>        answer;
    };
    auto desk = std::make_shared<Desk>();
    queue([desk, ask = std::move(ask)]() {
        T answer = ask();
        const std::lock_guard hold(desk->lock);
        desk->answer = std::move(answer);
        desk->said.notify_all();
    });
    std::unique_lock hold(desk->lock);
    while (!desk->answer && !ui::quitting()) desk->said.wait_for(hold, std::chrono::milliseconds(100));
    return std::move(desk->answer);
}

template <typename T>
std::optional<T> from_ui(std::function<T()> ask)
{
    return answer_of<T>([](std::function<void()> task) { aurore::sync(std::move(task)); }, std::move(ask));
}

template <typename T>
std::optional<T> from_queue(std::function<T()> ask)
{
    return answer_of<T>([](std::function<void()> task) { aurore::async(std::move(task)); }, std::move(ask));
}

}   // namespace ui
