/**
 * @file xt_runtime.c
 *
 * Runtime registry: map a manifest `appType` to the engine that executes it.
 * One appType, one runtime, so package routing never depends on registration
 * order.
 */

#include "xt_runtime.h"

#include <string.h>

/**********************
 *  STATIC VARIABLES
 **********************/
static const xt_runtime_t * s_runtimes[XT_RUNTIME_MAX];
static size_t s_count;

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

bool xt_runtime_register(const xt_runtime_t * rt)
{
    if(!rt || !rt->app_type || rt->app_type[0] == 0) return false;
    if(!rt->validate || !rt->create || !rt->destroy) return false;
    if(s_count >= XT_RUNTIME_MAX) return false;
    /* one runtime per appType: a second claim would make routing order-dependent */
    if(xt_runtime_find(rt->app_type)) return false;
    s_runtimes[s_count++] = rt;
    return true;
}

const xt_runtime_t * xt_runtime_find(const char * app_type)
{
    if(!app_type) return NULL;
    for(size_t i = 0; i < s_count; i++) {
        if(strcmp(s_runtimes[i]->app_type, app_type) == 0) return s_runtimes[i];
    }
    return NULL;
}

void xt_runtime_reset(void)
{
    memset(s_runtimes, 0, sizeof(s_runtimes));
    s_count = 0;
}