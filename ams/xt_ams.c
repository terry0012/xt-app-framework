/**
 * @file xt_ams.c
 *
 * Activity manager: instances, lifecycle and the foreground stack. AMS is the
 * single authority for "which package is in front"; at each lifecycle step it
 * publishes a window event to WMS and drives the package's runtime.
 */

#include "xt_ams.h"
#include "xt_pms.h"
#include "xt_wm.h"

#include <stdio.h>
#include <string.h>

/**********************
 *      TYPEDEFS
 **********************/

struct xt_app_instance {
    const xt_pkg_t *   pkg;
    const xt_runtime_t * rt;
    const xt_rt_host_t * host;
    xt_rt_app_t *      rt_app;
    xt_app_state_t     state;
    xt_wm_token_t *    token;
    xt_wm_window_t *   window;
};

/**********************
 *  STATIC VARIABLES
 **********************/
static struct xt_app_instance s_stack[XT_AMS_STACK_MAX];
static size_t s_depth;
static bool s_ready;

/**********************
 *  LOCAL FUNCTIONS
 **********************/

static struct xt_app_instance * find_instance(const char * package)
{
    for(size_t i = 0; i < s_depth; i++) {
        if(strcmp(xt_pkg_name(s_stack[i].pkg), package) == 0) return &s_stack[i];
    }
    return NULL;
}

static void set_state(struct xt_app_instance * app, xt_app_state_t st)
{
    app->state = st;
}

/** Pause an instance: it stopped being the foreground. */
static void pause_instance(struct xt_app_instance * app)
{
    if(app->state == XT_APP_RESUMED) set_state(app, XT_APP_PAUSED);
    if(app->rt->pause) app->rt->pause(app->rt_app);
    if(app->window) xt_wm_set_token_visibility(app->token, XT_WIN_HOLD);
}

/** Resume an instance: it becomes the foreground. */
static void resume_instance(struct xt_app_instance * app)
{
    if(app->state == XT_APP_PAUSED || app->state == XT_APP_STARTED) {
        set_state(app, XT_APP_RESUMED);
        if(app->rt->resume) app->rt->resume(app->rt_app);
    }
}

/** Destroy an instance, release its window and token. */
static void destroy_instance(struct xt_app_instance * app)
{
    if(app->rt && app->rt_app) {
        if(app->rt->stop) app->rt->stop(app->rt_app);
        if(app->rt->destroy) app->rt->destroy(app->rt_app);
    }
    if(app->window) {
        xt_wm_set_token_visibility(app->token, XT_WIN_GONE);
        xt_wm_remove_window(app->window);
    }
    if(app->token) xt_wm_remove_token(app->token);
    set_state(app, XT_APP_DESTROYED);
}

/** Move `app` to the top of the stack, pausing the previous top. */
static void bring_to_front(struct xt_app_instance * app)
{
    struct xt_app_instance * top = s_depth ? &s_stack[s_depth - 1] : NULL;
    if(top != app) {
        if(top) pause_instance(top);
        for(size_t i = 0; i < s_depth; i++) {
            if(&s_stack[i] == app) {
                struct xt_app_instance tmp = s_stack[i];
                for(size_t j = i; j + 1 < s_depth; j++) s_stack[j] = s_stack[j + 1];
                s_stack[s_depth - 1] = tmp;
                break;
            }
        }
        if(app->window) xt_wm_set_token_visibility(app->token, XT_WIN_VISIBLE);
        resume_instance(app);
    }
}

/** Start a fresh instance for `pkg` and push it to the top. */
static xt_ams_res_t launch_new(const xt_pkg_t * pkg, const xt_intent_t * intent, xt_err_t * err)
{
    const xt_runtime_t * rt = xt_runtime_find(xt_pkg_app_type(pkg));
    if(!rt) return XT_AMS_NO_RUNTIME;
    if(s_depth >= XT_AMS_STACK_MAX) return XT_AMS_FULL;

    /* Window + content come from WMS; the runtime builds widgets into content. */
    xt_wm_token_t * token = xt_wm_add_token(xt_pkg_name(pkg));
    xt_wm_window_t * window = token ? xt_wm_add_window(token, XT_WIN_APPLICATION, err) : NULL;
    if(!window) return XT_AMS_FAILED;

    struct xt_app_instance * app = &s_stack[s_depth];
    app->pkg = pkg;
    app->rt = rt;
    app->state = XT_APP_CREATED;
    app->token = token;
    app->window = window;
    app->host = NULL;

    void * content = xt_wm_window_content(window);
    app->rt_app = rt->create(pkg, intent, content, app->host, err);
    if(!app->rt_app) {
        xt_wm_remove_window(window);
        xt_wm_remove_token(token);
        return XT_AMS_FAILED;
    }

    /* Pause the old foreground before presenting the new one, so a window is
     * visible at every instant of the switch. */
    if(s_depth > 0) pause_instance(&s_stack[s_depth - 1]);
    s_depth++;

    set_state(app, XT_APP_RESUMED);
    if(rt->start) rt->start(app->rt_app);
    if(rt->resume) rt->resume(app->rt_app);
    xt_wm_set_token_visibility(token, XT_WIN_VISIBLE);
    return XT_AMS_OK;
}

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

bool xt_ams_init(void)
{
    s_depth = 0;
    for(size_t i = 0; i < XT_AMS_STACK_MAX; i++) memset(&s_stack[i], 0, sizeof(s_stack[i]));
    s_ready = true;
    return true;
}

void xt_ams_deinit(void)
{
    for(size_t i = s_depth; i > 0; i--) destroy_instance(&s_stack[i - 1]);
    s_depth = 0;
    s_ready = false;
}

xt_ams_res_t xt_ams_start(const xt_intent_t * intent, xt_err_t * err)
{
    if(err) xt_err_clear(err);
    if(!intent || intent->package[0] == 0) return XT_AMS_NOT_FOUND;
    const xt_pkg_t * pkg = xt_pms_find(intent->package);
    if(!pkg) return XT_AMS_NOT_FOUND;
    if(!xt_pkg_enabled(pkg) || !xt_pkg_launchable(pkg)) return XT_AMS_DISABLED;

    struct xt_app_instance * existing = find_instance(intent->package);
    if(existing) {
        if(existing == &s_stack[s_depth - 1]) return XT_AMS_ALREADY_TOP;
        bring_to_front(existing);
        /* bring_to_front shuffles the stack slots in place, which can move
         * `existing`; the moved instance is now the top. Deliver the intent to
         * the top instance (e.g. cross-app navigate to an already-running app). */
        {
            struct xt_app_instance * cur = xt_ams_top();
            if(cur && cur->rt->new_intent) cur->rt->new_intent(cur->rt_app, intent);
        }
        return XT_AMS_BROUGHT_FRONT;
    }
    return launch_new(pkg, intent, err);
}

xt_ams_res_t xt_ams_start_package(const char * package, xt_err_t * err)
{
    xt_intent_t intent;
    memset(&intent, 0, sizeof(intent));
    if(package) snprintf(intent.package, sizeof(intent.package), "%s", package);
    return xt_ams_start(&intent, err);
}

xt_ams_res_t xt_ams_navigate(const char * package, const char * page)
{
    xt_intent_t intent;
    memset(&intent, 0, sizeof(intent));
    if(package) snprintf(intent.package, sizeof(intent.package), "%s", package);
    if(page)    snprintf(intent.action, sizeof(intent.action), "%s", page);
    return xt_ams_start(&intent, NULL);
}

bool xt_ams_finish(void)
{
    if(s_depth == 0) return false;
    struct xt_app_instance * top = &s_stack[s_depth - 1];
    if(xt_pkg_is_home(top->pkg)) return false;    /* HOME is never finished */
    destroy_instance(top);
    s_depth--;
    if(s_depth > 0) {
        struct xt_app_instance * below = &s_stack[s_depth - 1];
        if(below->window) xt_wm_set_token_visibility(below->token, XT_WIN_VISIBLE);
        resume_instance(below);
    }
    return true;
}

void xt_ams_back(void)
{
    if(s_depth == 0) return;
    struct xt_app_instance * top = &s_stack[s_depth - 1];
    bool handled = top->rt->back_pressed ? top->rt->back_pressed(top->rt_app) : false;
    if(!handled) xt_ams_finish();
}

void xt_ams_back_to_home(void)
{
    while(s_depth > 1) xt_ams_finish();
}

bool xt_ams_stop_package(const char * package)
{
    for(size_t i = 0; i < s_depth; i++) {
        if(strcmp(xt_pkg_name(s_stack[i].pkg), package) == 0) {
            if(xt_pkg_is_home(s_stack[i].pkg)) return false;
            bool was_top = (i == s_depth - 1);
            destroy_instance(&s_stack[i]);
            for(size_t j = i; j + 1 < s_depth; j++) s_stack[j] = s_stack[j + 1];
            s_depth--;
            if(was_top && s_depth > 0) {
                struct xt_app_instance * below = &s_stack[s_depth - 1];
                if(below->window) xt_wm_set_token_visibility(below->token, XT_WIN_VISIBLE);
                resume_instance(below);
            }
            return true;
        }
    }
    return false;
}

xt_app_instance_t * xt_ams_top(void)
{
    return s_depth ? &s_stack[s_depth - 1] : NULL;
}

size_t xt_ams_depth(void)
{
    return s_depth;
}

const char * xt_ams_package(const xt_app_instance_t * app)
{
    return app && app->pkg ? xt_pkg_name(app->pkg) : NULL;
}

xt_app_state_t xt_ams_state(const xt_app_instance_t * app)
{
    return app ? app->state : XT_APP_DESTROYED;
}

void xt_ams_pump(uint32_t now_ms)
{
    if(s_depth == 0) return;
    struct xt_app_instance * top = &s_stack[s_depth - 1];
    if(top->rt->pump) top->rt->pump(top->rt_app, now_ms);
}

void xt_ams_dump(void)
{
    /* Logging is left to the platform layer; kept as a stable API. */
}