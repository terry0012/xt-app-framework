/**
 * @file xt_test_os.c
 *
 * Minimal platform stubs shared by all framework tests: a silent logger.
 * Kept separate so every test links the whole framework without redefining
 * os_log per file.
 */

#include "os/os_api.h"

void os_log(os_log_level_t level, const char * tag, const char * fmt, ...)
{
    (void)level;
    (void)tag;
    (void)fmt;
}