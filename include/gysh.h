#ifndef GEYSEROS_GYSH_H
#define GEYSEROS_GYSH_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define GYSH_MAX_LINE     256
#define GYSH_HISTORY_MAX  24
#define GYSH_ENV_MAX      16

typedef enum gysh_color {
    GYSH_COL_DEFAULT = 0,
    GYSH_COL_PROMPT  = 1,
    GYSH_COL_ACCENT  = 2,
    GYSH_COL_OK      = 3,
    GYSH_COL_WARN    = 4,
    GYSH_COL_ERR     = 5,
    GYSH_COL_MUTED   = 6
} gysh_color_t;

typedef void (*gysh_output_fn)(void *userdata, const char *text, gysh_color_t col);
typedef void (*gysh_clear_fn)(void *userdata);

typedef struct gysh_env_var {
    bool used;
    char key[24];
    char val[64];
} gysh_env_var_t;

typedef struct gysh_session {
    int            cwd_idx;
    bool           in_emergency;
    bool           request_exit_emergency;
    bool           request_enter_emergency;
    char           history[GYSH_HISTORY_MAX][GYSH_MAX_LINE];
    int            history_count;
    gysh_env_var_t env[GYSH_ENV_MAX];
    gysh_output_fn out_fn;
    gysh_clear_fn  clear_fn;
    void          *userdata;
} gysh_session_t;

void        gysh_init(gysh_session_t *sh, bool in_emergency,
                      gysh_output_fn out_fn, gysh_clear_fn clear_fn, void *userdata);
void        gysh_print_banner(gysh_session_t *sh);
void        gysh_format_prompt(const gysh_session_t *sh, char *buf, size_t size);
void        gysh_execute(gysh_session_t *sh, const char *cmdline);
bool        gysh_tab_complete(gysh_session_t *sh, char *line, size_t max_len);
const char *gysh_getenv(const gysh_session_t *sh, const char *key);
bool        gysh_setenv(gysh_session_t *sh, const char *key, const char *val);

#endif /* GEYSEROS_GYSH_H */
