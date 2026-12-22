// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "game_control.h"

#include <stdlib.h>
#include <switch.h>

#include "bl_trace.h"
#include "nacp.h"

#define LOGM "games"
#define LLU(x) ((unsigned long long)(x))

// NacpStruct's display_version: 0x10 bytes at 0x3060.
#define NACP_DISPLAY_VERSION      0x3060
#define NACP_DISPLAY_VERSION_SIZE 0x10

u8 core_game_language(void)
{
    u32 title_index;
    return nacp_console_language(&title_index);
}

bool core_game_control(u64 app_id, char *name, size_t name_size, char *version, size_t version_size, void *icon,
                       size_t *icon_size)
{
    if (name && name_size) name[0] = '\0';
    if (version && version_size) version[0] = '\0';
    if (icon_size) *icon_size = 0;
    const Result rn = nsInitialize();
    if (R_FAILED(rn)) {
        BL_TRACE(BL_LOG_WARN, LOGM, "ns not available for %016llX: 0x%08X", LLU(app_id), (unsigned)rn);
        return false;
    }
    NsApplicationControlData *cd = (NsApplicationControlData *)malloc(sizeof(*cd));
    if (!cd) BL_TRACE(BL_LOG_ERROR, LOGM, "no memory for the control data of %016llX", LLU(app_id));
    u64        size = 0;
    const bool ok = cd && nacp_read_control(app_id, cd, false, &size);
    if (ok) {
        if (name && name_size) {
            u32 title_index;
            nacp_console_language(&title_index);
            nacp_name(&cd->nacp, sizeof(cd->nacp), title_index, name, name_size);
        }
        if (version && version_size) {
            char shown[NACP_DISPLAY_VERSION_SIZE + 1] = {0};
            memcpy(shown, (const u8 *)&cd->nacp + NACP_DISPLAY_VERSION, NACP_DISPLAY_VERSION_SIZE);
            if (nacp_utf8_valid(shown, strlen(shown))) nacp_copy_utf8(version, version_size, shown);
        }
        if (icon && icon_size && size > sizeof(cd->nacp)) {
            size_t n = (size_t)(size - sizeof(cd->nacp));
            if (n > CORE_GAME_ICON_MAX) n = CORE_GAME_ICON_MAX;
            memcpy(icon, cd->icon, n);
            *icon_size = n;
        }
        BL_TRACE(BL_LOG_VERBOSE, LOGM, "control data of %016llX: %llu bytes", LLU(app_id), LLU(size));
    } else if (cd) {
        BL_TRACE(BL_LOG_DEBUG, LOGM, "%016llX has no readable control data", LLU(app_id));
    }
    free(cd);
    nsExit();
    return ok;
}

bool core_game_size(u64 app_id, u64 *bytes)
{
    *bytes = 0;
    Result rc = nsInitialize();
    if (R_FAILED(rc)) {
        BL_TRACE(BL_LOG_WARN, LOGM, "ns not available for the size of %016llX: 0x%08X", LLU(app_id), (unsigned)rc);
        return false;
    }
    NsApplicationOccupiedSize size;
    _Static_assert(sizeof(size) == CORE_GAME_OCCUPIED_SIZE, "NsApplicationOccupiedSize");
    memset(&size, 0, sizeof(size));
    rc = nsCalculateApplicationOccupiedSize(app_id, &size);
    nsExit();
    if (R_FAILED(rc)) {
        BL_TRACE(BL_LOG_DEBUG, LOGM, "size of %016llX not known: 0x%08X", LLU(app_id), (unsigned)rc);
        return false;
    }
    *bytes = core_game_occupied_sum((const u8 *)&size);
    BL_TRACE(BL_LOG_DEBUG, LOGM, "size of %016llX: %llu bytes", LLU(app_id), LLU(*bytes));
    return true;
}
