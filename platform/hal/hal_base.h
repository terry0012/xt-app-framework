/**
 * @file hal_base.h
 * @brief HAL base types and registration pattern.
 *
 * Each HAL module defines an ops struct. BSP registers implementation at boot.
 * SDK code calls hal_xxx_get_ops() → ops->method().
 */

#ifndef HAL_BASE_H
#define HAL_BASE_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

/** Common HAL return codes */
#define HAL_OK       0
#define HAL_ERR     (-1)
#define HAL_BUSY    (-2)

#ifdef __cplusplus
}
#endif

#endif /* HAL_BASE_H */
