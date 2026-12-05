/**
 * @file xt_runtime.h
 *
 * Runtime registry: the contract between AMS/PMS and the engines that execute
 * application packages (JSON today; Wasm, JS or native later).
 *
 * A runtime only builds an application's widget tree and dispatches its
 * actions. Lifecycle is driven by AMS, windows come from WMS, capabilities from
 * the feature registry.
 *
 * All calls are UI-thread only.
 */

#ifndef XT_RUNTIME_H
#define XT_RUNTIME_H

#ifdef __cplusplus
extern "C" {
#endif

/*********************
 *      INCLUDES
 *********************/
#include "xt_fw_types.h"
#include "xt_pkg.h"

/*********************
 *      DEFINES
 *********************/

/** Maximum number of registered runtimes. */
#define XT_RUNTIME_MAX      8

/**********************
 *      TYPEDEFS
 **********************/

typedef struct xt_rt_app xt_rt_app_t;   /**< runtime-private application instance */

/** Minimal intent: which package to start and optional parameters. */
typedef struct {
    char package[XT_PKG_NAME_MAX];       /**< target package */
    char action[32];                     /**< optional verb such as "view" */
    uint32_t flags;                      /**< reserved, 0 for now */
} xt_intent_t;

/**
 * Services the host (AMS) offers to a running application. Every callback is
 * optional; `context` is passed back unchanged.
 */
typedef struct {
    void * context;

    /** True while the instance is in the foreground and alive. */
    bool (*is_foreground)(void * context);

    /** The application wants to finish itself, e.g. its back action. */
    void (*request_finish)(void * context);

    /** The application wants another package started. */
    bool (*request_start)(void * context, const xt_intent_t * intent);

    /** Softkey labels or actions changed; the system bar must refresh. */
    void (*softkeys_changed)(void * context);
} xt_rt_host_t;

/**
 * Runtime descriptor. `validate` must work without any UI so PMS can decide
 * whether a package is launchable; the remaining callbacks follow the
 * application lifecycle.
 */
typedef struct xt_runtime {
    const char * app_type;              /**< manifest `appType`, e.g. "JSON" */
    int32_t version;                    /**< runtime interface version, currently 1 */

    /** Check a package at scan time. No UI, no side effects. */
    bool (*validate)(const xt_pkg_t * pkg, xt_err_t * err);

    /**
     * Create an instance and build its widgets into `content`, the container
     * handed out by WMS. `content` is opaque and only meaningful to the UI
     * backend paired with this runtime.
     */
    xt_rt_app_t * (*create)(const xt_pkg_t * pkg, const xt_intent_t * intent, void * content,
                            const xt_rt_host_t * host, xt_err_t * err);

    void (*start)(xt_rt_app_t * app);
    void (*resume)(xt_rt_app_t * app);
    void (*pause)(xt_rt_app_t * app);
    void (*stop)(xt_rt_app_t * app);
    void (*destroy)(xt_rt_app_t * app);

    /** A singleton instance was started again with a new intent. Optional. */
    void (*new_intent)(xt_rt_app_t * app, const xt_intent_t * intent);

    /** Back key. Return true when handled, false to let AMS finish the app. Optional. */
    bool (*back_pressed)(xt_rt_app_t * app);

    /** Called once per main-loop turn while the instance is resumed. Optional. */
    void (*pump)(xt_rt_app_t * app, uint32_t now_ms);
} xt_runtime_t;

/**********************
 * GLOBAL PROTOTYPES
 **********************/

/**
 * Register a runtime. The descriptor must outlive the registry.
 * @param  rt  runtime descriptor
 * @return  false when `app_type` is already registered or the table is full
 */
bool xt_runtime_register(const xt_runtime_t * rt);

/**
 * Find the runtime for a manifest `appType`.
 * @param  app_type  e.g. "JSON"; compared case-sensitively
 * @return  the runtime, or NULL
 */
const xt_runtime_t * xt_runtime_find(const char * app_type);

/** Remove every registration; used by tests and shutdown. */
void xt_runtime_reset(void);

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif /*XT_RUNTIME_H*/