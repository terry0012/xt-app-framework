/**
 * @file xt_log.h
 *
 * Framework diagnostics. Compiled to a no-op unless `XT_FW_DEBUG` is defined,
 * so the library has no logging dependency on any host OS layer.
 */

#ifndef XT_LOG_H
#define XT_LOG_H

#ifdef XT_FW_DEBUG
#include <stdio.h>
#define XT_LOGW(tag, ...)                                                      \
    do {                                                                       \
        fprintf(stderr, "[%s] ", (tag));                                       \
        fprintf(stderr, __VA_ARGS__);                                          \
        fputc('\n', stderr);                                                   \
    } while(0)
#else
#define XT_LOGW(tag, ...) ((void)0)
#endif

#endif /*XT_LOG_H*/