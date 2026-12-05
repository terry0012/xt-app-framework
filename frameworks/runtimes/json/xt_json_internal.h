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
/** Max softkeys. */
#define XT_JSON_SOFTKEY_MAX  8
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
 * One built widget: the backend handle plus the JSON node it was built from
 * (for property re-binding) and a stable id.
 */
typedef struct {
    char id[64];
    xt_widget_t * w;             /* backend widget, NULL until created */
    size_t row;                  /* list row this widget belongs to, or SIZE_MAX */
    bool in_row;                 /* built inside a list row */
    const xt_val_t * on;         /* this node's "on" actions object, or NULL */
    void * owner;                /* owning xt_json_app_t, for the event callback */
} xt_json_widget_t;

/** Softkey declaration from the page. */
typedef struct {
    char label[64];
    char action[8];
    bool visible;
} xt_json_softkey_t;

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

    xt_json_softkey_t softkeys[XT_JSON_SOFTKEY_MAX];
    size_t softkey_count;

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