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

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_native_app_dispatches_lifecycle);
    return UNITY_END();
}