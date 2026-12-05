/**
 * @file xt_val.h
 *
 * Generic value tree used across the framework for manifest data, feature
 * results and page binding. Values live in an arena pool so the whole tree of
 * one document shares one allocation and is freed together.
 */

#ifndef XT_VAL_H
#define XT_VAL_H

#ifdef __cplusplus
extern "C" {
#endif

/*********************
 *      INCLUDES
 *********************/
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*********************
 *      DEFINES
 *********************/

/** Bytes reserved by one pool. */
#define XT_VAL_MAX_BYTES    262144

/** Longest string stored in a pool. */
#define XT_VAL_MAX_STRING   256

/** Nesting limit for arrays/objects. UI page trees (view>column>list>row>label)
 *  need more than a couple of levels, so this is kept generous but bounded. */
#define XT_VAL_MAX_DEPTH    16

/** Values per pool. */
#define XT_VAL_MAX_NODES    4096

/** Entries per array/object. */
#define XT_VAL_MAX_CHILDREN 1024

/** Dotted path buffer. */
#define XT_VAL_PATH_MAX     160

/**********************
 *      TYPEDEFS
 **********************/
typedef enum {
    XT_VAL_NULL,
    XT_VAL_BOOL,
    XT_VAL_INT,
    XT_VAL_STRING,
    XT_VAL_ARRAY,
    XT_VAL_OBJECT,
} xt_val_type_t;

typedef struct xt_val xt_val_t;           /**< opaque value */
typedef struct xt_val_pool xt_val_pool_t; /**< arena pool */

/** Argument vector used by feature query/invoke calls. */
typedef struct {
    const xt_val_t * values;
    size_t count;
} xt_val_args_t;

/**********************
 * GLOBAL PROTOTYPES
 **********************/

/** Pool lifecycle. Destroying a pool invalidates every value from it. */
xt_val_pool_t * xt_val_pool_create(size_t capacity);
void xt_val_pool_destroy(xt_val_pool_t * pool);
/** Bytes actually consumed, for budget assertions in tests. */
size_t xt_val_pool_used(const xt_val_pool_t * pool);

/** Constructors. Return NULL on pool exhaustion, depth overflow or bad input. */
xt_val_t * xt_val_null(xt_val_pool_t * pool);
xt_val_t * xt_val_bool(xt_val_pool_t * pool, bool value);
xt_val_t * xt_val_int(xt_val_pool_t * pool, int32_t value);
xt_val_t * xt_val_string(xt_val_pool_t * pool, const char * value);
xt_val_t * xt_val_string_len(xt_val_pool_t * pool, const char * value, size_t len);
xt_val_t * xt_val_array(xt_val_pool_t * pool);
xt_val_t * xt_val_object(xt_val_pool_t * pool);

/** Container mutation. Both reject NULL containers and over-capacity growth. */
bool xt_val_array_push(xt_val_t * array, const xt_val_t * value);
bool xt_val_obj_set(xt_val_t * object, const char * key, const xt_val_t * value);

/** Typed readers. Return the fallback on type mismatch; never assert. */
xt_val_type_t xt_val_type(const xt_val_t * value);
bool xt_val_is_null(const xt_val_t * value);
bool xt_val_as_bool(const xt_val_t * value, bool fallback);
int32_t xt_val_as_int(const xt_val_t * value, int32_t fallback);
const char * xt_val_as_str(const xt_val_t * value, const char * fallback);

const xt_val_t * xt_val_obj_get(const xt_val_t * object, const char * key);
const xt_val_t * xt_val_at(const xt_val_t * container, size_t index);
const char * xt_val_key_at(const xt_val_t * object, size_t index);
size_t xt_val_len(const xt_val_t * container);
const xt_val_t * xt_val_child(const xt_val_t * container, const char * key);

/** Dotted path access, e.g. "router.pages.pages/main.component". */
const xt_val_t * xt_val_path(const xt_val_t * root, const char * path);

bool xt_val_path_set(xt_val_t * root, const char * path, const xt_val_t * value, bool create);
bool xt_val_path_remove(xt_val_t * root, const char * path);

/** Clone a tree into a pool. */
xt_val_t * xt_val_clone(xt_val_pool_t * pool, const xt_val_t * value);
bool xt_val_equal(const xt_val_t * a, const xt_val_t * b);

/** Text rendering of a value (for property string coercion). */
const char * xt_val_text(xt_val_pool_t * pool, const xt_val_t * value);

/** Container nesting depth (leaf = 1, each level adds one). */
size_t xt_val_depth(const xt_val_t * value);

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif /*XT_VAL_H*/