/**
 * @file xt_val.c
 *
 * Arena-pool value tree: null/bool/int/string/array/object. A document's whole
 * subtree shares one allocation, so features and manifests pass trees around
 * without ownership bookkeeping and free them together with the pool.
 */

#include "xt_val.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*********************
 *      DEFINES
 *********************/
#define XT_VAL_REC_DEPTH   32   /* recursion guard for clone/equal/text/depth */

/**********************
 *      TYPEDEFS
 **********************/

typedef struct val_item {
    const char * key;        /* object member key (pool or caller storage) */
    struct xt_val * val;
} val_item_t;

struct xt_val {
    xt_val_type_t type;
    const struct xt_val_pool * pool;   /* owning pool; NULL for non-pool values */
    union {
        bool boolean;
        int32_t integer;
        struct {
            const char * data;   /* pool-owned copy, NUL terminated */
        } str;
        struct {
            size_t len, cap;
            struct xt_val ** items;
        } arr;
        struct {
            size_t len, cap;
            val_item_t * items;
        } obj;
    } u;
};

struct xt_val_pool {
    size_t cap, used;
    struct xt_val * nodes;      /* arena of value slots */

    /* Every array/object in this pool keeps its item table on the heap (the
     * arena cannot grow in place). Collected here so `xt_val_pool_destroy`
     * can free every item table before the arena goes away. */
    struct xt_val ** containers;
    size_t n_containers;
};

/**********************
 *  LOCAL FUNCTIONS
 **********************/

static bool pool_alloc(struct xt_val_pool * pool, size_t n, void ** out)
{
    if(pool->used + n > pool->cap) return false;
    void * p = (void *)(pool->nodes) + pool->used;
    pool->used += n;
    *out = p;
    return true;
}

static const char * pool_str(struct xt_val_pool * pool, const char * s, size_t len)
{
    void * p = NULL;
    if(!pool_alloc(pool, len + 1, &p)) return NULL;
    if(s) memcpy(p, s, len);
    ((char *)p)[len] = 0;
    return (const char *)p;
}

static val_item_t * find_member(const struct xt_val * object, const char * key)
{
    for(size_t i = 0; i < object->u.obj.len; i++) {
        if(object->u.obj.items[i].key && strcmp(object->u.obj.items[i].key, key) == 0) {
            return &object->u.obj.items[i];
        }
    }
    return NULL;
}

/** Split a dotted path into one segment; returns the remaining path. */
static const char * path_next(const char * path, size_t * seg_len)
{
    *seg_len = 0;
    if(!path || path[0] == 0) return NULL;
    while(path[*seg_len] && path[*seg_len] != '.') *seg_len += 1;
    return path + *seg_len; /* points at '.' or end */
}

static struct xt_val * path_get(xt_val_t * cur, const char * path, int depth)
{
    if(!cur || depth > XT_VAL_REC_DEPTH) return NULL;
    size_t seg = 0;
    const char * rest = path_next(path, &seg);
    if(seg == 0) return NULL;

    char key[XT_VAL_MAX_STRING];
    if(seg >= sizeof(key)) return NULL;
    memcpy(key, path, seg);
    key[seg] = 0;

    xt_val_t * next = NULL;
    if(cur->type == XT_VAL_OBJECT) {
        val_item_t * m = find_member(cur, key);
        if(m) next = m->val;
    }
    else if(cur->type == XT_VAL_ARRAY) {
        /* numeric segment indexes an array */
        int idx = (int)strtol(key, NULL, 10);
        if(idx >= 0 && (size_t)idx < cur->u.arr.len) next = cur->u.arr.items[idx];
    }
    if(!next) return NULL;
    return (rest && rest[0]) ? path_get(next, rest + 1, depth + 1) : next;
}

static xt_val_t * clone_rec(xt_val_pool_t * pool, const xt_val_t * v, int depth)
{
    if(!v || depth > XT_VAL_REC_DEPTH) return NULL;
    xt_val_t * c = NULL;
    switch(v->type) {
    case XT_VAL_NULL: c = xt_val_null(pool); return c;
    case XT_VAL_BOOL: return xt_val_bool(pool, v->u.boolean);
    case XT_VAL_INT: return xt_val_int(pool, v->u.integer);
    case XT_VAL_STRING: return xt_val_string_len(pool, v->u.str.data, strlen(v->u.str.data));
    case XT_VAL_ARRAY: {
        xt_val_t * a = xt_val_array(pool);
        if(!a) return NULL;
        for(size_t i = 0; i < v->u.arr.len; i++) {
            xt_val_t * e = clone_rec(pool, v->u.arr.items[i], depth + 1);
            if(!e || !xt_val_array_push(a, e)) return NULL;
        }
        return a;
    }
    case XT_VAL_OBJECT: {
        xt_val_t * o = xt_val_object(pool);
        if(!o) return NULL;
        for(size_t i = 0; i < v->u.obj.len; i++) {
            xt_val_t * e = clone_rec(pool, v->u.obj.items[i].val, depth + 1);
            if(!e || !xt_val_obj_set(o, v->u.obj.items[i].key, e)) return NULL;
        }
        return o;
    }
    default: return NULL;
    }
}

static bool equal_rec(const xt_val_t * a, const xt_val_t * b, int depth)
{
    if(!a || !b || a->type != b->type || depth > XT_VAL_REC_DEPTH) return false;
    switch(a->type) {
    case XT_VAL_NULL: return true;
    case XT_VAL_BOOL: return a->u.boolean == b->u.boolean;
    case XT_VAL_INT: return a->u.integer == b->u.integer;
    case XT_VAL_STRING: return strcmp(a->u.str.data, b->u.str.data) == 0;
    case XT_VAL_ARRAY:
        if(a->u.arr.len != b->u.arr.len) return false;
        for(size_t i = 0; i < a->u.arr.len; i++)
            if(!equal_rec(a->u.arr.items[i], b->u.arr.items[i], depth + 1)) return false;
        return true;
    case XT_VAL_OBJECT:
        if(a->u.obj.len != b->u.obj.len) return false;
        for(size_t i = 0; i < a->u.obj.len; i++) {
            const xt_val_t * other = xt_val_obj_get(b, a->u.obj.items[i].key);
            if(!other || !equal_rec(a->u.obj.items[i].val, other, depth + 1)) return false;
        }
        return true;
    default: return false;
    }
}

static void emit_text(char * buf, size_t cap, size_t * pos, const xt_val_t * v, int depth)
{
    if(*pos >= cap || !v || depth > XT_VAL_REC_DEPTH) return;
    switch(v->type) {
    case XT_VAL_NULL: memcpy(buf + *pos, "null", 4); *pos += (*pos + 4 <= cap) ? 4 : 0; break;
    case XT_VAL_BOOL: {
        const char * s = v->u.boolean ? "true" : "false";
        size_t n = strlen(s);
        if(*pos + n <= cap) { memcpy(buf + *pos, s, n); *pos += n; }
        break;
    }
    case XT_VAL_INT: {
        char t[24];
        size_t n = (size_t)snprintf(t, sizeof(t), "%d", v->u.integer);
        if(*pos + n <= cap) { memcpy(buf + *pos, t, n); *pos += n; }
        break;
    }
    case XT_VAL_STRING: {
        size_t n = strlen(v->u.str.data);
        if(*pos + n <= cap) { memcpy(buf + *pos, v->u.str.data, n); *pos += n; }
        break;
    }
    case XT_VAL_ARRAY: {
        if(*pos + 1 > cap) return;
        buf[*pos++] = '[';
        for(size_t i = 0; i < v->u.arr.len && *pos < cap; i++) {
            if(i) buf[*pos++] = ',';
            emit_text(buf, cap, pos, v->u.arr.items[i], depth + 1);
        }
        if(*pos < cap) buf[*pos++] = ']';
        break;
    }
    case XT_VAL_OBJECT: {
        if(*pos + 1 > cap) return;
        buf[*pos++] = '{';
        for(size_t i = 0; i < v->u.obj.len && *pos < cap; i++) {
            if(i) buf[*pos++] = ',';
            const char * k = v->u.obj.items[i].key;
            size_t n = strlen(k);
            if(*pos + n + 1 < cap) {
                memcpy(buf + *pos, k, n);
                *pos += n;
                buf[*pos++] = ':';
            }
            emit_text(buf, cap, pos, v->u.obj.items[i].val, depth + 1);
        }
        if(*pos < cap) buf[*pos++] = '}';
        break;
    }
    default: break;
    }
}

static size_t depth_rec(const xt_val_t * v, int depth)
{
    if(!v) return 0;
    if(depth >= XT_VAL_REC_DEPTH) return (size_t)depth;
    size_t deepest = 0;
    if(v->type == XT_VAL_ARRAY) {
        for(size_t i = 0; i < v->u.arr.len; i++) {
            size_t d = depth_rec(v->u.arr.items[i], depth + 1);
            if(d > deepest) deepest = d;
        }
    }
    else if(v->type == XT_VAL_OBJECT) {
        for(size_t i = 0; i < v->u.obj.len; i++) {
            size_t d = depth_rec(v->u.obj.items[i].val, depth + 1);
            if(d > deepest) deepest = d;
        }
    }
    return 1 + deepest;
}

/**********************
 * GLOBAL FUNCTIONS
 **********************/

xt_val_pool_t * xt_val_pool_create(size_t capacity)
{
    if(capacity == 0 || capacity > (size_t)XT_VAL_MAX_BYTES) return NULL;
    struct xt_val_pool * pool = (struct xt_val_pool *)malloc(sizeof(*pool));
    if(!pool) return NULL;
    struct xt_val * nodes = (struct xt_val *)malloc(capacity);
    if(!nodes) { free(pool); return NULL; }
    struct xt_val ** contrib = (struct xt_val **)malloc(XT_VAL_MAX_NODES * sizeof(*contrib));
    if(!contrib) { free(nodes); free(pool); return NULL; }
    pool->cap = capacity;
    pool->used = 0;
    pool->nodes = nodes;
    pool->containers = contrib;
    pool->n_containers = 0;
    return pool;
}

/** Register an array/object so the pool frees its item table on destroy. */
static void pool_add_container(struct xt_val_pool * pool, struct xt_val * v)
{
    if(!pool || pool->n_containers >= XT_VAL_MAX_NODES) return;
    pool->containers[pool->n_containers++] = v;
}

void xt_val_pool_destroy(xt_val_pool_t * pool)
{
    if(!pool) return;
    /* Free every container's item table (heap-owned) before the arena. */
    for(size_t i = 0; i < pool->n_containers; i++) {
        struct xt_val * v = pool->containers[i];
        if(v->type == XT_VAL_ARRAY && v->u.arr.items) free(v->u.arr.items);
        if(v->type == XT_VAL_OBJECT && v->u.obj.items) free(v->u.obj.items);
    }
    free(pool->containers);
    free(pool->nodes);
    free(pool);
}

size_t xt_val_pool_used(const xt_val_pool_t * pool)
{
    return pool ? pool->used : 0;
}

xt_val_t * xt_val_null(xt_val_pool_t * pool)
{
    void * p = NULL;
    if(!pool || !pool_alloc(pool, sizeof(struct xt_val), &p)) return NULL;
    struct xt_val * v = (struct xt_val *)p;
    v->type = XT_VAL_NULL;
    v->pool = pool;
    return v;
}

xt_val_t * xt_val_bool(xt_val_pool_t * pool, bool value)
{
    void * p = NULL;
    if(!pool || !pool_alloc(pool, sizeof(struct xt_val), &p)) return NULL;
    struct xt_val * v = (struct xt_val *)p;
    v->type = XT_VAL_BOOL;
    v->pool = pool;
    v->u.boolean = value;
    return v;
}

xt_val_t * xt_val_int(xt_val_pool_t * pool, int32_t value)
{
    void * p = NULL;
    if(!pool || !pool_alloc(pool, sizeof(struct xt_val), &p)) return NULL;
    struct xt_val * v = (struct xt_val *)p;
    v->type = XT_VAL_INT;
    v->pool = pool;
    v->u.integer = value;
    return v;
}

xt_val_t * xt_val_string_len(xt_val_pool_t * pool, const char * value, size_t len)
{
    if(!pool || !value || len >= XT_VAL_MAX_STRING) return NULL;
    void * node = NULL;
    if(!pool_alloc(pool, sizeof(struct xt_val), &node)) return NULL;
    const char * copy = pool_str(pool, value, len);
    if(!copy) return NULL;
    struct xt_val * v = (struct xt_val *)node;
    v->type = XT_VAL_STRING;
    v->pool = pool;
    v->u.str.data = copy;
    return v;
}

xt_val_t * xt_val_string(xt_val_pool_t * pool, const char * value)
{
    return value ? xt_val_string_len(pool, value, strlen(value)) : NULL;
}

xt_val_t * xt_val_array(xt_val_pool_t * pool)
{
    void * p = NULL;
    if(!pool || !pool_alloc(pool, sizeof(struct xt_val), &p)) return NULL;
    struct xt_val * v = (struct xt_val *)p;
    v->type = XT_VAL_ARRAY;
    v->pool = pool;
    v->u.arr.len = 0;
    v->u.arr.cap = 0;
    v->u.arr.items = NULL;
    pool_add_container(pool, v);
    return v;
}

xt_val_t * xt_val_object(xt_val_pool_t * pool)
{
    void * p = NULL;
    if(!pool || !pool_alloc(pool, sizeof(struct xt_val), &p)) return NULL;
    struct xt_val * v = (struct xt_val *)p;
    v->type = XT_VAL_OBJECT;
    v->pool = pool;
    v->u.obj.len = 0;
    v->u.obj.cap = 0;
    v->u.obj.items = NULL;
    pool_add_container(pool, v);
    return v;
}

bool xt_val_array_push(xt_val_t * array, const xt_val_t * value)
{
    if(!array || !value || array->type != XT_VAL_ARRAY) return false;
    if(array->u.arr.len >= XT_VAL_MAX_CHILDREN) return false;
    if(array->u.arr.len == array->u.arr.cap) {
        size_t ncap = array->u.arr.cap ? array->u.arr.cap * 2 : 4;
        if(ncap > XT_VAL_MAX_CHILDREN) ncap = XT_VAL_MAX_CHILDREN;
        struct xt_val ** items = (struct xt_val **)malloc(ncap * sizeof(**items));
        if(!items) return false;
        if(array->u.arr.len) memcpy(items, array->u.arr.items, array->u.arr.len * sizeof(*items));
        if(array->u.arr.items) free(array->u.arr.items);
        array->u.arr.items = items;
        array->u.arr.cap = ncap;
    }
    array->u.arr.items[array->u.arr.len++] = (struct xt_val *)value;
    return true;
}

bool xt_val_obj_set(xt_val_t * object, const char * key, const xt_val_t * value)
{
    if(!object || !key || !value || object->type != XT_VAL_OBJECT) return false;
    val_item_t * m = find_member(object, key);
    if(m) { m->val = (struct xt_val *)value; return true; }   /* replace */
    if(object->u.obj.len >= XT_VAL_MAX_CHILDREN) return false;
    if(object->u.obj.len == object->u.obj.cap) {
        size_t ncap = object->u.obj.cap ? object->u.obj.cap * 2 : 4;
        if(ncap > XT_VAL_MAX_CHILDREN) ncap = XT_VAL_MAX_CHILDREN;
        val_item_t * items = (val_item_t *)malloc(ncap * sizeof(*items));
        if(!items) return false;
        if(object->u.obj.len) memcpy(items, object->u.obj.items, object->u.obj.len * sizeof(*items));
        if(object->u.obj.items) free(object->u.obj.items);
        object->u.obj.items = items;
        object->u.obj.cap = ncap;
    }
    /* The key must outlive the object. Caller-owned strings (e.g. keys from a
     * cJSON tree that static parsers free) may not, so copy it into the pool. */
    const char * kcopy = key;
    if(object->pool) {
        kcopy = pool_str((struct xt_val_pool *)object->pool, key, strlen(key));
        if(!kcopy) return false;
    }
    object->u.obj.items[object->u.obj.len].key = kcopy;
    object->u.obj.items[object->u.obj.len].val = (struct xt_val *)value;
    object->u.obj.len++;
    return true;
}

xt_val_type_t xt_val_type(const xt_val_t * value)
{
    return value ? value->type : XT_VAL_NULL;
}

bool xt_val_is_null(const xt_val_t * value)
{
    return !value || value->type == XT_VAL_NULL;
}

bool xt_val_as_bool(const xt_val_t * value, bool fallback)
{
    return value && value->type == XT_VAL_BOOL ? value->u.boolean : fallback;
}

int32_t xt_val_as_int(const xt_val_t * value, int32_t fallback)
{
    return value && value->type == XT_VAL_INT ? value->u.integer : fallback;
}

const char * xt_val_as_str(const xt_val_t * value, const char * fallback)
{
    return value && value->type == XT_VAL_STRING ? value->u.str.data : fallback;
}

const xt_val_t * xt_val_obj_get(const xt_val_t * object, const char * key)
{
    if(!object || !key || object->type != XT_VAL_OBJECT) return NULL;
    val_item_t * m = find_member(object, key);
    return m ? m->val : NULL;
}

const xt_val_t * xt_val_at(const xt_val_t * container, size_t index)
{
    if(!container) return NULL;
    if(container->type == XT_VAL_ARRAY) return index < container->u.arr.len ? container->u.arr.items[index] : NULL;
    if(container->type == XT_VAL_OBJECT) return index < container->u.obj.len ? container->u.obj.items[index].val : NULL;
    return NULL;
}

const char * xt_val_key_at(const xt_val_t * object, size_t index)
{
    if(!object || object->type != XT_VAL_OBJECT || index >= object->u.obj.len) return NULL;
    return object->u.obj.items[index].key;
}

size_t xt_val_len(const xt_val_t * container)
{
    if(!container) return 0;
    if(container->type == XT_VAL_ARRAY) return container->u.arr.len;
    if(container->type == XT_VAL_OBJECT) return container->u.obj.len;
    return 0;
}

const xt_val_t * xt_val_child(const xt_val_t * container, const char * key)
{
    return xt_val_obj_get(container, key);
}

const xt_val_t * xt_val_path(const xt_val_t * root, const char * path)
{
    return path_get((xt_val_t *)root, path, 0);
}

bool xt_val_path_set(xt_val_t * root, const char * path, const xt_val_t * value, bool create)
{
    if(!root || !path || !value) return false;
    size_t seg = 0;
    const char * rest = path_next(path, &seg);
    if(seg == 0) return false;
    char key[XT_VAL_MAX_STRING];
    if(seg >= sizeof(key)) return false;
    memcpy(key, path, seg);
    key[seg] = 0;

    if(rest && rest[0]) {
        /* Descend into an existing container; creating missing segments needs a
         * pool handle this API does not carry, so `create` only applies when the
         * immediate parent already holds the child segment. */
        xt_val_t * child = (xt_val_t *)path_get(root, path, 0);
        if(!child) return false;
        return xt_val_path_set(child, rest + 1, value, create);
    }
    return xt_val_obj_set(root, key, value);
}

bool xt_val_path_remove(xt_val_t * root, const char * path)
{
    if(!root || !path) return false;
    size_t seg = 0;
    const char * rest = path_next(path, &seg);
    if(seg == 0) return false;
    char key[XT_VAL_MAX_STRING];
    if(seg >= sizeof(key)) return false;
    memcpy(key, path, seg);
    key[seg] = 0;
    if(rest && rest[0]) {
        xt_val_t * child = (xt_val_t *)path_get(root, path, 0);
        return child && xt_val_path_remove(child, rest + 1);
    }
    if(root->type != XT_VAL_OBJECT) return false;
    for(size_t i = 0; i < root->u.obj.len; i++) {
        if(root->u.obj.items[i].key && strcmp(root->u.obj.items[i].key, key) == 0) {
            for(size_t j = i; j + 1 < root->u.obj.len; j++) root->u.obj.items[j] = root->u.obj.items[j + 1];
            root->u.obj.len--;
            return true;
        }
    }
    return false;
}

xt_val_t * xt_val_clone(xt_val_pool_t * pool, const xt_val_t * value)
{
    return clone_rec(pool, value, 0);
}

bool xt_val_equal(const xt_val_t * a, const xt_val_t * b)
{
    return equal_rec(a, b, 0);
}

const char * xt_val_text(xt_val_pool_t * pool, const xt_val_t * value)
{
    if(!pool || !value) return "";
    char buf[XT_VAL_MAX_STRING];
    size_t pos = 0;
    emit_text(buf, sizeof(buf), &pos, value, 0);
    xt_val_t * copy = xt_val_string_len(pool, buf, pos);
    return copy ? copy->u.str.data : "";
}

size_t xt_val_depth(const xt_val_t * value)
{
    return depth_rec(value, 0);
}