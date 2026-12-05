/**
 * @file hal_storage_impl.c
 * @brief Linux BSP — storage HAL using POSIX file I/O.
 */

#include "hal/hal_storage.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <errno.h>

static int linux_read_file(const char *path, void *buf, uint32_t max_len, uint32_t *out_len)
{
    FILE *f = fopen(path, "rb");
    if (!f) return HAL_ERR;
    fseek(f, 0, SEEK_END);
    long file_size = ftell(f);
    fseek(f, 0, SEEK_SET);

    if (file_size > (long)max_len) {
        /* Report the real size so the caller can tell truncation from a
         * complete short file; do not hand out a cut buffer as success. */
        if (out_len) *out_len = (uint32_t)file_size;
        fclose(f);
        return HAL_TRUNCATED;
    }
    size_t n = fread(buf, 1, max_len, f);
    fclose(f);
    if (out_len) *out_len = (uint32_t)n;
    return HAL_OK;
}

static int linux_write_file(const char *path, const void *buf, uint32_t len)
{
    FILE *f = fopen(path, "wb");
    if (!f) return HAL_ERR;
    size_t n = fwrite(buf, 1, len, f);
    fclose(f);
    return (n == len) ? HAL_OK : HAL_ERR;
}

static int linux_remove_file(const char *path)
{
    return (remove(path) == 0) ? HAL_OK : HAL_ERR;
}

static bool linux_file_exists(const char *path)
{
    return access(path, F_OK) == 0;
}

static int linux_mkdir(const char *path)
{
    return (mkdir(path, 0755) == 0 || errno == EEXIST) ? HAL_OK : HAL_ERR;
}

static int linux_stat(const char *path, hal_storage_stat_t *out)
{
    struct stat st;
    if (lstat(path, &st) != 0) return HAL_ERR;
    out->is_dir = S_ISDIR(st.st_mode);
    out->size = out->is_dir ? 0 : (uint32_t)st.st_size;
    return HAL_OK;
}

/* Directory iteration handle: keeps the DIR* plus the base path so each entry
 * can be answered with lstat (which needs a full path, not a bare name). */
typedef struct {
    DIR * dir;
    char path[512];
} linux_dir_t;

static int linux_dir_open(const char *path, void **handle)
{
    DIR * d = opendir(path);
    if (!d) return HAL_ERR;
    linux_dir_t * h = malloc(sizeof(linux_dir_t));
    if (!h) { closedir(d); return HAL_ERR; }
    h->dir = d;
    snprintf(h->path, sizeof(h->path), "%s", path);
    *handle = h;
    return HAL_OK;
}

static int linux_dir_next(void *handle, hal_storage_dirent_t *out)
{
    linux_dir_t * h = (linux_dir_t *)handle;
    for (;;) {
        struct dirent * e = readdir(h->dir);
        if (!e) return HAL_ERR;                     /* end of directory */
        if (e->d_name[0] == '.') continue;         /* skip ., .., hidden */
        /* A name too long for the fixed dirent buffer cannot be a package
         * anyway (package names are bounded at 63); skip it silently. */
        size_t nl = strlen(e->d_name);
        if (nl >= sizeof(out->name)) continue;
        memcpy(out->name, e->d_name, nl + 1);

        char full[600];
        size_t pl = strlen(h->path);
        if (pl + 1 + nl >= sizeof(full)) continue;
        memcpy(full, h->path, pl);
        full[pl] = '/';
        memcpy(full + pl + 1, e->d_name, nl + 1);
        struct stat st;
        if (lstat(full, &st) != 0) return HAL_ERR;
        out->is_dir = S_ISDIR(st.st_mode);
        out->size = out->is_dir ? 0 : (uint32_t)st.st_size;
        return HAL_OK;
    }
}

static void linux_dir_close(void *handle)
{
    if (!handle) return;
    linux_dir_t * h = (linux_dir_t *)handle;
    if (h->dir) closedir(h->dir);
    free(h);
}

static const hal_storage_ops_t s_ops = {
    .read_file   = linux_read_file,
    .write_file  = linux_write_file,
    .remove_file = linux_remove_file,
    .file_exists = linux_file_exists,
    .mkdir       = linux_mkdir,
    .stat        = linux_stat,
    .dir_open    = linux_dir_open,
    .dir_next    = linux_dir_next,
    .dir_close   = linux_dir_close,
};

void hal_storage_linux_init(void)
{
    hal_storage_register(&s_ops);
}
