/**
 * @file xt_fw_types.c
 *
 * Implementation of the shared error report helpers.
 */

#include "xt_fw_types.h"

#include <stdio.h>
#include <string.h>

void xt_err_clear(xt_err_t * err)
{
    if(!err) return;
    memset(err, 0, sizeof(*err));
}

bool xt_err_set(xt_err_t * err, const char * code, const char * path, const char * message)
{
    if(!err) return false;
    memset(err, 0, sizeof(*err));
    if(code) snprintf(err->code, sizeof(err->code), "%s", code);
    if(path) snprintf(err->path, sizeof(err->path), "%s", path);
    if(message) snprintf(err->message, sizeof(err->message), "%s", message);
    /* Always returns false so a failing caller can `return xt_err_set(...)`. */
    return false;
}