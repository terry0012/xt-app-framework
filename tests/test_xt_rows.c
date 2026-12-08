/**
 * @file test_xt_rows.c
 *
 * Verifies the framework list can select a per-row template from the source
 * item's `item_type` via the `rows` map: a header template and a contact
 * template are both built from the same flat source list.
 */

#include "xt_unittest.h"

#include "xt_pms.h"
#include "xt_ams.h"
#include "xt_fakes.h"

#define TEST_APP_ROOT "examples/apps"

void setUp(void)    { TEST_ASSERT_TRUE(xt_fakes_bringup(TEST_APP_ROOT)); }
void tearDown(void) { xt_fakes_teardown(); }

void test_rows_package_registered_and_launchable(void)
{
    const xt_pkg_t * pkg = xt_pms_find("com.xt.rows_test");
    TEST_ASSERT_NOT_NULL(pkg);
    TEST_ASSERT_TRUE(xt_pkg_launchable(pkg));
}

void test_rows_template_selection_by_item_type(void)
{
    xt_err_t err;
    TEST_ASSERT_EQUAL_INT(XT_AMS_OK, xt_ams_start_package("com.xt.rows_test", &err));

    /* Four flat items: header A, contact Alice, header B, contact Bob. */
    TEST_ASSERT_EQUAL_INT(4, xt_fakes_list_count());

    /* The header template renders only the letter; the contact template
     * renders name + number. Verify both templates produced their texts in
     * source order. */
    const char * const expect[] = { "A", "Alice", "10086", "B", "Bob", "10010" };
    int n = xt_fakes_text_count();
    TEST_ASSERT_EQUAL_INT(6, n);
    for(int i = 0; i < 6 && i < n; i++) {
        TEST_ASSERT_EQUAL_STRING(expect[i], xt_fakes_text_at(i));
    }
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_rows_package_registered_and_launchable);
    RUN_TEST(test_rows_template_selection_by_item_type);
    return UNITY_END();
}