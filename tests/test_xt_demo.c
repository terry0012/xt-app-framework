/**
 * @file test_xt_demo.c
 *
 * Verifies the acceptance "adding a pure JSON application needs no new C file
 * and no main.c registration change": a demo package with a static `$lit` list
 * and pure-`$set` UI actions loads via PMS, starts via AMS and builds widgets,
 * with zero host feature or runtime wiring.
 */

#include "xt_unittest.h"

#include "xt_pms.h"
#include "xt_ams.h"
#include "xt_fakes.h"

#define TEST_APP_ROOT "examples/apps"

void setUp(void)    { TEST_ASSERT_TRUE(xt_fakes_bringup(TEST_APP_ROOT)); }
void tearDown(void) { xt_fakes_teardown(); }

void test_demo_package_registered_and_launchable(void)
{
    const xt_pkg_t * pkg = xt_pms_find("com.xt.demo_board");
    TEST_ASSERT_NOT_NULL(pkg);
    TEST_ASSERT_EQUAL_STRING("JSON", xt_pkg_app_type(pkg));
    TEST_ASSERT_TRUE(xt_pkg_launchable(pkg));
}

void test_demo_starts_and_builds_lit_list(void)
{
    xt_err_t err;
    TEST_ASSERT_EQUAL_INT(XT_AMS_OK, xt_ams_start_package("com.xt.demo_board", &err));
    TEST_ASSERT_EQUAL_STRING("com.xt.demo_board", xt_ams_package(xt_ams_top()));

    /* The static $lit list has three rows. */
    TEST_ASSERT_EQUAL_INT(3, xt_fakes_list_count());
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_demo_package_registered_and_launchable);
    RUN_TEST(test_demo_starts_and_builds_lit_list);
    return UNITY_END();
}