/**
 * @file hal_registry.c
 *
 * Minimal HAL registry for the standalone framework repository: only the
 * storage module, which is all the packages/framework need. A host that has
 * its own full registry may simply not compile this file.
 */

#include "hal/hal_storage.h"

static const hal_storage_ops_t * s_storage_ops;

void hal_storage_register(const hal_storage_ops_t * ops)
{
    s_storage_ops = ops;
}

const hal_storage_ops_t * hal_storage_get_ops(void)
{
    return s_storage_ops;
}