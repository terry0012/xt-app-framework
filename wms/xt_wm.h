/**
 * @file xt_wm.h
 *
 * Window manager (WMS): window tokens, windows, visibility, z-order and input
 * gating, independent of any UI toolkit.
 *
 * WMS owns *which* windows exist and *how* they are stacked. Drawing is done
 * by a backend registered through `xt_wm_register_backend()`; LVGL is one such
 * backend. Two modes share this API:
 *   - `XT_WM_MODE_LITE`: single process, the backend hands out a content
 *     container that applications build their widgets into directly.
 *   - `XT_WM_MODE_COMPOSITE`: each window renders into its own buffer and the
 *     backend composes them. The hooks are declared now so the upper layers
 *     never change; no backend implements it yet.
 *
 * All calls are UI-thread only.
 */

#ifndef XT_WM_H
#define XT_WM_H

#ifdef __cplusplus
extern "C" {
#endif

/*********************
 *      INCLUDES
 *********************/
#include "xt_fw_types.h"

/*********************
 *      DEFINES
 *********************/

/** Maximum number of tokens (one per running package). */
#define XT_WM_TOKEN_MAX     16

/** Maximum number of windows across all tokens. */
#define XT_WM_WINDOW_MAX    32

/** Width/height value meaning "fill the parent". */
#define XT_WM_MATCH_PARENT  (-1)

/**********************
 *      TYPEDEFS
 **********************/

/** Window type. Values keep traces readable. */
typedef enum {
    XT_WIN_APPLICATION = 1,         /**< application main window, needs a token */
    XT_WIN_SYSTEM = 1000,           /**< system overlay, e.g. status bar */
    XT_WIN_TOAST = 1001,            /**< transient hint */
    XT_WIN_DIALOG = 1002,           /**< modal dialog */
} xt_win_type_t;

/** Visibility of a window or of every window under a token. */
typedef enum {
    XT_WIN_VISIBLE = 0,     /**< shown, raised to the top, accepts input */
    XT_WIN_HOLD = 1,        /**< still shown, not raised, no input, app not notified */
    XT_WIN_GONE = 2,        /**< hidden; widgets are kept */
} xt_win_visibility_t;

/** Capabilities a backend advertises. */
typedef enum {
    XT_WM_CAP_LITE = 1 << 0,        /**< hands out an in-process content container */
    XT_WM_CAP_COMPOSITE = 1 << 1,   /**< renders each window into its own buffer */
} xt_wm_caps_t;

/** Operating mode chosen at init from the backend capabilities. */
typedef enum {
    XT_WM_MODE_LITE,
    XT_WM_MODE_COMPOSITE,
} xt_wm_mode_t;

typedef struct xt_wm_token xt_wm_token_t;     /**< opaque, WMS-owned */
typedef struct xt_wm_window xt_wm_window_t;   /**< opaque, WMS-owned */

/**
 * Composite-mode hooks. A backend that advertises `XT_WM_CAP_COMPOSITE` fills
 * this table; WMS then drives frames per visible window instead of letting the
 * backend render on its own timer. Declared only: no backend implements it in
 * this release and WMS refuses to start in composite mode.
 */
typedef struct xt_wm_compose_ops {
    void * (*surface)(void * window);
    bool (*begin_frame)(void * window, void ** draw_ctx);
    void (*end_frame)(void * window, bool dirty);
    void * (*input_channel)(void * window);
    void (*on_size_changed)(void * window, int32_t w, int32_t h);
} xt_wm_compose_ops_t;

/**
 * Backend implementation. Every handle (`window`, `content`) is owned by the
 * backend and opaque to WMS.
 */
typedef struct xt_wm_backend {
    const char * name;              /**< e.g. "lvgl" */
    int32_t version;                /**< backend interface version, currently 1 */
    uint32_t caps;                  /**< bitwise OR of `xt_wm_caps_t` */

    /** Prepare the backend for `mode`. */
    bool (*init)(xt_wm_mode_t mode, xt_err_t * err);
    void (*deinit)(void);

    /** Create a window for `package`; returns the backend window handle. */
    void * (*window_create)(xt_win_type_t type, const char * package, xt_err_t * err);
    void (*window_destroy)(void * window);

    /** Lite mode: container that applications put their widgets into. */
    void * (*window_content)(void * window);

    void (*window_set_visibility)(void * window, xt_win_visibility_t visibility);
    void (*window_raise)(void * window);
    void (*window_set_input)(void * window, bool enabled);
    void (*window_set_rect)(void * window, int32_t x, int32_t y, int32_t w, int32_t h);

    /** Composite-mode hooks; NULL for lite-only backends. */
    const xt_wm_compose_ops_t * compose;
} xt_wm_backend_t;

/**
 * Notified when a window becomes visible or gone. Not called for HOLD, so an
 * application paused during a transition does not repaint needlessly.
 */
typedef void (*xt_wm_visibility_cb_t)(xt_wm_window_t * window, bool visible, void * user_data);

/**********************
 * GLOBAL PROTOTYPES
 **********************/

/**
 * Register the backend. Must be called before `xt_wm_init()`.
 * @param  backend  static descriptor; must outlive WMS
 * @return  false when a backend is already registered or the descriptor is incomplete
 */
bool xt_wm_register_backend(const xt_wm_backend_t * backend);

/**
 * Start WMS. Chooses lite mode when the backend supports it. Composite mode is
 * rejected in this release even if advertised.
 * @param[out] err  failure reason
 * @return  true on success
 */
bool xt_wm_init(xt_err_t * err);

/** Destroy every window and token, then stop the backend. */
void xt_wm_deinit(void);

/** @return  the mode chosen by `xt_wm_init()` */
xt_wm_mode_t xt_wm_mode(void);

/**
 * Create the window group of a package. A package has at most one token.
 * @param  package  package name, copied
 * @return  the token, or NULL when the table is full or the name is invalid
 */
xt_wm_token_t * xt_wm_add_token(const char * package);

/** Find the token of a package; NULL when absent. */
xt_wm_token_t * xt_wm_find_token(const char * package);

/**
 * Remove a token and every window under it.
 * @param  token  token from `xt_wm_add_token()`; NULL is ignored
 */
void xt_wm_remove_token(xt_wm_token_t * token);

/**
 * Create a window under a token. New windows start GONE so nothing flashes
 * before the owner is ready.
 * @param  token  owning token; required for `XT_WIN_APPLICATION`
 * @param  type   window type
 * @param[out] err  failure reason
 * @return  the window, or NULL
 */
xt_wm_window_t * xt_wm_add_window(xt_wm_token_t * token, xt_win_type_t type, xt_err_t * err);

/** Destroy a window. NULL is ignored. */
void xt_wm_remove_window(xt_wm_window_t * window);

/**
 * Apply a visibility to every window of a token. VISIBLE also raises them.
 * @param  token       target token
 * @param  visibility  new visibility
 */
void xt_wm_set_token_visibility(xt_wm_token_t * token, xt_win_visibility_t visibility);

/** Apply a visibility to one window. */
void xt_wm_set_window_visibility(xt_wm_window_t * window, xt_win_visibility_t visibility);

/** @return  current visibility of a window */
xt_win_visibility_t xt_wm_window_visibility(const xt_wm_window_t * window);

/**
 * Lite mode: the container applications build their widgets into. The pointer
 * is only meaningful to the matching UI backend.
 * @return  the container, or NULL in composite mode
 */
void * xt_wm_window_content(xt_wm_window_t * window);

/** Enable or disable input for a window. Only VISIBLE windows receive input. */
void xt_wm_window_set_input(xt_wm_window_t * window, bool enabled);

/** Position and size a window. Negative `w`/`h` mean `XT_WM_MATCH_PARENT`. */
void xt_wm_window_set_rect(xt_wm_window_t * window, int32_t x, int32_t y, int32_t w, int32_t h);

/** Install the visibility callback of a window. */
void xt_wm_window_set_visibility_cb(xt_wm_window_t * window, xt_wm_visibility_cb_t cb, void * user_data);

/** @return  package name of the token that owns a window, or NULL */
const char * xt_wm_window_package(const xt_wm_window_t * window);

/** Print tokens, windows, visibility and z-order to the log. */
void xt_wm_dump(void);

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif /*XT_WM_H*/