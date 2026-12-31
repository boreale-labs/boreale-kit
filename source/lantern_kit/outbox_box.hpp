// outbox_box — the app's side of the outbox (core/outbox.h): the encrypted
// backup it writes on the SD card before sending it, held while it does, so
// that the console's agent finishes the sending when the app is closed.
//
// The agent is asked through a Courier: console_courier() on the console
// (outbox_courier.cpp, over boreale-link's bl_relay_nx), a made-up one in the
// host tests. An empty one is a console without an agent that sends backups.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <functional>
#include <mutex>
#include <optional>
#include <string>

#include <lantern/lantern.hpp>

#include "core/outbox.h"

namespace lantern_kit
{

enum class Held
{
    YES,        // the agent leaves the box alone
    NO_AGENT,   // none, or one that sends no backups
    BUSY,       // it has not let go: the files are not to be touched
};

struct Courier
{
    std::function<Held(const std::string& homebrew)> hold;   // blocks while the agent has the box
    std::function<void()>                            release;
};
Courier console_courier();

namespace outbox_box
{

// One at a time in this app: whoever writes, sends or reads the box.
std::mutex& lock();

// The box of `homebrew` is held until this goes.
class Hold
{
  public:
    Hold(const Courier& courier, const std::string& homebrew);
    ~Hold();
    Hold(const Hold&)            = delete;
    Hold& operator=(const Hold&) = delete;
    Held held() const { return held_; }

  private:
    const Courier& courier_;
    Held           held_ = Held::NO_AGENT;
};

// Whether anything of a box is on the card.
bool there(const std::string& homebrew);

struct Read
{
    OutboxRead how = OUTBOX_INVALID;   // INVALID too when there is no send.json
    Outbox     box{};
    bool       payload = false;        // send.bin is there, with the size send.json says
};
Read read(const std::string& homebrew);

// send.bin from `bytes` (`size` of them), then send.json from `box`, whose
// size and sha256 are filled in. A box of a newer version is left alone.
// `written`: told how far it is. False with why; nothing is left then.
bool write(Outbox box, lantern::UploadSource& bytes, uint64_t size,
           const std::function<void(uint64_t done)>& written, std::string* why);

void erase(const std::string& homebrew);

// send.bin as it goes out.
class Payload final : public lantern::UploadSource
{
  public:
    explicit Payload(const std::string& homebrew);
    ~Payload() override;
    Payload(const Payload&)            = delete;
    Payload& operator=(const Payload&) = delete;
    lantern::Result<void> read(std::uint64_t offset, std::span<std::byte> out) override;

  private:
    std::FILE* file_ = nullptr;
};

}   // namespace outbox_box
}   // namespace lantern_kit
