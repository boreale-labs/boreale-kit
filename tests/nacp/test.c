// Host tests for source/core/nacp.c: the name of a game from its control.nacp,
// tolerant of a longer block, an unknown titles format and a broken entry.
#include "check.h"
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#include "nacp.h"

#define ENTRY 0x300

static void set_title(u8 *titles, unsigned i, const char *name)
{
    memset(titles + (size_t)i * ENTRY, 0, ENTRY);
    strcpy((char *)titles + (size_t)i * ENTRY, name);
}

static u8 *plain(size_t size)
{
    u8 *n = (u8 *)calloc(1, size);
    return n;
}

static void test_plain(void)
{
    u8 *n = plain(NACP_SIZE);
    set_title(n, 0, "Star Quest");
    set_title(n, 3, "Quete des etoiles");
    char out[64];
    CHECK(nacp_name(n, NACP_SIZE, 3, out, sizeof(out)) && strcmp(out, "Quete des etoiles") == 0);
    // An empty entry falls back to the first one with a name.
    CHECK(nacp_name(n, NACP_SIZE, 5, out, sizeof(out)) && strcmp(out, "Star Quest") == 0);
    CHECK(!nacp_name(n, NACP_SIZE - 1, 0, out, sizeof(out)) && out[0] == '\0');
    free(n);
}

static void test_longer_block(void)
{
    // A newer revision may be longer than NACP_SIZE: the extra bytes are ignored.
    u8 *n = plain(NACP_SIZE + 0x100);
    memset(n + NACP_SIZE, 0xAB, 0x100);
    set_title(n, 0, "Star Quest");
    char out[64];
    CHECK(nacp_name(n, NACP_SIZE + 0x100, 0, out, sizeof(out)) && strcmp(out, "Star Quest") == 0);
    free(n);
}

static void test_broken_entry(void)
{
    u8 *n = plain(NACP_SIZE);
    set_title(n, 0, "Bad \xC3 name");   // not UTF-8
    set_title(n, 1, "Good Name");
    char out[64];
    // The broken preferred entry does not hide the next usable one.
    CHECK(nacp_name(n, NACP_SIZE, 0, out, sizeof(out)) && strcmp(out, "Good Name") == 0);
    // A name filling its whole field (no terminator) is not used.
    u8 *m = plain(NACP_SIZE);
    memset(m, 'A', 0x200);
    CHECK(!nacp_name(m, NACP_SIZE, 0, out, sizeof(out)) && out[0] == '\0');
    free(n);
    free(m);
}

static void test_unknown_format(void)
{
    u8 *n = plain(NACP_SIZE);
    n[NACP_TITLES_FORMAT] = 2;   // a format this code does not know
    set_title(n, 0, "Star Quest");
    char out[64];
    CHECK(nacp_name(n, NACP_SIZE, 0, out, sizeof(out)) && strcmp(out, "Star Quest") == 0);
    // Bytes that are not text (a block of another layout) give no name.
    memset(n, 0x01, 0x3000);
    n[0x3000 - 1] = 0;
    CHECK(!nacp_name(n, NACP_SIZE, 0, out, sizeof(out)) && out[0] == '\0');
    free(n);
}

static void test_compressed(void)
{
    u8 titles[32 * ENTRY];
    memset(titles, 0, sizeof(titles));
    set_title(titles, 0, "Star Quest");
    u8 *n = plain(NACP_SIZE + 0x40);
    z_stream z;
    memset(&z, 0, sizeof(z));
    REQUIRE(deflateInit2(&z, 6, Z_DEFLATED, -15, 8, Z_DEFAULT_STRATEGY) == Z_OK);
    z.next_in = titles;
    z.avail_in = sizeof(titles);
    z.next_out = n + 2;
    z.avail_out = 0x3000 - 2;
    REQUIRE(deflate(&z, Z_FINISH) == Z_STREAM_END);
    const unsigned packed = (unsigned)z.total_out;
    deflateEnd(&z);
    n[0] = (u8)(packed & 0xFF);
    n[1] = (u8)(packed >> 8);
    n[NACP_TITLES_FORMAT] = 1;
    char out[64];
    CHECK(nacp_name(n, NACP_SIZE + 0x40, 0, out, sizeof(out)) && strcmp(out, "Star Quest") == 0);
    n[2] ^= 0xFF;   // a broken stream: no name, no crash
    n[3] ^= 0xFF;
    nacp_name(n, NACP_SIZE, 0, out, sizeof(out));
    free(n);
}

static void test_ratings(void)
{
    int8_t ages[NACP_RATING_COUNT];
    u8 *n = plain(NACP_SIZE);
    n[NACP_RATING_AGE] = 12;
    CHECK(nacp_rating_ages(n, NACP_SIZE, ages) && ages[0] == 12);
    CHECK(!nacp_rating_ages(n, NACP_RATING_AGE, ages) && ages[0] == -1);
    free(n);
}

int main(void)
{
    test_plain();
    test_longer_block();
    test_broken_entry();
    test_unknown_format();
    test_compressed();
    test_ratings();
    return CHECK_DONE("nacp: ok");
}
