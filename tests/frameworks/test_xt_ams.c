/**
 * @file test_xt_ams.c
 *
 * Unit tests for AMS: instances, the foreground stack and finish/back/stop.
 * Uses the shared fakes to bring the framework up. Headless, no LVGL.
 */

#include "xt_unittest.h"

#include "xt_ams.h"
#include "xt_pms.h"
#include "xt_fakes.h"

#define TEST_APP_ROOT "examples/apps"

void setUp(void)    { TEST_ASSERT_TRUE(xt_fakes_bringup(TEST_APP_ROOT)); }
void tearDown(void) { xt_fakes_teardown(); }

/*--- start ---*/

void test_start_single_app(void)
{
    xt_err_t err;
    TEST_ASSERT_EQUAL_INT(XT_AMS_OK, xt_ams_start_package("com.xt.calllog", &err));
    TEST_ASSERT_EQUAL_INT(1, (int)xt_ams_depth());
    TEST_ASSERT_EQUAL_STRING("com.xt.calllog", xt_ams_package(xt_ams_top()));
    TEST_ASSERT_EQUAL_INT(XT_APP_RESUMED, xt_ams_state(xt_ams_top()));
}

void test_start_unknown_package(void)
{
    xt_err_t err;
    TEST_ASSERT_EQUAL_INT(XT_AMS_NOT_FOUND, xt_ams_start_package("com.xt.nope", &err));
    TEST_ASSERT_EQUAL_INT(0, (int)xt_ams_depth());
}

/*--- stacking ---*/

void test_switch_apps_pauses_previous(void)
{
    xt_err_t err;
    TEST_ASSERT_EQUAL_INT(XT_AMS_OK, xt_ams_start_package("com.xt.launcher", &err));
    xt_app_instance_t * home = xt_ams_top();

    TEST_ASSERT_EQUAL_INT(XT_AMS_OK, xt_ams_start_package("com.xt.calllog", &err));
    TEST_ASSERT_EQUAL_INT(2, (int)xt_ams_depth());
    TEST_ASSERT_EQUAL_STRING("com.xt.calllog", xt_ams_package(xt_ams_top()));
    TEST_ASSERT_EQUAL_INT(XT_APP_PAUSED, xt_ams_state(home));    /* home paused behind */
}

void test_start_existing_brings_to_front(void)
{
    xt_err_t err;
    xt_ams_start_package("com.xt.launcher", &err);
    xt_ams_start_package("com.xt.calllog", &err);

    /* Starting launcher again reuses its instance, does not grow the stack. */
    TEST_ASSERT_EQUAL_INT(XT_AMS_BROUGHT_FRONT, xt_ams_start_package("com.xt.launcher", &err));
    TEST_ASSERT_EQUAL_INT(2, (int)xt_ams_depth());
    TEST_ASSERT_EQUAL_STRING("com.xt.launcher", xt_ams_package(xt_ams_top()));
}

/*--- finish / back ---*/

void test_finish_returns_to_home(void)
{
    xt_err_t err;
    xt_ams_start_package("com.xt.launcher", &err);
    xt_ams_start_package("com.xt.calllog", &err);

    TEST_ASSERT_TRUE(xt_ams_finish());
    TEST_ASSERT_EQUAL_INT(1, (int)xt_ams_depth());
    TEST_ASSERT_EQUAL_STRING("com.xt.launcher", xt_ams_package(xt_ams_top()));
    TEST_ASSERT_EQUAL_INT(XT_APP_RESUMED, xt_ams_state(xt_ams_top()));
}

void test_home_cannot_finish(void)
{
    xt_err_t err;
    xt_ams_start_package("com.xt.launcher", &err);
    TEST_ASSERT_FALSE(xt_ams_finish());
    TEST_ASSERT_EQUAL_INT(1, (int)xt_ams_depth());
}

void test_back_on_home_keeps_home(void)
{
    xt_err_t err;
    xt_ams_start_package("com.xt.launcher", &err);
    xt_ams_back();                                   /* HOME is never finished */
    TEST_ASSERT_EQUAL_INT(1, (int)xt_ams_depth());
    TEST_ASSERT_EQUAL_STRING("com.xt.launcher", xt_ams_package(xt_ams_top()));
}

/*--- stop by package ---*/

void test_stop_background_package(void)
{
    xt_err_t err;
    xt_ams_start_package("com.xt.launcher", &err);
    xt_ams_start_package("com.xt.calllog", &err);

    TEST_ASSERT_TRUE(xt_ams_stop_package("com.xt.calllog"));
    TEST_ASSERT_EQUAL_INT(1, (int)xt_ams_depth());
    TEST_ASSERT_EQUAL_STRING("com.xt.launcher", xt_ams_package(xt_ams_top()));
}

void test_stop_home_is_refused(void)
{
    xt_err_t err;
    xt_ams_start_package("com.xt.launcher", &err);
    TEST_ASSERT_FALSE(xt_ams_stop_package("com.xt.launcher"));
    TEST_ASSERT_EQUAL_INT(1, (int)xt_ams_depth());
}

int main(void)
{
    extern void hal_storage_linux_init(void);
    hal_storage_linux_init();

    UNITY_BEGIN();
    RUN_TEST(test_start_single_app);
    RUN_TEST(test_start_unknown_package);
    RUN_TEST(test_switch_apps_pauses_previous);
    RUN_TEST(test_start_existing_brings_to_front);
    RUN_TEST(test_finish_returns_to_home);
    RUN_TEST(test_home_cannot_finish);
    RUN_TEST(test_back_on_home_keeps_home);
    RUN_TEST(test_stop_background_package);
    RUN_TEST(test_stop_home_is_refused);
    return UNITY_END();
}