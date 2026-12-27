#ifndef STORAGE_H
#define STORAGE_H

#include "ps5_env.h"
#include "trophy_file.h"
#include <stddef.h>
#include <stdint.h>

#include <time.h>

#define STORAGE_BACKUP_ROOT "/data/ps5_trophy_unlocker_backups"

typedef struct {
    char user[16];
    char set[16];
    char ppsa[16];
    char platform[8];    /* "ps5" or "ps4" */
    char title[256];
    int earned;
    int total;
    int earned_plat;
    int earned_gold;
    int earned_silver;
    int earned_bronze;
    int total_plat;
    int total_gold;
    int total_silver;
    int total_bronze;
    int understood;
    int packs_fit;
    int on_psn;
    int has_original;
    int snapshot_count;
    int is_running;
    int has_platinum;
    int platinum_earned;
    uint64_t file_size;
    int64_t mtime;
    char problem[128];
    char report[256];
} game_summary_t;

typedef struct {
    char name[96];       /* folder name under backup root, e.g. "originals", "before_..." */
    char kind[24];       /* "original", "before", "backup", "imported", "uploaded", "snapshot" */
    char date[32];       /* formatted timestamp */
    char user[16];
    char set[16];
    char title[256];     /* human-readable game title (or summary of games for global snapshot) */
    char ppsa[16];
    char games_summary[256];
    uint64_t size;
    int64_t mtime;
    char sha256[65];
    int earned;
    int total;
    int understood;
    int on_psn;
    int file_count;      /* used when listing whole backup folders */
    int has_report;
} backup_snapshot_t;

typedef struct {
    char path[32];       /* e.g. "/mnt/usb0" */
    char label[16];      /* e.g. "USB0" */
    int mounted;
    int writable;
    int has_backups;
    int backup_files;
    uint64_t free_bytes;
    uint64_t total_bytes;
} usb_drive_t;

typedef struct {
    int total_files;
    int valid_files;
    int corrupt_files;
    int skipped_files;
    uint64_t total_bytes;
    char details[2048];
} backup_verify_t;

int storage_is_valid_user(const char *user);
int storage_is_valid_set(const char *set);
int storage_is_valid_snapshot(const char *name);
int storage_is_valid_usb_path(const char *path);

/* Returns malloc'd array of ps5_user_t, count in *out_count */
ps5_user_t *storage_list_users(size_t *out_count);

/* Returns malloc'd array of game_summary_t sorted by title */
game_summary_t *storage_list_games(const char *user, size_t *out_count, int *out_user_linked);

/* Loads a game's TRPTITLE.DAT, trophy names from TROPHY.UCP (optional lang), marks own unlocks, returns SHA-256 hex */
int storage_load_game_lang(const char *user, const char *set, const char *lang,
                           trophy_file_t *out_tf,
                           char out_title[256],
                           char out_ppsa[16],
                           char out_sha256[65],
                           char out_used_lang[32],
                           char out_langs[][32], size_t max_langs, size_t *out_lang_count,
                           int *out_has_original,
                           int *out_snapshot_count,
                           uint64_t *out_file_size,
                           int64_t *out_mtime,
                           char out_problem[128]);

int storage_load_game(const char *user, const char *set,
                      trophy_file_t *out_tf,
                      char out_title[256],
                      char out_sha256[65],
                      int *out_has_original,
                      char out_problem[128]);

/* Loads a game cover icon (trophy_id < 0) or trophy icon (trophy_id >= 0) */
int storage_load_icon(const char *set, int trophy_id,
                      uint8_t **out_data, size_t *out_len, const char **out_mime);
int storage_load_icon_platform(const char *set, const char *platform, int trophy_id,
                               uint8_t **out_data, size_t *out_len, const char **out_mime);

/* Unlocks selected trophies (or all if unlock_all != 0) safely with backups + verification */
int storage_unlock_game(const char *user, const char *set,
                        const int *ids, size_t id_count,
                        int unlock_all,
                        const char *expected_sha256,
                        int *out_unlocked_count,
                        int *out_here_mode,
                        char errbuf[256]);

/* Extended unlock with optional randomized date range or per-trophy Unix seconds timestamps. */
int storage_unlock_game_dates(const char *user, const char *set,
                              const int *ids, size_t id_count,
                              int unlock_all,
                              int randomize_dates,
                              uint64_t range_start_sec,
                              uint64_t range_end_sec,
                              const uint64_t *custom_unix_sec,
                              const char *expected_sha256,
                              int *out_unlocked_count,
                              int *out_here_mode,
                              char errbuf[256]);

/* Restores saved original TRPTITLE.DAT safely with verification */
int storage_restore_game(const char *user, const char *set, char errbuf[256]);

/* Backup snapshot manager */
backup_snapshot_t *storage_list_game_snapshots(const char *user, const char *set, size_t *out_count);
backup_snapshot_t *storage_list_all_snapshots(size_t *out_count);
void storage_backup_stats(uint64_t *out_total_bytes, int *out_snapshot_count, int *out_file_count, int *out_orig_count);
int storage_restore_snapshot(const char *user, const char *set, const char *snapshot, char errbuf[256]);
int storage_delete_snapshot(const char *snapshot, const char *user, const char *set, char errbuf[256]);
int storage_verify_backups(const char *snapshot_or_null, backup_verify_t *out_res);
uint8_t *storage_read_snapshot_report(const char *snapshot, size_t *out_len, char errbuf[256]);

/* Browser download / upload helpers */
uint8_t *storage_read_game_file(const char *user, const char *set, const char *snapshot_or_null,
                                size_t *out_len, char errbuf[256]);
int storage_upload_game_file(const char *user, const char *set,
                             const uint8_t *data, size_t len,
                             const char *expected_sha256,
                             int save_only,
                             char out_saved_snapshot[96],
                             char errbuf[256]);

/* Backs up all games for a user into a timestamped folder with report.txt */
int storage_backup_all(const char *user, char out_folder[512], int *out_count, char errbuf[256]);

/* USB backup & restore (/mnt/usb0 .. /mnt/usb7) */
usb_drive_t *storage_list_usb_drives(size_t *out_count);
backup_snapshot_t *storage_usb_list_snapshots(const char *usb_path, size_t *out_count);
int storage_usb_export(const char *usb_path, const char *mode,
                       const char *user, const char *snapshot,
                       char out_dest[512], int *out_files, uint64_t *out_bytes,
                       char errbuf[256]);
int storage_usb_import(const char *usb_path, const char *snapshot_or_null,
                       int *out_files, int *out_skipped, uint64_t *out_bytes,
                       char errbuf[256]);

/* Low-level helpers used by storage and unit tests */
uint8_t *storage_read_file(const char *path, size_t max_bytes, size_t *out_len);
int storage_write_verified(const char *path, const uint8_t *data, size_t len, int preserve_meta);

#endif
