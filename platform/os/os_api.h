/**
 * @file os_api.h
 * @brief OS abstraction layer — platform-independent interface.
 *
 * sdk/ code calls os_* APIs only. BSP implements them.
 * No LVGL, no pthread, no platform headers here.
 */

#ifndef OS_API_H
#define OS_API_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

/**********************
 *   RETURN CODES
 **********************/
#define OS_OK       0
#define OS_ERR     (-1)
#define OS_TIMEOUT (-2)

/**********************
 *   THREAD PRIORITY
 **********************/
typedef enum {
    OS_PRIO_LOW = 0,
    OS_PRIO_MID,
    OS_PRIO_HIGH,
    OS_PRIO_REALTIME,
} os_prio_t;

/**********************
 *      TYPEDEFS
 **********************/
typedef struct os_mutex os_mutex_t;
typedef struct os_thread os_thread_t;
typedef struct os_queue os_queue_t;
typedef struct os_sem os_sem_t;
typedef void (*os_thread_fn_t)(void *arg);

/**********************
 *       MUTEX
 **********************/
os_mutex_t *os_mutex_create(void);
int         os_mutex_lock(os_mutex_t *m, uint32_t timeout_ms);
int         os_mutex_unlock(os_mutex_t *m);
void        os_mutex_destroy(os_mutex_t *m);

/**********************
 *     SEMAPHORE
 **********************/
os_sem_t   *os_sem_create(uint32_t init_count, uint32_t max_count);
int         os_sem_wait(os_sem_t *s, uint32_t timeout_ms);
int         os_sem_post(os_sem_t *s);
void        os_sem_destroy(os_sem_t *s);

/**********************
 *       THREAD
 **********************/
os_thread_t *os_thread_create(const char *name, os_thread_fn_t fn,
                              void *arg, uint32_t stack_size, os_prio_t prio);
void         os_thread_destroy(os_thread_t *t);

/**********************
 *    MESSAGE QUEUE
 **********************/
os_queue_t *os_queue_create(uint32_t msg_size, uint32_t depth);
int         os_queue_send(os_queue_t *q, const void *msg, uint32_t timeout_ms);
int         os_queue_recv(os_queue_t *q, void *msg, uint32_t timeout_ms);
void        os_queue_destroy(os_queue_t *q);

/**********************
 *       TIME
 **********************/
uint32_t    os_tick_ms(void);
void        os_sleep_ms(uint32_t ms);

/**********************
 *        LOG
 **********************/
typedef enum {
    OS_LOG_LVL_DEBUG = 0,
    OS_LOG_LVL_INFO,
    OS_LOG_LVL_WARN,
    OS_LOG_LVL_ERROR,
} os_log_level_t;

void os_log(os_log_level_t level, const char *tag, const char *fmt, ...);

#define OS_LOGD(tag, ...) os_log(OS_LOG_LVL_DEBUG, tag, __VA_ARGS__)
#define OS_LOGI(tag, ...) os_log(OS_LOG_LVL_INFO,  tag, __VA_ARGS__)
#define OS_LOGW(tag, ...) os_log(OS_LOG_LVL_WARN,  tag, __VA_ARGS__)
#define OS_LOGE(tag, ...) os_log(OS_LOG_LVL_ERROR, tag, __VA_ARGS__)

#ifdef __cplusplus
}
#endif

#endif /* OS_API_H */
