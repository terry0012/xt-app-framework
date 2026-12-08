/**
 * @file test_xt_json.c
 *
 * Unit tests for the JSON runtime's binding evaluator (xt_json_expr): state /
 * item / text / literal / coalesce / feature resolution. Headless, no LVGL.
 * Uses the module's internal header to drive the evaluator directly.
 */

#include "xt_unittest.h"

#include "xt_json_internal.h"
#include "xt_feature.h"
#include "xt_fakes.h"

#include <string.h>

static xt_json_app_t app;
static xt_json_ctx_t ctx;

static bool text_cb(const char * key, char * out, size_t cap)
{
    if(strcmp(key, "calllog_title") == 0) { snprintf(out, cap, "Calls"); return true; }
    return false;
}

/* Build a single-key binding object: { op: arg }. */
static xt_val_t * bind(const char * op, xt_val_t * arg)
{
    xt_val_t * o = xt_val_object(app.pool);
    xt_val_obj_set(o, op, arg);
    return o;
}

void setUp(void)
{
    xt_feature_reset();
    TEST_ASSERT_TRUE(xt_fakes_register_calllog_feature());

    memset(&app, 0, sizeof(app));
    app.pool = xt_val_pool_create(65536);
    TEST_ASSERT_NOT_NULL(app.pool);
    app.state = xt_val_object(app.pool);

    memset(&ctx, 0, sizeof(ctx));
    ctx.state = app.state;
    ctx.text_cb = text_cb;
}

void tearDown(void)
{
    xt_val_pool_destroy(app.pool);
    app.pool = NULL;
}

/*--- state / item ---*/

void test_state_binding(void)
{
    xt_val_obj_set(app.state, "title", xt_val_string(app.pool, "Inbox"));
    const xt_val_t * v = xt_json_resolve(&app, bind("$state", xt_val_string(app.pool, "title")), &ctx, app.pool);
    TEST_ASSERT_NOT_NULL(v);
    TEST_ASSERT_EQUAL_STRING("Inbox", xt_val_as_str(v, ""));
}

void test_state_missing_path_is_null(void)
{
    const xt_val_t * v = xt_json_resolve(&app, bind("$state", xt_val_string(app.pool, "nope")), &ctx, app.pool);
    TEST_ASSERT_NULL(v);
}

void test_item_binding(void)
{
    xt_val_t * item = xt_val_object(app.pool);
    xt_val_obj_set(item, "name", xt_val_string(app.pool, "Alice"));
    ctx.item = item;

    const xt_val_t * v = xt_json_resolve(&app, bind("$item", xt_val_string(app.pool, "name")), &ctx, app.pool);
    TEST_ASSERT_NOT_NULL(v);
    TEST_ASSERT_EQUAL_STRING("Alice", xt_val_as_str(v, ""));
}

/*--- literal / text ---*/

void test_literal_passthrough(void)
{
    xt_val_t * lit = xt_val_string(app.pool, "hello");
    TEST_ASSERT_TRUE(xt_json_resolve(&app, lit, &ctx, app.pool) == lit);
}

void test_text_binding(void)
{
    const xt_val_t * v = xt_json_resolve(&app, bind("$text", xt_val_string(app.pool, "calllog_title")), &ctx, app.pool);
    TEST_ASSERT_NOT_NULL(v);
    TEST_ASSERT_EQUAL_STRING("Calls", xt_val_as_str(v, ""));
}

void test_text_unknown_falls_back_to_key(void)
{
    const xt_val_t * v = xt_json_resolve(&app, bind("$text", xt_val_string(app.pool, "missing")), &ctx, app.pool);
    TEST_ASSERT_NOT_NULL(v);
    TEST_ASSERT_EQUAL_STRING("missing", xt_val_as_str(v, ""));
}

/*--- coalesce ---*/

void test_coalesce_skips_missing(void)
{
    xt_val_t * arr = xt_val_array(app.pool);
    xt_val_array_push(arr, bind("$state", xt_val_string(app.pool, "nope")));
    xt_val_array_push(arr, bind("$lit", xt_val_string(app.pool, "fallback")));

    const xt_val_t * v = xt_json_resolve(&app, bind("$coalesce", arr), &ctx, app.pool);
    TEST_ASSERT_NOT_NULL(v);
    TEST_ASSERT_EQUAL_STRING("fallback", xt_val_as_str(v, ""));
}

/*--- feature ---*/

void test_feature_entries_returns_array(void)
{
    const xt_val_t * v = xt_json_resolve(&app,
        bind("$feature", xt_val_string(app.pool, "phone.calllog.entries")), &ctx, app.pool);
    TEST_ASSERT_NOT_NULL(v);
    TEST_ASSERT_EQUAL_INT(2, (int)xt_val_len(v));
}

/*--- string rendering ---*/

void test_eval_string_renders_int(void)
{
    char out[64];
    TEST_ASSERT_TRUE(xt_json_eval_string(&app, xt_val_int(app.pool, 42), &ctx, out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("42", out);
}

/*--- $eq / $map (compiled expression paths) ---*/

void test_eq_compares_ints(void)
{
    xt_val_obj_set(app.state, "filter", xt_val_int(app.pool, -1));
    xt_val_t * e = bind("$eq", xt_val_array(app.pool));
    xt_val_t * arr = (xt_val_t *)xt_val_at(e, 0);
    xt_val_array_push(arr, bind("$state", xt_val_string(app.pool, "filter")));
    xt_val_array_push(arr, bind("$lit", xt_val_int(app.pool, -1)));
    const xt_val_t * v = xt_json_resolve(&app, e, &ctx, app.pool);
    TEST_ASSERT_NOT_NULL(v);
    TEST_ASSERT_TRUE(xt_val_as_bool(v, false));
}

void test_eq_mismatch_is_false(void)
{
    xt_val_obj_set(app.state, "filter", xt_val_int(app.pool, 2));
    xt_val_t * e = bind("$eq", xt_val_array(app.pool));
    xt_val_t * arr = (xt_val_t *)xt_val_at(e, 0);
    xt_val_array_push(arr, bind("$state", xt_val_string(app.pool, "filter")));
    xt_val_array_push(arr, bind("$lit", xt_val_int(app.pool, 1)));
    const xt_val_t * v = xt_json_resolve(&app, e, &ctx, app.pool);
    TEST_ASSERT_NOT_NULL(v);
    TEST_ASSERT_FALSE(xt_val_as_bool(v, true));
}

void test_map_by_direction_string(void)
{
    ctx.item = xt_val_object(app.pool);
    xt_val_obj_set((xt_val_t *)ctx.item, "direction", xt_val_string(app.pool, "missed"));
    xt_val_t * m = bind("$map", xt_val_array(app.pool));
    xt_val_t * arr = (xt_val_t *)xt_val_at(m, 0);
    xt_val_array_push(arr, bind("$item", xt_val_string(app.pool, "direction")));
    xt_val_t * table = xt_val_object(app.pool);
    xt_val_obj_set(table, "out", xt_val_string(app.pool, "O"));
    xt_val_obj_set(table, "in", xt_val_string(app.pool, "I"));
    xt_val_obj_set(table, "missed", xt_val_string(app.pool, "X"));
    xt_val_array_push(arr, table);
    const xt_val_t * v = xt_json_resolve(&app, m, &ctx, app.pool);
    TEST_ASSERT_NOT_NULL(v);
    TEST_ASSERT_EQUAL_STRING("X", xt_val_as_str(v, ""));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_state_binding);
    RUN_TEST(test_state_missing_path_is_null);
    RUN_TEST(test_item_binding);
    RUN_TEST(test_literal_passthrough);
    RUN_TEST(test_text_binding);
    RUN_TEST(test_text_unknown_falls_back_to_key);
    RUN_TEST(test_coalesce_skips_missing);
    RUN_TEST(test_feature_entries_returns_array);
    RUN_TEST(test_eval_string_renders_int);
    RUN_TEST(test_eq_compares_ints);
    RUN_TEST(test_eq_mismatch_is_false);
    RUN_TEST(test_map_by_direction_string);
    return UNITY_END();
}