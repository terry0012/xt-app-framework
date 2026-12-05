/**
 * @file xt_json_strict.c
 *
 * Strict JSON decoding into an `xt_val_t` tree, layered on cJSON.
 *
 * cJSON checks syntax only. Manifests and page files come from packages that
 * may be malformed or hostile, so this layer re-walks cJSON's tree and enforces
 * a byte limit, valid UTF-8, duplicate-key rejection, nesting and node limits,
 * and numbers that are pure `int32_t`.
 */

#include "xt_json_strict.h"
#include "cJSON.h"

#include <stdint.h>
#include <string.h>

/*********************
 *      DEFINES
 *********************/
/* cJSON stores extra flags above the low byte; mask to the base type. */
#define XT_JSON_STRICT_TYPE(node)   ((node)->type & 0xFF)

/**********************
 *  LOCAL FUNCTIONS
 **********************/

/**
 * Reject any byte sequence that is not valid UTF-8.
 *
 * cJSON decodes strings byte-wise without validating; a hostile document could
 * smuggle invalid UTF-8 into fields that are later rendered. Iterate the raw
 * document once, accepting only well-formed UTF-8 (no surrogates, no overlong
 * encodings, no values past U+10FFFF).
 */
static bool utf8_ok(const unsigned char * bytes, size_t len)
{
    size_t i = 0;
    while(i < len) {
        unsigned char c = bytes[i];
        if(c < 0x80) {
            i++;
            continue;
        }
        if((c & 0xE0) == 0xC0) {                 /* 2-byte: 110xxxxx */
            if(i + 1 >= len) return false;
            unsigned char c1 = bytes[i + 1];
            if(c < 0xC2 || (c1 & 0xC0) != 0x80) return false;   /* overlong or bad continuation */
            i += 2;
        }
        else if((c & 0xF0) == 0xE0) {            /* 3-byte: 1110xxxx */
            if(i + 2 >= len) return false;
            unsigned char c1 = bytes[i + 1];
            unsigned char c2 = bytes[i + 2];
            if((c1 & 0xC0) != 0x80 || (c2 & 0xC0) != 0x80) return false;
            if(c == 0xE0 && c1 < 0xA0) return false;            /* overlong 3-byte */
            if(c == 0xED && c1 >= 0xA0) return false;            /* surrogate U+D800..DFFF */
            i += 3;
        }
        else if((c & 0xF8) == 0xF0) {            /* 4-byte: 11110xxx */
            if(i + 3 >= len) return false;
            unsigned char c1 = bytes[i + 1];
            unsigned char c2 = bytes[i + 2];
            unsigned char c3 = bytes[i + 3];
            if((c1 & 0xC0) != 0x80 || (c2 & 0xC0) != 0x80 || (c3 & 0xC0) != 0x80) return false;
            if(c == 0xF0 && c1 < 0x90) return false;            /* overlong 4-byte */
            if(c == 0xF4 && c1 > 0x8F) return false;            /* > U+10FFFF */
            if(c > 0xF4) return false;
            i += 4;
        }
        else {
            /* stray continuation or 0xF8..0xFF cannot start a codepoint */
            return false;
        }
    }
    return true;
}

/**
 * Copy a cJSON `node` (and its descendants) into the pool.
 * `nodes` is the running count against the document node budget.
 */
static bool build(const cJSON * node, xt_val_pool_t * pool, xt_val_t ** out, size_t * nodes)
{
    if(!node || *nodes >= XT_JSON_STRICT_NODES_MAX) return false;
    *nodes += 1;

    switch(XT_JSON_STRICT_TYPE(node)) {
    case cJSON_NULL:
        *out = xt_val_null(pool);
        return *out != NULL;
    case cJSON_True:
        *out = xt_val_bool(pool, true);
        return *out != NULL;
    case cJSON_False:
        *out = xt_val_bool(pool, false);
        return *out != NULL;
    case cJSON_Number:
        /* int32-only validated in the pre-flight walk; valueint is exact. */
        *out = xt_val_int(pool, node->valueint);
        return *out != NULL;
    case cJSON_String:
        *out = xt_val_string_len(pool, node->valuestring, strlen(node->valuestring));
        return *out != NULL;
    case cJSON_Array: {
        xt_val_t * arr = xt_val_array(pool);
        if(!arr) return false;
        for(const cJSON * child = node->child; child; child = child->next) {
            xt_val_t * val = NULL;
            if(!build(child, pool, &val, nodes)) return false;
            if(!xt_val_array_push(arr, val)) return false;
        }
        *out = arr;
        return true;
    }
    case cJSON_Object: {
        xt_val_t * obj = xt_val_object(pool);
        if(!obj) return false;
        for(const cJSON * child = node->child; child; child = child->next) {
            xt_val_t * val = NULL;
            if(!build(child, pool, &val, nodes)) return false;
            /* key strings are owned by the cJSON tree; keep the reference. */
            if(!child->string || !xt_val_obj_set(obj, child->string, val)) return false;
        }
        *out = obj;
        return true;
    }
    default:
        return false;
    }
}

/**
 * Pre-flight walk over the raw cJSON tree needing no pool: reject duplicate
 * object keys, fractional / out-of-range numbers, and node-count overflow
 * before any allocation. Uses an explicit stack so nesting beyond the pool
 * depth is caught cheaply and safely.
 */
static bool validate(const cJSON * root)
{
    const cJSON * stack[XT_JSON_STRICT_NODES_MAX + 1];
    size_t sp = 0;
    size_t seen = 0;
    stack[sp++] = root;

    while(sp) {
        const cJSON * cur = stack[--sp];
        if(seen++ >= XT_JSON_STRICT_NODES_MAX) return false;
        switch(XT_JSON_STRICT_TYPE(cur)) {
        case cJSON_Number:
            if(cur->valuedouble != (double)cur->valueint
               || cur->valueint > INT32_MAX || cur->valueint < INT32_MIN) {
                return false;
            }
            break;
        case cJSON_Object:
            /* O(n^2) duplicate scan per object; object sizes are bounded by
             * XT_VAL_MAX_CHILDREN so this stays cheap. */
            for(const cJSON * a = cur->child; a; a = a->next) {
                if(!a->string) return false;
                for(const cJSON * b = a->next; b; b = b->next) {
                    if(b->string && strcmp(a->string, b->string) == 0) return false;
                }
            }
            break;
        default:
            break;
        }
        if(XT_JSON_STRICT_TYPE(cur) == cJSON_Array || XT_JSON_STRICT_TYPE(cur) == cJSON_Object) {
            for(const cJSON * child = cur->child; child; child = child->next) {
                if(sp < XT_JSON_STRICT_NODES_MAX) stack[sp++] = child;
            }
        }
    }
    return true;
}

/**********************
 * GLOBAL FUNCTIONS
 **********************/

bool xt_json_strict_parse(const char * bytes, size_t len, size_t max_bytes, xt_val_pool_t * pool,
                          xt_val_t ** out, xt_err_t * err)
{
    if(err) xt_err_clear(err);
    if(out) *out = NULL;

    if(!bytes || len == 0 || len > max_bytes || !pool) {
        xt_err_set(err, "E_ARGS", NULL, "invalid document or pool argument");
        return false;
    }
    if(!utf8_ok((const unsigned char *)bytes, len)) {
        xt_err_set(err, "E_UTF8", NULL, "document is not valid UTF-8");
        return false;
    }

    const char * parse_end = NULL;
    cJSON * root = cJSON_ParseWithLengthOpts(bytes, len, &parse_end, false);
    if(!root) {
        xt_err_set(err, "E_SYNTAX", NULL, "malformed JSON");
        return false;
    }

    /* Reject trailing non-whitespace after the root value. Bound the scan to
     * `len`: the byte after the document is not guaranteed initialized. */
    const char * scan = parse_end;
    while(scan < bytes + len && *scan) {
        unsigned char c = (unsigned char)*scan;
        if(c != ' ' && c != '\t' && c != '\n' && c != '\r') break;
        scan++;
    }
    if(scan < bytes + len) {
        cJSON_Delete(root);
        xt_err_set(err, "E_TRAILING", NULL, "unexpected content after root value");
        return false;
    }

    if(!validate(root)) {
        cJSON_Delete(root);
        xt_err_set(err, "E_SCHEMA", NULL, "duplicate keys or invalid number");
        return false;
    }

    size_t nodes = 0;
    xt_val_t * built = NULL;
    bool ok = build(root, pool, &built, &nodes);
    cJSON_Delete(root);

    if(!ok || !built) {
        xt_err_set(err, "E_LIMIT", NULL, "document exceeds value-pool representation limits");
        return false;
    }
    if(xt_val_depth(built) > XT_VAL_MAX_DEPTH) {
        xt_err_set(err, "E_LIMIT", NULL, "document nests deeper than the value pool allows");
        return false;
    }
    *out = built;
    return true;
}