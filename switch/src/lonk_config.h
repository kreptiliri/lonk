#pragma once
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { LONK_INI_MAX = 4096, LONK_LINE_MAX = 256, LONK_LOG_MAX_KB = 4096 };

typedef struct {
    int mode, auto_spawn, preset, enable_chords;
    int mem_cache, log_to_sd, max_log_kb;
} lonk_switch_config;

/* Always returns a complete configuration. NULL or an oversized file uses defaults. */
lonk_switch_config lonk_config_parse(const char *bytes, size_t length);

#ifdef __cplusplus
}
#endif
