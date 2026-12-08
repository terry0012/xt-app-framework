/**
 * @file xt_fakes.h
 *
 * Shared test fakes for framework tests: a fake WMS window backend, a fake
 * widget backend that records what the JSON runtime builds, and a calllog
 * feature. Tests register these, then assert on the recorded behaviour instead
 * of reaching into module internals.
 */

#ifndef XT_FAKES_H
#define XT_FAKES_H

#include <stdbool.h>

/** Clear all recorded state and the open index; call from setUp(). */
void xt_fakes_reset(void);

/**
 * Bring the whole framework up from scratch: reset every module, register the
 * fake WMS/widget backends, native + JSON runtimes, the calllog feature and
 * text resolver, then `xt_pms_init(app_root)` + register the native launcher +
 * scan + `xt_ams_init()`. Returns false at the first step that fails.
 * `app_root` is the directory that holds package directories.
 */
bool xt_fakes_bringup(const char * app_root);

/** Tear the framework down: AMS, PMS and WMS in order. */
void xt_fakes_teardown(void);

/** Register the fake WMS window backend. Returns false if already registered. */
bool xt_fakes_register_wms(void);

/** Register the fake widget backend. Returns false if already registered. */
bool xt_fakes_register_widget(void);

/** Register the "phone.calllog" feature (entries query + open invoke). */
bool xt_fakes_register_calllog_feature(void);

/* --- widget-backend capture ------------------------------------------- */

int         xt_fakes_widget_count(void);
int         xt_fakes_text_count(void);
const char * xt_fakes_text_at(int index);
int         xt_fakes_list_count(void);

/* --- calllog feature capture ------------------------------------------ */

/** Index passed to the most recent phone.calllog.open, or -1. */
int xt_fakes_open_index(void);

/* --- navigation feature capture --------------------------------------- */

/** Package passed to the most recent phone.navigation.push, or "". */
const char * xt_fakes_nav_package(void);

/** Deliver a SELECT event to the first widget that registered a callback. */
void xt_fakes_fire_select(int row_index);

/** Deliver a CLICK event to the first widget that registered a callback. */
void xt_fakes_fire_click(void);

/* --- native launcher lifecycle capture --------------------------------- */

int xt_fakes_native_create_count(void);
int xt_fakes_native_resume_count(void);
int xt_fakes_native_pause_count(void);
int xt_fakes_native_destroy_count(void);

/** Page passed to the most recent native open (intent action), or "". */
const char * xt_fakes_native_open_page(void);

#endif /*XT_FAKES_H*/