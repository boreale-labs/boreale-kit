// Host tests for source/core/game_control.c against a fake ns: a game's name
// in the console's language, its version and icon, what a caller leaves out,
// ns' cache then the storage, the failures (nothing stale left in what was
// asked, ns closed every time), and the size a game takes.
#include "check.h"
#include <string.h>

#include <switch.h>

#include "core/game_control.h"

#define GAME 0x0100AAAA00010000ULL

_Static_assert(sizeof(NacpStruct) == 0x4000, "NacpStruct");

static struct {
    Result      ns, size;
    int         open;
    bool        cached, stored;
    int         storage_reads;
    SetLanguage lang;
    size_t      icon;
    const char *version;
    u8          occupied[0x80];
} s;

Result nsInitialize(void)
{
    if (R_FAILED(s.ns)) return s.ns;
    s.open++;
    return 0;
}
void nsExit(void) { s.open--; }

Result nsGetApplicationControlData(NsApplicationControlSource source, u64 id, NsApplicationControlData *cd, size_t size,
                                   u64 *actual)
{
    CHECK(s.open == 1 && size == sizeof(*cd));
    if (source == NsApplicationControlSource_Storage) s.storage_reads++;
    if (id != GAME || !(source == NsApplicationControlSource_CacheOnly ? s.cached : s.stored)) return 1;
    memset(cd, 0, sizeof(*cd));
    strcpy(cd->nacp.lang[0].name, "Star Quest");
    strcpy(cd->nacp.lang[3].name, "La Quete des etoiles");
    memcpy(cd->nacp.display_version, s.version, strlen(s.version));   // may fill the field: no '\0'
    memset(cd->icon, 0x5A, s.icon);
    *actual = sizeof(cd->nacp) + s.icon;
    return 0;
}
Result nsCalculateApplicationOccupiedSize(u64 id, NsApplicationOccupiedSize *out)
{
    CHECK(s.open == 1 && id == GAME);
    memcpy(out, s.occupied, sizeof(*out));
    return s.size;
}
Result setInitialize(void) { return 0; }
void   setExit(void) { }
Result setGetSystemLanguage(u64 *code) { *code = 42; return 0; }
Result setMakeLanguage(u64 code, SetLanguage *lang) { CHECK(code == 42); *lang = s.lang; return 0; }

static void reset(void)
{
    memset(&s, 0, sizeof(s));
    s.cached = s.stored = true;
    s.lang = SetLanguage_FR;
    s.icon = 100;
    s.version = "1.2.0";
}

static u8 icon[CORE_GAME_ICON_MAX];

static void test_control(void)
{
    reset();
    char   name[CORE_GAME_NAME_MAX], version[0x20];
    size_t size = 7;
    CHECK(core_game_control(GAME, name, sizeof(name), version, sizeof(version), icon, &size));
    CHECK(strcmp(name, "La Quete des etoiles") == 0 && strcmp(version, "1.2.0") == 0);
    CHECK(size == 100 && icon[0] == 0x5A && icon[99] == 0x5A && icon[100] == 0);
    CHECK(s.open == 0 && s.storage_reads == 0);   // the cache was enough
    CHECK(core_game_language() == SetLanguage_FR + 1);
    // Another language, and the storage when the cache has nothing.
    s.lang = SetLanguage_ENUS;
    s.cached = false;
    CHECK(core_game_control(GAME, name, sizeof(name), version, sizeof(version), icon, &size));
    CHECK(strcmp(name, "Star Quest") == 0 && s.storage_reads == 1 && s.open == 0);
    // The largest icon, and a version that fills its field.
    s.icon = CORE_GAME_ICON_MAX;
    s.version = "1234567890.12345";
    CHECK(core_game_control(GAME, name, sizeof(name), version, sizeof(version), icon, &size));
    CHECK(size == CORE_GAME_ICON_MAX && strcmp(version, "1234567890.12345") == 0);
    // No icon.
    s.icon = 0;
    CHECK(core_game_control(GAME, name, sizeof(name), version, sizeof(version), icon, &size) && size == 0);
    // A version that is not text is not shown.
    s.version = "1.\xC3";
    CHECK(core_game_control(GAME, name, sizeof(name), version, sizeof(version), icon, &size) && version[0] == '\0');
}

static void test_only_what_is_asked(void)
{
    reset();
    char name[8];   // too short: cut, never past its end
    CHECK(core_game_control(GAME, name, sizeof(name), NULL, 0, NULL, NULL));
    CHECK(strcmp(name, "La Quet") == 0);
    size_t size = 0;
    CHECK(core_game_control(GAME, NULL, 0, NULL, 0, icon, &size) && size == 100);
    CHECK(core_game_control(GAME, NULL, 0, NULL, 0, NULL, NULL) && s.open == 0);
}

static void test_failures(void)
{
    reset();
    char   name[32] = "old", version[32] = "old";
    size_t size = 7;
    s.cached = s.stored = false;
    CHECK(!core_game_control(GAME, name, sizeof(name), version, sizeof(version), icon, &size));
    CHECK(!name[0] && !version[0] && size == 0 && s.open == 0);
    reset();
    s.ns = 0x1234;
    strcpy(name, "old");
    size = 7;
    CHECK(!core_game_control(GAME, name, sizeof(name), version, sizeof(version), icon, &size));
    CHECK(!name[0] && size == 0 && s.open == 0);
}

static void put(int storage, u8 id, int64_t base, int64_t update, int64_t dlc)
{
    u8           *e = s.occupied + storage * 0x20;
    const int64_t sizes[3] = { base, update, dlc };
    e[0] = id;
    memcpy(e + 8, sizes, sizeof(sizes));
}

static void test_size(void)
{
    reset();
    put(0, 5, 1000, 200, 30);
    put(1, 4, 4, 0, 0);
    put(2, 0, 999999, 999999, 999999);   // no storage: whatever is there does not count
    put(3, 2, -1, 5, 0);                 // a negative size neither
    u64 bytes = 7;
    CHECK(core_game_size(GAME, &bytes) && bytes == 1239 && s.open == 0);
    s.size = 1;
    CHECK(!core_game_size(GAME, &bytes) && bytes == 0 && s.open == 0);
    reset();
    s.ns = 1;
    bytes = 7;
    CHECK(!core_game_size(GAME, &bytes) && bytes == 0 && s.open == 0);
}

int main(void)
{
    test_control();
    test_only_what_is_asked();
    test_failures();
    test_size();
    return CHECK_DONE("game_control tests passed");
}
