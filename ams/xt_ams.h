/**
 * @file xt_ams.h
 *
 * Activity manager (AMS): application instances, their lifecycle and the
 * foreground stack.
 *
 * AMS decides which package runs and in which lifecycle state. It does not
 * draw: at each lifecycle step it tells WMS what to do with the package's
 * windows, and it asks the package's runtime to build and drive the content.
 *
 * Lifecycle (single process, transitions complete synchronously):
 *
 *     INIT -> CREATED -> STARTED -> RESUMED <-> PAUSED -> STOPPED -> DESTROYED
 *
 * Foreground switch order: pause old -> create/start/resume new -> stop old,
 * so a window is visible at every moment of the switch.
 *
 * All calls are UI-thread only.
 */

#ifndef XT_AMS_H
#define XT_AMS_H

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

/** Maximum depth of the foreground stack, HOME included. */
#define XT_AMS_STACK_MAX    8

/**********************
 *      TYPEDEFS
 **********************/

/** Lifecycle state of an instance. */
typedef enum {
    XT_APP_INIT,
    XT_APP_CREATED,
    XT_APP_STARTED,
    XT_APP_RESUMED,
    XT_APP_PAUSED,
    XT_APP_STOPPED,
    XT_APP_DESTROYED,
} xt_app_state_t;

/** Result of `xt_ams_start()`. */
typedef enum {
    XT_AMS_OK,              /**< started and now in the foreground */
    XT_AMS_ALREADY_TOP,     /**< already the foreground instance; intent delivered */
    XT_AMS_BROUGHT_FRONT,   /**< existing instance moved to the foreground */
    XT_AMS_NOT_FOUND,       /**< unknown package */
    XT_AMS_DISABLED,        /**< package disabled or not launchable */
    XT_AMS_NO_RUNTIME,      /**< no runtime for the package `appType` */
    XT_AMS_FULL,            /**< stack is full */
    XT_AMS_FAILED,          /**< creation failed; see the error report */
} xt_ams_res_t;

typedef struct xt_app_instance xt_app_instance_t;   /**< opaque, AMS-owned */

/**********************
 * GLOBAL PROTOTYPES
 **********************/

/**
 * Start AMS. PMS and WMS must already be initialised.
 * @return  true on success
 */
bool xt_ams_init(void);

/** Destroy every instance, HOME last. */
void xt_ams_deinit(void);

/**
 * Start a package or bring it to the foreground.
 *
 * Packages are singletons: if an instance exists it is moved to the top and
 * receives the intent through `new_intent` instead of being recreated.
 * @param  intent    target package and optional action
 * @param[out] err   failure detail, may be NULL
 * @return  the outcome
 */
xt_ams_res_t xt_ams_start(const xt_intent_t * intent, xt_err_t * err);

/** Convenience wrapper around `xt_ams_start()` for a package name. */
xt_ams_res_t xt_ams_start_package(const char * package, xt_err_t * err);

/**
 * Cross-application navigate: bring `package` up and ask it to open `page`.
 *
 * Equivalent to `xt_ams_start()` with a constructed intent of
 * `{package, action = page}`. The framework only resolves which package and
 * instance is in front; the destination application itself interprets `page`
 * (its `open`/page handling) -- the framework does not know page names.
 * @param  package  target package, e.g. "com.xt.contacts"
 * @param  page     destination page/action inside the target application
 * @return  the start outcome
 */
xt_ams_res_t xt_ams_navigate(const char * package, const char * page);

/**
 * Finish the foreground instance and resume the one below it.
 * @return  false when the foreground instance is HOME
 */
bool xt_ams_finish(void);

/**
 * Deliver the back key to the foreground instance. If its runtime does not
 * consume it, the instance is finished (HOME is never finished).
 */
void xt_ams_back(void);

/** Finish every instance above HOME. */
void xt_ams_back_to_home(void);

/**
 * Stop a package wherever it is in the stack.
 * @return  false when the package is not running or is HOME
 */
bool xt_ams_stop_package(const char * package);

/** @return  foreground instance, or NULL */
xt_app_instance_t * xt_ams_top(void);

/** @return  number of running instances */
size_t xt_ams_depth(void);

/** @return  package of an instance */
const char * xt_ams_package(const xt_app_instance_t * app);

/** @return  lifecycle state of an instance */
xt_app_state_t xt_ams_state(const xt_app_instance_t * app);

/**
 * Drive the foreground runtime. Call once per main-loop turn, after the UI
 * toolkit has processed its timers and input.
 * @param  now_ms  monotonic time in milliseconds
 */
void xt_ams_pump(uint32_t now_ms);

/** Print the stack and instance states to the log. */
void xt_ams_dump(void);

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif /*XT_AMS_H*/