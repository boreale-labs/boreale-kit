// message_parts — a Lantern server's rich message (SPEC § 5.9) as the screens
// take it (util/rich_message), and the calls it needs of a client. An app
// whose Lantern SDK has no rich messages compiles this to nothing.
//
// The app fills the rest of a server_space::Message as it did, then its
// `parts` with this, and gives view/message_view's Host functions that call
// the ones below, off the UI thread.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#if __has_include(<lantern/rich_messages.hpp>)

#include <cstdint>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include <lantern/client.hpp>
#include <lantern/rich_messages.hpp>

#include "util/rich_message.hpp"

namespace lantern_kit
{

// What `message` holds beyond its text. A block of a kind that is not known
// leaves the body in place of them all, a button of one is left out. To be
// sanitized with its message (server_space::sanitize).
rich_message::Parts parts_of(const lantern::Message& message);

// Whether the server lets its administrators know what was seen, for who
// agrees: absent when it does not, or is too old to say.
std::optional<bool> views_of(const lantern::AccountDetails& account);

// The images of the messages read, to ask for one by what the screens know of
// it: its digest. Any thread.
class MessageImages
{
  public:
    void keep(const lantern::Message& message);
    // Read and checked by the SDK (its origin, digest, type and size); nothing
    // when it is not to be had. Blocks: off the UI thread.
    std::optional<std::vector<uint8_t>> read(lantern::Client& client, const rich_message::Image& image) const;

  private:
    mutable std::mutex                           lock_;
    std::map<std::string, lantern::MessageImage> images_;
};

}   // namespace lantern_kit

#endif   // the Lantern SDK's rich messages
