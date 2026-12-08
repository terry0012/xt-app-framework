/**
 * @file xt_json_expr.c
 *
 * Binding evaluation for the JSON runtime. A binding is either a literal or a
 * single-key object describing a source:
 *
 *   {"$state": "path"}     value at a path in the page state
 *   {"$item":  "path"}     value at a path in the current list row
 *   {"$text":  "key"}      localized string via the text callback
 *   {"$feature": "name.op"}  result of a feature query/invoke (no args)
 *   {"$lit":   <value>}    literal value
 *   {"$coalesce": [ ... ]} first non-null binding in the array
 *
 * Anything that is not a single-key object is treated as a literal.
 */

#include "xt_json_internal.h"
#include "xt_feature.h"

#include <stdio.h>
#include <string.h>

/**********************
 *  LOCAL FUNCTIONS
 **********************/

/** True when `node` is a single-key object whose key starts with '$'. */
static bool is_binding(const xt_val_t * node, const char ** op)
{
    if(!node || xt_val_type(node) != XT_VAL_OBJECT || xt_val_len(node) != 1) return false;
    const char * key = xt_val_key_at(node, 0);
    if(!key || key[0] != '$') return false;
    if(op) *op = key;
    return true;
}

/** Call `feat.op` (name is everything before the last dot). */
static const xt_val_t * call_feature(const char * spec, const xt_val_t * args, xt_val_pool_t * scratch)
{
    if(!spec) return NULL;
    const char * dot = strrchr(spec, '.');
    if(!dot || dot == spec) return NULL;
    char name[64];
    size_t nlen = (size_t)(dot - spec);
    if(nlen >= sizeof(name)) return NULL;
    memcpy(name, spec, nlen);
    name[nlen] = 0;
    const char * op = dot + 1;

    /* Features are matched by name+version; try the common version 1. */
    const xt_feature_t * f = xt_feature_find(name, 1);
    if(!f) return NULL;
    xt_val_t * out = NULL;
    if(xt_feature_call(f, op, args, scratch, &out) != XT_FEATURE_OK) return NULL;
    return out;
}

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

const xt_val_t * xt_json_resolve(xt_json_app_t * app, const xt_val_t * node, xt_json_ctx_t * ctx,
                                 xt_val_pool_t * scratch)
{
    if(!node) return NULL;
    const char * op = NULL;
    if(!is_binding(node, &op)) return node;    /* literal */

    const xt_val_t * arg = xt_val_at(node, 0);

    if(strcmp(op, "$state") == 0) {
        return ctx && ctx->state ? xt_val_path(ctx->state, xt_val_as_str(arg, "")) : NULL;
    }
    if(strcmp(op, "$item") == 0) {
        return ctx && ctx->item ? xt_val_path(ctx->item, xt_val_as_str(arg, "")) : NULL;
    }
    if(strcmp(op, "$lit") == 0) {
        return arg;
    }
    if(strcmp(op, "$text") == 0) {
        char buf[XT_VAL_MAX_STRING];
        const char * key = xt_val_as_str(arg, "");
        buf[0] = 0;
        if(ctx && ctx->text_cb && ctx->text_cb(key, buf, sizeof(buf))) {
            return xt_val_string_len(scratch, buf, strlen(buf));
        }
        return xt_val_string_len(scratch, key, strlen(key));   /* fall back to the key */
    }
    if(strcmp(op, "$feature") == 0) {
        const xt_val_t * args = xt_val_obj_get(node, "args");
        /* Resolve arg values through bindings ($state/$item/...) so features
         * can be parameterised, e.g. {"$feature":"phone.calllog.entries",
         * "args":{"filter":{"$state":"filter"}}}. */
        xt_val_t * resolved = NULL;
        if(args && xt_val_type(args) == XT_VAL_OBJECT) {
            resolved = xt_val_object(scratch);
            for(size_t i = 0; i < xt_val_len(args); i++) {
                const char * key = xt_val_key_at(args, i);
                const xt_val_t * v = xt_val_at(args, i);
                const xt_val_t * rv = xt_json_resolve(app, v, ctx, scratch);
                if(key) xt_val_obj_set(resolved, key, rv ? rv : xt_val_null(scratch));
            }
        }
        return call_feature(xt_val_as_str(arg, ""), resolved, scratch);
    }
    if(strcmp(op, "$eq") == 0) {
        xt_val_t * res = xt_val_bool(scratch, false);
        /* {"$eq":[a,b]}: operands are array elements, not object keys. */
        const xt_val_t * a1 = (arg && xt_val_type(arg) == XT_VAL_ARRAY) ? xt_val_at(arg, 0) : NULL;
        const xt_val_t * a2 = (arg && xt_val_type(arg) == XT_VAL_ARRAY) ? xt_val_at(arg, 1) : NULL;
        const xt_val_t * v1 = a1 ? xt_json_resolve(app, a1, ctx, scratch) : NULL;
        const xt_val_t * v2 = a2 ? xt_json_resolve(app, a2, ctx, scratch) : NULL;
        if(v1 && v2) {
            bool eq = xt_val_equal(v1, v2);
            if(!eq && xt_val_type(v1) == XT_VAL_INT && xt_val_type(v2) == XT_VAL_INT) {
                eq = xt_val_as_int(v1, 0) == xt_val_as_int(v2, 0);
            }
            res = xt_val_bool(scratch, eq);
        }
        return res;
    }
    if(strcmp(op, "$not") == 0) {
        /* {"$not":[expr]} -> boolean inversion. */
        const xt_val_t * a = (arg && xt_val_type(arg) == XT_VAL_ARRAY) ? xt_val_at(arg, 0) : arg;
        const xt_val_t * v = a ? xt_json_resolve(app, a, ctx, scratch) : NULL;
        bool b = v ? xt_val_as_bool(v, false) : false;
        return xt_val_bool(scratch, !b);
    }
    if(strcmp(op, "$map") == 0) {
        /* {"$map":[ <value>, {k1:r1, k2:r2} ]} -> mapped string */
        const xt_val_t * val = (arg && xt_val_type(arg) == XT_VAL_ARRAY) ? xt_val_at(arg, 0) : NULL;
        const xt_val_t * table = (arg && xt_val_type(arg) == XT_VAL_ARRAY) ? xt_val_at(arg, 1) : NULL;
        const char * key = xt_val_as_str(val ? xt_json_resolve(app, val, ctx, scratch) : NULL, "");
        if(table && xt_val_type(table) == XT_VAL_OBJECT) {
            const xt_val_t * hit = xt_val_obj_get(table, key);
            if(hit) {
                const xt_val_t * rv = xt_json_resolve(app, hit, ctx, scratch);
                if(rv) return rv;
            }
        }
        return xt_val_string_len(scratch, key, strlen(key));   /* fallback: raw key */
    }
    if(strcmp(op, "$dir_icon") == 0) {
        /* calllog direction -> glyph (kept generic: table driven) */
        return NULL;
    }
    if(strcmp(op, "$coalesce") == 0) {
        if(xt_val_type(arg) != XT_VAL_ARRAY) return NULL;
        for(size_t i = 0; i < xt_val_len(arg); i++) {
            const xt_val_t * v = xt_json_resolve(app, xt_val_at(arg, i), ctx, scratch);
            if(v && !xt_val_is_null(v)) return v;
        }
        return NULL;
    }
    (void)app;
    return NULL;
}

bool xt_json_eval_string(xt_json_app_t * app, const xt_val_t * node, xt_json_ctx_t * ctx,
                         char * out, size_t cap)
{
    if(out && cap) out[0] = 0;
    if(!out || cap == 0) return false;

    /* Literal string or number binds directly as text. A literal that starts
     * with "@string/" is resolved through the text callback. */
    if(node && xt_val_type(node) == XT_VAL_STRING && !is_binding(node, NULL)) {
        const char * s = xt_val_as_str(node, "");
        if(ctx && ctx->text_cb && strncmp(s, "@string/", 8) == 0) {
            char tmp[XT_VAL_MAX_STRING];
            if(ctx->text_cb(s + 8, tmp, sizeof(tmp))) { snprintf(out, cap, "%s", tmp); return true; }
        }
        snprintf(out, cap, "%s", s);
        return true;
    }
    const xt_val_t * v = xt_json_resolve(app, node, ctx, app ? app->pool : NULL);
    if(!v) return false;
    if(xt_val_type(v) == XT_VAL_STRING) {
        snprintf(out, cap, "%s", xt_val_as_str(v, ""));
        return true;
    }
    if(xt_val_type(v) == XT_VAL_INT) {
        snprintf(out, cap, "%d", xt_val_as_int(v, 0));
        return true;
    }
    if(xt_val_type(v) == XT_VAL_BOOL) {
        snprintf(out, cap, "%s", xt_val_as_bool(v, false) ? "true" : "false");
        return true;
    }
    return false;
}