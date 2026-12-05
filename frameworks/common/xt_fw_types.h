/**
 * @file xt_fw_types.h
 *
 * Shared framework types: error reports and cross-module size constants.
 * Every `frameworks` layer uses these; nothing here depends on a UI toolkit.
 */

#ifndef XT_FW_TYPES_H
#define XT_FW_TYPES_H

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

/** Longest package name, e.g. "com.xt.calllog", including the terminator. */
#define XT_PKG_NAME_MAX     64

/** Longest package-relative path, including the terminator. */
#define XT_PKG_PATH_MAX     128

/** Platform API level; manifests above this are rejected at scan time. */
#define XT_PLATFORM_VERSION 1

/** Size of the textual fields in `xt_err_t`. */
#define XT_ERR_CODE_MAX     24
#define XT_ERR_PATH_MAX     160
#define XT_ERR_MSG_MAX      160

/**********************
 *      TYPEDEFS
 **********************/

/**
 * Error report filled by framework calls that can fail.
 *
 * `code` is a short machine-readable token such as "E_SCHEMA", `path` locates
 * the failure (a JSON Pointer into a manifest, a package-relative file path or
 * a package name) and `message` is a human-readable explanation.
 */
typedef struct {
    char code[XT_ERR_CODE_MAX];     /**< e.g. "E_SCHEMA", "E_NOT_FOUND" */
    char path[XT_ERR_PATH_MAX];     /**< where the error was detected */
    char message[XT_ERR_MSG_MAX];   /**< human readable explanation */
} xt_err_t;

/**********************
 * GLOBAL PROTOTYPES
 **********************/

/**
 * Fill an error report. Accepts NULL `err` so callers can ignore details.
 * @param  err      destination, may be NULL
 * @param  code     short error token
 * @param  path     location of the error, may be NULL
 * @param  message  explanation, may be NULL
 * @return  always false, so a failing function can `return xt_err_set(...)`
 */
bool xt_err_set(xt_err_t * err, const char * code, const char * path, const char * message);

/**
 * Reset an error report to the empty state.
 * @param  err  report to clear, may be NULL
 */
void xt_err_clear(xt_err_t * err);

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif /*XT_FW_TYPES_H*/