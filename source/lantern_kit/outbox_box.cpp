// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#if __has_include(<lantern/client.hpp>)   // an app without the SDK compiles this file to nothing

#include "lantern_kit/outbox_box.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

#include "util/klog.hpp"
#include "util/paths.hpp"
#include "util/sha256.hpp"

namespace lantern_kit::outbox_box
{
namespace
{
constexpr size_t CHUNK = 64 * 1024;

std::string path_of(const std::string& homebrew, const char* file)
{
    char rel[256];
    if (!outbox_path(homebrew.c_str(), file, rel, sizeof(rel))) return "";
    std::string root = paths::sd_root();
    if (root.empty() || root.back() != '/') root += '/';
    return root + rel;
}

uint64_t size_of(const std::string& path)
{
    struct stat st;
    return stat(path.c_str(), &st) == 0 ? (uint64_t)st.st_size : 0;
}

// send.json and what a write cut short leaves of it.
void erase_json(const std::string& homebrew)
{
    const std::string json = path_of(homebrew, OUTBOX_JSON);
    for (const char* suffix : { "", ".tmp", ".part" }) std::remove((json + suffix).c_str());
}
}   // namespace

std::mutex& lock()
{
    static std::mutex one;
    return one;
}

Hold::Hold(const Courier& courier, const std::string& homebrew) : courier_(courier)
{
    if (courier_.hold) held_ = courier_.hold(homebrew);
}

Hold::~Hold()
{
    if (held_ == Held::YES && courier_.release) courier_.release();
}

bool there(const std::string& homebrew)
{
    const std::string json = path_of(homebrew, OUTBOX_JSON);
    if (json.empty()) return false;
    return paths::exists_or_pending(json) || paths::file_exists(path_of(homebrew, OUTBOX_PAYLOAD));
}

Read read(const std::string& homebrew)
{
    Read        out;
    std::string text;
    if (!paths::read_file(path_of(homebrew, OUTBOX_JSON), text)) return out;
    out.how = outbox_parse(&out.box, text.data(), text.size());
    if (out.how == OUTBOX_READ && homebrew != out.box.homebrew) out.how = OUTBOX_INVALID;
    if (out.how == OUTBOX_READ) out.payload = size_of(path_of(homebrew, OUTBOX_PAYLOAD)) == out.box.size;
    return out;
}

bool write(Outbox box, lantern::UploadSource& bytes, uint64_t size,
           const std::function<void(uint64_t done)>& written, std::string* why)
{
    const std::string homebrew = box.homebrew;
    const std::string payload  = path_of(homebrew, OUTBOX_PAYLOAD);
    if (payload.empty() || size == 0 || size > OUTBOX_SIZE_MAX) {
        *why = "not a backup the outbox takes";
        return false;
    }
    if (read(homebrew).how == OUTBOX_NEWER) {
        *why = "the box is a newer version's";
        return false;
    }
    if (!paths::ensure_dir(payload.substr(0, payload.find_last_of('/')))) {
        *why = "cannot create the outbox folder";
        return false;
    }
    // Without send.json nothing is sent: it goes first and comes back last.
    erase_json(homebrew);
    std::FILE* file = std::fopen(payload.c_str(), "wb");
    if (!file) {
        *why = "send.bin cannot be opened";
        return false;
    }
    Sha256                 sum;
    std::vector<std::byte> chunk(CHUNK);
    bool                   ok = true;
    for (uint64_t at = 0; ok && at < size;) {
        const size_t n    = (size_t)std::min<uint64_t>(CHUNK, size - at);
        const auto   part = std::span(chunk).first(n);
        ok                = (bool)bytes.read(at, part) && std::fwrite(part.data(), 1, n, file) == n;
        if (ok) {
            sum.update(std::span(reinterpret_cast<const uint8_t*>(part.data()), n));
            at += n;
            if (written) written(at);
        }
    }
    if (std::fclose(file) != 0) ok = false;
    if (!ok) *why = "send.bin was not written whole";
    if (ok) {
        box.size = size;
        std::snprintf(box.sha256, sizeof(box.sha256), "%s", sum.hex().c_str());
        char         text[OUTBOX_TEXT_MAX];
        const size_t n = outbox_write(&box, nullptr, 0, text, sizeof(text));
        ok             = n > 0 && paths::atomic_write(path_of(homebrew, OUTBOX_JSON), std::string(text, n), why);
        if (!n) *why = "send.json does not hold it";
    }
    if (!ok) erase(homebrew);
    return ok;
}

void erase(const std::string& homebrew)
{
    if (path_of(homebrew, OUTBOX_JSON).empty()) return;
    // The description first: bytes without one are never sent.
    erase_json(homebrew);
    const std::string payload = path_of(homebrew, OUTBOX_PAYLOAD);
    if (paths::file_exists(payload) && std::remove(payload.c_str()) != 0) klog::warn("backup", "outbox: send.bin not erased");
}

Payload::Payload(const std::string& homebrew) : file_(std::fopen(path_of(homebrew, OUTBOX_PAYLOAD).c_str(), "rb")) {}

Payload::~Payload()
{
    if (file_) std::fclose(file_);
}

lantern::Result<void> Payload::read(std::uint64_t offset, std::span<std::byte> out)
{
    if (!file_ || std::fseek(file_, (long)offset, SEEK_SET) != 0 || std::fread(out.data(), 1, out.size(), file_) != out.size())
        return lantern::fail(lantern::Category::usage, "the waiting backup cannot be read");
    return {};
}

}   // namespace lantern_kit::outbox_box

#endif   // the Lantern SDK
