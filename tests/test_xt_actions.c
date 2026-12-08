/**
 * @file test_xt_actions.c
 *
 * Unit tests for the compiled-action model: `on.<event>` handlers are
 * compiled at page build time into a dispatch table, and an event runs the
 * compiled steps directly (no JSON re-parse, no feature lookup at runtime).
 * Headless, no LVGL.
 */

#include "xt_unittest.h"

#include "xt_pms.h"
#include "xt_ams.h"
#include "xt_feature.h"
#include "xt_runtime.h"
#include "xt_widget_ops.h"
#include "xt_json_runtime.h"
#include "xt_native_runtime.h"

#include "xt_fakes.h"

#include <string.h>

#define TEST_APP_ROOT "examples/apps"

/* Shared fakes drive the whole stack; we assert on the compiled behaviour. */
void setUp(void)    { TEST_ASSERT_TRUE(xt_fakes_bringup(TEST_APP_ROOT)); }
void tearDown(void) { xt_fakes_teardown(); }

void test_refresh_and_feature_call(void)
{
    xt_err_t err;
    TEST_ASSERT_EQUAL_INT(XT_AMS_OK, xt_ams_start_package("com.xt.calllog", &err));

    /* select row index 1 -> dispatch compiled $call phone.calllog.open */
    xt_fakes_fire_select(1);
    TEST_ASSERT_EQUAL_INT(1, xt_fakes_open_index());
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_refresh_and_feature_call);
    return UNITY_END();
}