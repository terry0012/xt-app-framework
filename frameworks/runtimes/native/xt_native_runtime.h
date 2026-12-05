/**
 * @file xt_native_runtime.h
 *
 * Native runtime: serves applications compiled into the firmware that register
 * through `xt_pms_register_native()` with `appType == "NATIVE"`. The runtime
 * has no page engine; the native application builds its own UI through whatever
 * backend it owns. This runtime only plugs such packages into AMS's lifecycle so
 * they share the same foreground stack and window model.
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

/**********************
 * GLOBAL PROTOTYPES
 **********************/

/** Register the native runtime with the runtime registry. Must be called once. */
bool xt_native_runtime_register(void);

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif /*XT_NATIVE_RUNTIME_H*/