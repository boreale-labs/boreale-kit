# A link between two consoles

`util/direct_link` joins two consoles by radio, with no router and no network around them: the games' local communication (`ldn`). It is the transport under a transfer between two consoles away from home. What such a link may do is in the Lantern specification, § 19.8; this page says how the kit keeps to it, how an app calls it, and what a trial on two consoles must still show.

Back to [what the kit does](features.md).

**Off by default, and not tried on a console yet.** An app that has it shows its own setting, off, before anything. Everything below was run on a fake radio (`tests/direct_link`) and on the simulator's.

## The rules

| Rule | Where |
|---|---|
| Nothing opens by itself: only `open()` or `join()`, called from what the user does on that console. The app's setting only allows it (`set_allowed`, off by default). | `L-19.8-3` |
| Never where the parental controls restrict communication with others, nor where that cannot be read. Two reads, the setting and the system's own answer; the stricter one decides. No PIN is asked. | `L-19.8-4` |
| One other console, one link at a time. | `L-19.8-5` |
| Closed by `close()` when the transfer ends, by `shutdown()` when the app closes, when the other console is gone, and after 2 minutes with nobody. | `L-19.8-5` |
| The console goes back to the network it left. The networks it keeps are never touched: the kit only asks the system to connect again, once, when the network is not back by itself after 30 s. | `L-19.8-5` |
| The radio says a name and 16 bytes drawn at random: no account, no serial number, no server, no file. | `L-19.8-6` |

Whatever way a link ends, an error included, the same code gives the radio back and watches the network until it is back, or says after 50 s that it is not.

What goes over the link is not the transport's: the caller speaks HTTPS to a pinned certificate (`L-19.8-1`, `L-19.8-2`, `L-19.8-7`), which the Lantern SDK does. `ldn` wants a passphrase; the kit's is public and protects nothing.

## Calling it

```cpp
#include "util/direct_link.hpp"

direct_link::set_allowed(settings.direct_link);   // the app's own setting, off by default

// On the user's request, off the UI thread (each call may take seconds):
if (direct_link::open(console_name) != direct_link::End::None) { /* say why */ }
// or, on the other console:  direct_link::join();

while (direct_link::busy()) {
    direct_link::step();                           // every 300 ms or so
    const auto st = direct_link::status();
    if (st.phase == direct_link::Phase::Linked) { /* st.other: where the other console is */ }
}

direct_link::close();      // the transfer ended; keep stepping until !busy()
direct_link::shutdown();   // the app is closing
```

- `open()` and `join()` answer `End::None` when the link is being made, or why nothing was opened: `Off`, `Busy`, `Restricted`, `Unread`, `Airplane`, `NoRadio`, `Failed`.
- `status()` says the phase (`Waiting`, `Linked`, `Returning`, `Idle`), why the last link ended, the seconds left before it closes with nobody, both addresses once linked (host order; `link_local` when both are in `169.254/16`), the name the other console says (the joining side only) and the link's random value, the same on both consoles.
- While a link is up the console is off its network: no server, no broker. The app stops what needs them. The automatic sleep is held off (`util/keep_awake`).
- The name given to `open()` is a console's, never an account's: 32 bytes of UTF-8 at most, cleaned and cut here.
- The console's side is `core/direct_link_nx.c`; an app's simulator builds `sim/sim_direct_link.c` instead.

## The screen

`activity/direct_link_activity` is the screen two consoles are linked from, so that no app draws its own:

```cpp
DirectLinkActivity::show({
    .name = lantern_kit::load_device_name(),          // said by radio
    .give = { "upload", title, text, ready },           // opens
    .take = { "download", title, text, ready },         // joins
    .opening = ..., .linked = ..., .dropped = ...,     // stop what needs the network, start what goes over the link
    .ended = ...,                                      // back on the network, or nothing opened
    .doing = ...,                                      // what goes over the link now
});
```

It shows the two ways, the wait and its seconds, the same code on both screens (the first 8 digits of the link's random value), the return to the network and why a link ended. B stops the wait and asks before closing a link; leaving the screen closes it. `util/direct_link_page` is what it decides from a status (host-tested). The app calls `direct_link::set_allowed()` before showing it and `direct_link::shutdown()` when it closes.

## In the simulator

`<APP>_SIM_DIRECT_LINK` picks what the radio does: unset, the other console is there after 3 s (`169.254.77.1` and `.2`); `loop` (both at `127.0.0.1`), `alone`, `lost`, `restricted`, `unread`, `airplane`, `noradio`, `slow` (the network comes back only once asked for), `stuck` (never).

## The journal

Module `direct_link`, every level used. Each call of the console's services leaves a line with the code it returned. It never holds an address, a network's name, a console's or a user's name; it says the first 8 hex digits of the link's random value, so that the journals of both consoles can be read side by side.

```
I direct_link parental controls: communication setting=free system_answer=free
I direct_link network before: connected
I direct_link open asked: taking the radio, the console leaves its network
I direct_link console: applet_type=0 hos=21.0.0
D direct_link ldnInitialize(ldn:u) rc=0x0
D direct_link ldnCreateNetwork rc=0x0
I direct_link network: channel=6 link_level=3 consoles=1/2 security=1 version=0
I direct_link linked: role=open channel=6 consoles=2 addresses in 169.254/16=yes value 3fa91c07… after 8420 ms
I direct_link link ended: closed (role=open, phase=linked, after 95210 ms)
I direct_link network back after 3120 ms, by itself
```

## What a trial on two consoles must show

Two consoles side by side, the journal at Debug, the link allowed in the app on both. One opens, the other joins within 2 minutes. After each case, keep both journals.

1. **The link is made.** On the console that opens: `ldnInitialize(ldn:u) rc=0x0` and `ldnCreateNetwork rc=0x0`. On the one that joins: `ldnScan found=1` or more (Verbose), then `ldnConnect rc=0x0`. On both: a `linked:` line with the same value. To try in both directions, a Switch 2 opening for a Switch 1 and the reverse; a Switch 1 runs the app from the album, not over a game. A refusal is an answer too: the line holds its code (`0x2ecb`, `0xc2cb`).
2. **The addresses.** The `linked:` line says `addresses in 169.254/16=yes` on both. A `no` means the Lantern rule for such a link has to be read again.
3. **The network comes back**, on both consoles, with `network back after … ms, by itself` (or `once asked for`), after each of: the transfer closed by the app; 2 minutes with nobody (`link ended: nobody`); the other console closing first (`link ended: lost`); a console put to sleep and woken while linked (`link ended: lost`, then the return); the app closed from HOME while linked (no line can be written then: look at the console's network icon, and at the next start's journal). `network not back after 50000 ms` is the failure to report.
4. **The parental controls.** With "communicating with others" restricted on one console: `open refused: the parental controls restrict communication with others. Nothing was opened.`, and the line before it says what each read answered (`setting=`, `system_answer=`). Put the setting back afterwards.
5. **The time it takes**: the `after … ms` of the `linked:` line, and the channel it names.

The transport moves no bytes itself, so the speed of the link is measured elsewhere: by boreale-link's probe, and by the first real transfer over it.

## Kept for after the trial

They depend on what it shows: choosing the role alone (which model can open for which), asking for a 5 GHz channel, opening again by itself after a sleep, choosing among several consoles that are open at once (today: the first one found, with a warning in the journal).
