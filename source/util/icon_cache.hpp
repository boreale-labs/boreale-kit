// icon_cache — what an app keeps of the pictures it shows (the games' icons,
// covers): an LRU of bytes or decoded pictures in memory, so one shown again
// is not read, decoded and reduced again; the reduction to the size it is
// drawn at (a 256 x 256 icon shown at 144 px); and a size bound on a folder
// of fetched files (the oldest go first). Decoding is util/icon_decode's.
// Plain C++ for the host tests (tests/icon_cache).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>
#include <list>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace icon_cache
{

// A least-recently-used map from a key (a url, a title ID) to a shared value
// that weighs `bytes` (a decoded picture: its RGBA). It holds at most
// `max_entries` values and `max_bytes` bytes together; a value heavier than
// `max_bytes` is not kept. A value read stays valid for its reader once it is
// pushed out. Safe to call from any thread.
template <class T, class Key = std::string>
class Lru
{
  public:
    explicit Lru(size_t max_entries, size_t max_bytes = std::numeric_limits<size_t>::max())
        : max_entries_(max_entries), max_bytes_(max_bytes)
    {
    }

    // The value of `key`, now the most recently used; nullptr when absent.
    std::shared_ptr<const T> get(const Key& key)
    {
        std::lock_guard<std::mutex> hold(lock_);
        const auto                  it = index_.find(key);
        if (it == index_.end()) return nullptr;
        items_.splice(items_.begin(), items_, it->second);
        return it->second->value;
    }

    // Whether `key` is kept; not a use of it.
    bool contains(const Key& key) const
    {
        std::lock_guard<std::mutex> hold(lock_);
        return index_.contains(key);
    }

    // `value` kept under `key` (replacing one), the least recently used
    // values dropped until both bounds hold. Too heavy to be kept: the value
    // `key` had goes all the same, it is not the current one any more. No
    // value (nullptr): nothing changes.
    void put(const Key& key, std::shared_ptr<const T> value, size_t bytes = 0)
    {
        if (!value) return;
        std::lock_guard<std::mutex> hold(lock_);
        drop(key);
        if (bytes > max_bytes_) return;
        items_.push_front({ key, std::move(value), bytes });
        index_[key] = items_.begin();
        total_ += bytes;
        while (items_.size() > max_entries_ || total_ > max_bytes_) {
            total_ -= items_.back().bytes;
            index_.erase(items_.back().key);
            items_.pop_back();
        }
    }

    // No longer kept (nothing when it was not).
    void erase(const Key& key)
    {
        std::lock_guard<std::mutex> hold(lock_);
        drop(key);
    }

    void clear()
    {
        std::lock_guard<std::mutex> hold(lock_);
        items_.clear();
        index_.clear();
        total_ = 0;
    }

    size_t size() const
    {
        std::lock_guard<std::mutex> hold(lock_);
        return items_.size();
    }
    size_t bytes() const
    {
        std::lock_guard<std::mutex> hold(lock_);
        return total_;
    }

  private:
    struct Item
    {
        Key                      key;
        std::shared_ptr<const T> value;
        size_t                   bytes;
    };

    // With lock_ held.
    void drop(const Key& key)
    {
        const auto it = index_.find(key);
        if (it == index_.end()) return;
        total_ -= it->second->bytes;
        items_.erase(it->second);
        index_.erase(it);
    }

    mutable std::mutex                                          lock_;
    std::list<Item>                                             items_;   // most recent first
    std::unordered_map<Key, typename std::list<Item>::iterator> index_;
    size_t                                                      total_ = 0;
    const size_t                                                max_entries_, max_bytes_;
};

// The size a `width` x `height` picture is reduced to so that it fits in
// `max_w` x `max_h`, its proportions kept (at least 1 x 1); its own size when
// it fits already, or for a size or a bound of 0 or less.
std::pair<int, int> fit(int width, int height, int max_w, int max_h);

// `rgba` (`width` x `height`) reduced to exactly `out_w` x `out_h`, no larger
// than it: each pixel is the mean, rounded, of those it covers, so a small
// icon keeps its detail. Empty for a bad size.
std::vector<uint8_t> shrink(const uint8_t* rgba, int width, int height, int out_w, int out_h);

// Both: `rgba` reduced to fit in `max_w` x `max_h`. The pixels go to `out`,
// the new size to `out_w` and `out_h`; false when there was nothing to
// reduce (`out`, `out_w` and `out_h` untouched).
bool reduce(const uint8_t* rgba, int width, int height, int max_w, int max_h, std::vector<uint8_t>& out, int& out_w,
            int& out_h);

// The regular files of `dir` (not its sub-folders) removed, the least
// recently modified first, until they weigh `max_bytes` or less; how many
// went. A missing folder: 0.
size_t prune_dir(const std::string& dir, size_t max_bytes);

}   // namespace icon_cache
