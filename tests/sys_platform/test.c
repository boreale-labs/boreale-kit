// Host tests for source/core/sys_platform.c: the platform and model rules.
#include "check.h"
#include <string.h>

#include "sys_platform.h"
#include "sysinfo.h"

// sysinfo_get stands in for the console: the facts the test sets.
static SysInfo s_info;
void sysinfo_get(SysInfo *out) { *out = s_info; }

static SysPlatformFacts F(bool ams, bool kai, u32 model)
{
    SysPlatformFacts f = { ams, kai, model };
    return f;
}

static void test_platform(void)
{
    SysPlatformFacts atmo = F(true, false, 1), kai = F(false, true, 9), stock = F(false, false, 1);
    CHECK(sys_platform_classify(&atmo) == SysPlatform_Atmosphere);
    CHECK(sys_platform_classify(&kai) == SysPlatform_KaiHen);
    CHECK(sys_platform_classify(&stock) == SysPlatform_Other);
    // A /kaihen folder on a Switch 1's card does not change what Atmosphère says.
    SysPlatformFacts both = F(true, true, 1);
    CHECK(sys_platform_classify(&both) == SysPlatform_Atmosphere);
    CHECK(sys_platform_classify(NULL) == SysPlatform_Unknown);
}

static void test_model(void)
{
    CHECK(sys_model_classify(0) == SysModel_NotRead);
    for (u32 m = 1; m <= 6; m++) CHECK(sys_model_classify(m) == SysModel_Switch1);
    CHECK(sys_model_classify(7) == SysModel_Unknown);
    CHECK(sys_model_classify(0xFFFFFFFFu) == SysModel_Unknown);
}

static void test_switch2(void)
{
    SysPlatformFacts kai = F(false, true, 0), atmo_unknown_model = F(true, false, 9);
    SysPlatformFacts stock1 = F(false, false, 3), stock_unk = F(false, false, 9), stock_none = F(false, false, 0);
    CHECK(sys_platform_is_switch2(&kai));            // kaiHEN exists only there, even when the model was not read
    CHECK(!sys_platform_is_switch2(&atmo_unknown_model)); // Atmosphère is Switch 1 only
    CHECK(!sys_platform_is_switch2(&stock1));
    CHECK(sys_platform_is_switch2(&stock_unk));      // a model no Switch 1 has
    CHECK(!sys_platform_is_switch2(&stock_none));    // not read: not claimed
    CHECK(!sys_platform_is_switch2(NULL));
}

static void test_names(void)
{
    CHECK(!strcmp(sys_platform_name(SysPlatform_Atmosphere), "atmosphere"));
    CHECK(!strcmp(sys_platform_name(SysPlatform_KaiHen), "kaihen"));
    CHECK(!strcmp(sys_platform_name(SysPlatform_Other), "other"));
    CHECK(!strcmp(sys_platform_name(SysPlatform_Unknown), "unknown"));
    CHECK(!strcmp(sys_model_name(SysModel_Switch1), "switch1"));
    CHECK(!strcmp(sys_model_name(SysModel_Unknown), "unknown"));
    CHECK(!strcmp(sys_model_name(SysModel_NotRead), "not read"));
}

static void test_get(void)
{
    memset(&s_info, 0, sizeof(s_info));
    s_info.kaihen_marker = true;
    s_info.product_model = 9;
    CHECK(sys_platform_get() == SysPlatform_KaiHen);
    CHECK(sys_platform_get_is_switch2());
    memset(&s_info, 0, sizeof(s_info));
    s_info.is_atmosphere = true;
    s_info.product_model = 1;
    CHECK(sys_platform_get() == SysPlatform_Atmosphere);
    CHECK(!sys_platform_get_is_switch2());
}

int main(void)
{
    test_platform();
    test_model();
    test_switch2();
    test_names();
    test_get();
    return CHECK_DONE("sys_platform: all tests passed");
}
