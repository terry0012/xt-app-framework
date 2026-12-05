/**
 * @file xt_pkg_internal.h
 *
 * Private layout of `xt_pkg_t` shared by `xt_pkg.c` (accessors) and
 * `xt_pms.c` (construction). Not part of the public contract: other modules
 * see only the opaque handle from `xt_pkg.h`.
 */

#ifndef XT_PKG_INTERNAL_H
#define XT_PKG_INTERNAL_H

#ifdef __cplusplus
extern "C" {
#endif

/*********************
 *      INCLUDES
 *********************/
#include "xt_pkg.h"

/*********************
 *      DEFINES
 *********************/

/** Longest package-root path stored in a handle, including the terminator. */
#define XT_PKG_ROOT_MAX      256

/** Manifest bytes kept per handle, including the terminator. */
#define XT_PKG_MANIFEST_MAX  16384

/**********************
 *      TYPEDEFS
 **********************/

/**
 * One catalog entry. Owned by PMS; allocated/filled by `_xt_pkg_alloc` during
 * a scan and released by `_xt_pkg_free`.
 */
struct xt_pkg {
    char root[XT_PKG_ROOT_MAX];      /**< package root dir, native path */
    char manifest[XT_PKG_MANIFEST_MAX];/**< raw manifest bytes, NUL terminated */
    size_t manifest_len;             /**< manifest byte count without terminator */

    char name[XT_PKG_NAME_MAX];      /**< manifest `package` */
    char label[64];                  /**< manifest `name` */
    char app_type[16];               /**< manifest `appType` */
    char version_name[32];           /**< manifest `versionName` */
    int32_t version_code;            /**< manifest `versionCode` */
    char entry[64];                  /**< manifest `router.entry`, "" when none */

    bool is_home;                    /**< declares action.system.HOME in its filter */
    bool enabled;                    /**< cleared by `xt_pms_set_enabled()` */
    bool launchable;                 /**< runtime accepted the package at scan */
    bool has_router;                 /**< JSON packages carry a `router` object */
    bool native;                     /**< registered from code, not from a directory */
};

/**********************
 * GLOBAL PROTOTYPES
 **********************/

/** Allocate an empty package handle. */
struct xt_pkg * _xt_pkg_alloc(void);

/** Free a handle from `_xt_pkg_alloc()`. Accepts NULL. */
void _xt_pkg_free(struct xt_pkg * pkg);

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif /*XT_PKG_INTERNAL_H*/