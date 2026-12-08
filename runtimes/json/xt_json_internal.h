/**
 * @file xt_json_internal.h
 *
 * Internal bits shared by the JSON runtime modules (expression evaluation,
 * page build, runtime callbacks). Not part of the public contract.
 */

#ifndef XT_JSON_INTERNAL_H
#define XT_JSON_INTERNAL_H

#ifdef __cplusplus
extern "C" {
#endif

/*********************
 *      INCLUDES
 *********************/
#include "xt_val.h"
#include "xt_widget_ops.h"
#include "xt_feature.h"
#include "xt_pkg.h"
#include "xt_runtime.h"
#include "xt_json_runtime.h"

/*********************
 *      DEFINES
 *********************/

/** Max widgets per page. */
#define XT_JSON_WIDGET_MAX   256
/** Max state depth. */
#define XT_JSON_STATE_DEPTH  XT_VAL_MAX_DEPTH

/**********************
 *      TYPEDEFS
 **********************/

/** Evaluate-time scope: where a `$something` token looks for its value. */
typedef struct {
    const xt_val_t * root;       /* page json root (state/view bound target) */
    const xt_val_t * state;      /* page state object */
    const xt_val_t * item;       /* list row object, NULL outside a row */
    const xt_val_t * event;      /* current event args object, NULL otherwise */
    xt_val_t * out;              /* target slot for actions such as $text */
    xt_json_text_cb_t text_cb;   /* "@string/<key>" resolver */
    xt_json_symbol_cb_t symbol_cb;
} xt_json_ctx_t;

/**
 * One built widget event handler, compiled (not parsed) at page-build time.
 */
#define XT_JSON_ACT_MAX 16

/** Compiled action kind: what to do at event time without JSON re-parsing. */
typedef enum {
    XT_JSON_ACT_SET,          /* write a page-state path */
    XT_JSON_ACT_REFRESH,      /* re-run a list binding by widget id */
    XT_JSON_ACT_CALL,         /* invoke a pre-resolved feature op */
} xt_json_act_kind_t;

/**
 * One compiled action step, filled from the `on` map during build. At event
 * time the runtime walks these directly: no string keys, no feature lookup,
 * no JSON re-parse.
 */
typedef struct {
    xt_json_act_kind_t kind;
    char path[64];                  /* state path ($set) / list widget id ($refresh) */
    const xt_val_t * value;         /* bound value expression for $set */
    const xt_feature_t * feature;   /* resolved feature for $call */
    char op[32];                    /* feature op name for $call */
    const xt_val_t * args;          /* bound args expression for $call, else NULL */
} xt_json_action_t;

/** Compiled handlers for a widget, indexed by event kind: click/select/change. */
typedef struct {
    bool has;
    xt_json_action_t items[XT_JSON_ACT_MAX];
    size_t count;
} xt_json_handler_t;

/**
 * One built widget: the backend handle plus compiled event handlers.
 */
typedef struct {
    char id[64];
    xt_widget_t * w;             /* backend widget, NULL until created */
    size_t row;                  /* list row this widget belongs to, or SIZE_MAX */
    bool in_row;                 /* built inside a list row */
    const xt_val_t * node;       /* this widget's page node (for $refresh) */
    xt_json_handler_t on[3];     /* index = click/select/change */
    void * owner;                /* owning xt_json_app_t, for the event callback */
} xt_json_widget_t;

/**
 * A running JSON instance: the package, its page tree and the widget backend.
 * Owned by `xt_json_runtime.c`.
 */
typedef struct xt_json_app {
    const xt_pkg_t * pkg;
    const xt_rt_host_t * host;

    void * content;              /* opaque window content from AMS/WMS */
    xt_val_pool_t * pool;
    xt_val_t * page;             /* parsed page json (strict) */
    xt_val_t * state;            /* mutable state object */

    xt_json_widget_t widgets[XT_JSON_WIDGET_MAX];
    size_t widget_count;
    xt_widget_t * root;          /* top container built into content */

    const xt_widget_ops_t * ops; /* widget backend in use */
    bool resumed;
} xt_json_app_t;

/**********************
 * GLOBAL PROTOTYPES
 **********************/

/** Evaluate a value binding (string prop or expression) into `out` text. */
bool xt_json_eval_string(xt_json_app_t * app, const xt_val_t * node, xt_json_ctx_t * ctx,
                         char * out, size_t cap);

/** Resolve a binding value to a concrete `xt_val_t` via context. */
const xt_val_t * xt_json_resolve(xt_json_app_t * app, const xt_val_t * node, xt_json_ctx_t * ctx,
                                 xt_val_pool_t * scratch);

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif /*XT_JSON_INTERNAL_H*/