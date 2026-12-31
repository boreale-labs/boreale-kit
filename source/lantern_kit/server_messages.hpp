// server_messages — the messages of the people who run a Lantern server, and
// the answers to them (SPEC.md § 5.9), for the kit's screens
// (activity/server_messages_activity, action/message_flow). Every call
// blocks, off the UI thread, on the connection it is given. The texts are
// someone else's: nothing here acts on what they say.
//
// For an app linked with the Lantern SDK (README, "Using it").
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#if __has_include(<lantern/rich_messages.hpp>)

#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "lantern_kit/message_parts.hpp"
#include "lantern_kit/servers.hpp"
#include "lantern_kit/session.hpp"
#include "util/server_space.hpp"

namespace server_messages
{

// Whose, and with what: servers.json's entry as it is now, and the client's world.
struct With
{
    const lantern_kit::Server& server;
    lantern_kit::Env&          env;
    lantern::CredentialStore&  store;
};

// What the reads of one server leave for the calls after them: where each
// message stands in its list (the kit asks for the ones before a message, the
// server gives them after a cursor) and the images. Any thread.
class Shelf
{
  public:
    void        note(const lantern::Messages& page);
    std::string before(const std::string& id) const;   // "": nothing older
    const lantern_kit::MessageImages& images() const { return pictures; }

  private:
    mutable std::mutex                 lock;
    std::map<std::string, std::string> next;   // a message's id: the page after its own
    lantern_kit::MessageImages         pictures;
};

// The newest messages, or with `before` (a message's id) the ones older than
// it. Not sanitized: the kit's screen does it, action/server_messages_flow too.
server_space::ConversationReply read(const With& with, Shelf& shelf, const std::string& before = "");

// The same, with what the main screen needs to know besides.
struct Look
{
    server_space::ConversationReply reply;
    // Whether the server may be told what was seen: absent when it does not ask.
    std::optional<bool> views;
    bool                suspended = false;   // the access is: its account is not read, `views` says nothing
    // It has messages and this console has no right to them: signing in again
    // would give it (it was never asked for, or the account has it since).
    bool again = false;
};
Look look(const With& with, Shelf& shelf);

// `draft.key` is what makes the same text sent again one message.
server_space::SendReply send(const With& with, const server_space::Draft& draft);
// Read up to the message `id`, on every device of the account.
bool mark_read(const With& with, const std::string& id);
// Takes a message out of the person's own view; false, with why.
bool remove(const With& with, const std::string& id, std::string* why);
// The account's answer to a message's question; false, with why.
bool answer(const With& with, const std::string& id, const std::string& choice, std::string* why);
// The image's file, checked by the SDK; nothing when it is not to be had.
std::optional<std::vector<uint8_t>> image(const With& with, const Shelf& shelf, const rich_message::Image& which);

// The account's agreement to say which messages were seen; false, with why.
bool share_views(const With& with, bool on, std::string* why);
enum class Told
{
    YES,
    NOT_SHARED,   // the agreement is no longer there: nothing was sent, nor is to be
    NOT_YET,      // no answer: to say again later
};
Told say_seen(const With& with, const std::vector<std::string>& ids);

}   // namespace server_messages

#endif   // the Lantern SDK's rich messages
