#ifndef PS5_ENV_H
#define PS5_ENV_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
    char id_hex[16];        /* 8 hex chars matching /user/home/<id_hex> */
    int32_t user_id;        /* SceUserServiceUserId */
    char display_name[128]; /* Real PS5 display name (UTF-8), or id_hex fallback */
    int has_display_name;   /* 1 if resolved via UserService */
    int is_initial;         /* 1 if currently active/initial user */
    int has_np_account;     /* 1 if bound to a PSN account id != 0 */
    int has_psn_trophies;   /* 1 if any game has Earned && !Waiting trophies */
    int game_count;         /* number of PS5 trophy sets found */
} ps5_user_t;

void ps5_env_log_reset(void);
void ps5_env_log(const char *fmt, ...);
void ps5_env_set_proc_name(const char *name);
void ps5_env_kill_existing(const char *name);
void ps5_env_detach_stdio(void);

int ps5_env_init(void);
void ps5_env_shutdown(void);

int ps5_env_users_ready(void);
int ps5_env_get_initial_user(int32_t *out_uid);

/* Resolves display name and PSN-account flag for a user home folder (e.g. "10000000") */
void ps5_env_resolve_user(const char *id_hex, ps5_user_t *out_user);

/* Detects first non-loopback IPv4 address (or "127.0.0.1") */
void ps5_env_get_ip(char *buf, size_t len);

/* Sends a system toast notification on the PS5 */
void ps5_env_notify(const char *fmt, ...);

/* Attempts to open the PS5 web browser to url; returns 0 on success */
int ps5_env_launch_browser(const char *url);

/* Returns PS5 firmware hex (0 on host build) */
uint32_t ps5_env_fw_version(void);

/* Copies recent log lines into out (null-terminated); returns number of bytes written */
size_t ps5_env_read_logs(char *out, size_t max_len);

/* Checks running processes for PPSA title IDs or eboot.bin.
 * Returns 1 if a game/PPSA process is detected, 0 otherwise. */
int ps5_env_get_running_game(char out_ppsa[16], char out_name[64]);

/* Checks if the given PPSA title ID appears to be currently running. */
int ps5_env_is_game_running(const char *ppsa);

#endif
