/**
 * @file xt_pkg.c
 *
 * Package handle accessors plus package-relative file reads. PMS owns the
 * handles; this module only reads the struct filled by scan and translates
 * `xt_pkg_read()` into a bounds-checked, path-validated storage call.
 */

#include "xt_pkg_internal.h"
#include "hal/hal_storage.h"

#include <stdlib.h>
#include <string.h>

/*********************
 *      DEFINES
 *********************/
#define XT_PKG_TAG "xt_pkg"

/**********************
 *  LOCAL FUNCTIONS
 **********************/

/**
 * Validate a package-relative path before it reaches storage.
 *
 * Rejects absolute paths, `..`/`.` segments, empty segments, backslashes and
 * control characters so a package can never read outside its own directory no
 * matter what the storage backend resolves. Returns the normalized total
 * length (without a leading separator) or 0 when unsafe.
 */
static size_t path_safe_len(const char * relpath)
{
    if(!relpath || relpath[0] == '/' || relpath[0] == '\\') return 0;
    if(relpath[0] == 0) return 0;

    size_t len = 0;
    const char * seg = relpath;
    for(;;) {
        size_t seg_len = 0;
        while(seg[seg_len] && seg[seg_len] != '/' && seg[seg_len] != '\\') seg_len++;
        if(seg_len == 0) return 0;                       /* empty segment */
        if(seg_len == 2 && seg[0] == '.' && seg[1] == '.') return 0;
        if(seg_len == 1 && seg[0] == '.') return 0;
        for(size_t i = 0; i < seg_len; i++) {
            unsigned char c = (unsigned char)seg[i];
            if(c == '\\' || c < 0x20) return 0;
        }
        len += seg_len;
        if(!seg[seg_len]) break;                          /* last segment */
        len += 1;                                         /* separator */
        seg = seg + seg_len + 1;
    }
    return len;
}

/** Build the absolute native path for a package-relative read. */
static const char * resolve_path(const struct xt_pkg * pkg, const char * relpath, char * out, size_t out_size)
{
    if(!path_safe_len(relpath)) return NULL;
    size_t root_len = strlen(pkg->root);
    size_t rel_len = strlen(relpath);
    if(root_len + 1 + rel_len >= out_size) return NULL;
    memcpy(out, pkg->root, root_len);
    out[root_len] = '/';
    memcpy(out + root_len + 1, relpath, rel_len);
    out[root_len + 1 + rel_len] = 0;
    return out;
}

/**********************
 * GLOBAL FUNCTIONS
 **********************/

struct xt_pkg * _xt_pkg_alloc(void)
{
    struct xt_pkg * pkg = (struct xt_pkg *)calloc(1, sizeof(struct xt_pkg));
    if(pkg) pkg->enabled = true;
    return pkg;
}

void _xt_pkg_free(struct xt_pkg * pkg)
{
    if(pkg) free(pkg);
}

const char * xt_pkg_name(const xt_pkg_t * pkg)
{
    return pkg ? pkg->name : "";
}

const char * xt_pkg_label(const xt_pkg_t * pkg)
{
    return pkg ? pkg->label : "";
}

const char * xt_pkg_app_type(const xt_pkg_t * pkg)
{
    return pkg ? pkg->app_type : "";
}

const char * xt_pkg_version_name(const xt_pkg_t * pkg)
{
    return pkg ? pkg->version_name : "";
}

int32_t xt_pkg_version_code(const xt_pkg_t * pkg)
{
    return pkg ? pkg->version_code : 0;
}

const char * xt_pkg_entry(const xt_pkg_t * pkg)
{
    return pkg ? pkg->entry : "";
}

bool xt_pkg_is_home(const xt_pkg_t * pkg)
{
    return pkg ? pkg->is_home : false;
}

bool xt_pkg_enabled(const xt_pkg_t * pkg)
{
    return pkg ? pkg->enabled : false;
}

bool xt_pkg_launchable(const xt_pkg_t * pkg)
{
    return pkg ? pkg->launchable : false;
}

const char * xt_pkg_manifest(const xt_pkg_t * pkg, size_t * len)
{
    if(len) *len = pkg ? pkg->manifest_len : 0;
    return pkg ? pkg->manifest : NULL;
}

xt_pkg_res_t xt_pkg_read(const xt_pkg_t * pkg, const char * relpath, void * buf, size_t buf_size,
                         size_t * out_len)
{
    if(out_len) *out_len = 0;
    if(!pkg || !buf || buf_size == 0) return XT_PKG_IO;

    char abs_path[XT_PKG_ROOT_MAX + XT_PKG_PATH_MAX + 2];
    if(!resolve_path(pkg, relpath, abs_path, sizeof(abs_path))) return XT_PKG_DENIED;

    const hal_storage_ops_t * ops = hal_storage_get_ops();
    if(!ops || !ops->read_file) return XT_PKG_IO;
    if(buf_size > UINT32_MAX) return XT_PKG_TOO_LARGE;

    uint32_t real = 0;
    int rc = ops->read_file(abs_path, buf, (uint32_t)buf_size, &real);
    if(out_len) *out_len = real;
    if(rc == HAL_TRUNCATED) return XT_PKG_TOO_LARGE;
    if(rc != HAL_OK) return XT_PKG_NOT_FOUND;
    return XT_PKG_OK;
}

bool xt_pkg_exists(const xt_pkg_t * pkg, const char * relpath)
{
    if(!pkg) return false;
    char abs_path[XT_PKG_ROOT_MAX + XT_PKG_PATH_MAX + 2];
    if(!resolve_path(pkg, relpath, abs_path, sizeof(abs_path))) return false;
    const hal_storage_ops_t * ops = hal_storage_get_ops();
    if(!ops || !ops->file_exists) return false;
    return ops->file_exists(abs_path);
}