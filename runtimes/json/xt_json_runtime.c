/**
 * @file xt_json_runtime.c
 *
 * JSON runtime: loads a package's entry page, builds a widget tree through the
 * registered widget backend, binds properties from page state and list rows,
 * and dispatches events to feature calls. No UI toolkit is touched directly.
 */

#include "xt_json_runtime.h"
#include "xt_json_internal.h"
#include "xt_json_strict.h"
#include "xt_feature.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/**********************
 *  STATIC VARIABLES
 **********************/
static xt_json_text_cb_t   s_text_cb;
static xt_json_symbol_cb_t s_symbol_cb;

/**********************
 *  LOCAL FUNCTIONS
 **********************/

/** Map a page "kind" string to a widget kind. */
static bool kind_of(const char * s, xt_widget_kind_t * out)
{
    if(!s) return false;
    if(!strcmp(s, "container")) *out = XT_WIDGET_CONTAINER;
    else if(!strcmp(s, "row")) *out = XT_WIDGET_ROW;
    else if(!strcmp(s, "column")) *out = XT_WIDGET_COLUMN;
    else if(!strcmp(s, "label")) *out = XT_WIDGET_LABEL;
    else if(!strcmp(s, "button")) *out = XT_WIDGET_BUTTON;
    else if(!strcmp(s, "input")) *out = XT_WIDGET_INPUT;
    else if(!strcmp(s, "list")) *out = XT_WIDGET_LIST;
    else return false;
    return true;
}

/** Run an action binding: {"$call": "feat.op"} with the event as args. */
static void run_action(xt_json_app_t * app, const xt_val_t * action, xt_json_ctx_t * ctx)
{
    if(!action || xt_val_type(action) != XT_VAL_OBJECT) return;
    const xt_val_t * call = xt_val_obj_get(action, "$call");
    if(!call) return;
    const char * spec = xt_val_as_str(call, NULL);
    if(!spec) return;
    const char * dot = strrchr(spec, '.');
    if(!dot || dot == spec) return;
    char name[64];
    size_t nl = (size_t)(dot - spec);
    if(nl >= sizeof(name)) return;
    memcpy(name, spec, nl);
    name[nl] = 0;
    const xt_feature_t * f = xt_feature_find(name, 1);
    if(!f) return;
    /* Pass the current event args (index/item) as the feature arguments. */
    const xt_val_t * args = ctx ? ctx->event : NULL;
    xt_val_t * out = NULL;
    if(xt_feature_call(f, dot + 1, args, app->pool, &out) != XT_FEATURE_OK) return;
}

/** Widget event callback: dispatch to the node's "on" action. */
static void on_widget_event(void * user_data, xt_widget_t * w, const xt_widget_event_t * ev)
{
    (void)w;
    xt_json_widget_t * entry = (xt_json_widget_t *)user_data;
    if(!entry || !entry->owner) return;
    xt_json_app_t * app = (xt_json_app_t *)entry->owner;

    const char * key = ev->kind == XT_EVENT_SELECT ? "select"
                     : ev->kind == XT_EVENT_CHANGE ? "change" : "click";
    const xt_val_t * action = entry->on ? xt_val_obj_get(entry->on, key) : NULL;

    /* Build a small event-args object: {"index": ev->index}. */
    xt_json_ctx_t ctx;
    memset(&ctx, 0, sizeof(ctx));
    xt_val_t * args = xt_val_object(app->pool);
    xt_val_obj_set(args, "index", xt_val_int(app->pool, ev->index));
    ctx.event = args;
    ctx.state = app->state;
    ctx.text_cb = s_text_cb;
    run_action(app, action, &ctx);
}

/** Set the common props of a widget from its page node. */
static void set_common_props(xt_json_app_t * app, xt_widget_t * w, const xt_val_t * node, xt_json_ctx_t * ctx)
{
    if(!app->ops || !app->ops->set_prop) return;
    const xt_val_t * t = xt_val_obj_get(node, "text");
    if(t) {
        char buf[XT_VAL_MAX_STRING];
        if(xt_json_eval_string(app, t, ctx, buf, sizeof(buf))) {
            app->ops->set_prop(w, XT_WPROP_TEXT, xt_val_string(app->pool, buf));
        }
    }
    const xt_val_t * vis = xt_val_obj_get(node, "visible");
    if(vis) {
        const xt_val_t * v = xt_json_resolve(app, vis, ctx, app->pool);
        app->ops->set_prop(w, XT_WPROP_VISIBLE, xt_val_bool(app->pool, v ? xt_val_as_bool(v, true) : true));
    }
    const xt_val_t * alert = xt_val_obj_get(node, "alert");
    if(alert) {
        const xt_val_t * v = xt_json_resolve(app, alert, ctx, app->pool);
        app->ops->set_prop(w, XT_WPROP_ALERT, xt_val_bool(app->pool, v ? xt_val_as_bool(v, false) : false));
    }
}

/** Build one page node (and its children) under `parent`. */
static xt_widget_t * build_node(xt_json_app_t * app, const xt_val_t * node, xt_widget_t * parent,
                                xt_json_ctx_t * ctx)
{
    if(!node || xt_val_type(node) != XT_VAL_OBJECT || !app->ops || !app->ops->create) return NULL;

    xt_widget_kind_t kind;
    if(!kind_of(xt_val_as_str(xt_val_obj_get(node, "kind"), NULL), &kind)) return NULL;

    xt_widget_t * w = app->ops->create(kind, parent);
    if(!w) return NULL;

    set_common_props(app, w, node, ctx);

    /* Record the widget and, if this node has actions, attach the event
     * callback now (it needs only the entry, not the children). */
    if(app->widget_count < XT_JSON_WIDGET_MAX) {
        xt_json_widget_t * entry = &app->widgets[app->widget_count++];
        entry->w = w;
        entry->on = xt_val_obj_get(node, "on");
        entry->owner = app;
        entry->in_row = (ctx && ctx->item) ? true : false;
        if(entry->on && app->ops->set_event_cb) {
            app->ops->set_event_cb(w, on_widget_event, entry);
        }
    }

    if(kind == XT_WIDGET_LIST) {
        /* source: array binding; row: template built per element. */
        const xt_val_t * src_node = xt_val_obj_get(node, "source");
        const xt_val_t * src = xt_json_resolve(app, src_node, ctx, app->pool);
        int count = src && xt_val_type(src) == XT_VAL_ARRAY ? (int)xt_val_len(src) : 0;
        if(app->ops->list_set_count) app->ops->list_set_count(w, count);

        const xt_val_t * row_tpl = xt_val_obj_get(node, "row");
        if(row_tpl && app->ops->list_row) {
            for(int i = 0; i < count; i++) {
                xt_widget_t * row = app->ops->list_row(w, i);
                xt_json_ctx_t rctx = *ctx;
                rctx.item = xt_val_at(src, (size_t)i);
                build_node(app, row_tpl, row, &rctx);
            }
        }
        return w;
    }

    /* children */
    const xt_val_t * children = xt_val_obj_get(node, "children");
    if(children && xt_val_type(children) == XT_VAL_ARRAY) {
        for(size_t i = 0; i < xt_val_len(children); i++) {
            build_node(app, xt_val_at(children, i), w, ctx);
        }
    }
    return w;
}

/** Copy page "state" initial values into a fresh state object. */
static xt_val_t * build_state(xt_json_app_t * app)
{
    xt_val_t * state = xt_val_object(app->pool);
    const xt_val_t * defs = xt_val_obj_get(app->page, "state");
    if(!defs || xt_val_type(defs) != XT_VAL_OBJECT) return state;
    for(size_t i = 0; i < xt_val_len(defs); i++) {
        const char * name = xt_val_key_at(defs, i);
        const xt_val_t * spec = xt_val_at(defs, i);
        const xt_val_t * initial = spec ? xt_val_obj_get(spec, "initial") : NULL;
        if(name && initial) {
            xt_val_t * copy = xt_val_clone(app->pool, initial);
            if(copy) xt_val_obj_set(state, name, copy);
        }
    }
    return state;
}

/** Read the entry page file into `buf`; returns bytes or 0. */
static size_t read_entry_page(const xt_pkg_t * pkg, char * buf, size_t cap)
{
    const char * entry = xt_pkg_entry(pkg);      /* e.g. "pages/main" */
    if(!entry || entry[0] == 0) return 0;
    char rel[XT_PKG_PATH_MAX];
    /* page file = "<entry>/index.json" */
    if((size_t)snprintf(rel, sizeof(rel), "%s/index.json", entry) >= sizeof(rel)) return 0;
    size_t n = 0;
    if(xt_pkg_read(pkg, rel, buf, cap, &n) != XT_PKG_OK) return 0;
    return n;
}

/**********************
 *   RUNTIME CALLBACKS
 **********************/

static bool json_validate(const xt_pkg_t * pkg, xt_err_t * err)
{
    if(!pkg || !xt_pkg_entry(pkg)[0]) {
        return xt_err_set(err, "E_JSON", "router.entry", "missing entry");
    }
    char buf[4096];
    size_t n = read_entry_page(pkg, buf, sizeof(buf));
    if(n == 0) return xt_err_set(err, "E_JSON", "pages", "entry page missing or too large");

    xt_val_pool_t * pool = xt_val_pool_create(XT_VAL_MAX_BYTES);
    if(!pool) return xt_err_set(err, "E_MEM", NULL, "no pool");
    xt_val_t * page = NULL;
    bool ok = xt_json_strict_parse(buf, n, XT_JSON_PAGE_MAX, pool, &page, err);
    if(ok && (!page || xt_val_type(page) != XT_VAL_OBJECT || !xt_val_obj_get(page, "view"))) {
        ok = xt_err_set(err, "E_JSON", "view", "page has no view");
    }
    xt_val_pool_destroy(pool);
    return ok;
}

static xt_rt_app_t * json_create(const xt_pkg_t * pkg, const xt_intent_t * intent, void * content,
                                 const xt_rt_host_t * host, xt_err_t * err)
{
    (void)intent;
    if(!pkg) return NULL;

    char buf[4096];
    size_t n = read_entry_page(pkg, buf, sizeof(buf));
    if(n == 0) { xt_err_set(err, "E_JSON", "pages", "entry page missing"); return NULL; }

    xt_json_app_t * app = (xt_json_app_t *)calloc(1, sizeof(*app));
    if(!app) return NULL;
    app->pkg = pkg;
    app->host = host;
    app->content = content;
    app->ops = xt_widget_ops();
    app->pool = xt_val_pool_create(XT_VAL_MAX_BYTES);
    if(!app->pool) { free(app); return NULL; }

    if(!xt_json_strict_parse(buf, n, XT_JSON_PAGE_MAX, app->pool, &app->page, err)) {
        xt_val_pool_destroy(app->pool);
        free(app);
        return NULL;
    }
    app->state = build_state(app);

    xt_json_ctx_t ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.root = app->page;
    ctx.state = app->state;
    ctx.text_cb = s_text_cb;
    ctx.symbol_cb = s_symbol_cb;

    const xt_val_t * view = xt_val_obj_get(app->page, "view");
    /* Build into the window content so WMS visibility applies to the page.
     * A backend may treat a NULL parent as "its own root". */
    app->root = build_node(app, view, (xt_widget_t *)app->content, &ctx);
    return (xt_rt_app_t *)app;
}

static void json_start(xt_rt_app_t * a) { (void)a; }
static void json_resume(xt_rt_app_t * a) { xt_json_app_t * app = (xt_json_app_t *)a; if(app) app->resumed = true; }

static void json_teardown(xt_rt_app_t * a)
{
    xt_json_app_t * app = (xt_json_app_t *)a;
    if(!app) return;
    /* Backend widgets are owned by WMS content; WMS removes them with the
     * window. Just release the value pool here. */
    if(app->pool) xt_val_pool_destroy(app->pool);
}

static void json_pause(xt_rt_app_t * a) { xt_json_app_t * app = (xt_json_app_t *)a; if(app) app->resumed = false; }
static void json_stop(xt_rt_app_t * a) { (void)a; }

static void json_destroy(xt_rt_app_t * a)
{
    xt_json_app_t * app = (xt_json_app_t *)a;
    if(!app) return;
    json_teardown(a);
    free(app);
}

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

bool xt_json_runtime_register(void)
{
    static const xt_runtime_t s_rt = {
        .app_type = "JSON",
        .version = 1,
        .validate = json_validate,
        .create = json_create,
        .start = json_start,
        .resume = json_resume,
        .pause = json_pause,
        .stop = json_stop,
        .destroy = json_destroy,
    };
    return xt_runtime_register(&s_rt);
}

void xt_json_runtime_set_text_cb(xt_json_text_cb_t cb)
{
    s_text_cb = cb;
}

void xt_json_runtime_set_symbol_cb(xt_json_symbol_cb_t cb)
{
    s_symbol_cb = cb;
}