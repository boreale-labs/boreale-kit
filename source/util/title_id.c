// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "title_id.h"

#include <string.h>

static int hex_value(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static bool is_blank(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

bool title_id_parse(const char *text, uint64_t *out)
{
    if (!text || !out) return false;
    while (is_blank(*text)) text++;
    if (text[0] == '0' && (text[1] == 'x' || text[1] == 'X')) text += 2;
    uint64_t id = 0;
    int digits = 0;
    while (hex_value(*text) >= 0) {
        if (++digits > TITLE_ID_TEXT_LEN) return false;
        id = (id << 4) | (uint64_t)hex_value(*text++);
    }
    while (is_blank(*text)) text++;
    if (digits == 0 || *text != '\0') return false;
    *out = id;
    return true;
}

void title_id_format(uint64_t id, char *out)
{
    static const char hex[] = "0123456789ABCDEF";
    for (int i = 0; i < TITLE_ID_TEXT_LEN; i++) out[i] = hex[(id >> (60 - 4 * i)) & 0xF];
    out[TITLE_ID_TEXT_LEN] = '\0';
}

bool title_id_normalize(const char *text, char *out)
{
    uint64_t id;
    if (!title_id_parse(text, &id)) {
        out[0] = '\0';
        return false;
    }
    title_id_format(id, out);
    return true;
}

TitleFamily title_id_family(uint64_t id)
{
    switch ((unsigned)(id >> 56)) {
        case 0x00: return TitleFamily_System;
        case 0x01: return TitleFamily_Switch1;
        case 0x04: return TitleFamily_Switch2;
        case 0x05: return TitleFamily_Forwarder;
        default:   return TitleFamily_Unknown;
    }
}

bool title_id_is_switch2(uint64_t id) { return title_id_family(id) == TitleFamily_Switch2; }

bool title_id_is_game(uint64_t id)
{
    // The system keeps what is below; an application's id ends in 000, its update's and add-ons' do not.
    const uint64_t first = 0x0100000000010000ULL, past = 0x0200000000000000ULL, part = 0x1FFF;
    return title_id_is_switch2(id) || (id >= first && id < past && (id & part) == 0);
}

const char *title_family_name(TitleFamily family)
{
    switch (family) {
        case TitleFamily_System:    return "system";
        case TitleFamily_Switch1:   return "switch1";
        case TitleFamily_Switch2:   return "switch2";
        case TitleFamily_Forwarder: return "forwarder";
        default:                    return "unknown";
    }
}
