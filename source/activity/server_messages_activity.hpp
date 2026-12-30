// ServerMessagesActivity — "Messages": what the person and the people who run a
// server wrote to each other, and their announcements to everyone; the same
// screen in every app. The newest are at the bottom, over the line to write
// one. A message that could not be sent is kept there, to try again.
//
// The app gives a Service; the data is plain (util/server_space.hpp) and
// nothing of the protocol is known here. A message changes nothing by itself:
// what it holds beyond its text (view/message_view) is what the app takes.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <aurore.hpp>
#include <functional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include <aurore/cadran/ui/guarded.hpp>

#include "util/server_space.hpp"
#include "view/message_view.hpp"

class ServerMessagesActivity : public aurore::Activity
{
  public:
    CONTENT_FROM_XML_RES("activity/server_messages.xml");

    // Every call that may block runs off the UI thread.
    struct Service
    {
        server_space::Server server;
        std::function<server_space::ConversationReply()> load;   // the newest messages
        // The ones before the message `id`. Unset: no older ones are asked for.
        std::function<server_space::ConversationReply(const std::string& id)> older;
        // Unset: nothing can be written.
        std::function<server_space::SendReply(const server_space::Draft& draft)> send;
        // Read up to the message `id`, on every device of the account.
        std::function<bool(const std::string& id)> mark_read;
        // Takes a message out of the person's own view; false, with why. Unset: not offered.
        std::function<bool(const std::string& id, std::string* why)> remove;
        // Seconds between two looks for new ones while the screen is the one in
        // use; 0: none but refresh()'s, for an app told by its server's events.
        int every = 0;
        // Opens the sign-in screen, once this one has closed. Unset: not offered.
        std::function<void()> sign_in_again;
        // Shows what the server requires, when a call says it waits for the
        // agreement (server_space::owes, Sent::TERMS, WHY_TERMS): then what was
        // asked is done again. Unset: said, without a way from here.
        server_space::Agreement agreement;
        // What the server's rich messages may do. Unset: their text, in its blocks.
        message_view::Host host{};
    };

    explicit ServerMessagesActivity(Service s);
    ~ServerMessagesActivity() override;
    void onContentAvailable() override;

    // The server said a message came (an event): the screen, when one is open,
    // asks for it. On the UI thread.
    static void refresh();

  private:
    enum class Writing
    {
        IDLE,
        SENDING,
        NOT_SENT,   // `draft` waits, `not_sent` says why
    };

    // `quiet`: nobody asked, a failure goes to the journal only.
    void load(bool quiet = false);
    std::string focused_message();   // its id, "" for none
    void load_older();
    void fill(bool to_bottom, const std::string& focus_id = "");
    void add_message(const server_space::Message& m, const std::string& focus_id);
    void add_notice();
    void fill_foot();
    void read_all(const server_space::Message& m);
    void answered(const std::string& id, const std::string& choice);
    void look();   // says which messages were on the screen, whole
    void write(const std::string& initial);
    void send();
    void sent(const server_space::SendReply& reply);
    void not_sent_menu();
    void ask_remove(const std::string& id);
    void leave();
    void sign_in_again();
    // The screen of what the server requires, `then` once answered.
    void agree(std::function<void()> then);
    void scroll_to_bottom();

    Service                         service;
    server_space::Lead              lead;
    server_space::ConversationReply reply;
    bool                            loaded = false;
    bool                            loading = false;
    bool                            again = false;   // refresh() while loading
    size_t                          shown;           // how many of the newest are built
    std::string                     read_id;         // the last one said read
    Writing                         writing = Writing::IDLE;
    server_space::Draft             draft;
    std::string                     not_sent;
    aurore::View*                   focus_on = nullptr;   // fill(): the message to focus
    ui::Alive                       alive = ui::make_alive();
    aurore::RepeatingTimer          look_timer;
    // The messages shown whole here (their id, and the view that holds them),
    // and those said seen already.
    std::vector<std::pair<std::string, aurore::View*>> whole;
    std::set<std::string>           in_sight;
    std::set<std::string>           seen;
    aurore::RepeatingTimer          sight_timer;

    AURORE_BIND(aurore::Box, head, "cv_head");
    AURORE_BIND(aurore::ScrollingFrame, frame, "cv_scroll");
    AURORE_BIND(aurore::Box, list, "cv_list");
    AURORE_BIND(aurore::Box, foot, "cv_foot");
};
