/**
 * @file test_xt_common.c
 *
 * Unit tests for the common layer: the arena value tree (xt_val) and the
 * strict JSON decoder (xt_json_strict). Headless, no LVGL.
 */

#include "xt_unittest.h"

#include "xt_val.h"
#include "xt_json_strict.h"

#include <string.h>

static xt_val_pool_t * pool;

void setUp(void)    { pool = xt_val_pool_create(65536); TEST_ASSERT_NOT_NULL(pool); }
void tearDown(void) { xt_val_pool_destroy(pool); pool = NULL; }

/*--- value tree ---*/

void test_value_scalars(void)
{
    TEST_ASSERT_EQUAL_INT(42, xt_val_as_int(xt_val_int(pool, 42), -1));
    TEST_ASSERT_EQUAL_STRING("hi", xt_val_as_str(xt_val_string(pool, "hi"), ""));
    TEST_ASSERT_TRUE(xt_val_as_bool(xt_val_bool(pool, true), false));
    TEST_ASSERT_TRUE(xt_val_is_null(xt_val_null(pool)));
}

void test_object_and_array(void)
{
    xt_val_t * obj = xt_val_object(pool);
    xt_val_t * arr = xt_val_array(pool);
    xt_val_array_push(arr, xt_val_int(pool, 10));
    xt_val_array_push(arr, xt_val_string(pool, "x"));
    xt_val_obj_set(obj, "n", xt_val_int(pool, 5));
    xt_val_obj_set(obj, "list", arr);

    TEST_ASSERT_EQUAL_INT(5, xt_val_as_int(xt_val_obj_get(obj, "n"), 0));
    TEST_ASSERT_EQUAL_INT(2, (int)xt_val_len(arr));
    TEST_ASSERT_EQUAL_STRING("x", xt_val_as_str(xt_val_at(arr, 1), ""));
    TEST_ASSERT_TRUE(xt_val_path(obj, "list") == arr);
}

void test_clone_equals_origin(void)
{
    xt_val_t * obj = xt_val_object(pool);
    xt_val_obj_set(obj, "a", xt_val_int(pool, 1));
    xt_val_obj_set(obj, "b", xt_val_string(pool, "two"));
    xt_val_t * copy = xt_val_clone(pool, obj);
    TEST_ASSERT_NOT_NULL(copy);
    TEST_ASSERT_TRUE(xt_val_equal(obj, copy));
}

/*--- strict decoder ---*/

void test_strict_accepts_valid(void)
{
    xt_val_t * out = NULL;
    const char * json = "{\"a\":1,\"b\":[true,null]}";
    TEST_ASSERT_TRUE(xt_json_strict_parse(json, strlen(json), 4096, pool, &out, NULL));
    TEST_ASSERT_NOT_NULL(out);
    TEST_ASSERT_EQUAL_INT(1, xt_val_as_int(xt_val_obj_get(out, "a"), 0));
}

void test_strict_rejects_duplicate_key(void)
{
    const char * json = "{\"a\":1,\"a\":2}";
    TEST_ASSERT_FALSE(xt_json_strict_parse(json, strlen(json), 4096, pool, NULL, NULL));
}

void test_strict_rejects_fraction(void)
{
    const char * json = "{\"a\":1.5}";
    TEST_ASSERT_FALSE(xt_json_strict_parse(json, strlen(json), 4096, pool, NULL, NULL));
}

void test_strict_rejects_trailing_garbage(void)
{
    const char * json = "{\"a\":1} x";
    TEST_ASSERT_FALSE(xt_json_strict_parse(json, strlen(json), 4096, pool, NULL, NULL));
}

void test_strict_rejects_invalid_utf8(void)
{
    const char json[] = { '{', '"', 'a', '"', ':', '"', (char)0xC3, (char)0x28, '"', '}', 0 };
    TEST_ASSERT_FALSE(xt_json_strict_parse(json, sizeof(json) - 1, 4096, pool, NULL, NULL));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_value_scalars);
    RUN_TEST(test_object_and_array);
    RUN_TEST(test_clone_equals_origin);
    RUN_TEST(test_strict_accepts_valid);
    RUN_TEST(test_strict_rejects_duplicate_key);
    RUN_TEST(test_strict_rejects_fraction);
    RUN_TEST(test_strict_rejects_trailing_garbage);
    RUN_TEST(test_strict_rejects_invalid_utf8);
    return UNITY_END();
}