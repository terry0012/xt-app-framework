/**
 * @file xt_feature.c
 *
 * Feature registry: store descriptors, match by exact name+version, dispatch
 * synchronously to the handler.
 */

#include "xt_feature.h"

#include <string.h>

/**********************
 *  STATIC VARIABLES
 **********************/
static const xt_feature_t * s_features[XT_FEATURE_MAX];
static size_t s_count;

/**********************
 *  LOCAL FUNCTIONS
 **********************/

static bool name_listed(const char * const * names, const char * name)
{
    if(!names) return true;                /* not checked */
    for(const char * const * it = names; *it; it++) {
        if(strcmp(*it, name) == 0) return true;
    }
    return false;
}

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

bool xt_feature_register(const xt_feature_t * feature)
{
    if(!feature || !feature->name || feature->name[0] == 0) return false;
    if(!feature->call) return false;
    if(feature->op_count > 0 && !feature->ops) return false;
    if(s_count >= XT_FEATURE_MAX) return false;
    /* one name+version may be claimed only once */
    if(xt_feature_find(feature->name, feature->version)) return false;
    s_features[s_count++] = feature;
    return true;
}

void xt_feature_reset(void)
{
    memset(s_features, 0, sizeof(s_features));
    s_count = 0;
}

const xt_feature_t * xt_feature_find(const char * name, int32_t version)
{
    if(!name) return NULL;
    for(size_t i = 0; i < s_count; i++) {
        if(s_features[i]->version == version && strcmp(s_features[i]->name, name) == 0) {
            return s_features[i];
        }
    }
    return NULL;
}

const xt_feature_op_t * xt_feature_find_op(const xt_feature_t * feature, const char * op)
{
    if(!feature || !op) return NULL;
    for(size_t i = 0; i < feature->op_count; i++) {
        if(strcmp(feature->ops[i].name, op) == 0) return &feature->ops[i];
    }
    return NULL;
}

xt_feature_res_t xt_feature_call(const xt_feature_t * feature, const char * op, const xt_val_t * args,
                                 xt_val_pool_t * pool, xt_val_t ** out)
{
    if(out) *out = NULL;
    if(!feature || !op) return XT_FEATURE_NOT_FOUND;

    const xt_feature_op_t * o = xt_feature_find_op(feature, op);
    if(!o) return XT_FEATURE_NOT_FOUND;
    if(o->kind == XT_FEATURE_OP_EVENT) return XT_FEATURE_UNSUPPORTED;

    /* Validate argument names when the op declares a list. */
    if(o->args && args && xt_val_type(args) == XT_VAL_OBJECT) {
        for(size_t i = 0; i < xt_val_len(args); i++) {
            const char * key = xt_val_key_at(args, i);
            if(!key || !name_listed(o->args, key)) return XT_FEATURE_BAD_ARGS;
        }
    }
    return feature->call(feature->context, op, args, pool, out);
}

void xt_feature_app_attach(const char * package)
{
    for(size_t i = 0; i < s_count; i++) {
        if(s_features[i]->on_app_attach) s_features[i]->on_app_attach(s_features[i]->context, package);
    }
}

void xt_feature_app_detach(const char * package)
{
    for(size_t i = 0; i < s_count; i++) {
        if(s_features[i]->on_app_detach) s_features[i]->on_app_detach(s_features[i]->context, package);
    }
}