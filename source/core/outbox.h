// outbox — a backup waiting on the SD card to be sent: an app writes it,
// already encrypted, before sending it, and the console's agent finishes the
// sending when the app is closed. At most one for each homebrew:
//
//     sd:/config/boreale/outbox/<homebrew>/send.bin    the bytes, as they go
//     sd:/config/boreale/outbox/<homebrew>/send.json   this: where and what
//
// Neither holds a key, a token or anything in clear: the agent reads the
// access of the server `uid` where the apps keep it.
//
// send.json carries `schema`. A field added keeps it; a meaning changed makes
// it grow. A newer one is not read (OUTBOX_NEWER) and never written over, and
// the members this version does not know are kept when the file is written
// again. No allocation, and no file access: the caller reads and writes.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <stdbool.h>

#include "nx_types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define OUTBOX_SCHEMA   1
// Under the SD card's root.
#define OUTBOX_DIR      "config/boreale/outbox"
#define OUTBOX_JSON     "send.json"
#define OUTBOX_PAYLOAD  "send.bin"
// The room of send.json's text: a longer one is not this version's.
#define OUTBOX_TEXT_MAX 4096
// The largest backup a server takes (Lantern SPEC.md 9.5).
#define OUTBOX_SIZE_MAX (64u * 1024u * 1024u)

#define OUTBOX_UID_MAX      65
#define OUTBOX_URL_MAX      257
#define OUTBOX_HOMEBREW_MAX 129
#define OUTBOX_PLATFORM_MAX 33
#define OUTBOX_KEY_ID_MAX   17    // 16 hex digits
#define OUTBOX_SHA256_MAX   65    // 64 hex digits
#define OUTBOX_PRINT_MAX    129

typedef enum {
    OUTBOX_PENDING,
    OUTBOX_SENT,
    OUTBOX_FAILED,   // given up: `reason` says why
} OutboxState;

typedef enum {
    OUTBOX_NO_REASON,
    OUTBOX_EXPIRED,        // not sent before `expires`
    OUTBOX_TERMS,          // the server waits for the person's agreement
    OUTBOX_SIGNED_OUT,     // the access was revoked
    OUTBOX_CLOSED,         // the server takes no new backup
    OUTBOX_TOO_LARGE,      // above the size the server takes
    OUTBOX_FULL,           // the account's room is used up
    OUTBOX_OTHER_SERVER,   // another server answers at this address
    OUTBOX_PINNED,         // its certificate is pinned: the agent cannot check it
    OUTBOX_REFUSED,        // anything else, one a later version names included
} OutboxReason;

typedef struct {
    char uid[OUTBOX_UID_MAX];             // the server's
    char lan_url[OUTBOX_URL_MAX];         // its addresses, "" for none: one at least
    char wan_url[OUTBOX_URL_MAX];
    char homebrew[OUTBOX_HOMEBREW_MAX];   // "playguard"
    char platform[OUTBOX_PLATFORM_MAX];   // "switch"
    char key_id[OUTBOX_KEY_ID_MAX];       // of the key send.bin is encrypted with
    char sha256[OUTBOX_SHA256_MAX];       // of send.bin
    char print[OUTBOX_PRINT_MAX];         // of its content, as the app tells whether it changed; may be ""
    u64  size;                            // of send.bin
    s64  created, expires;                // POSIX seconds
    s64  tried;                           // the last try, 0: none
    s64  done;                            // when it was sent or given up, 0: pending
    u32  tries;
    OutboxState  state;
    OutboxReason reason;
} Outbox;

typedef enum {
    OUTBOX_READ,
    OUTBOX_INVALID,   // not JSON, or a member missing or wrong: nothing to send
    OUTBOX_NEWER,     // a newer version's: nothing to send, and left as it is
} OutboxRead;

// A homebrew's id as Lantern writes one, so also a safe folder name.
bool outbox_homebrew_valid(const char *homebrew);
// "config/boreale/outbox/<homebrew>/<file>"; false for an id that is not one or
// a `cap` too small.
bool outbox_path(const char *homebrew, const char *file, char *out, size_t cap);

// send.json into `o`, which is all zeros unless OUTBOX_READ is returned.
OutboxRead outbox_parse(Outbox *o, const char *text, size_t len);

// The text of send.json for `o`; the length written, 0 when it does not fit.
// `old` is the text `o` was read from, NULL for a new backup: its members this
// version does not know are kept, and 0 is returned when it is a newer one's.
size_t outbox_write(const Outbox *o, const char *old, size_t old_len, char *out, size_t cap);

#ifdef __cplusplus
}
#endif
