/**
 * @file test_xt_native.c
 *
 * Verifies the native runtime drives a registered native application through
 * AMS/WMS: launching a NATIVE package calls its builder with the window content
 * and dispatches resume/pause/destroy to the lifecycle callbacks.
 */

#include "xt_unittest.h"

#include "xt_pms.h"
#include "xt_ams.h"
#include "xt_fakes.h"

#define TEST_APP_ROOT "examples/apps"

void setUp(void)    { TEST_ASSERT_TRUE(xt_fakes_bringup(TEST_APP_ROOT)); }
void tearDown(void) { xt_fakes_teardown(); }

void test_native_app_dispatches_lifecycle(void)
{
    xt_err_t err;
    TEST_ASSERT_EQUAL_INT(0, xt_fakes_native_create_count());

    /* Start the HOME launcher (a NATIVE package) through AMS. */
    TEST_ASSERT_EQUAL_INT(XT_AMS_OK, xt_ams_start_package("com.xt.launcher", &err));
    TEST_ASSERT_EQUAL_INT(1, xt_fakes_native_create_count());
    TEST_ASSERT_EQUAL_INT(1, xt_fakes_native_resume_count());   /* started + resumed */

    /* Begin a non-home JSON package above it. */
    TEST_ASSERT_EQUAL_INT(XT_AMS_OK, xt_ams_start_package("com.xt.calllog", &err));
    TEST_ASSERT_EQUAL_INT(2, (int)xt_ams_depth());
    TEST_ASSERT_EQUAL_INT(1, xt_fakes_native_pause_count());    /* launcher paused */

    /* Finish the JSON top; the native launcher resumes. */
    TEST_ASSERT_TRUE(xt_ams_finish());
    TEST_ASSERT_EQUAL_INT(1, (int)xt_ams_depth());
    TEST_ASSERT_EQUAL_STRING("com.xt.launcher", xt_ams_package(xt_ams_top()));
    TEST_ASSERT_EQUAL_INT(2, xt_fakes_native_resume_count());

    /* HOME cannot be finished. */
    TEST_ASSERT_FALSE(xt_ams_finish());
    TEST_ASSERT_EQUAL_INT(0, xt_fakes_native_destroy_count());
}

/* A fresh navigate carries the page (action) to a newly-started instance. */
void test_navigate_opens_page_on_create(void)
{
    TEST_ASSERT_EQUAL_STRING("", xt_fakes_native_open_page());
    xt_ams_res_t res = xt_ams_navigate("com.xt.launcher", "settings");
    TEST_ASSERT_EQUAL_INT(XT_AMS_OK, res);
    TEST_ASSERT_EQUAL_STRING("settings", xt_fakes_native_open_page());
}

/* Navigating to an already-running instance delivers the page via new_intent. */
void test_navigate_brings_front_and_opens_page(void)
{
    xt_err_t err;
    TEST_ASSERT_EQUAL_INT(XT_AMS_OK, xt_ams_start_package("com.xt.launcher", &err));
    TEST_ASSERT_EQUAL_INT(1, (int)xt_ams_depth());

    /* A non-home app on top first. */
    TEST_ASSERT_EQUAL_INT(XT_AMS_OK, xt_ams_start_package("com.xt.calllog", &err));
    TEST_ASSERT_EQUAL_INT(2, (int)xt_ams_depth());

    /* Navigate back to the launcher with a destination page: brought to front
     * and the page (action) delivered to the running instance via new_intent. */
    TEST_ASSERT_EQUAL_STRING("", xt_fakes_native_open_page());
    xt_ams_res_t res = xt_ams_navigate("com.xt.launcher", "idle");
    TEST_ASSERT_EQUAL_INT(XT_AMS_BROUGHT_FRONT, res);
    TEST_ASSERT_EQUAL_INT(2, (int)xt_ams_depth());
    TEST_ASSERT_EQUAL_STRING("com.xt.launcher", xt_ams_package(xt_ams_top()));
    TEST_ASSERT_EQUAL_STRING("idle", xt_fakes_native_open_page());
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_native_app_dispatches_lifecycle);
    RUN_TEST(test_navigate_opens_page_on_create);
    RUN_TEST(test_navigate_brings_front_and_opens_page);
    return UNITY_END();
}