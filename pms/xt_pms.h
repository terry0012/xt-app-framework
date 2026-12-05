/**
 * @file xt_pms.h
 *
 * Package manager (PMS): discovers application packages, validates their
 * manifests against the schema and the registered runtimes, and keeps the
 * catalog that AMS and the launcher read.
 *
 * PMS never creates widgets and never runs application code. A rejected
 * package does not abort the scan: the reason is recorded and the remaining
 * packages are still considered.
 */

#ifndef XT_PMS_H
#define XT_PMS_H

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

/** Maximum number of packages in the catalog. */
#define XT_PMS_PKG_MAX      24

/** Largest manifest accepted, in bytes. */
#define XT_PMS_MANIFEST_MAX 16384

/**********************
 * GLOBAL PROTOTYPES
 **********************/

/**
 * Point PMS at the directory that holds the package directories.
 *
 * The path is a platform path as understood by the storage HAL.
 * @param  root  package root directory, copied
 * @return  false when `root` is empty or too long
 */
bool xt_pms_init(const char * root);

/**
 * Scan the package root. Every subdirectory holding a `manifest.json` becomes
 * a catalog entry. Idempotent: entries are rebuilt from disk, packages that
 * disappeared are dropped and the enabled flag is carried over by name.
 *
 * Native entries registered through `xt_pms_register_native()` are kept.
 * @return  number of packages registered (launchable or not)
 */
size_t xt_pms_scan(void);

/**
 * Register an application that is compiled into the firmware rather than a
 * directory package. Native apps still carry a package name so PMS, AMS and
 * logging treat them like any other package.
 *
 * The native package is validated against the runtime registered for
 * `app_type` (e.g. "NATIVE"); a missing runtime leaves it unlaunchable.
 * @param  package    package name, e.g. "com.xt.launcher"
 * @param  label      display name (literal or "@string/<key>")
 * @param  app_type   runtime type, e.g. "NATIVE"
 * @param  is_home    true when this package is the launcher
 * @return  true on success; entries survive later `xt_pms_scan()` calls
 */
bool xt_pms_register_native(const char * package, const char * label, const char * app_type, bool is_home);

/** @return  number of catalog entries */
size_t xt_pms_count(void);

/** @return  entry at `index`, or NULL */
const xt_pkg_t * xt_pms_at(size_t index);

/** @return  package named `package`, or NULL */
const xt_pkg_t * xt_pms_find(const char * package);

/** @return  the package that declares `action.system.HOME`, or NULL */
const xt_pkg_t * xt_pms_home(void);

/**
 * Enable or disable a package. Disabled packages keep their catalog entry but
 * refuse to launch.
 */
bool xt_pms_set_enabled(const char * package, bool enabled);

/** Error from the most recent failure; never NULL, `code` empty when fine. */
const xt_err_t * xt_pms_last_error(void);

/** Drop the catalog and free cached manifests. */
void xt_pms_deinit(void);

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif /*XT_PMS_H*/