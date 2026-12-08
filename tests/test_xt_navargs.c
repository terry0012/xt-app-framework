/**
 * @file test_xt_navargs.c
 *
 * Verifies a `$call` action may carry `args` into a feature invocation: a page
 * label's click calls `phone.navigation.push {"package": ...}` and the runtime
 * passes the resolved package through to the feature.
 */

#include "xt_unittest.h"

#include "xt_pms.h"
#include "xt_ams.h"
#include "xt_fakes.h"

#define TEST_APP_ROOT "examples/apps"

void setUp(void)    { TEST_ASSERT_TRUE(xt_fakes_bringup(TEST_APP_ROOT)); }
void tearDown(void) { xt_fakes_teardown(); }

void test_call_args_reach_feature(void)
{
    xt_err_t err;
    TEST_ASSERT_EQUAL_INT(XT_AMS_OK, xt_ams_start_package("com.xt.nav_test", &err));

    /* Before any click the fake navigation recorded no package yet. */
    TEST_ASSERT_EQUAL_STRING("", xt_fakes_nav_package());

    /* Clicking the "go" label dispatches the compiled $call with args. */
    xt_fakes_fire_click();
    TEST_ASSERT_EQUAL_STRING("com.xt.calllog", xt_fakes_nav_package());
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_call_args_reach_feature);
    return UNITY_END();
}