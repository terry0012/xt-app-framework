/**
 * @file xt_native_runtime.c
 *
 * Native runtime: a thin adapter that lets firmware-compiled applications take
 * part in AMS's lifecycle. It holds no page state; a native app's own code owns
 * its widgets. The runtime exists so `appType == "NATIVE"` packages become
 * launchable and can be started/switched/finished like JSON apps.
 */

#include "xt_native_runtime.h"
#include "xt_runtime.h"

#include <stdlib.h>

/**********************
 *      TYPEDEFS
 **********************/

/** One running native instance. Kept minimal: native apps own their own UI. */
struct xt_rt_app {
    const xt_pkg_t * pkg;
    const xt_rt_host_t * host;
};

/**********************
 *  LOCAL FUNCTIONS
 **********************/

static bool native_validate(const xt_pkg_t * pkg, xt_err_t * err)
{
    /* A native app is compiled in and trusted; its package name is enough. */
    (void)err;
    return pkg != NULL;
}

static xt_rt_app_t * native_create(const xt_pkg_t * pkg, const xt_intent_t * intent, void * content,
                                   const xt_rt_host_t * host, xt_err_t * err)
{
    (void)intent;
    (void)content;    /* native code builds its own widgets */
    (void)err;
    struct xt_rt_app * app = (struct xt_rt_app *)calloc(1, sizeof(*app));
    if(app) {
        app->pkg = pkg;
        app->host = host;
    }
    return app;
}

static void native_start(xt_rt_app_t * app) { (void)app; }
static void native_resume(xt_rt_app_t * app) { (void)app; }
static void native_pause(xt_rt_app_t * app) { (void)app; }
static void native_stop(xt_rt_app_t * app) { (void)app; }

static void native_destroy(xt_rt_app_t * app)
{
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