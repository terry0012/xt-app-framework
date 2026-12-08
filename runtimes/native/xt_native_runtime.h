/**
 * @file xt_native_runtime.h
 *
 * Native runtime: serves applications compiled into the firmware that register
 * through `xt_pms_register_native()` with `appType == "NATIVE"`. The runtime
 * has no page engine; the firmware's native application builds its own UI into
 * the window content handed over by WMS. This runtime only plugs such
 * applications into AMS's lifecycle so they share the same foreground stack
 * and window model as JSON apps.
 *
 * The firmware registers a builder + lifecycle callbacks per package through
 * `xt_native_register_app()`. The runtime keeps one opaque handle per running
 * instance and dispatches AMS lifecycle steps to it.
 */

#ifndef XT_NATIVE_RUNTIME_H
#define XT_NATIVE_RUNTIME_H

#ifdef __cplusplus
extern "C" {
#endif

/*********************
 *      INCLUDES
 *********************/
#include "xt_fw_types.h"
#include "xt_runtime.h"

/*********************
 *      DEFINES
 *********************/

/** Maximum number of registered native applications. */
#define XT_NATIVE_APP_MAX  16

/**********************
 *      TYPEDEFS
 **********************/

/**
 * Build a native application's widgets into `content` (the WMS window container).
 * @return  an opaque handle the firmware owns, or NULL on failure
 */
typedef void * (*xt_native_create_cb)(const char * package, void * content, xt_err_t * err);

/** One lifecycle step callback; `handle` is the value returned by create_cb. */
typedef void (*xt_native_life_cb)(void * handle);

/**
 * Open a destination `page`/action inside an already-running application, e.g.
 * a cross-application navigate. `intent` is the full intent (package + action
 * + flags); the application interprets the page itself. Optional.
 */
typedef void (*xt_native_open_cb)(void * handle, const char * page, const xt_intent_t * intent);

/**
 * A firmware-compiled native application and its lifecycle. Registered before
 * any package is started; the descriptor must outlive the registry.
 */
typedef struct {
    const char * package;            /**< package name, e.g. "com.xt.contacts" */
    xt_native_create_cb create;      /**< required: build UI into the window content */
    xt_native_life_cb  resume;       /**< optional */
    xt_native_life_cb  pause;        /**< optional */
    xt_native_life_cb  stop;         /**< optional */
    xt_native_life_cb  destroy;      /**< optional */
    xt_native_open_cb  open;         /**< optional: open a page from an intent */
} xt_native_app_t;

/**********************
 * GLOBAL PROTOTYPES
 **********************/

/** Register the native runtime with the runtime registry. Must be called once. */
bool xt_native_runtime_register(void);

/**
 * Register the firmware builder + lifecycle for one native package.
 * The descriptor is copied; the caller may pass a stack/local object (its
 * `package` string must outlive the registration -- a literal is fine).
 * @return  false when `app` is invalid or the table is full
 */
bool xt_native_register_app(const xt_native_app_t * app);

/** Clear the native-app registry; used by tests and shutdown. */
void xt_native_reset(void);

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif /*XT_NATIVE_RUNTIME_H*/