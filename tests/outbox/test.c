// core/outbox.c: send.json written and read back, a newer schema left alone,
// the members this version does not know kept, and what is missing or wrong
// (a folder that would leave the outbox, a header injected through a text)
// read as nothing to send.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include <stdio.h>
#include <string.h>

#include "check.h"
#include "core/outbox.h"

#define SHA "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"

static Outbox sample(void)
{
    Outbox o;
    memset(&o, 0, sizeof o);
    strcpy(o.uid, "srv-1");
    strcpy(o.lan_url, "http://192.0.2.10:8080");
    strcpy(o.wan_url, "https://bridge.example.org");
    strcpy(o.homebrew, "playguard");
    strcpy(o.platform, "switch");
    strcpy(o.key_id, "00112233445566ff");
    strcpy(o.sha256, SHA);
    strcpy(o.print, "a \"print\" \\ of it");
    o.size    = 8u * 1024u * 1024u;
    o.created = 1830000000;
    o.expires = o.created + 3 * 86400;
    return o;
}

static bool same(const Outbox *a, const Outbox *b)
{
    return !strcmp(a->uid, b->uid) && !strcmp(a->lan_url, b->lan_url) && !strcmp(a->wan_url, b->wan_url) &&
           !strcmp(a->homebrew, b->homebrew) && !strcmp(a->platform, b->platform) && !strcmp(a->key_id, b->key_id) &&
           !strcmp(a->sha256, b->sha256) && !strcmp(a->print, b->print) && a->size == b->size &&
           a->created == b->created && a->expires == b->expires && a->tried == b->tried && a->done == b->done &&
           a->tries == b->tries && a->state == b->state && a->reason == b->reason;
}

static OutboxRead parse(Outbox *o, const char *text) { return outbox_parse(o, text, strlen(text)); }

static void test_round_trip(void)
{
    char         text[OUTBOX_TEXT_MAX];
    const Outbox o = sample();
    Outbox       back;
    const size_t n = outbox_write(&o, NULL, 0, text, sizeof text);
    CHECK(n > 0 && n == strlen(text));
    CHECK(outbox_parse(&back, text, n) == OUTBOX_READ && same(&o, &back));
    Outbox failed = o;
    failed.state  = OUTBOX_FAILED;
    failed.reason = OUTBOX_TOO_LARGE;
    failed.tries  = 4;
    failed.tried  = failed.done = o.created + 100;
    CHECK(outbox_write(&failed, NULL, 0, text, sizeof text) > 0);
    CHECK(parse(&back, text) == OUTBOX_READ && same(&failed, &back));
    CHECK(outbox_write(&o, NULL, 0, text, 40) == 0);
}

// The text of `o` with the value of one member replaced.
static const char *with(const char *key, const char *value)
{
    static char  out[OUTBOX_TEXT_MAX];
    char         text[OUTBOX_TEXT_MAX], needle[40];
    const Outbox o = sample();
    outbox_write(&o, NULL, 0, text, sizeof text);
    snprintf(needle, sizeof needle, "\"%s\":", key);
    char *at = strstr(text, needle);
    if (!at) return "";
    char *from = at + strlen(needle), *to = from;
    for (bool quoted = false; *to && (quoted || (*to != ',' && *to != '}')); to++) {
        if (*to == '\\' && to[1]) to++;
        else if (*to == '"') quoted = !quoted;
    }
    snprintf(out, sizeof out, "%.*s%s%s", (int)(from - text), text, value, to);
    return out;
}

static void test_refused(void)
{
    static const char *const BAD[][2] = {
        { "schema", "0" },          { "uid", "\"\"" },
        { "uid", "\"a\\r\\nX: y\"" }, { "lan_url", "\"ftp://x\"" },
        { "wan_url", "\"https://a b\"" }, { "homebrew", "\"../x\"" },
        { "homebrew", "\"a..b\"" },   { "homebrew", "\"a.\"" },
        { "homebrew", "\"A\"" },      { "platform", "\"\"" },
        { "key_id", "\"00112233445566FF\"" }, { "key_id", "\"00\"" },
        { "sha256", "\"00\"" },       { "size", "0" },
        { "size", "67108865" },       { "size", "\"8\"" },
        { "created", "0" },           { "expires", "-1" },
        { "tries", "4294967296" },    { "state", "\"later\"" },
    };
    Outbox o;
    for (size_t i = 0; i < sizeof BAD / sizeof BAD[0]; i++) {
        const char *text = with(BAD[i][0], BAD[i][1]);
        if (!CHECK(*text && parse(&o, text) == OUTBOX_INVALID && !o.uid[0])) printf("  %s = %s\n", BAD[i][0], BAD[i][1]);
    }
    CHECK(parse(&o, "") == OUTBOX_INVALID);
    CHECK(parse(&o, "{\"schema\":1") == OUTBOX_INVALID);
    CHECK(parse(&o, "[1]") == OUTBOX_INVALID);
    CHECK(parse(&o, "{}") == OUTBOX_INVALID);
    // One address is enough, and a reason not known is still a refusal.
    CHECK(parse(&o, with("lan_url", "\"\"")) == OUTBOX_READ);
    CHECK(parse(&o, with("reason", "\"some_later_reason_with_a_long_name\"")) == OUTBOX_READ && o.reason == OUTBOX_REFUSED);
    CHECK(parse(&o, with("reason", "\"later\"")) == OUTBOX_READ && o.reason == OUTBOX_REFUSED);
}

static void test_newer(void)
{
    const char *newer = "{\"schema\":2,\"uid\":\"srv-1\",\"size\":\"other\"}";
    const Outbox mine = sample();
    Outbox       o;
    char         out[OUTBOX_TEXT_MAX];
    CHECK(parse(&o, newer) == OUTBOX_NEWER && !o.uid[0]);
    CHECK(outbox_write(&mine, newer, strlen(newer), out, sizeof out) == 0);
    // Longer, or with more members, than this version writes: the same.
    static char big[OUTBOX_TEXT_MAX + 1];
    memset(big, ' ', sizeof big - 1);
    CHECK(parse(&o, big) == OUTBOX_NEWER);
    char many[1024] = "{\"schema\":1";
    for (int i = 0; i < 60; i++) snprintf(many + strlen(many), sizeof many - strlen(many), ",\"k%d\":1", i);
    strcat(many, "}");
    CHECK(parse(&o, many) == OUTBOX_NEWER);
}

static void test_unknown_kept(void)
{
    char         old[OUTBOX_TEXT_MAX], out[OUTBOX_TEXT_MAX];
    const Outbox o = sample();
    const size_t n = outbox_write(&o, NULL, 0, old, sizeof old);
    REQUIRE(n > 0);
    snprintf(old + n - 1, sizeof old - n + 1, ",\"root\":\"PEM\",\"more\":{\"a\":[1,2]}}");
    Outbox read;
    REQUIRE(parse(&read, old) == OUTBOX_READ);
    read.tries = 1;
    CHECK(outbox_write(&read, old, strlen(old), out, sizeof out) > 0);
    CHECK(strstr(out, "\"root\":\"PEM\"") && strstr(out, "\"more\":{\"a\":[1,2]}"));
    Outbox again;
    CHECK(parse(&again, out) == OUTBOX_READ && again.tries == 1 && same(&read, &again));
    // A new backup carries nothing over, nor does a damaged file.
    CHECK(outbox_write(&o, NULL, 0, out, sizeof out) > 0 && !strstr(out, "root"));
    CHECK(outbox_write(&o, "{\"root\":", 8, out, sizeof out) > 0 && !strstr(out, "root"));
}

static void test_paths(void)
{
    char path[256];
    CHECK(outbox_path("playguard", OUTBOX_PAYLOAD, path, sizeof path) &&
          !strcmp(path, "config/boreale/outbox/playguard/send.bin"));
    CHECK(outbox_path("io.example.app-2", OUTBOX_JSON, path, sizeof path));
    CHECK(!outbox_path("..", OUTBOX_JSON, path, sizeof path));
    CHECK(!outbox_path("a/b", OUTBOX_JSON, path, sizeof path));
    CHECK(!outbox_path("playguard", OUTBOX_JSON, path, 10));
}

int main(void)
{
    test_round_trip();
    test_refused();
    test_newer();
    test_unknown_kept();
    test_paths();
    return CHECK_DONE("outbox: round trip, wrong members, a newer schema, unknown members, paths passed");
}
