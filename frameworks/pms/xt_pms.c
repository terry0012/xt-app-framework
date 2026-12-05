/**
 * @file xt_pms.c
 *
 * Package manager: discovers application packages under a root directory,
 * validates each manifest against the V1 schema and the registered runtimes,
 * and keeps the catalog that AMS and the launcher read.
 *
 * A rejected package never aborts the scan: its reason is left in
 * `xt_pms_last_error()` and the remaining subdirectories are still examined.
 */

#include "xt_pms.h"
#include "xt_pkg_internal.h"
#include "xt_json_strict.h"
#include "xt_runtime.h"
#include "xt_feature.h"
#include "hal/hal_storage.h"
#include "os/os_api.h"

#include <stdio.h>
#include <string.h>

/*********************
 *      DEFINES
 *********************/
#define XT_PMS_TAG       "xt_pms"

/** Known top-level manifest keys; anything else warns unless `x-` prefixed. */
static const char * const XT_PMS_KNOWN_KEYS[] = {
    "package", "name", "appType", "versionName", "versionCode",
    "minPlatformVersion", "icon", "router", "features", "permissions",
    "intent-filter", "priority", "i18n",
};
#define XT_PMS_KNOWN_KEY_COUNT  (sizeof(XT_PMS_KNOWN_KEYS) / sizeof(XT_PMS_KNOWN_KEYS[0]))

/**********************
 *  STATIC VARIABLES
 **********************/
static char             g_root[XT_PKG_ROOT_MAX];
static struct xt_pkg *  g_catalog[XT_PMS_PKG_MAX];
static size_t           g_count;
static xt_err_t         g_err;

/**********************
 *  LOCAL FUNCTIONS
 **********************/

/** True when `s` is a valid `com.xt(.segment)+` name of length <= 63. */
static bool package_name_ok(const char * s)
{
    if(!s || s[0] == 0) return false;
    size_t n = strlen(s);
    if(n > 63 || n < 7) return false;
    if(strncmp(s, "com.xt.", 7) != 0) return false;
    for(size_t i = 7; i < n; i++) {
        char c = s[i];
        if((c < 'a' || c > 'z') && (c < '0' || c > '9') && c != '_') return false;
    }
    return true;
}

/** Copy a string field from the manifest; returns false on wrong type/overflow. */
static bool str_field(const xt_val_t * m, const char * key, char * out, size_t cap)
{
    const xt_val_t * v = xt_val_obj_get(m, key);
    if(!v || xt_val_type(v) != XT_VAL_STRING) return false;
    const char * s = xt_val_as_str(v, "");
    if(strlen(s) >= cap) return false;
    memcpy(out, s, strlen(s) + 1);
    return true;
}

/**
 * Validate one manifest against the V1 common schema and, when a runtime is
 * registered for its `appType`, hand the package to that runtime's own
 * validator. Returns false when the package must be recorded as unlaunchable.
 */
static bool manifest_ok(struct xt_pkg * pkg, const char * dir_name, xt_err_t * err)
{
    xt_val_pool_t * pool = xt_val_pool_create(XT_VAL_MAX_BYTES);
    if(!pool) {
        xt_err_set(err, "E_MEM", NULL, "no pool for manifest");
        return false;
    }
    xt_val_t * m = NULL;
    if(!xt_json_strict_parse(pkg->manifest, pkg->manifest_len, XT_PMS_MANIFEST_MAX, pool, &m, err)) {
        xt_val_pool_destroy(pool);
        return false;
    }
    if(!m || xt_val_type(m) != XT_VAL_OBJECT) {
        xt_err_set(err, "E_SCHEMA", NULL, "manifest root must be an object");
        xt_val_pool_destroy(pool);
        return false;
    }

    /* Warn on unknown top-level keys; `x-` prefixed keys are silent extensions. */
    for(size_t i = 0; i < xt_val_len(m); i++) {
        const char * key = xt_val_key_at(m, i);
        if(!key || (key[0] == 'x' && key[1] == '-')) continue;
        bool known = false;
        for(size_t k = 0; k < XT_PMS_KNOWN_KEY_COUNT; k++) {
            if(strcmp(key, XT_PMS_KNOWN_KEYS[k]) == 0) { known = true; break; }
        }
        if(!known) OS_LOGW(XT_PMS_TAG, "manifest '%s': unknown field '%s' ignored", dir_name, key);
    }

    /* package: required, must equal the subdirectory name. */
    if(!str_field(m, "package", pkg->name, sizeof(pkg->name)) || !package_name_ok(pkg->name)) {
        xt_err_set(err, "E_SCHEMA", "package", "missing or invalid 'package'");
        xt_val_pool_destroy(pool);
        return false;
    }
    if(strcmp(pkg->name, dir_name) != 0) {
        xt_err_set(err, "E_SCHEMA", "package", "package must equal its directory name");
        xt_val_pool_destroy(pool);
        return false;
    }

    /* name / appType / versionName: required strings. */
    if(!str_field(m, "name", pkg->label, sizeof(pkg->label))) {
        xt_err_set(err, "E_SCHEMA", "name", "missing or non-string 'name'");
        xt_val_pool_destroy(pool);
        return false;
    }
    if(!str_field(m, "appType", pkg->app_type, sizeof(pkg->app_type))) {
        xt_err_set(err, "E_SCHEMA", "appType", "missing or non-string 'appType'");
        xt_val_pool_destroy(pool);
        return false;
    }
    if(!str_field(m, "versionName", pkg->version_name, sizeof(pkg->version_name))) {
        xt_err_set(err, "E_SCHEMA", "versionName", "missing or too long 'versionName'");
        xt_val_pool_destroy(pool);
        return false;
    }

    /* versionCode: required positive int32. */
    const xt_val_t * vc = xt_val_obj_get(m, "versionCode");
    if(!vc || xt_val_type(vc) != XT_VAL_INT || xt_val_as_int(vc, 0) <= 0) {
        xt_err_set(err, "E_SCHEMA", "versionCode", "missing or non-positive 'versionCode'");
        xt_val_pool_destroy(pool);
        return false;
    }
    pkg->version_code = xt_val_as_int(vc, 1);

    /* minPlatformVersion: required, must not exceed the platform level. */
    const xt_val_t * mp = xt_val_obj_get(m, "minPlatformVersion");
    if(!mp || xt_val_type(mp) != XT_VAL_INT) {
        xt_err_set(err, "E_SCHEMA", "minPlatformVersion", "missing or non-int 'minPlatformVersion'");
        xt_val_pool_destroy(pool);
        return false;
    }
    if(xt_val_as_int(mp, 0) > XT_PLATFORM_VERSION) {
        xt_err_set(err, "E_PLATFORM", "minPlatformVersion", "requires a newer platform");
        xt_val_pool_destroy(pool);
        return false;
    }

    /* intent-filter.actions: mark HOME apps. */
    const xt_val_t * filter = xt_val_obj_get(m, "intent-filter");
    if(filter && xt_val_type(filter) == XT_VAL_OBJECT) {
        const xt_val_t * actions = xt_val_obj_get(filter, "actions");
        if(actions && xt_val_type(actions) == XT_VAL_ARRAY) {
            for(size_t i = 0; i < xt_val_len(actions); i++) {
                const xt_val_t * a = xt_val_at(actions, i);
                if(a && xt_val_type(a) == XT_VAL_STRING
                   && strcmp(xt_val_as_str(a, ""), "action.system.HOME") == 0) {
                    pkg->is_home = true;
                }
            }
        }
    }

    /* router: required for JSON packages; entry must be a declared page. */
    pkg->has_router = false;
    const xt_val_t * router = xt_val_obj_get(m, "router");
    if(router && xt_val_type(router) == XT_VAL_OBJECT) {
        pkg->has_router = true;
        const xt_val_t * entry = xt_val_obj_get(router, "entry");
        const xt_val_t * pages = xt_val_obj_get(router, "pages");
        if(entry && xt_val_type(entry) == XT_VAL_STRING) {
            const char * e = xt_val_as_str(entry, "");
            memcpy(pkg->entry, e, strlen(e) + 1);
        }
        if(pages && xt_val_type(pages) == XT_VAL_OBJECT && pkg->entry[0]
           && !xt_val_obj_get(pages, pkg->entry)) {
            xt_err_set(err, "E_SCHEMA", "router.entry", "entry is not a declared page");
            xt_val_pool_destroy(pool);
            return false;
        }
    }

    /* features[]: each must resolve in the registry; a miss => unlaunchable. */
    bool features_ok = true;
    const xt_val_t * features = xt_val_obj_get(m, "features");
    if(features && xt_val_type(features) == XT_VAL_ARRAY) {
        for(size_t i = 0; i < xt_val_len(features); i++) {
            const xt_val_t * f = xt_val_at(features, i);
            if(!f || xt_val_type(f) != XT_VAL_OBJECT) { features_ok = false; break; }
            const char * fname = xt_val_as_str(xt_val_obj_get(f, "name"), NULL);
            const xt_val_t * fver = xt_val_obj_get(f, "version");
            int32_t version = fver && xt_val_type(fver) == XT_VAL_INT ? xt_val_as_int(fver, 1) : 1;
            if(!fname || fname[0] == 0 || !xt_feature_find(fname, version)) { features_ok = false; break; }
        }
    }
    xt_val_pool_destroy(pool);

    pkg->launchable = false;
    if(!features_ok) {
        xt_err_set(err, "E_FEATURE", "features", "referenced feature is not registered");
        return false;
    }
    const xt_runtime_t * rt = xt_runtime_find(pkg->app_type);
    if(!rt) {
        xt_err_set(err, "E_RUNTIME", "appType", "no runtime for type");
        return false;
    }
    if(rt->validate && !rt->validate(pkg, err)) {
        return false;
    }
    pkg->launchable = true;
    return true;
}

/**********************
 * GLOBAL FUNCTIONS
 **********************/

bool xt_pms_init(const char * root)
{
    xt_err_clear(&g_err);
    if(!root || root[0] == 0 || strlen(root) >= XT_PKG_ROOT_MAX) {
        xt_err_set(&g_err, "E_ARGS", NULL, "bad package root");
        return false;
    }
    memcpy(g_root, root, strlen(root) + 1);
    return true;
}

size_t xt_pms_scan(void)
{
    const hal_storage_ops_t * ops = hal_storage_get_ops();
    if(!ops || !ops->dir_open || !ops->dir_next || !ops->dir_close || !ops->read_file) {
        xt_err_set(&g_err, "E_HAL", NULL, "storage HAL not ready");
        return 0;
    }

    /* Remember previous enabled states by name across the rebuild. */
    char prev_name[XT_PMS_PKG_MAX][XT_PKG_NAME_MAX];
    bool prev_enabled[XT_PMS_PKG_MAX];
    size_t prev_count = g_count;
    for(size_t i = 0; i < prev_count && i < XT_PMS_PKG_MAX; i++) {
        memcpy(prev_name[i], g_catalog[i]->name, XT_PKG_NAME_MAX);
        prev_enabled[i] = g_catalog[i]->enabled;
    }

    /* Keep native entries (registered from code); rebuild only disk packages. */
    size_t kept = 0;
    for(size_t i = 0; i < g_count; i++) {
        if(g_catalog[i]->native) {
            g_catalog[kept++] = g_catalog[i];
        } else {
            _xt_pkg_free(g_catalog[i]);
        }
    }
    g_count = kept;
    xt_err_clear(&g_err);

    void * handle = NULL;
    if(ops->dir_open(g_root, &handle) != HAL_OK) {
        xt_err_set(&g_err, "E_IO", g_root, "cannot open package root");
        return 0;
    }

    hal_storage_dirent_t dirent;
    while(g_count < XT_PMS_PKG_MAX && ops->dir_next(handle, &dirent) == HAL_OK) {
        if(!dirent.is_dir) continue;

        char pkg_root[XT_PKG_ROOT_MAX];
        size_t rl = strlen(g_root);
        size_t nl = strlen(dirent.name);
        if(rl + 1 + nl >= sizeof(pkg_root)) continue;
        memcpy(pkg_root, g_root, rl);
        pkg_root[rl] = '/';
        memcpy(pkg_root + rl + 1, dirent.name, nl + 1);

        char manifest_path[XT_PKG_ROOT_MAX + 32];
        size_t ml = strlen(pkg_root);
        if(ml + strlen("/manifest.json") >= sizeof(manifest_path)) continue;
        memcpy(manifest_path, pkg_root, ml);
        memcpy(manifest_path + ml, "/manifest.json", strlen("/manifest.json") + 1);

        struct xt_pkg * pkg = _xt_pkg_alloc();
        if(!pkg) break;
        memcpy(pkg->root, pkg_root, strlen(pkg_root) + 1);
        memcpy(pkg->name, dirent.name, strlen(dirent.name) + 1);

        uint32_t real = 0;
        int rc = ops->read_file(manifest_path, pkg->manifest, sizeof(pkg->manifest), &real);
        if(rc == HAL_TRUNCATED) {
            xt_err_set(&g_err, "E_LIMIT", manifest_path, "manifest too large");
            _xt_pkg_free(pkg);
            continue;
        }
        if(rc != HAL_OK) {
            _xt_pkg_free(pkg);            /* not a package directory */
            continue;
        }
        pkg->manifest_len = real;
        pkg->manifest[real] = 0;

        xt_err_t err = {0};
        if(!manifest_ok(pkg, dirent.name, &err)) {
            if(err.code[0]) xt_err_set(&g_err, err.code, dirent.name, err.message);
            _xt_pkg_free(pkg);
            continue;
        }

        /* Carry the previous enabled state by name. */
        for(size_t i = 0; i < prev_count && i < XT_PMS_PKG_MAX; i++) {
            if(strcmp(prev_name[i], pkg->name) == 0) {
                pkg->enabled = prev_enabled[i];
                break;
            }
        }
        g_catalog[g_count++] = pkg;
    }
    if(ops->dir_close) ops->dir_close(handle);
    return g_count;
}

size_t xt_pms_count(void)
{
    return g_count;
}

bool xt_pms_register_native(const char * package, const char * label, const char * app_type, bool is_home)
{
    if(!package || package[0] == 0 || !label || !app_type || app_type[0] == 0) return false;
    if(strlen(package) >= XT_PKG_NAME_MAX) return false;
    if(xt_pms_find(package)) return false;          /* already catalogued */
    if(g_count >= XT_PMS_PKG_MAX) return false;

    struct xt_pkg * pkg = _xt_pkg_alloc();
    if(!pkg) return false;
    memcpy(pkg->name, package, strlen(package) + 1);
    snprintf(pkg->label, sizeof(pkg->label), "%s", label);
    snprintf(pkg->app_type, sizeof(pkg->app_type), "%s", app_type);
    snprintf(pkg->version_name, sizeof(pkg->version_name), "%s", "1.0.0");
    pkg->version_code = 1;
    pkg->is_home = is_home;
    pkg->native = true;
    pkg->enabled = true;
    pkg->root[0] = 0;                               /* no directory */

    const xt_runtime_t * rt = xt_runtime_find(pkg->app_type);
    pkg->launchable = (rt && (!rt->validate || rt->validate(pkg, &g_err))) ? true : false;
    g_catalog[g_count++] = pkg;
    return true;
}

const xt_pkg_t * xt_pms_at(size_t index)
{
    return index < g_count ? g_catalog[index] : NULL;
}

const xt_pkg_t * xt_pms_find(const char * package)
{
    if(!package) return NULL;
    for(size_t i = 0; i < g_count; i++) {
        if(strcmp(g_catalog[i]->name, package) == 0) return g_catalog[i];
    }
    return NULL;
}

const xt_pkg_t * xt_pms_home(void)
{
    for(size_t i = 0; i < g_count; i++) {
        if(g_catalog[i]->is_home) return g_catalog[i];
    }
    return NULL;
}

bool xt_pms_set_enabled(const char * package, bool enabled)
{
    for(size_t i = 0; i < g_count; i++) {
        if(strcmp(g_catalog[i]->name, package) == 0) {
            g_catalog[i]->enabled = enabled;
            return true;
        }
    }
    return false;
}

const xt_err_t * xt_pms_last_error(void)
{
    return &g_err;
}

void xt_pms_deinit(void)
{
    for(size_t i = 0; i < g_count; i++) _xt_pkg_free(g_catalog[i]);
    g_count = 0;
    memset(g_root, 0, sizeof(g_root));
    xt_err_clear(&g_err);
}