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

static xt_widget_t * build_node_no_record(xt_json_app_t * app, const xt_val_t * node,
                                         xt_widget_t * parent, xt_json_ctx_t * ctx);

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

/** Event-kind index into `xt_json_widget_t.on[]`. */
static int handler_index(xt_widget_event_kind_t kind)
{
    switch(kind) {
    case XT_EVENT_SELECT: return 1;
    case XT_EVENT_CHANGE: return 2;
    default:              return 0;   /* click */
    }
}

/** Compile one `on.<event>` action object (or array) into a handler. */
static void compile_handler_step(xt_json_app_t * app, xt_json_handler_t * h,
                                 const xt_val_t * act)
{
    if(!h || !act || xt_val_type(act) != XT_VAL_OBJECT) return;
    if(h->count >= XT_JSON_ACT_MAX) return;

    xt_json_action_t * a = &h->items[h->count];

    if(xt_val_obj_get(act, "$set")) {               /* $set */
        a->kind = XT_JSON_ACT_SET;
        const char * path = xt_val_as_str(xt_val_obj_get(act, "path"), NULL);
        snprintf(a->path, sizeof(a->path), "%s", path ? path : "");
        a->value = xt_val_obj_get(act, "value");
        h->count++;
        return;
    }
    if(xt_val_obj_get(act, "$refresh")) {           /* $refresh */
        a->kind = XT_JSON_ACT_REFRESH;
        const char * id = xt_val_as_str(xt_val_obj_get(act, "$refresh"), NULL);
        snprintf(a->path, sizeof(a->path), "%s", id ? id : "");
        h->count++;
        return;
    }
    /* $call : "name.op" -> resolve feature at build time. */
    const xt_val_t * call = xt_val_obj_get(act, "$call");
    if(call) {
        const char * spec = xt_val_as_str(call, NULL);
        if(spec) {
            const char * dot = strrchr(spec, '.');
            if(dot && dot != spec) {
                char name[64];
                size_t nl = (size_t)(dot - spec);
                if(nl < sizeof(name)) {
                    memcpy(name, spec, nl);
                    name[nl] = 0;
                    const xt_feature_t * f = xt_feature_find(name, 1);
                    a->kind = XT_JSON_ACT_CALL;
                    a->feature = f;                       /* may be NULL (unknown) */
                    snprintf(a->op, sizeof(a->op), "%s", dot + 1);
                    a->args = xt_val_obj_get(act, "args");  /* optional $call args */
                    h->count++;
                }
            }
        }
        return;
    }
    (void)app;
}

/** Compile a widget node's `on` map (click/select/change) into `entry->on[]`. */
static void compile_handler(xt_json_app_t * app, xt_json_widget_t * entry, const xt_val_t * on)
{
    if(!on || xt_val_type(on) != XT_VAL_OBJECT) return;
    const char * const keys[] = { "click", "select", "change" };
    for(int k = 0; k < 3; k++) {
        const xt_val_t * spec = xt_val_obj_get(on, keys[k]);
        if(!spec) continue;
        xt_json_handler_t * h = &entry->on[k];
        h->has = true;
        if(xt_val_type(spec) == XT_VAL_ARRAY) {
            for(size_t i = 0; i < xt_val_len(spec); i++) {
                compile_handler_step(app, h, xt_val_at(spec, i));
            }
        } else {
            compile_handler_step(app, h, spec);
        }
    }
}

/**
 * Pick the row template for a source item. A list may declare a single `row`
 * template (the existing form) or a `rows` map keyed by each item's
 * `item_type` so different kinds of rows render with different templates
 * (e.g. a section header vs. a contact row). The `rows[item_type]` entry wins;
 * otherwise the plain `row` template applies.
 */
static const xt_val_t * row_template_for(const xt_val_t * node, const xt_val_t * item)
{
    const xt_val_t * rows = node ? xt_val_obj_get(node, "rows") : NULL;
    if(rows && xt_val_type(rows) == XT_VAL_OBJECT && item
       && xt_val_type(item) == XT_VAL_OBJECT) {
        const char * type = xt_val_as_str(xt_val_obj_get(item, "item_type"), NULL);
        if(type && type[0]) {
            const xt_val_t * tpl = xt_val_obj_get(rows, type);
            if(tpl) return tpl;
        }
    }
    return node ? xt_val_obj_get(node, "row") : NULL;
}

/** Build every row of a resolved list source under `list`. */
static void build_list_rows(xt_json_app_t * app, const xt_val_t * node, xt_widget_t * list,
                            const xt_val_t * src, int count, const xt_json_ctx_t * base)
{
    if(!src || count <= 0 || !app->ops->list_row) return;
    for(int i = 0; i < count; i++) {
        const xt_val_t * item = xt_val_at(src, (size_t)i);
        const xt_val_t * tpl = row_template_for(node, item);
        if(!tpl) continue;
        xt_widget_t * row = app->ops->list_row(list, i);
        xt_json_ctx_t rctx = *base;
        rctx.item = item;
        rctx.symbol_cb = s_symbol_cb;
        build_node_no_record(app, tpl, row, &rctx);
    }
}

/** Re-run a list binding: rebuild rows from a fresh source. */
static void refresh_list(xt_json_app_t * app, const char * id)
{
    if(!id) return;
    for(size_t i = 0; i < app->widget_count; i++) {
        xt_json_widget_t * entry = &app->widgets[i];
        if(!entry || strcmp(entry->id, id) != 0) continue;
        xt_widget_t * w = entry->w;
        const xt_val_t * node = entry->node;
        if(!node || !app->ops || !app->ops->list_set_count) continue;

        xt_json_ctx_t ctx;
        memset(&ctx, 0, sizeof(ctx));
        ctx.state = app->state;
        ctx.text_cb = s_text_cb;
        const xt_val_t * src = xt_json_resolve(app, xt_val_obj_get(node, "source"), &ctx, app->pool);
        int count = src && xt_val_type(src) == XT_VAL_ARRAY ? (int)xt_val_len(src) : 0;
        app->ops->list_set_count(w, count);
        build_list_rows(app, node, w, src, count, &ctx);
        break;
    }
}

/** Execute one compiled action at event time. */
static void dispatch_action(xt_json_app_t * app, const xt_json_action_t * a, xt_json_ctx_t * ctx)
{
    switch(a->kind) {
    case XT_JSON_ACT_SET:
        if(!app->state || a->path[0] == 0) break;
        {
            const xt_val_t * resolved = a->value
                ? xt_json_resolve(app, a->value, ctx, app->pool) : NULL;
            xt_val_t * copy = resolved ? xt_val_clone(app->pool, resolved) : NULL;
            if(copy) xt_val_path_set(app->state, a->path, copy, true);
        }
        break;
    case XT_JSON_ACT_REFRESH:
        refresh_list(app, a->path);
        break;
    case XT_JSON_ACT_CALL:
        if(a->feature) {
            /* Arguments for the feature call: when the action declares `args`
             * they win (self-describing, e.g. phone.navigation.push
             * {"package":"..."}); otherwise the event args (e.g. a list
             * select's {"index":..}) are passed through. Restricting to one
             * source keeps the args within the op's declared parameter list. */
            xt_val_t * call_args = app->pool ? xt_val_object(app->pool) : NULL;
            if(call_args) {
                if(a->args) {
                    for(size_t i = 0; i < xt_val_len(a->args); i++) {
                        const char * key = xt_val_key_at(a->args, i);
                        if(!key) continue;
                        const xt_val_t * raw = xt_val_at(a->args, i);
                        const xt_val_t * resolved = xt_json_resolve(app, raw, ctx, app->pool);
                        xt_val_obj_set(call_args, key, resolved ? resolved : xt_val_null(app->pool));
                    }
                } else if(ctx && ctx->event) {
                    for(size_t i = 0; i < xt_val_len(ctx->event); i++) {
                        const char * key = xt_val_key_at(ctx->event, i);
                        const xt_val_t * v = key ? xt_val_at(ctx->event, i) : NULL;
                        if(key && v) xt_val_obj_set(call_args, key, v);
                    }
                }
            }
            xt_val_t * out = NULL;
            xt_feature_call(a->feature, a->op, call_args, app->pool, &out);
        }
        break;
    default:
        break;
    }
}

/** Run a compiled handler's steps in order. */
static void dispatch_handler(xt_json_app_t * app, const xt_json_handler_t * h, xt_json_ctx_t * ctx)
{
    if(!h || !h->has) return;
    for(size_t i = 0; i < h->count; i++) {
        dispatch_action(app, &h->items[i], ctx);
    }
}

/** Widget event callback: dispatch the pre-compiled handler. */
static void on_widget_event(void * user_data, xt_widget_t * w, const xt_widget_event_t * ev)
{
    (void)w;
    xt_json_widget_t * entry = (xt_json_widget_t *)user_data;
    if(!entry || !entry->owner) return;
    xt_json_app_t * app = (xt_json_app_t *)entry->owner;

    int k = handler_index(ev->kind);
    const xt_json_handler_t * h = &entry->on[k];
    if(!h->has) return;

    /* Build a small event-args object: {"index": ev->index}. */
    xt_json_ctx_t ctx;
    memset(&ctx, 0, sizeof(ctx));
    xt_val_t * args = xt_val_object(app->pool);
    xt_val_obj_set(args, "index", xt_val_int(app->pool, ev->index));
    ctx.event = args;
    ctx.state = app->state;
    ctx.text_cb = s_text_cb;

    dispatch_handler(app, h, &ctx);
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
    const xt_val_t * sel = xt_val_obj_get(node, "selected");
    if(sel) {
        const xt_val_t * v = xt_json_resolve(app, sel, ctx, app->pool);
        app->ops->set_prop(w, XT_WPROP_SELECTED, xt_val_bool(app->pool, v ? xt_val_as_bool(v, false) : false));
    }
}

/** Build one page node under `parent`; `record` controls meta bookkeeping. */
static xt_widget_t * build_node_internal(xt_json_app_t * app, const xt_val_t * node,
                                         xt_widget_t * parent, xt_json_ctx_t * ctx, bool record)
{
    if(!node || xt_val_type(node) != XT_VAL_OBJECT || !app->ops || !app->ops->create) return NULL;

    xt_widget_kind_t kind;
    if(!kind_of(xt_val_as_str(xt_val_obj_get(node, "kind"), NULL), &kind)) return NULL;

    xt_widget_t * w = app->ops->create(kind, parent);
    if(!w) return NULL;

    set_common_props(app, w, node, ctx);

    /* Record the widget and, if this node has actions, attach the event
     * callback now (it needs only the entry, not the children). */
    if(record && app->widget_count < XT_JSON_WIDGET_MAX) {
        xt_json_widget_t * entry = &app->widgets[app->widget_count++];
        entry->w = w;
        entry->id[0] = 0;
        {
            const char * nid = xt_val_as_str(xt_val_obj_get(node, "id"), NULL);
            if(nid) snprintf(entry->id, sizeof(entry->id), "%s", nid);
        }
        entry->node = node;
        compile_handler(app, entry, xt_val_obj_get(node, "on"));
        entry->owner = app;
        entry->in_row = (ctx && ctx->item) ? true : false;
        bool has_ev = entry->on[0].has || entry->on[1].has || entry->on[2].has;
        if(has_ev && app->ops->set_event_cb) {
            app->ops->set_event_cb(w, on_widget_event, entry);
        }
    }

    if(kind == XT_WIDGET_LIST) {
        /* source: array binding; row: template built per element. */
        const xt_val_t * src_node = xt_val_obj_get(node, "source");
        const xt_val_t * src = xt_json_resolve(app, src_node, ctx, app->pool);
        int count = src && xt_val_type(src) == XT_VAL_ARRAY ? (int)xt_val_len(src) : 0;
        if(app->ops->list_set_count) app->ops->list_set_count(w, count);
        build_list_rows(app, node, w, src, count, ctx);
        return w;
    }

    /* children */
    const xt_val_t * children = xt_val_obj_get(node, "children");
    if(children && xt_val_type(children) == XT_VAL_ARRAY) {
        for(size_t i = 0; i < xt_val_len(children); i++) {
            build_node_internal(app, xt_val_at(children, i), w, ctx, record);
        }
    }
    return w;
}

/** Build and record a page node (normal page construction). */
static xt_widget_t * build_node(xt_json_app_t * app, const xt_val_t * node, xt_widget_t * parent,
                                xt_json_ctx_t * ctx)
{
    return build_node_internal(app, node, parent, ctx, true);
}

/** Build without recording (list rows, refresh). */
static xt_widget_t * build_node_no_record(xt_json_app_t * app, const xt_val_t * node,
                                         xt_widget_t * parent, xt_json_ctx_t * ctx)
{
    return build_node_internal(app, node, parent, ctx, false);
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