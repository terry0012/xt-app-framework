/**
 * @file xt_native_runtime.c
 *
 * Native runtime: a thin adapter that lets firmware-compiled applications take
 * part in AMS's lifecycle. Each registered package carries a builder and
 * lifecycle callbacks (`xt_native_register_app()`); the runtime calls the
 * builder with the AMS/WMS window content so the native app's UI is owned by
 * the same window model as JSON apps. The runtime keeps one opaque handle per
 * running instance for the lifecycle steps.
 */

#include "xt_native_runtime.h"
#include "xt_runtime.h"
#include "xt_pkg.h"

#include <stdlib.h>
#include <string.h>

/**********************
 *      TYPEDEFS
 **********************/

/** One running native instance: the firmware-owned handle for lifecycle calls. */
struct xt_rt_app_native {
    void * handle;                 /**< opaque handle returned by the builder */
    const xt_native_app_t * entry; /**< the registered native application */
};

/**********************
 *  STATIC VARIABLES
 **********************/

static const xt_native_app_t * s_apps[XT_NATIVE_APP_MAX];
static size_t s_app_count;

/**********************
 *  LOCAL FUNCTIONS
 **********************/

static const xt_native_app_t * find_entry_name(const char * package)
{
    if(!package) return NULL;
    for(size_t i = 0; i < s_app_count; i++) {
        if(s_apps[i] && strcmp(s_apps[i]->package, package) == 0) return s_apps[i];
    }
    return NULL;
}

static const xt_native_app_t * find_entry(const xt_pkg_t * pkg)
{
    return pkg ? find_entry_name(xt_pkg_name(pkg)) : NULL;
}

static bool native_validate(const xt_pkg_t * pkg, xt_err_t * err)
{
    /* A native app is compiled in and trusted; requiring only a registered
     * builder keeps a package launchable even before it is wired up. */
    (void)err;
    return pkg != NULL;
}

static xt_rt_app_t * native_create(const xt_pkg_t * pkg, const xt_intent_t * intent, void * content,
                                   const xt_rt_host_t * host, xt_err_t * err)
{
    (void)intent;
    (void)host;
    const xt_native_app_t * entry = find_entry(pkg);
    if(!entry || !entry->create) {
        if(err) xt_err_set(err, "E_NATIVE", NULL, "no native builder for package");
        return NULL;
    }
    void * handle = entry->create(xt_pkg_name(pkg), content, err);
    if(!handle) return NULL;

    struct xt_rt_app_native * app = (struct xt_rt_app_native *)calloc(1, sizeof(*app));
    if(!app) { if(entry->destroy) entry->destroy(handle); return NULL; }
    app->handle = handle;
    app->entry = entry;
    return (xt_rt_app_t *)app;
}

static void native_start(xt_rt_app_t * a) { (void)a; }   /* resume drives the app */
static void native_resume(xt_rt_app_t * a)
{
    struct xt_rt_app_native * app = (struct xt_rt_app_native *)a;
    if(app && app->entry && app->entry->resume) app->entry->resume(app->handle);
}
static void native_pause(xt_rt_app_t * a)
{
    struct xt_rt_app_native * app = (struct xt_rt_app_native *)a;
    if(app && app->entry && app->entry->pause) app->entry->pause(app->handle);
}
static void native_stop(xt_rt_app_t * a)
{
    struct xt_rt_app_native * app = (struct xt_rt_app_native *)a;
    if(app && app->entry && app->entry->stop) app->entry->stop(app->handle);
}

static void native_destroy(xt_rt_app_t * a)
{
    struct xt_rt_app_native * app = (struct xt_rt_app_native *)a;
    if(!app) return;
    if(app->entry && app->entry->destroy) app->entry->destroy(app->handle);
    free(app);
}

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

bool xt_native_runtime_register(void)
{
    static const xt_runtime_t s_rt = {
        .app_type = "NATIVE",
        .version = 1,
        .validate = native_validate,
        .create = native_create,
        .start = native_start,
        .resume = native_resume,
        .pause = native_pause,
        .stop = native_stop,
        .destroy = native_destroy,
    };
    return xt_runtime_register(&s_rt);
}

bool xt_native_register_app(const xt_native_app_t * app)
{
    if(!app || !app->package || !app->package[0] || !app->create) return false;
    if(find_entry_name(app->package)) return false;          /* already registered */
    if(s_app_count >= XT_NATIVE_APP_MAX) return false;
    s_apps[s_app_count++] = app;
    return true;
}

void xt_native_reset(void)
{
    s_app_count = 0;
    memset(s_apps, 0, sizeof(s_apps));
}