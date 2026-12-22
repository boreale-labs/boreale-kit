// DownloadProgress — the dialog of a download that ends in an install
// (cadran::progress_body): what is under way (the download, then the checks,
// then the install), what is downloaded, a bar, the share and "3,2 of 4,7 MB ·
// 1,1 MB/s", what it replaces, and Cancel (B too), updated from the download
// thread (at most once per percent, through aurore::sync). Cancel sets the flag
// the download checks (it stops within a second) and closes the dialog at once;
// nothing touches the dialog after it closed, whichever way (Cancel, B, the
// download's end) it did. Once the build is being put in place (installing()),
// Cancel goes: nothing can stop that.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <string>

#include <aurore.hpp>

#include <aurore/cadran/ui/cadran_modal.hpp>

class DownloadProgress
{
  public:
    struct Texts
    {
        std::string downloading;   // the heading while it comes in
        std::string installing;    // ...and once it is put in place
        std::string name;          // what is downloaded
        std::string note;          // what it replaces ("": nothing is said)
    };

    // Opens the dialog. `bytes`: the size to come (0: not known yet). Held by a
    // shared_ptr until the last of the download's callbacks ran.
    DownloadProgress(const Texts& texts, uint64_t bytes);

    // From the download thread.
    void received(uint64_t done, uint64_t total);
    // What the download checks.
    const std::atomic<bool>* cancel_flag() const { return &this->cancelled; }
    bool was_cancelled() const { return this->cancelled.load(); }

    // On the UI thread: the build is put in place (said, and Cancel goes), then all is over.
    void installing();
    void close();

    // "4,7" (MB, one decimal, the language's decimal mark).
    static std::string mb_text(uint64_t bytes);

  private:
    const Texts texts;
    const uint64_t size;
    std::atomic<int> percent{ -1 };
    std::atomic<bool> cancelled{ false };
    // The first bytes seen, and when: the speed is counted from them (a
    // download resumed starts with what an earlier attempt kept).
    uint64_t first_done = 0;
    std::chrono::steady_clock::time_point first_at;
    bool first_seen = false;
    aurore::Dialog* dialog = nullptr;   // null once it is closing: never touched again
    aurore::Button* button = nullptr;
    bool placing = false;   // installing(): nothing to cancel any more
    cadran::Progress body;

    void cancel();
    void show(uint64_t done, uint64_t total);
};
