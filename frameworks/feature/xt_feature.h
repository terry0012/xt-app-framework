/**
 * @file xt_feature.h
 *
 * Feature registry: the only way an application reaches platform capability.
 *
 * Skeleton release: features are registered statically, described by an
 * operation table so runtimes can reject unknown operations at load time, and
 * invoked synchronously. Events, asynchronous completion and permission
 * enforcement are reserved and report `XT_FEATURE_UNSUPPORTED`.
 *
 * All calls are UI-thread only.
 */

#ifndef XT_FEATURE_H
#define XT_FEATURE_H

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

/** Maximum number of registered features. */
#define XT_FEATURE_MAX      16

/**********************
 *      TYPEDEFS
 **********************/

/** Kind of an operation exposed by a feature. */
typedef enum {
    XT_FEATURE_OP_QUERY,    /**< reads data, no side effect */
    XT_FEATURE_OP_INVOKE,   /**< performs an action */
    XT_FEATURE_OP_EVENT,    /**< reserved: subscribable event */
} xt_feature_op_kind_t;

/** Result of a feature call. */
typedef enum {
    XT_FEATURE_OK,
    XT_FEATURE_NOT_FOUND,       /**< unknown feature or operation */
    XT_FEATURE_BAD_ARGS,        /**< arguments do not match the operation */
    XT_FEATURE_FAILED,          /**< the operation ran and failed */
    XT_FEATURE_UNSUPPORTED,     /**< reserved capability not implemented yet */
} xt_feature_res_t;

/**
 * One operation of a feature. `args` and `fields` are NULL-terminated name
 * lists used for load-time validation; NULL means "not checked".
 */
typedef struct {
    const char * name;                  /**< e.g. "entries", "delete" */
    xt_feature_op_kind_t kind;
    const char * const * args;          /**< accepted argument names */
    const char * const * fields;        /**< row fields a query result may contain */
    const char * permission;            /**< recorded only, NULL when none */
} xt_feature_op_t;

/**
 * Synchronous handler.
 * @param  context  feature context from the descriptor
 * @param  op       operation name, already checked against `ops`
 * @param  args     argument object, never NULL
 * @param  pool     pool the result must be allocated from
 * @param[out] out  result; an empty array or object when there is nothing to return
 */
typedef xt_feature_res_t (*xt_feature_call_t)(void * context, const char * op, const xt_val_t * args,
                                              xt_val_pool_t * pool, xt_val_t ** out);

/** Feature descriptor. Must outlive the registry (static storage). */
typedef struct xt_feature {
    const char * name;                  /**< e.g. "phone.calllog" */
    int32_t version;                    /**< matched against manifest `features[].version` */
    const xt_feature_op_t * ops;
    size_t op_count;
    xt_feature_call_t call;
    void * context;

    /** Reserved lifecycle hooks; may be NULL. */
    void (*on_app_attach)(void * context, const char * package);
    void (*on_app_detach)(void * context, const char * package);
} xt_feature_t;

/**********************
 * GLOBAL PROTOTYPES
 **********************/

/**
 * Register a feature. Duplicate `name` + `version` is rejected.
 * @return  false on duplicate, incomplete descriptor or full table
 */
bool xt_feature_register(const xt_feature_t * feature);

/** Remove every registration; used by tests and shutdown. */
void xt_feature_reset(void);

/**
 * Find a feature by name and version.
 * @return  the descriptor, or NULL when absent or the version differs
 */
const xt_feature_t * xt_feature_find(const char * name, int32_t version);

/**
 * Find an operation of a feature.
 * @return  the operation, or NULL
 */
const xt_feature_op_t * xt_feature_find_op(const xt_feature_t * feature, const char * op);

/**
 * Call an operation synchronously.
 * @param  feature  descriptor from `xt_feature_find()`
 * @param  op       operation name
 * @param  args     argument object, NULL for none
 * @param  pool     pool for the result
 * @param[out] out  result value
 * @return  outcome
 */
xt_feature_res_t xt_feature_call(const xt_feature_t * feature, const char * op, const xt_val_t * args,
                                 xt_val_pool_t * pool, xt_val_t ** out);

/** Reserved: notify a feature its app attached/detached. May be no-op. */
void xt_feature_app_attach(const char * package);
void xt_feature_app_detach(const char * package);

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif /*XT_FEATURE_H*/