// Host tests for source/util/title_id.c: parsing, canonical text, families.
#include "check.h"
#include <string.h>

#include "title_id.h"

static void test_parse(void)
{
    uint64_t id = 0;
    CHECK(title_id_parse("0100000000010000", &id) && id == 0x0100000000010000ull);
    CHECK(title_id_parse("0x0400a1b2c3d4e000", &id) && id == 0x0400A1B2C3D4E000ull);
    CHECK(title_id_parse("  0X0400A1B2C3D4E000\n", &id) && id == 0x0400A1B2C3D4E000ull);
    CHECK(title_id_parse("1", &id) && id == 1);                       // left-padded
    CHECK(title_id_parse("FFFFFFFFFFFFFFFF", &id) && id == ~0ull);
    id = 42;
    CHECK(!title_id_parse("", &id) && id == 42);                      // untouched on failure
    CHECK(!title_id_parse("0x", &id));
    CHECK(!title_id_parse("   ", &id));
    CHECK(!title_id_parse("01000000000100000", &id));                 // 17 digits
    CHECK(!title_id_parse("010000000001000G", &id));
    CHECK(!title_id_parse("0100 0000 0001 0000", &id));
    CHECK(!title_id_parse(NULL, &id));
    CHECK(!title_id_parse("1", NULL));
    CHECK(id == 42);
}

static void test_format(void)
{
    char out[TITLE_ID_TEXT_LEN + 1];
    title_id_format(0x0400A1B2C3D4E000ull, out);
    CHECK(strcmp(out, "0400A1B2C3D4E000") == 0);
    title_id_format(1, out);
    CHECK(strcmp(out, "0000000000000001") == 0);
    CHECK(title_id_normalize(" 0x0400a1b2c3d4e000 ", out) && strcmp(out, "0400A1B2C3D4E000") == 0);
    CHECK(!title_id_normalize("nope", out) && out[0] == '\0');
}

static void test_family(void)
{
    CHECK(title_id_family(0x0100000000010000ull) == TitleFamily_Switch1);
    CHECK(title_id_family(0x0400000000010000ull) == TitleFamily_Switch2);
    CHECK(title_id_family(0x0500000000010000ull) == TitleFamily_Forwarder);
    CHECK(title_id_family(0x0000000000000001ull) == TitleFamily_System);
    CHECK(title_id_family(0x0200000000000000ull) == TitleFamily_Unknown);
    CHECK(title_id_is_switch2(0x04FFFFFFFFFFFFFFull));
    CHECK(!title_id_is_switch2(0x01FFFFFFFFFFFFFFull));
    CHECK(strcmp(title_family_name(TitleFamily_Switch2), "switch2") == 0);
    CHECK(strcmp(title_family_name(TitleFamily_Unknown), "unknown") == 0);
}

static void test_game(void)
{
    CHECK(title_id_is_game(0x0100000000010000ull));
    CHECK(title_id_is_game(0x01007EF00011E000ull));
    CHECK(title_id_is_game(0x0400A1B2C3D4E000ull));
    CHECK(!title_id_is_game(0x051EC3EBE3A5C000ull));   // a homebrew's HOME menu icon
    CHECK(!title_id_is_game(0x0100000000001000ull));   // the system's own
    CHECK(!title_id_is_game(0x01007EF00011E800ull));   // an update
    CHECK(!title_id_is_game(0x0200000000000000ull));
    CHECK(!title_id_is_game(0));
}

int main(void)
{
    test_parse();
    test_format();
    test_family();
    test_game();
    return CHECK_DONE("title_id: all tests passed");
}
