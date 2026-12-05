/**
 * @file test_xt_load.c
 *
 * End-to-end framework test: two application load paths.
 *   - launcher: registered from code as a native app ("NATIVE" runtime)
 *   - calllog : loaded from a JSON package on disk ("JSON" runtime)
 *
 * Exercises PMS scan/catalog -> AMS foreground stack -> runtime -> widget
 * backend -> feature, using the shared fakes. Runs without LVGL.
 */

#include "xt_unittest.h"

#include "xt_pms.h"
#include "xt_ams.h"
#include "xt_wm.h"
#include "xt_runtime.h"
#include "xt_feature.h"
#include "xt_widget_ops.h"
#include "xt_json_runtime.h"
#include "xt_native_runtime.h"
#include "hal/hal_storage.h"
#include "os/os_api.h"

#include "xt_fakes.h"

#include <string.h>

/* The sample package tree shipped in the repository. */
#define TEST_APP_ROOT "examples/apps"

/* Bring the whole framework up in a known state for each test. */
void setUp(void)
{
    TEST_ASSERT_TRUE(xt_fakes_bringup(TEST_APP_ROOT));
    TEST_ASSERT_EQUAL_INT(2, (int)xt_pms_count());   /* launcher + calllog */
}

void tearDown(void)
{
    xt_fakes_teardown();
}

/*--- launcher: native registration ---*/

void test_launcher_native_is_home_and_launchable(void)
{
    const xt_pkg_t * pkg = xt_pms_find("com.xt.launcher");
    TEST_ASSERT_NOT_NULL(pkg);
    TEST_ASSERT_EQUAL_STRING("NATIVE", xt_pkg_app_type(pkg));
    TEST_ASSERT_TRUE(xt_pkg_is_home(pkg));
    TEST_ASSERT_TRUE(xt_pkg_launchable(pkg));
}

/*--- calllog: JSON package from disk ---*/

void test_calllog_json_package_is_launchable(void)
{
    const xt_pkg_t * pkg = xt_pms_find("com.xt.calllog");
    TEST_ASSERT_NOT_NULL(pkg);
    TEST_ASSERT_EQUAL_STRING("JSON", xt_pkg_app_type(pkg));
    TEST_ASSERT_EQUAL_STRING("pages/main", xt_pkg_entry(pkg));
    TEST_ASSERT_TRUE(xt_pkg_launchable(pkg));
    TEST_ASSERT_FALSE(xt_pkg_is_home(pkg));
}

/*--- AMS: foreground stack across the two apps ---*/

void test_ams_foreground_stack(void)
{
    xt_err_t err;

    TEST_ASSERT_EQUAL_INT(XT_AMS_OK, xt_ams_start_package("com.xt.launcher", &err));
    TEST_ASSERT_EQUAL_INT(1, (int)xt_ams_depth());
    TEST_ASSERT_EQUAL_STRING("com.xt.launcher", xt_ams_package(xt_ams_top()));

    TEST_ASSERT_EQUAL_INT(XT_AMS_OK, xt_ams_start_package("com.xt.calllog", &err));
    TEST_ASSERT_EQUAL_INT(2, (int)xt_ams_depth());
    TEST_ASSERT_EQUAL_STRING("com.xt.calllog", xt_ams_package(xt_ams_top()));

    /* finish calllog -> back to launcher */
    TEST_ASSERT_TRUE(xt_ams_finish());
    TEST_ASSERT_EQUAL_INT(1, (int)xt_ams_depth());
    TEST_ASSERT_EQUAL_STRING("com.xt.launcher", xt_ams_package(xt_ams_top()));

    /* HOME cannot be finished */
    TEST_ASSERT_FALSE(xt_ams_finish());
}

/*--- JSON runtime: builds the calllog widget tree ---*/

void test_calllog_builds_list_and_rows(void)
{
    xt_err_t err;
    TEST_ASSERT_EQUAL_INT(XT_AMS_OK, xt_ams_start_package("com.xt.calllog", &err));

    /* Two call entries -> list count 2; labels carry row values. */
    TEST_ASSERT_EQUAL_INT(2, xt_fakes_list_count());
    TEST_ASSERT_TRUE(xt_fakes_widget_count() > 0);

    /* Title resolved via @string, first row values present. */
    bool saw_calls = false, saw_alice = false, saw_bob = false;
    for(int i = 0; i < xt_fakes_text_count(); i++) {
        const char * t = xt_fakes_text_at(i);
        if(t && !strcmp(t, "Calls")) saw_calls = true;
        if(t && !strcmp(t, "Alice")) saw_alice = true;
        if(t && !strcmp(t, "Bob"))   saw_bob = true;
    }
    TEST_ASSERT_TRUE(saw_calls);
    TEST_ASSERT_TRUE(saw_alice);
    TEST_ASSERT_TRUE(saw_bob);
}

/*--- event dispatch: list select -> feature call ---*/

void test_list_select_invokes_feature_open(void)
{
    xt_err_t err;
    TEST_ASSERT_EQUAL_INT(XT_AMS_OK, xt_ams_start_package("com.xt.calllog", &err));

    xt_fakes_fire_select(1);
    TEST_ASSERT_EQUAL_INT(1, xt_fakes_open_index());
}

int main(void)
{
    extern void hal_storage_linux_init(void);
    hal_storage_linux_init();

    UNITY_BEGIN();
    RUN_TEST(test_launcher_native_is_home_and_launchable);
    RUN_TEST(test_calllog_json_package_is_launchable);
    RUN_TEST(test_ams_foreground_stack);
    RUN_TEST(test_calllog_builds_list_and_rows);
    RUN_TEST(test_list_select_invokes_feature_open);
    return UNITY_END();
}