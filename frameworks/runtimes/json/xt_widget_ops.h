/**
 * @file xt_widget_ops.h
 *
 * Widget backend abstraction: the only way a runtime builds a page. Through
 * these callbacks a runtime creates containers/labels/buttons/inputs/lists,
 * sets properties and receives events, without knowing the concrete UI
 * toolkit. A backend (LVGL in `ui/`) registers one implementation.
 *
 * Layout tokens are strings (e.g. "fill", "center") resolved by the backend's
 * theme; the runtime never deals with pixels or colours.
 */

#ifndef XT_WIDGET_OPS_H
#define XT_WIDGET_OPS_H

#ifdef __cplusplus
extern "C" {
#endif

/*********************
 *      INCLUDES
 *********************/
#include "xt_fw_types.h"
#include "xt_val.h"

/*********************
 *      DEFINES
 *********************/

/**********************
 *      TYPEDEFS
 **********************/

typedef struct xt_widget xt_widget_t;   /**< backend widget handle, opaque */

/** Widget kinds a page can build. */
typedef enum {
    XT_WIDGET_CONTAINER,
    XT_WIDGET_ROW,
    XT_WIDGET_COLUMN,
    XT_WIDGET_LABEL,
    XT_WIDGET_BUTTON,
    XT_WIDGET_INPUT,
    XT_WIDGET_LIST,
} xt_widget_kind_t;

/** Widget properties; layout tokens are strings resolved by the backend. */
typedef enum {
    XT_WPROP_TEXT,       /**< label text (string value) */
    XT_WPROP_VISIBLE,    /**< bool */
    XT_WPROP_CHECKED,    /**< bool (button/switch) */
    XT_WPROP_ALERT,      /**< bool: row is "unread" / highlighted (e.g. missed calls) */
    XT_WPROP_ENABLED,    /**< bool */
    XT_WPROP_SELECTED,   /**< bool: list row selected */
    XT_WPROP_WIDTH,      /**< layout token string or int */
    XT_WPROP_HEIGHT,     /**< layout token string or int */
    XT_WPROP_STYLE,      /**< style token string */
    XT_WPROP_GAP,        /**< layout token string or int */
    XT_WPROP_PADDING,    /**< layout token string or int */
    XT_WPROP_ALIGN,      /**< align token string */
    XT_WPROP_GROW,       /**< layout token string or int */
} xt_widget_prop_t;

/** Event kinds delivered to a widget's callback. */
typedef enum {
    XT_EVENT_CLICK,      /**< button/row pressed */
    XT_EVENT_SELECT,     /**< list row chosen */
    XT_EVENT_CHANGE,     /**< input text changed */
} xt_widget_event_kind_t;

/** An event delivered to a widget callback. */
typedef struct {
    xt_widget_event_kind_t kind;
    int index;                   /**< list row index, -1 otherwise */
    int action;                  /**< action id on row click */
    const char * text;           /**< input text on CHANGE, else NULL */
} xt_widget_event_t;

/**
 * Widget backend ops. `create` hands back a handle, `destroy` frees it. All
 * properties are pushed to the backend which knows how to render them.
 */
typedef struct xt_widget_ops {
    const char * name;           /**< e.g. "lvgl" */
    int32_t version;             /**< interface version, currently 1 */

    /** Build a widget of `kind` as a child of `parent` (NULL = root / content). */
    xt_widget_t * (*create)(xt_widget_kind_t kind, xt_widget_t * parent);
    void (*destroy)(xt_widget_t * w);

    /** Set one property from a generic value. */
    void (*set_prop)(xt_widget_t * w, xt_widget_prop_t prop, const xt_val_t * value);

    /** Subscribe to events; `cb` receives them with `user_data`. */
    void (*set_event_cb)(xt_widget_t * w,
                         void (*cb)(void * user_data, xt_widget_t * w, const xt_widget_event_t * ev),
                         void * user_data);

    /* Lists: runtime reports the row count; the backend recycles row containers. */
    void (*list_set_count)(xt_widget_t * w, int count);
    void (*list_set_selected)(xt_widget_t * w, int index);
    void (*list_scroll_to)(xt_widget_t * w, int index);
    /** Get the container of row `index` so the runtime can build row internals. */
    xt_widget_t * (*list_row)(xt_widget_t * w, int index);

    /** Resolve a layout token (e.g. "fill", "12") to a size; -1 for unknown. */
    int32_t (*size_token)(const char * token);
} xt_widget_ops_t;

/**********************
 * GLOBAL PROTOTYPES
 **********************/

/**
 * Register a widget backend. One implementation at a time.
 * @return  false when one is already registered
 */
bool xt_widget_register(const xt_widget_ops_t * ops);

/** @return  the active ops, or NULL before registration */
const xt_widget_ops_t * xt_widget_ops(void);

/** Clear registration; used by tests and shutdown. */
void xt_widget_reset(void);

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif /*XT_WIDGET_OPS_H*/