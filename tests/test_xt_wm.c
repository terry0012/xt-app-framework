/**
 * @file test_xt_wm.c
 *
 * Unit tests for WMS: three-state visibility, callbacks on VISIBLE<->GONE only,
 * and token cascade removal. Uses the fake WMS backend. Headless, no LVGL.
 */

#include "xt_unittest.h"

#include "xt_wm.h"
#include "xt_fakes.h"

static int g_visible_calls;
static int g_gone_calls;

static void on_vis(xt_wm_window_t * w, bool visible, void * user)
{
    (void)w; (void)user;
    if(visible) g_visible_calls++;
    else        g_gone_calls++;
}

void setUp(void)
{
    xt_wm_deinit();
    xt_fakes_reset();
    g_visible_calls = 0;
    g_gone_calls = 0;
    TEST_ASSERT_TRUE(xt_fakes_register_wms());
    TEST_ASSERT_TRUE(xt_wm_init(NULL));
}

void tearDown(void)
{
    xt_wm_deinit();
}

/*--- creation ---*/

void test_new_window_starts_gone(void)
{
    xt_wm_token_t * tok = xt_wm_add_token("com.xt.app");
    TEST_ASSERT_NOT_NULL(tok);
    xt_wm_window_t * win = xt_wm_add_window(tok, XT_WIN_APPLICATION, NULL);
    TEST_ASSERT_NOT_NULL(win);
    TEST_ASSERT_EQUAL_INT(XT_WIN_GONE, xt_wm_window_visibility(win));
    TEST_ASSERT_EQUAL_STRING("com.xt.app", xt_wm_window_package(win));
}

/*--- three-state visibility ---*/

void test_visible_notifies_and_raises(void)
{
    xt_wm_token_t * tok = xt_wm_add_token("com.xt.app");
    xt_wm_window_t * win = xt_wm_add_window(tok, XT_WIN_APPLICATION, NULL);
    xt_wm_window_set_visibility_cb(win, on_vis, NULL);

    xt_wm_set_token_visibility(tok, XT_WIN_VISIBLE);
    TEST_ASSERT_EQUAL_INT(XT_WIN_VISIBLE, xt_wm_window_visibility(win));
    TEST_ASSERT_EQUAL_INT(1, g_visible_calls);
    TEST_ASSERT_EQUAL_INT(0, g_gone_calls);
}

void test_hold_does_not_notify(void)
{
    xt_wm_token_t * tok = xt_wm_add_token("com.xt.app");
    xt_wm_window_t * win = xt_wm_add_window(tok, XT_WIN_APPLICATION, NULL);
    xt_wm_window_set_visibility_cb(win, on_vis, NULL);

    xt_wm_set_token_visibility(tok, XT_WIN_VISIBLE);
    int vis_before = g_visible_calls, gone_before = g_gone_calls;

    xt_wm_set_token_visibility(tok, XT_WIN_HOLD);
    TEST_ASSERT_EQUAL_INT(XT_WIN_HOLD, xt_wm_window_visibility(win));
    TEST_ASSERT_EQUAL_INT(vis_before, g_visible_calls);    /* no new visible */
    TEST_ASSERT_EQUAL_INT(gone_before, g_gone_calls);      /* no gone either */
}

void test_gone_notifies(void)
{
    xt_wm_token_t * tok = xt_wm_add_token("com.xt.app");
    xt_wm_window_t * win = xt_wm_add_window(tok, XT_WIN_APPLICATION, NULL);
    xt_wm_window_set_visibility_cb(win, on_vis, NULL);

    xt_wm_set_token_visibility(tok, XT_WIN_VISIBLE);
    xt_wm_set_token_visibility(tok, XT_WIN_GONE);
    TEST_ASSERT_EQUAL_INT(XT_WIN_GONE, xt_wm_window_visibility(win));
    TEST_ASSERT_EQUAL_INT(1, g_visible_calls);
    TEST_ASSERT_EQUAL_INT(1, g_gone_calls);
}

/*--- cascade removal ---*/

void test_remove_token_drops_its_windows(void)
{
    xt_wm_token_t * tok = xt_wm_add_token("com.xt.app");
    xt_wm_window_t * w1 = xt_wm_add_window(tok, XT_WIN_APPLICATION, NULL);
    xt_wm_window_t * w2 = xt_wm_add_window(tok, XT_WIN_DIALOG, NULL);
    TEST_ASSERT_NOT_NULL(w1);
    TEST_ASSERT_NOT_NULL(w2);

    xt_wm_remove_token(tok);
    TEST_ASSERT_NULL(xt_wm_find_token("com.xt.app"));
}

void test_find_token_unknown_is_null(void)
{
    TEST_ASSERT_NULL(xt_wm_find_token("com.xt.nope"));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_new_window_starts_gone);
    RUN_TEST(test_visible_notifies_and_raises);
    RUN_TEST(test_hold_does_not_notify);
    RUN_TEST(test_gone_notifies);
    RUN_TEST(test_remove_token_drops_its_windows);
    RUN_TEST(test_find_token_unknown_is_null);
    return UNITY_END();
}