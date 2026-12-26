// title_id — a title's 64-bit id, as text and by family. Pure: the family is
// the id's top byte, so an app tells a Switch 2 title (04…) from a Switch 1
// one (01…), a forwarder (05…) or a system title (00…) without a service.
// Not certain: a "Switch 2 Edition" of a Switch 1 game may keep an 01… id
// and then reads as Switch 1; the id alone cannot say more (workbench#1186).
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    TitleFamily_Unknown = 0,  // a top byte none of the others claims
    TitleFamily_System,       // 00…: system titles and modules
    TitleFamily_Switch1,      // 01…: a Switch 1 application, or a system application
    TitleFamily_Switch2,      // 04…: a Switch 2 application
    TitleFamily_Forwarder,    // 05…: a homebrew's HOME menu icon (SYSINFO_FWD_ID_PREFIX)
} TitleFamily;

#define TITLE_ID_TEXT_LEN 16  // hex digits; the buffer needs one more for the NUL

// Reads an id written as 16 hex digits, any case, with an optional "0x" and
// blanks around it. Fewer digits are left-padded with zeros (a bare "1" is
// 0000000000000001). Returns false for empty text, a non-hex character, or
// more than 16 digits; *out is then left alone.
bool title_id_parse(const char *text, uint64_t *out);

// The canonical text: 16 upper-case hex digits and a NUL. `out` holds 17 bytes.
void title_id_format(uint64_t id, char *out);

// Parse then format: "0x0400a1b2c3d4e000" gives "0400A1B2C3D4E000". False when
// the text is not an id (`out` is then empty).
bool title_id_normalize(const char *text, char *out);

TitleFamily title_id_family(uint64_t id);
bool        title_id_is_switch2(uint64_t id);

// A game, not a homebrew's HOME menu icon nor a program of the system: a Switch 2
// title, or an application's own id in the Switch 1 range.
bool title_id_is_game(uint64_t id);

// "system", "switch1", "switch2", "forwarder", "unknown": for logs and reports.
const char *title_family_name(TitleFamily family);

#ifdef __cplusplus
}
#endif
