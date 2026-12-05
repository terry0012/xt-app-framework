/**
 * @file xt_json_runtime.h
 *
 * JSON runtime: executes a package's JSON pages through the widget backend.
 * Registering this runtime makes package `appType == "JSON"` launchable.
 *
 * The runtime itself never touches a UI toolkit; it only talks to the widget
 * backend registered with `xt_widget_register()`.
 */

#ifndef XT_JSON_RUNTIME_H
#define XT_JSON_RUNTIME_H

#ifdef __cplusplus
extern "C" {
#endif

/*********************
 *      INCLUDES
 *********************/
#include "xt_runtime.h"
#include "xt_widget_ops.h"

/*********************
 *      DEFINES
 *********************/

/** Largest page file accepted, in bytes. */
#define XT_JSON_PAGE_MAX    65536

/** Runtime poll interval for the foreground instance, in ms. */
#define XT_JSON_POLL_MS     1000

/**********************
 *      TYPEDEFS
 **********************/

/**
 * Resolve `@string/<key>` text to the localized string.
 * @param  key   key without the "@string/" prefix
 * @param  out   destination, at most `cap` bytes
 * @param  cap   capacity of `out`
 * @return  true when the key was resolved
 */
typedef bool (*xt_json_text_cb_t)(const char * key, char * out, size_t cap);

/**
 * Resolve a layout token to a size; -1 = let the backend decide.
 * @param  token  e.g. "fill", "center", "12"
 * @return  size in pixels, or -1
 */
typedef int32_t (*xt_json_symbol_cb_t)(const char * token);

/**********************
 * GLOBAL PROTOTYPES
 **********************/

/** Register the JSON runtime with the runtime registry. Must be called once. */
bool xt_json_runtime_register(void);

/**
 * Install the text resolver used for "@string/<key>" bindings.
 * Required before any JSON app starts; may be set once.
 */
void xt_json_runtime_set_text_cb(xt_json_text_cb_t cb);

/** Install the layout-token resolver; optional (backend default when unset). */
void xt_json_runtime_set_symbol_cb(xt_json_symbol_cb_t cb);

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif /*XT_JSON_RUNTIME_H*/