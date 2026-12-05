/**
 * @file hal_storage.h
 * @brief Storage HAL interface (for config/db persistence).
 *
 * BSP implements hal_storage_ops_t for each platform:
 *   Linux: POSIX file I/O
 *   NuttX: VFS / littlefs
 *   ESP32: SPIFFS / NVS
 */

#ifndef HAL_STORAGE_H
#define HAL_STORAGE_H

#include "hal_base.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Returned by `read_file` when the file is larger than the buffer. */
#define HAL_TRUNCATED  (-3)

/** Stat result used by the package manager to recognise directories. */
typedef struct {
    uint32_t size;      /**< file size in bytes; 0 for directories */
    bool is_dir;        /**< true for directories */
} hal_storage_stat_t;

/** One directory entry; `name` carries no path and never "." / "..". */
typedef struct {
    char name[128];
    uint32_t size;
    bool is_dir;
} hal_storage_dirent_t;

typedef struct hal_storage_ops {
    int  (*read_file)(const char *path, void *buf, uint32_t max_len, uint32_t *out_len);
    int  (*write_file)(const char *path, const void *buf, uint32_t len);
    int  (*remove_file)(const char *path);
    bool (*file_exists)(const char *path);
    int  (*mkdir)(const char *path);

    /* Directory traversal, added for the package manager. All are optional:
     * a backend that only serves flat files may leave them NULL. */
    int  (*stat)(const char *path, hal_storage_stat_t *out);
    int  (*dir_open)(const char *path, void **handle);
    int  (*dir_next)(void *handle, hal_storage_dirent_t *out);  /* HAL_ERR at end */
    void (*dir_close)(void *handle);
} hal_storage_ops_t;

void                       hal_storage_register(const hal_storage_ops_t *ops);
const hal_storage_ops_t   *hal_storage_get_ops(void);

#ifdef __cplusplus
}
#endif

#endif /* HAL_STORAGE_H */
