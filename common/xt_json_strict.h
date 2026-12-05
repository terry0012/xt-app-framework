/**
 * @file xt_json_strict.h
 *
 * Strict JSON decoding into an `xt_val_t` tree, layered on cJSON.
 *
 * cJSON only checks syntax. Manifests and page files come from packages that
 * may be malformed or hostile, so this layer adds the checks cJSON leaves out:
 * a byte limit, UTF-8 validation, duplicate-key rejection, nesting and node
 * limits, and integer-only numbers that fit `int32_t`.
 */

#ifndef XT_JSON_STRICT_H
#define XT_JSON_STRICT_H

#ifdef __cplusplus
extern "C" {
#endif

/*********************
 *      INCLUDES
 *********************/
#include "xt_fw_types.h"
#include "xt_val.h"

/*********************
 *      DEFINES
 *********************/

/** Deepest object/array nesting accepted; matches the value pool's depth. */
#define XT_JSON_STRICT_DEPTH_MAX  XT_VAL_MAX_DEPTH

/** Most values accepted in one document; matches the pool's node budget. */
#define XT_JSON_STRICT_NODES_MAX  XT_VAL_MAX_NODES

/**********************
 * GLOBAL PROTOTYPES
 **********************/

/**
 * Decode `bytes` into a value tree allocated from `pool`.
 *
 * Rejects (with `err` filled and `*out` left NULL):
 *   - input longer than `max_bytes`, empty input or trailing garbage
 *   - invalid UTF-8
 *   - duplicate keys inside one object
 *   - nesting deeper than `XT_JSON_STRICT_DEPTH_MAX`
 *   - more than `XT_JSON_STRICT_NODES_MAX` values
 *   - numbers that are fractional or outside `int32_t`
 * @param  bytes      document, not necessarily NUL terminated
 * @param  len        byte count of `bytes`
 * @param  max_bytes  largest accepted document
 * @param  pool       pool for the resulting tree
 * @param[out] out    root value on success
 * @param[out] err    failure detail, may be NULL
 * @return  true on success
 */
bool xt_json_strict_parse(const char * bytes, size_t len, size_t max_bytes, xt_val_pool_t * pool,
                          xt_val_t ** out, xt_err_t * err);

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif /*XT_JSON_STRICT_H*/