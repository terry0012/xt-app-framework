/**
 * @file xt_widget_ops.c
 *
 * Widget backend registry: holds the single active implementation that the
 * JSON runtime builds pages through.
 */

#include "xt_widget_ops.h"

/**********************
 *  STATIC VARIABLES
 **********************/
static const xt_widget_ops_t * s_ops;

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

bool xt_widget_register(const xt_widget_ops_t * ops)
{
    if(s_ops) return false;                 /* one backend at a time */
    if(!ops || !ops->create || !ops->destroy) return false;
    s_ops = ops;
    return true;
}

const xt_widget_ops_t * xt_widget_ops(void)
{
    return s_ops;
}

void xt_widget_reset(void)
{
    s_ops = NULL;
}