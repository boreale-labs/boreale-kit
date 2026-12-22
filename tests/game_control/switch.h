// Minimal fake <switch.h> for the game_control host tests: the ns and set
// calls core/game_control.c and core/nacp_read.c make, played by test.c.
#pragma once
#include "../fake_switch_base.h"

typedef struct { char name[0x200]; char author[0x100]; } NacpLanguageEntry;
// libnx's layout where the code reads it: the title entries at 0, the display
// version at 0x3060, the titles' format at 0x3215, 0x4000 bytes in all.
typedef struct { NacpLanguageEntry lang[16]; u8 x3000[0x60]; char display_version[0x10]; u8 rest[0xF90]; } NacpStruct;
typedef struct { NacpStruct nacp; u8 icon[0x20000]; } NsApplicationControlData;
typedef enum { NsApplicationControlSource_CacheOnly = 0, NsApplicationControlSource_Storage = 1 } NsApplicationControlSource;
typedef struct { u8 unk_x0[0x80]; } NsApplicationOccupiedSize;

Result nsInitialize(void);
void   nsExit(void);
Result nsGetApplicationControlData(NsApplicationControlSource source, u64 application_id, NsApplicationControlData *buffer,
                                   size_t size, u64 *actual_size);
Result nsCalculateApplicationOccupiedSize(u64 application_id, NsApplicationOccupiedSize *out);

typedef enum {
    SetLanguage_JA = 0, SetLanguage_ENUS = 1, SetLanguage_FR = 2, SetLanguage_DE = 3, SetLanguage_IT = 4,
    SetLanguage_ES = 5, SetLanguage_ZHCN = 6, SetLanguage_KO = 7, SetLanguage_NL = 8, SetLanguage_PT = 9,
    SetLanguage_RU = 10, SetLanguage_ZHTW = 11, SetLanguage_ENGB = 12, SetLanguage_FRCA = 13, SetLanguage_ES419 = 14,
    SetLanguage_ZHHANS = 15, SetLanguage_ZHHANT = 16, SetLanguage_PTBR = 17, SetLanguage_Total = 18,
} SetLanguage;
Result setInitialize(void);
void   setExit(void);
Result setGetSystemLanguage(u64 *language_code);
Result setMakeLanguage(u64 language_code, SetLanguage *language);
