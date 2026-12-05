/**
 * @file xt_pkg.h
 *
 * Read-only view of one installed application package.
 *
 * Packages are owned by PMS. Other modules get `const xt_pkg_t *` handles that
 * stay valid until the next `xt_pms_scan()` or `xt_pms_deinit()`.
 */

#ifndef XT_PKG_H
#define XT_PKG_H

#ifdef __cplusplus
extern "C" {
#endif

/*********************
 *      INCLUDES
 *********************/
#include "xt_fw_types.h"

/**********************
 *      TYPEDEFS
 **********************/

typedef struct xt_pkg xt_pkg_t;     /**< opaque, PMS-owned */

/** Result of a package file access. */
typedef enum {
    XT_PKG_OK,
    XT_PKG_NOT_FOUND,   /**< no such file in the package */
    XT_PKG_DENIED,      /**< absolute path, `..`, empty segment, backslash or link */
    XT_PKG_TOO_LARGE,   /**< file larger than the buffer; nothing copied */
    XT_PKG_IO,          /**< storage error */
} xt_pkg_res_t;

/**********************
 * GLOBAL PROTOTYPES
 **********************/

/** @return  manifest `package`, e.g. "com.xt.calllog" */
const char * xt_pkg_name(const xt_pkg_t * pkg);

/** @return  manifest `name`: a literal or "@string/<key>" */
const char * xt_pkg_label(const xt_pkg_t * pkg);

/** @return  manifest `appType`, e.g. "JSON" or "NATIVE" */
const char * xt_pkg_app_type(const xt_pkg_t * pkg);

/** @return  manifest `versionName` */
const char * xt_pkg_version_name(const xt_pkg_t * pkg);

/** @return  manifest `versionCode` */
int32_t xt_pkg_version_code(const xt_pkg_t * pkg);

/** @return  manifest `router.entry`, e.g. "pages/main"; NULL for native packages */
const char * xt_pkg_entry(const xt_pkg_t * pkg);

/** @return  true when `intent-filter.actions` contains "action.system.HOME" */
bool xt_pkg_is_home(const xt_pkg_t * pkg);

/** @return  false while the package is disabled by `xt_pms_set_enabled()` */
bool xt_pkg_enabled(const xt_pkg_t * pkg);

/** @return  false when the runtime rejected the package at scan time */
bool xt_pkg_launchable(const xt_pkg_t * pkg);

/**
 * Raw manifest bytes, NUL terminated. Runtimes parse their own sections from
 * it so PMS never needs to know runtime-specific fields.
 * @param[out] len  byte count without the terminator; may be NULL
 * @return  the bytes; valid as long as the package handle
 */
const char * xt_pkg_manifest(const xt_pkg_t * pkg, size_t * len);

/**
 * Read one file of the package into `buf`.
 *
 * `relpath` is relative to the package root, e.g. "pages/main/index.json".
 * Absolute paths, `..`, empty segments and backslashes are rejected so a
 * package can never read outside its own directory.
 * @param  pkg       package
 * @param  relpath   path inside the package
 * @param  buf       destination
 * @param  buf_size  size of `buf` in bytes
 * @param[out] out_len  real file size, written also on `XT_PKG_TOO_LARGE`; may be NULL
 * @return  `XT_PKG_OK` or the reason of the failure
 */
xt_pkg_res_t xt_pkg_read(const xt_pkg_t * pkg, const char * relpath, void * buf, size_t buf_size,
                         size_t * out_len);

/**
 * Check whether a package-relative path names an existing regular file.
 * Unsafe paths report false.
 */
bool xt_pkg_exists(const xt_pkg_t * pkg, const char * relpath);

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif /*XT_PKG_H*/