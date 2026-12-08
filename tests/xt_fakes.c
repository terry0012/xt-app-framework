/**
 * @file xt_fakes.c
 *
 * Implementations for the shared framework-test fakes. See xt_fakes.h.
 */

#include "xt_fakes.h"

#include "xt_wm.h"
#include "xt_widget_ops.h"
#include "xt_feature.h"
#include "xt_val.h"
#include "xt_pms.h"
#include "xt_ams.h"
#include "xt_runtime.h"
#include "xt_native_runtime.h"
#include "xt_json_runtime.h"

#include <stdio.h>
#include <string.h>

/**********************
 *      DEFINES
 **********************/
#define FAKE_MAX_WIDGETS 256
#define FAKE_MAX_TEXTS   32
#define FAKE_MAX_EVENTS  8

/**********************
 *  FAKE WMS BACKEND
 **********************/

static bool bw_init(xt_wm_mode_t mode, xt_err_t * err) { (void)mode; (void)err; return true; }
static void bw_deinit(void) {}
static void * bw_create(xt_win_type_t t, const char * pkg, xt_err_t * err) { (void)t; (void)pkg; (void)err; return (void *)0x100; }
static void bw_destroy(void * w) { (void)w; }
static void bw_vis(void * w, xt_win_visibility_t v) { (void)w; (void)v; }
static void bw_raise(void * w) { (void)w; }
static void bw_input(void * w, bool e) { (void)w; (void)e; }
static void bw_rect(void * w, int32_t x, int32_t y, int32_t a, int32_t b) { (void)w; (void)x; (void)y; (void)a; (void)b; }
static void * bw_content(void * w) { (void)w; return (void *)0x200; }

static const xt_wm_backend_t s_wms = {
    .name = "fake-wm", .version = 1, .caps = XT_WM_CAP_LITE,
    .init = bw_init, .deinit = bw_deinit,
    .window_create = bw_create, .window_destroy = bw_destroy,
    .window_set_visibility = bw_vis, .window_raise = bw_raise,
    .window_set_input = bw_input, .window_set_rect = bw_rect,
    .window_content = bw_content,
};

/**********************
 *  FAKE WIDGET BACKEND
 **********************/

typedef struct { int kind; int id; } fake_widget_t;
typedef struct {
    void (*cb)(void *, xt_widget_t *, const xt_widget_event_t *);
    void * ud;
} fake_event_t;

static fake_widget_t g_widgets[FAKE_MAX_WIDGETS];
static int g_widget_n;
static char g_texts[FAKE_MAX_TEXTS][48];
static int g_text_n;
static int g_list_count = -1;
static fake_event_t g_events[FAKE_MAX_EVENTS];
static int g_event_n;
static int g_row_seq;

static xt_widget_t * w_create(xt_widget_kind_t k, xt_widget_t * parent)
{
    (void)parent;
    if(g_widget_n >= FAKE_MAX_WIDGETS) return NULL;
    fake_widget_t * w = &g_widgets[g_widget_n];
    w->kind = (int)k;
    w->id = g_widget_n;
    g_widget_n++;
    return (xt_widget_t *)w;
}
static void w_destroy(xt_widget_t * w) { (void)w; }
static void w_set_prop(xt_widget_t * w, xt_widget_prop_t p, const xt_val_t * v)
{
    (void)w;
    if(p == XT_WPROP_TEXT && v && xt_val_type(v) == XT_VAL_STRING && g_text_n < FAKE_MAX_TEXTS) {
        snprintf(g_texts[g_text_n], sizeof(g_texts[0]), "%s", xt_val_as_str(v, ""));
        g_text_n++;
    }
}
static void w_set_event(xt_widget_t * w,
                        void (*cb)(void *, xt_widget_t *, const xt_widget_event_t *),
                        void * ud)
{
    (void)w;
    if(g_event_n < FAKE_MAX_EVENTS) {
        g_events[g_event_n].cb = cb;
        g_events[g_event_n].ud = ud;
        g_event_n++;
    }
}
static void w_list_count(xt_widget_t * w, int c) { (void)w; g_list_count = c; }
static void w_list_sel(xt_widget_t * w, int i) { (void)w; (void)i; }
static void w_list_scroll(xt_widget_t * w, int i) { (void)w; (void)i; }
static xt_widget_t * w_list_row(xt_widget_t * w, int i)
{
    (void)w; (void)i;
    if(g_widget_n >= FAKE_MAX_WIDGETS) return NULL;
    fake_widget_t * r = &g_widgets[g_widget_n];
    r->kind = 99;
    r->id = g_row_seq++;
    g_widget_n++;
    return (xt_widget_t *)r;
}
static int32_t w_size_token(const char * t) { (void)t; return -1; }

static const xt_widget_ops_t s_widget = {
    .name = "fake-widget", .version = 1,
    .create = w_create, .destroy = w_destroy,
    .set_prop = w_set_prop, .set_event_cb = w_set_event,
    .list_set_count = w_list_count, .list_set_selected = w_list_sel,
    .list_scroll_to = w_list_scroll, .list_row = w_list_row,
    .size_token = w_size_token,
};

/**********************
 *  FAKE CALL-LOG FEATURE
 **********************/

static int g_open_index = -1;
static char g_nav_package[64];
/* Fake native launcher lifecycle capture. */
static int g_native_create_count;
static int g_native_resume_count;
static int g_native_pause_count;
static int g_native_destroy_count;
static char g_native_open_page[64];

static xt_feature_res_t cl_call(void * ctx, const char * op, const xt_val_t * args,
                                xt_val_pool_t * pool, xt_val_t ** out)
{
    (void)ctx;
    if(!strcmp(op, "entries")) {
        xt_val_t * arr = xt_val_array(pool);
        xt_val_t * r0 = xt_val_object(pool);
        xt_val_obj_set(r0, "name", xt_val_string(pool, "Alice"));
        xt_val_obj_set(r0, "number", xt_val_string(pool, "123"));
        xt_val_obj_set(r0, "missed", xt_val_bool(pool, false));
        xt_val_array_push(arr, r0);
        xt_val_t * r1 = xt_val_object(pool);
        xt_val_obj_set(r1, "name", xt_val_string(pool, "Bob"));
        xt_val_obj_set(r1, "number", xt_val_string(pool, "456"));
        xt_val_obj_set(r1, "missed", xt_val_bool(pool, true));
        xt_val_array_push(arr, r1);
        *out = arr;
        return XT_FEATURE_OK;
    }
    if(!strcmp(op, "open")) {
        const xt_val_t * ix = (args && xt_val_type(args) == XT_VAL_OBJECT)
                                  ? xt_val_obj_get(args, "index") : NULL;
        g_open_index = xt_val_as_int(ix, -1);
        *out = xt_val_null(pool);
        return XT_FEATURE_OK;
    }
    return XT_FEATURE_NOT_FOUND;
}

static const char * const s_open_args[] = { "index", NULL };
static const xt_feature_op_t s_cl_ops[] = {
    { "entries", XT_FEATURE_OP_QUERY,  NULL,         NULL, NULL },
    { "open",    XT_FEATURE_OP_INVOKE, s_open_args,  NULL, NULL },
};
static const xt_feature_t s_calllog = {
    .name = "phone.calllog", .version = 1,
    .ops = s_cl_ops, .op_count = sizeof(s_cl_ops) / sizeof(s_cl_ops[0]),
    .call = cl_call,
};

/* --- FAKE NAVIGATION FEATURE ---
 * Records the destination package of `push` so tests can assert that the
 * runtime passed a `$call` argument through to the feature. */

static xt_feature_res_t nav_call(void * ctx, const char * op, const xt_val_t * args,
                                 xt_val_pool_t * pool, xt_val_t ** out)
{
    (void)ctx;
    (void)pool;
    *out = NULL;
    if(strcmp(op, "push") == 0) {
        const char * pkg = (args && xt_val_type(args) == XT_VAL_OBJECT)
                              ? xt_val_as_str(xt_val_obj_get(args, "package"), NULL) : NULL;
        snprintf(g_nav_package, sizeof(g_nav_package), "%s", pkg ? pkg : "");
        return XT_FEATURE_OK;
    }
    return XT_FEATURE_NOT_FOUND;
}

static const char * const s_push_args[] = { "package", NULL };
static const xt_feature_op_t s_nav_ops[] = {
    { "push", XT_FEATURE_OP_INVOKE, s_push_args, NULL, NULL },
};
static const xt_feature_t s_navigation = {
    .name = "phone.navigation", .version = 1,
    .ops = s_nav_ops, .op_count = sizeof(s_nav_ops) / sizeof(s_nav_ops[0]),
    .call = nav_call,
};

/* --- FAKE NATIVE LAUNCHER ---
 * The framework's native runtime drives a registered native application. Tests
 * register "com.xt.launcher" here as one so starting it through AMS exercises
 * the dispatch; the lifecycle counters let tests assert it ran. */

static void * fake_native_create(const char * package, void * content, xt_err_t * err)
{
    (void)package; (void)content; (void)err;
    g_native_create_count++;
    return (void *)0xDEAD;
}
static void fake_native_resume(void * h) { (void)h; g_native_resume_count++; }
static void fake_native_pause(void * h)  { (void)h; g_native_pause_count++; }
static void fake_native_destroy(void * h){ (void)h; g_native_destroy_count++; }
static void fake_native_open(void * h, const char * page, const xt_intent_t * intent)
{
    (void)h; (void)intent;
    snprintf(g_native_open_page, sizeof(g_native_open_page), "%s", page ? page : "");
}

static const xt_native_app_t s_fake_launcher = {
    .package = "com.xt.launcher",
    .create = fake_native_create,
    .resume = fake_native_resume,
    .pause  = fake_native_pause,
    .destroy = fake_native_destroy,
    .open   = fake_native_open,
};

/**********************
 *   PUBLIC FUNCTIONS
 **********************/

void xt_fakes_reset(void)
{
    memset(g_widgets, 0, sizeof(g_widgets));
    g_widget_n = 0;
    memset(g_texts, 0, sizeof(g_texts));
    g_text_n = 0;
    g_list_count = -1;
    memset(g_events, 0, sizeof(g_events));
    g_event_n = 0;
    g_row_seq = 0;
    g_open_index = -1;
    memset(g_nav_package, 0, sizeof(g_nav_package));
    g_native_create_count = 0;
    g_native_resume_count = 0;
    g_native_pause_count = 0;
    g_native_destroy_count = 0;
    memset(g_native_open_page, 0, sizeof(g_native_open_page));
}

bool xt_fakes_register_wms(void)    { return xt_wm_register_backend(&s_wms); }
bool xt_fakes_register_widget(void) { return xt_widget_register(&s_widget); }
bool xt_fakes_register_calllog_feature(void) { return xt_feature_register(&s_calllog); }
bool xt_fakes_register_navigation_feature(void) { return xt_feature_register(&s_navigation); }

int xt_fakes_widget_count(void) { return g_widget_n; }
int xt_fakes_text_count(void)   { return g_text_n; }
const char * xt_fakes_text_at(int index)
{
    return (index >= 0 && index < g_text_n) ? g_texts[index] : NULL;
}
int xt_fakes_list_count(void) { return g_list_count; }
int xt_fakes_open_index(void) { return g_open_index; }
const char * xt_fakes_nav_package(void) { return g_nav_package; }
int xt_fakes_native_create_count(void)  { return g_native_create_count; }
int xt_fakes_native_resume_count(void)  { return g_native_resume_count; }
int xt_fakes_native_pause_count(void)   { return g_native_pause_count; }
int xt_fakes_native_destroy_count(void) { return g_native_destroy_count; }
const char * xt_fakes_native_open_page(void) { return g_native_open_page; }

void xt_fakes_fire_select(int row_index)
{
    if(g_event_n <= 0) return;
    xt_widget_event_t ev;
    memset(&ev, 0, sizeof(ev));
    ev.kind = XT_EVENT_SELECT;
    ev.index = row_index;
    g_events[0].cb(g_events[0].ud, NULL, &ev);
}

/** Deliver a CLICK event to the first widget that registered a callback. */
void xt_fakes_fire_click(void)
{
    if(g_event_n <= 0) return;
    xt_widget_event_t ev;
    memset(&ev, 0, sizeof(ev));
    ev.kind = XT_EVENT_CLICK;
    ev.index = -1;
    g_events[0].cb(g_events[0].ud, NULL, &ev);
}

/**********************
 *   FULL BRING-UP
 **********************/

static bool s_text_cb(const char * key, char * out, size_t cap)
{
    if(strcmp(key, "calllog_title") == 0) { snprintf(out, cap, "Calls"); return true; }
    return false;
}

bool xt_fakes_bringup(const char * app_root)
{
    xt_ams_deinit();
    xt_pms_deinit();
    xt_wm_deinit();
    xt_widget_reset();
    xt_feature_reset();
    xt_runtime_reset();
    xt_fakes_reset();

    if(!xt_wm_register_backend(&s_wms))  return false;
    if(!xt_wm_init(NULL))                return false;
    if(!xt_widget_register(&s_widget))   return false;
    xt_native_reset();
    if(!xt_native_runtime_register())    return false;
    if(!xt_native_register_app(&s_fake_launcher)) return false;
    if(!xt_json_runtime_register())      return false;
    xt_json_runtime_set_text_cb(s_text_cb);
    if(!xt_feature_register(&s_calllog)) return false;
    if(!xt_feature_register(&s_navigation)) return false;

    if(!xt_pms_init(app_root))           return false;
    if(!xt_pms_register_native("com.xt.launcher", "Launcher", "NATIVE", true)) return false;
    xt_pms_scan();

    return xt_ams_init();
}

void xt_fakes_teardown(void)
{
    xt_ams_deinit();
    xt_pms_deinit();
    xt_wm_deinit();
}