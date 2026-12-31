// SignInActivity — signing in to a server as on a web site, the same screen in
// every app: the server's name, a QR code and a code to approve on a phone,
// the server's key to compare, and beside them an invitation's code and the
// console's name when the server takes them. No password is ever typed here.
// How it ends is said in place (approved, refused, expired, no answer, not
// secure, the server's key changed), with what to do next.
//
// While the code waits, a strip under it says where the pairing stands (the
// code is waited for, it was given and is to be approved, no answer) and counts
// the time left, on a ring that empties (view/pairing_clock). A server that
// requires choices before any code (Started::terms) has them answered first,
// on the sharing screen: nothing is sent before, and a refusal sends nothing.
//
// The app gives a Service and nothing of its protocol is known here
// (util/sign_in.hpp has the states and the waits; Service::start runs off the
// UI thread). The layout is the kit's (resources/xml/activity/sign_in.xml).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <atomic>
#include <aurore.hpp>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <aurore/cadran/ui/guarded.hpp>

#include "util/sign_in.hpp"
#include "view/pairing_clock.hpp"

class SignInActivity : public aurore::Activity
{
  public:
    CONTENT_FROM_XML_RES("activity/sign_in.xml");

    struct Service
    {
        std::string server;     // its name: "Living room shelf"
        std::string address;    // under it: "shelf.example.org"; may be empty
        std::string provider;   // who runs it, when it says; may be empty
        std::string icon;       // a Cadran icon in place of the name's first letter; may be empty
        std::vector<uint8_t> logo;   // the server's picture, PNG or JPEG (server_space::logo_ok), without `icon`
        std::string note;       // what the access allows, in place of the kit's words; may be empty
        std::string device;     // this console's name, sent with each request
        // The person types the code on the page (GitHub); otherwise the page
        // shows it and it is only compared.
        bool code_typed = false;
        bool invitation = false;   // the server takes an invitation's code
        // Set: the console's name can be changed here. Called with the new one,
        // to keep it, before a new code is asked for under that name.
        std::function<void(const std::string& device)> rename;
        // Asks the server for a code, or redeems an invitation. Blocking, off
        // the UI thread; it may run again while an older attempt still asks.
        std::function<sign_in::Started(const sign_in::Request&)> start;
        // Whether the person may agree to what a server requires before its code
        // (a parent's code); on the UI thread. Unset: yes. Refusing never asks.
        std::function<bool()> allowed;
        // The server this app's backups go to now, when it is another one than
        // this: a yes to them here moves them. "" else.
        std::string backups_elsewhere;
        // Once the screen has closed: signed in (the access is kept) or not.
        std::function<void(bool signed_in)> done;
    };

    // Opens the screen and asks for a code. False when one is open already:
    // `service` is dropped, its `done` never called.
    static bool show(Service service);

    ~SignInActivity() override;
    void onContentAvailable() override;

  private:
    explicit SignInActivity(Service s);

    void begin(const std::string& invitation = "", std::optional<sharing::Items> agreed = {}, std::optional<services::Set> services = {});
    void show_terms();
    void build_status(aurore::Box* into);
    void update(sign_in::State next);
    void build_head();
    void build_offer();
    void build_outcome();
    void build_side();
    void add_row(const char* icon, const std::string& title, const std::string& text, std::function<void()> act);
    void ask_invitation();
    void ask_device();
    void tick();        // every second
    void tick_text();
    void close_later();
    void close(bool signed_in);

    Service                            service;
    sign_in::State                     state;
    std::shared_ptr<std::atomic<bool>> given_up;   // the attempt under way's
    aurore::Label*                     progress = nullptr;   // where it stands, in words
    aurore::Label*                     left = nullptr;       // the time left, "4:32"
    PairingClock*                      clock = nullptr;
    std::string                        invitation;           // the attempt under way's
    std::optional<sharing::Items>      agreed;               // what was accepted of the server's terms
    std::optional<services::Set>       services;             // and of its services
    bool                               closing = false;
    ui::Alive                          alive = ui::make_alive();

    AURORE_BIND(aurore::Box, head, "si_head");
    AURORE_BIND(aurore::Box, body, "si_state");
    AURORE_BIND(aurore::Box, side, "si_side");
};
