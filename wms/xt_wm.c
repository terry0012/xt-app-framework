/**
 * @file xt_wm.c
 *
 * Window manager: token/window tables, three-state visibility, z-order
 * (raise) and input gating. Drawing is delegated to a registered backend whose
 * handles are opaque to WMS.
 */

#include "xt_wm.h"

#include <string.h>

/**********************
 *      TYPEDEFS
 **********************/

struct xt_wm_token {
    char package[XT_PKG_NAME_MAX];
};

struct xt_wm_window {
    struct xt_wm_token * token;
    xt_win_type_t type;
    xt_win_visibility_t visibility;   /* starts GONE */
    void * backend_window;            /* opaque backend handle */
    void * content;                   /* lite-mode container from the backend */
    bool input_enabled;
    xt_wm_visibility_cb_t vis_cb;
    void * vis_cb_data;
    bool notified_visible;            /* last visibility reported to the owner */
    /* z-order: higher index = higher on screen */
    uint32_t z;
};

/**********************
 *  STATIC VARIABLES
 **********************/
static const xt_wm_backend_t * s_backend;
static bool s_initialized;
static xt_wm_mode_t s_mode;

static struct xt_wm_token   s_tokens[XT_WM_TOKEN_MAX];
static struct xt_wm_window  s_windows[XT_WM_WINDOW_MAX];
static uint32_t             s_window_count;
static uint32_t             s_z_clock;
static uint32_t             s_token_count;

/* Ensure the tables were zapped once so empty slots read clean. */
static bool s_tables_ready;

/**********************
 *  LOCAL FUNCTIONS
 **********************/

static void tables_init(void)
{
    if(s_tables_ready) return;
    for(uint32_t i = 0; i < XT_WM_TOKEN_MAX; i++) memset(&s_tokens[i], 0, sizeof(s_tokens[i]));
    for(uint32_t i = 0; i < XT_WM_WINDOW_MAX; i++) memset(&s_windows[i], 0, sizeof(s_windows[i]));
    s_token_count = 0;
    s_window_count = 0;
    s_z_clock = 0;
    s_tables_ready = true;
}

static struct xt_wm_window * find_window(xt_wm_window_t * window)
{
    for(uint32_t i = 0; i < s_window_count; i++) {
        if(&s_windows[i] == window) return window;
    }
    return NULL;
}

/** Backend visibility for our tri-state. */
static void backend_set_vis(struct xt_wm_window * w, xt_win_visibility_t vis)
{
    if(!s_backend || !s_backend->window_set_visibility) return;
    s_backend->window_set_visibility(w->backend_window, vis);
}

/** Raise to the top and renumber z-order. */
static void raise(struct xt_wm_window * w)
{
    uint32_t top = s_z_clock++;
    w->z = top;
    if(s_backend && s_backend->window_raise) s_backend->window_raise(w->backend_window);
}

static void apply_visibility(struct xt_wm_window * w, xt_win_visibility_t vis)
{
    if(w->visibility == vis) return;
    w->visibility = vis;

    switch(vis) {
    case XT_WIN_VISIBLE:
        raise(w);
        backend_set_vis(w, vis);
        /* Report becoming visible only if the owner was not already told so. */
        if(!w->notified_visible) {
            w->notified_visible = true;
            if(w->vis_cb) w->vis_cb(w, true, w->vis_cb_data);
        }
        break;
    case XT_WIN_HOLD:
        /* Still shown, not raised, no input, owner not notified: keep the last
         * reported visibility so a pause during a transition repaints nothing. */
        backend_set_vis(w, vis);
        break;
    case XT_WIN_GONE:
        backend_set_vis(w, vis);
        if(w->notified_visible) {
            w->notified_visible = false;
            if(w->vis_cb) w->vis_cb(w, false, w->vis_cb_data);
        }
        break;
    default:
        break;
    }
}

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

bool xt_wm_register_backend(const xt_wm_backend_t * backend)
{
    if(s_backend) return false;
    if(!backend || !backend->name || !backend->init || !backend->deinit) return false;
    if(!backend->window_create || !backend->window_destroy) return false;
    s_backend = backend;
    return true;
}

bool xt_wm_init(xt_err_t * err)
{
    xt_err_clear(err);
    if(!s_backend) {
        if(err) xt_err_set(err, "E_WM", NULL, "no backend registered");
        return false;
    }
    tables_init();

    /* Choose lite when the backend supports it; composite is refused this release. */
    if(s_backend->caps & XT_WM_CAP_LITE) {
        s_mode = XT_WM_MODE_LITE;
    } else {
        if(err) xt_err_set(err, "E_WM", NULL, "composite mode not supported yet");
        return false;
    }
    if(!s_backend->init(s_mode, err)) return false;
    s_initialized = true;
    return true;
}

void xt_wm_deinit(void)
{
    if(s_initialized && s_backend && s_backend->deinit) s_backend->deinit();
    /* destroy every backend window */
    for(uint32_t i = 0; i < s_window_count; i++) {
        if(s_backend && s_backend->window_destroy && s_windows[i].backend_window) {
            s_backend->window_destroy(s_windows[i].backend_window);
        }
        memset(&s_windows[i], 0, sizeof(s_windows[i]));
    }
    for(uint32_t i = 0; i < s_token_count; i++) memset(&s_tokens[i], 0, sizeof(s_tokens[i]));
    s_window_count = 0;
    s_token_count = 0;
    s_initialized = false;
    s_backend = NULL;
}

xt_wm_mode_t xt_wm_mode(void)
{
    return s_mode;
}

xt_wm_token_t * xt_wm_add_token(const char * package)
{
    tables_init();
    if(!package || package[0] == 0 || strlen(package) >= XT_PKG_NAME_MAX) return NULL;
    if(s_token_count >= XT_WM_TOKEN_MAX) return NULL;
    struct xt_wm_token * t = &s_tokens[s_token_count++];
    memcpy(t->package, package, strlen(package) + 1);
    return t;
}

xt_wm_token_t * xt_wm_find_token(const char * package)
{
    if(!package) return NULL;
    for(uint32_t i = 0; i < s_token_count; i++) {
        if(strcmp(s_tokens[i].package, package) == 0) return &s_tokens[i];
    }
    return NULL;
}

void xt_wm_remove_token(xt_wm_token_t * token)
{
    if(!token) return;
    /* Remove every window under the token (from the top of the table). */
    for(int32_t i = (int32_t)s_window_count - 1; i >= 0; i--) {
        if(s_windows[i].token == token) {
            if(s_backend && s_backend->window_destroy && s_windows[i].backend_window) {
                s_backend->window_destroy(s_windows[i].backend_window);
            }
            /* shift the tail down */
            for(uint32_t j = (uint32_t)i; j + 1 < s_window_count; j++) {
                s_windows[j] = s_windows[j + 1];
            }
            s_window_count--;
        }
    }
    /* drop the token by compacting the table */
    for(uint32_t i = 0; i < s_token_count; i++) {
        if(&s_tokens[i] == token) {
            for(uint32_t j = i; j + 1 < s_token_count; j++) s_tokens[j] = s_tokens[j + 1];
            memset(&s_tokens[s_token_count - 1], 0, sizeof(s_tokens[0]));
            s_token_count--;
            break;
        }
    }
}

xt_wm_window_t * xt_wm_add_window(xt_wm_token_t * token, xt_win_type_t type, xt_err_t * err)
{
    xt_err_clear(err);
    if(!token) {
        if(err) xt_err_set(err, "E_WM", NULL, "application window needs a token");
        return NULL;
    }
    if(s_window_count >= XT_WM_WINDOW_MAX) {
        if(err) xt_err_set(err, "E_WM", NULL, "window table full");
        return NULL;
    }
    if(!s_backend || !s_backend->window_create) {
        if(err) xt_err_set(err, "E_WM", NULL, "backend not ready");
        return NULL;
    }
    void * bw = s_backend->window_create(type, token->package, err);
    if(!bw) return NULL;

    struct xt_wm_window * w = &s_windows[s_window_count++];
    w->token = token;
    w->type = type;
    w->visibility = XT_WIN_GONE;       /* never flash before the owner is ready */
    w->backend_window = bw;
    w->content = NULL;
    w->input_enabled = false;
    w->vis_cb = NULL;
    w->vis_cb_data = NULL;
    w->notified_visible = false;   /* starts GONE, owner not yet told visible */
    w->z = s_z_clock++;
    if(s_mode == XT_WM_MODE_LITE && s_backend->window_content) {
        w->content = s_backend->window_content(bw);
    }
    return w;
}

void xt_wm_remove_window(xt_wm_window_t * window)
{
    if(!window || !find_window(window)) return;
    if(s_backend && s_backend->window_destroy && window->backend_window) {
        s_backend->window_destroy(window->backend_window);
    }
    for(uint32_t i = 0; i < s_window_count; i++) {
        if(&s_windows[i] == window) {
            for(uint32_t j = i; j + 1 < s_window_count; j++) s_windows[j] = s_windows[j + 1];
            memset(&s_windows[s_window_count - 1], 0, sizeof(s_windows[0]));
            s_window_count--;
            return;
        }
    }
}

void xt_wm_set_token_visibility(xt_wm_token_t * token, xt_win_visibility_t visibility)
{
    if(!token) return;
    for(uint32_t i = 0; i < s_window_count; i++) {
        if(s_windows[i].token == token) apply_visibility(&s_windows[i], visibility);
    }
}

void xt_wm_set_window_visibility(xt_wm_window_t * window, xt_win_visibility_t visibility)
{
    if(!window || !find_window(window)) return;
    apply_visibility(window, visibility);
}

xt_win_visibility_t xt_wm_window_visibility(const xt_wm_window_t * window)
{
    return window ? window->visibility : XT_WIN_GONE;
}

void * xt_wm_window_content(xt_wm_window_t * window)
{
    if(!window || s_mode != XT_WM_MODE_LITE) return NULL;
    return window->content;
}

void xt_wm_window_set_input(xt_wm_window_t * window, bool enabled)
{
    if(!window) return;
    window->input_enabled = enabled;
    if(s_backend && s_backend->window_set_input) s_backend->window_set_input(window->backend_window, enabled);
}

void xt_wm_window_set_rect(xt_wm_window_t * window, int32_t x, int32_t y, int32_t w, int32_t h)
{
    if(!window || !s_backend || !s_backend->window_set_rect) return;
    s_backend->window_set_rect(window->backend_window, x, y, w, h);
}

void xt_wm_window_set_visibility_cb(xt_wm_window_t * window, xt_wm_visibility_cb_t cb, void * user_data)
{
    if(!window) return;
    window->vis_cb = cb;
    window->vis_cb_data = user_data;
}

const char * xt_wm_window_package(const xt_wm_window_t * window)
{
    return (window && window->token) ? window->token->package : NULL;
}

void xt_wm_dump(void)
{
    /* Logging of the tables; silenced here as there is no logger in scope.
     * Kept for parity with the other layers and future instrumentation. */
}