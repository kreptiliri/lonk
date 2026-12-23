#include "lonk_config.h"
#include <string.h>

static int whitespace(char ch) {
    return ch == ' ' || ch == '\t' || ch == '\r';
}

static char *trim(char *s) {
    while (whitespace(*s)) ++s;
    size_t n = strlen(s);
    while (n && whitespace(s[n - 1])) s[--n] = 0;
    return s;
}

static int boolean(const char *s, int fallback) {
    if (!strcmp(s, "1")) return 1;
    if (!strcmp(s, "0")) return 0;
    return fallback;
}

static int log_limit(const char *s) {
    int kb = 0;
    for (; *s; ++s) {
        if (*s < '0' || *s > '9') return 256;
        kb = kb * 10 + (*s - '0');
        if (kb > LONK_LOG_MAX_KB) return 256;
    }
    return kb ? kb : 256;
}

static void parse_line(lonk_switch_config *cfg, char *line) {
    line[strcspn(line, "#;")] = 0;
    char *value = strchr(line, '=');
    if (!value) return;
    *value++ = 0;
    const char *key = trim(line);
    value = trim(value);
    if (!strcmp(key, "mode"))
        cfg->mode = !strcmp(value, "full") ? 2 : !strcmp(value, "follow") ? 1 : 0;
    else if (!strcmp(key, "preset"))
        cfg->preset = !strcmp(value, "nemesis") ? 3 : !strcmp(value, "duel") ? 2 :
                      !strcmp(value, "fight") ? 1 : 0;
    else if (!strcmp(key, "auto_spawn")) cfg->auto_spawn = boolean(value, 1);
    else if (!strcmp(key, "enable_chords")) cfg->enable_chords = boolean(value, 0);
    else if (!strcmp(key, "mem_cache")) cfg->mem_cache = boolean(value, 1);
    else if (!strcmp(key, "log_to_sd")) cfg->log_to_sd = boolean(value, 1);
    else if (!strcmp(key, "max_log_kb")) cfg->max_log_kb = log_limit(value);
}

lonk_switch_config lonk_config_parse(const char *bytes, size_t length) {
    const lonk_switch_config defaults = {0, 1, 0, 0, 1, 1, 256};
    lonk_switch_config cfg = defaults;
    if (!bytes || length > LONK_INI_MAX || memchr(bytes, 0, length)) return defaults;
    for (size_t pos = 0; pos < length;) {
        size_t start = pos;
        while (pos < length && bytes[pos] != '\n') ++pos;
        size_t n = pos - start;
        if (pos < length) ++pos;
        if (n > LONK_LINE_MAX) continue;
        char line[LONK_LINE_MAX + 1];
        memcpy(line, bytes + start, n);
        line[n] = 0;
        parse_line(&cfg, line);
    }
    return cfg;
}
