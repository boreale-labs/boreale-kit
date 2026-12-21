// Host tests for source/core/capabilities.c: the table and the startup lines.
#include "check.h"
#include <string.h>

#include "capabilities.h"

static SysInfo s_info;
void sysinfo_get(SysInfo *out) { *out = s_info; }

static SysPlatformFacts F(bool ams, bool kai, u32 model)
{
    SysPlatformFacts f = { ams, kai, model };
    return f;
}

static void test_table(void)
{
    SysPlatformFacts atmo = F(true, false, 1), kai = F(false, true, 9), stock = F(false, false, 1);
    SysPlatformFacts hw2 = F(false, false, 9), none = F(false, false, 0);
    CHECK(sys_capabilities_of(&atmo) == SYS_CAP_ALL);
    CHECK(sys_capabilities_of(&kai) == 0);
    CHECK(sys_capabilities_of(&hw2) == 0);                 // a Switch 2 model without kaiHEN
    CHECK(sys_capabilities_of(&stock) == SysCap_Compression);
    CHECK(sys_capabilities_of(&none) == SysCap_Compression); // stock firmware on a model not read
    CHECK(sys_capabilities_of(NULL) == 0);
    CHECK(sys_cap_has(SYS_CAP_ALL, SysCap_HbmenuLock));
    CHECK(!sys_cap_has(SysCap_Compression, SysCap_Installer));
}

static void test_reasons(void)
{
    SysPlatformFacts atmo = F(true, false, 1), kai = F(false, true, 9), stock = F(false, false, 1);
    CHECK(strcmp(sys_cap_missing_reason(&atmo, SysCap_Installer), "") == 0);
    CHECK(strstr(sys_cap_missing_reason(&kai, SysCap_Installer), "Switch 2") != NULL);
    CHECK(strstr(sys_cap_missing_reason(&stock, SysCap_Installer), "Atmosph") != NULL);
    CHECK(strcmp(sys_cap_name(SysCap_HbmenuLock), "hbmenu-lock") == 0);
    CHECK(strcmp(sys_cap_name(SysCap_Forwarders), "forwarders") == 0);
}

static void test_get(void)
{
    memset(&s_info, 0, sizeof(s_info));
    s_info.is_atmosphere = true;
    s_info.product_model = 1;
    CHECK(sys_capable(SysCap_Installer));
    memset(&s_info, 0, sizeof(s_info));
    s_info.kaihen_marker = true;
    CHECK(!sys_capable(SysCap_Installer));
    CHECK(sys_capabilities() == 0);
}

static char s_levels[32];
static char s_lines[32][200];
static int  s_n;
static bool s_want[256];

static bool on(char level) { return s_want[(unsigned char)level]; }
static void write(char level, const char *line)
{
    if (s_n < 32) {
        s_levels[s_n] = level;
        strncpy(s_lines[s_n], line, sizeof(s_lines[0]) - 1);
        s_n++;
    }
}
static void reset(bool all)
{
    s_n = 0;
    memset(s_want, all, sizeof(s_want));
}
static int count(char level)
{
    int c = 0;
    for (int i = 0; i < s_n; i++) c += s_levels[i] == level;
    return c;
}

static void test_report_atmosphere(void)
{
    SysInfo info;
    memset(&info, 0, sizeof(info));
    info.is_atmosphere = true;
    info.product_model = 1;
    info.hos_version = (21u << 16) | (1u << 8) | 0u;
    reset(true);
    sys_report_startup(&info, on, write);
    CHECK(count('E') == 0 && count('W') == 0);
    CHECK(count('I') == 1 && count('D') == 1 && count('V') == SYS_CAP_COUNT);
    for (int i = 0; i < s_n; i++)
        if (s_levels[i] == 'I') CHECK(strcmp(s_lines[i], "startup: Switch 1, platform atmosphere, firmware 21.1.0") == 0);
}

static void test_report_switch2_and_odd(void)
{
    SysInfo info;
    memset(&info, 0, sizeof(info));
    info.kaihen_marker = true;
    info.product_model = 9;
    info.hos_version = 20u << 16;
    reset(true);
    sys_report_startup(&info, on, write);
    CHECK(count('E') == 0 && count('W') == 0 && count('I') == 1);
    int no = 0;
    for (int i = 0; i < s_n; i++) no += s_levels[i] == 'V' && strstr(s_lines[i], ": no (") != NULL;
    CHECK(no == SYS_CAP_COUNT);

    memset(&info, 0, sizeof(info));              // nothing read
    reset(true);
    sys_report_startup(&info, on, write);
    CHECK(count('E') == 1 && count('W') == 1);   // no firmware; a system nobody knows

    memset(&info, 0, sizeof(info));              // stock firmware: a warning
    info.product_model = 1;
    info.hos_version = 19u << 16;
    reset(true);
    sys_report_startup(&info, on, write);
    CHECK(count('W') == 1 && count('E') == 0);

    memset(&info, 0, sizeof(info));              // kaiHEN folder beside Atmosphère
    info.is_atmosphere = true;
    info.kaihen_marker = true;
    info.product_model = 1;
    info.hos_version = 19u << 16;
    reset(true);
    sys_report_startup(&info, on, write);
    CHECK(count('W') == 1);
}

static void test_report_filter(void)
{
    SysInfo info;
    memset(&info, 0, sizeof(info));
    info.is_atmosphere = true;
    info.product_model = 1;
    info.hos_version = 21u << 16;
    reset(false);
    s_want['I'] = true;
    sys_report_startup(&info, on, write);
    CHECK(s_n == 1 && s_levels[0] == 'I');
    s_n = 0;
    sys_report_startup(NULL, NULL, write);        // no filter: everything written
    CHECK(count('E') == 1);
    sys_report_startup(&info, on, NULL);          // no writer: nothing, no crash
}

int main(void)
{
    test_table();
    test_reasons();
    test_get();
    test_report_atmosphere();
    test_report_switch2_and_odd();
    test_report_filter();
    return CHECK_DONE("capabilities: all tests passed");
}
