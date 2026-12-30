// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "outbox.h"

#include <stdio.h>
#include <string.h>

#include "bl_jread.h"
#include "bl_json.h"

#define TOKENS 96

static const char *const STATES[]  = { "pending", "sent", "failed" };
static const char *const REASONS[] = { "",       "expired", "terms",        "signed_out", "closed",
                                       "too_large", "full", "other_server", "pinned",     "refused" };
#define COUNT(a) (sizeof(a) / sizeof((a)[0]))

static const char *const KNOWN[] = { "schema", "uid",  "lan_url", "wan_url", "homebrew", "platform",
                                     "key_id", "size", "sha256",  "print",   "created",  "expires",
                                     "tried",  "done", "tries",   "state",   "reason" };

static bool lower(char c) { return c >= 'a' && c <= 'z'; }
static bool digit(char c) { return c >= '0' && c <= '9'; }

bool outbox_homebrew_valid(const char *homebrew)
{
    if (!homebrew || !lower(homebrew[0]) || strlen(homebrew) >= OUTBOX_HOMEBREW_MAX) return false;
    bool start = true;   // of a part, between the dots
    for (const char *p = homebrew; *p; p++) {
        if (start && !lower(*p) && !digit(*p)) return false;
        start = *p == '.';
        if (!start && !lower(*p) && !digit(*p) && *p != '_' && *p != '-') return false;
    }
    return !start;
}

bool outbox_path(const char *homebrew, const char *file, char *out, size_t cap)
{
    if (!outbox_homebrew_valid(homebrew)) return false;
    const int n = snprintf(out, cap, "%s/%s/%s", OUTBOX_DIR, homebrew, file);
    return n > 0 && (size_t)n < cap;
}

typedef struct {
    const char *text;
    BlJTok      toks[TOKENS];
    int         count;
} Doc;

// The value of the member `key` of the document's object, -1 when none.
static int member(const Doc *d, const char *key)
{
    int found = -1;
    for (int i = 1, k = 0; k < d->toks[0].size; k++) {
        if (bl_jread_eq(d->text, &d->toks[i], key)) found = i + 1;
        i = bl_jread_skip(d->toks, d->count, i + 1);
    }
    return found;
}

// A text with no control character (it goes into an HTTP request), absent
// reading as "": false for another type, one too long or a bad one.
static bool text_of(const Doc *d, const char *key, char *out, size_t cap)
{
    const int i = member(d, key);
    if (i < 0) return true;
    // Its escapes only make it longer than what it holds: none is cut.
    if ((size_t)(d->toks[i].end - d->toks[i].start) >= cap) return false;
    if (!bl_jread_str(d->text, &d->toks[i], out, cap)) return false;
    for (const char *p = out; *p; p++)
        if ((unsigned char)*p < 0x20 || *p == 0x7f) return false;
    return true;
}

// A count or a time, 0 or more; absent reading as 0.
static bool number_of(const Doc *d, const char *key, s64 *out)
{
    const int i = member(d, key);
    int64_t   v = 0;
    if (i >= 0 && (!bl_jread_int(d->text, &d->toks[i], &v) || v < 0)) return false;
    *out = v;
    return true;
}

static bool hex_of(const char *s, size_t len)
{
    for (size_t i = 0; i < len; i++)
        if (!digit(s[i]) && !(s[i] >= 'a' && s[i] <= 'f')) return false;
    return s[len] == '\0';
}

static bool url_ok(const char *url)
{
    if (!*url) return true;
    if (strchr(url, ' ')) return false;
    return !strncmp(url, "https://", 8) || !strncmp(url, "http://", 7);
}

static bool platform_ok(const char *s)
{
    for (const char *p = s; *p; p++)
        if (!lower(*p) && !digit(*p) && *p != '_' && *p != '-') return false;
    return *s != '\0';
}

// The document's tokens and its schema: OUTBOX_READ for one of this version or
// an earlier one.
static OutboxRead open_doc(Doc *d, const char *text, size_t len)
{
    if (len >= OUTBOX_TEXT_MAX) return OUTBOX_NEWER;
    d->text  = text;
    d->count = bl_jread_parse(text, len, d->toks, TOKENS);
    if (d->count == -2) return OUTBOX_NEWER;   // more members than this version writes
    if (d->count < 1 || d->toks[0].type != BlJ_Obj) return OUTBOX_INVALID;
    s64 schema;
    if (!number_of(d, "schema", &schema) || schema < 1) return OUTBOX_INVALID;
    return schema > OUTBOX_SCHEMA ? OUTBOX_NEWER : OUTBOX_READ;
}

static bool fields(Outbox *o, const Doc *d)
{
    s64  size = 0, tries = 0;
    char state[16] = "", reason[24] = "";
    if (!text_of(d, "uid", o->uid, sizeof o->uid) || !text_of(d, "lan_url", o->lan_url, sizeof o->lan_url) ||
        !text_of(d, "wan_url", o->wan_url, sizeof o->wan_url) ||
        !text_of(d, "homebrew", o->homebrew, sizeof o->homebrew) ||
        !text_of(d, "platform", o->platform, sizeof o->platform) ||
        !text_of(d, "key_id", o->key_id, sizeof o->key_id) || !text_of(d, "sha256", o->sha256, sizeof o->sha256) ||
        !text_of(d, "print", o->print, sizeof o->print) || !text_of(d, "state", state, sizeof state) ||
        !number_of(d, "size", &size) || !number_of(d, "created", &o->created) ||
        !number_of(d, "expires", &o->expires) || !number_of(d, "tried", &o->tried) ||
        !number_of(d, "done", &o->done) || !number_of(d, "tries", &tries))
        return false;
    // A reason this version does not know, a long one too, is still a refusal.
    if (!text_of(d, "reason", reason, sizeof reason)) snprintf(reason, sizeof reason, "refused");

    size_t s = 0;
    while (s < COUNT(STATES) && strcmp(state, STATES[s])) s++;
    if (s == COUNT(STATES)) return false;
    o->state = (OutboxState)s;
    size_t r = 0;
    while (r < COUNT(REASONS) && strcmp(reason, REASONS[r])) r++;
    o->reason = r == COUNT(REASONS) ? OUTBOX_REFUSED : (OutboxReason)r;

    if (size < 1 || size > (s64)OUTBOX_SIZE_MAX || tries > (s64)UINT32_MAX) return false;
    o->size  = (u64)size;
    o->tries = (u32)tries;
    return o->uid[0] && (o->lan_url[0] || o->wan_url[0]) && url_ok(o->lan_url) && url_ok(o->wan_url) &&
           outbox_homebrew_valid(o->homebrew) && platform_ok(o->platform) && hex_of(o->key_id, 16) &&
           hex_of(o->sha256, 64) && o->created > 0 && o->expires > 0;
}

OutboxRead outbox_parse(Outbox *o, const char *text, size_t len)
{
    Doc d;
    memset(o, 0, sizeof *o);
    OutboxRead r = open_doc(&d, text, len);
    if (r == OUTBOX_READ && !fields(o, &d)) r = OUTBOX_INVALID;
    if (r != OUTBOX_READ) memset(o, 0, sizeof *o);
    return r;
}

static bool known(const Doc *d, const BlJTok *key)
{
    for (size_t i = 0; i < COUNT(KNOWN); i++)
        if (bl_jread_eq(d->text, key, KNOWN[i])) return true;
    return false;
}

size_t outbox_write(const Outbox *o, const char *old, size_t old_len, char *out, size_t cap)
{
    Doc        d;
    OutboxRead was = OUTBOX_INVALID;
    if (old) was = open_doc(&d, old, old_len);
    if (was == OUTBOX_NEWER || (unsigned)o->state >= COUNT(STATES) || (unsigned)o->reason >= COUNT(REASONS)) return 0;

    BlJson j;
    bl_json_init(&j, out, cap < OUTBOX_TEXT_MAX ? cap : OUTBOX_TEXT_MAX);
    bl_json_obj(&j);
    bl_json_kint(&j, "schema", OUTBOX_SCHEMA);
    bl_json_kstr(&j, "uid", o->uid);
    bl_json_kstr(&j, "lan_url", o->lan_url);
    bl_json_kstr(&j, "wan_url", o->wan_url);
    bl_json_kstr(&j, "homebrew", o->homebrew);
    bl_json_kstr(&j, "platform", o->platform);
    bl_json_kstr(&j, "key_id", o->key_id);
    bl_json_kint(&j, "size", (int64_t)o->size);
    bl_json_kstr(&j, "sha256", o->sha256);
    bl_json_kstr(&j, "print", o->print);
    bl_json_kint(&j, "created", o->created);
    bl_json_kint(&j, "expires", o->expires);
    bl_json_kint(&j, "tried", o->tried);
    bl_json_kint(&j, "done", o->done);
    bl_json_kint(&j, "tries", o->tries);
    bl_json_kstr(&j, "state", STATES[o->state]);
    bl_json_kstr(&j, "reason", REASONS[o->reason]);
    if (was == OUTBOX_READ) {
        char one[512];
        for (int i = 1, k = 0; k < d.toks[0].size; k++) {
            if (!known(&d, &d.toks[i])) {
                if (!bl_jread_member(d.text, d.toks, d.count, i, one, sizeof one)) return 0;
                bl_json_members(&j, one);
            }
            i = bl_jread_skip(d.toks, d.count, i + 1);
        }
    }
    bl_json_obj_end(&j);
    return bl_json_end(&j);
}
