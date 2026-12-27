#include "storage.h"
#include "catalog.h"
#include "json_util.h"
#include "sha256.h"
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifndef _WIN32
#include <sys/statvfs.h>
#endif
#include <time.h>
#include <unistd.h>

typedef struct {
    char set[16];
    char ppsa[16];
    char title[256];
} title_map_entry_t;

static void format_time_str(time_t t, char *buf, size_t len) {
    struct tm tmv;
#if defined(_WIN32)
    gmtime_s(&tmv, &t);
#else
    localtime_r(&t, &tmv);
#endif
    strftime(buf, len, "%Y-%m-%d %H:%M:%S", &tmv);
}

static const char *snapshot_kind_of(const char *name) {
    if (!name) return "snapshot";
    if (strcmp(name, "originals") == 0) return "original";
    if (strncmp(name, "before_", 7) == 0) return "before";
    if (strncmp(name, "backup_", 7) == 0) return "backup";
    if (strncmp(name, "imported_", 9) == 0) return "imported";
    if (strncmp(name, "uploaded_", 9) == 0) return "uploaded";
    return "snapshot";
}

int storage_is_valid_snapshot(const char *name) {
    if (!name) return 0;
    size_t len = strlen(name);
    if (len == 0 || len > 95) return 0;
    if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) return 0;
    if (strstr(name, "..") != NULL) return 0;
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)name[i];
        if (!isalnum(c) && c != '_' && c != '-' && c != '.') return 0;
    }
    return 1;
}

int storage_is_valid_usb_path(const char *path) {
    if (!path || strlen(path) != 9) return 0;
    if (memcmp(path, "/mnt/usb", 8) != 0) return 0;
    return path[8] >= '0' && path[8] <= '7';
}

static void bytes_to_hex(const uint8_t *src, size_t n, char *dst) {
    static const char hex[] = "0123456789abcdef";
    for (size_t i = 0; i < n; i++) {
        dst[i * 2]     = hex[src[i] >> 4];
        dst[i * 2 + 1] = hex[src[i] & 0x0F];
    }
    dst[n * 2] = '\0';
}

int storage_is_valid_user(const char *user) {
    if (!user || strlen(user) != 8) return 0;
    for (int i = 0; i < 8; i++) {
        if (!isxdigit((unsigned char)user[i])) return 0;
    }
    return 1;
}

int storage_is_valid_set(const char *set) {
    if (!set || strlen(set) != 12) return 0;
    if (memcmp(set, "NPWR", 4) != 0) return 0;
    for (int i = 4; i < 9; i++) if (!isdigit((unsigned char)set[i])) return 0;
    if (set[9] != '_') return 0;
    if (!isdigit((unsigned char)set[10]) || !isdigit((unsigned char)set[11])) return 0;
    return 1;
}

static int file_exists(const char *path);
static title_map_entry_t *load_title_map(size_t *out_count);
static const char *lookup_title(const title_map_entry_t *map, size_t n, const char *set);
static const char *lookup_ppsa(const title_map_entry_t *map, size_t n, const char *set);

static int is_valid_ppsa(const char *name) {
    if (!name || strlen(name) != 9) return 0;
    if (memcmp(name, "PPSA", 4) != 0) return 0;
    for (int i = 4; i < 9; i++) if (!isdigit((unsigned char)name[i])) return 0;
    return 1;
}

static int mkdir_p(const char *path) {
    char tmp[512];
    size_t len = strlen(path);
    if (len == 0 || len >= sizeof(tmp)) return -1;
    memcpy(tmp, path, len + 1);
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            mkdir(tmp, 0755);
            *p = '/';
        }
    }
    if (mkdir(tmp, 0755) != 0 && errno != EEXIST) return -1;
    return 0;
}

uint8_t *storage_read_file(const char *path, size_t max_bytes, size_t *out_len) {
    *out_len = 0;
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;
    if (fseek(fp, 0, SEEK_END) != 0) { fclose(fp); return NULL; }
    long sz = ftell(fp);
    if (sz < 0 || (size_t)sz > max_bytes) { fclose(fp); return NULL; }
    if (fseek(fp, 0, SEEK_SET) != 0) { fclose(fp); return NULL; }

    uint8_t *buf = (uint8_t *)malloc((size_t)sz + 1);
    if (!buf) { fclose(fp); return NULL; }
    size_t rd = (sz > 0) ? fread(buf, 1, (size_t)sz, fp) : 0;
    fclose(fp);
    if (rd != (size_t)sz) { free(buf); return NULL; }
    buf[sz] = '\0';
    *out_len = (size_t)sz;
    return buf;
}

int storage_write_verified(const char *path, const uint8_t *data, size_t len, int preserve_meta) {
    struct stat st;
    int have_st = 0;
    if (preserve_meta && stat(path, &st) == 0) have_st = 1;

    FILE *fp = fopen(path, "wb");
    if (!fp) return -1;
    if (len > 0 && fwrite(data, 1, len, fp) != len) {
        fclose(fp);
        return -2;
    }
    if (fflush(fp) != 0) { fclose(fp); return -3; }
    int fd = fileno(fp);
    if (fd >= 0) fsync(fd);
    if (fclose(fp) != 0) return -4;

    if (have_st) {
        chmod(path, st.st_mode & 07777);
#ifndef _WIN32
        chown(path, st.st_uid, st.st_gid);
#endif
    }

    size_t blen = 0;
    uint8_t *back = storage_read_file(path, len + 1024, &blen);
    if (!back || blen != len || (len > 0 && memcmp(back, data, len) != 0)) {
        free(back);
        return -5;
    }
    free(back);
    return 0;
}

static void game_path(const char *user, const char *set, char *out, size_t out_len) {
    snprintf(out, out_len, "/user/home/%s/trophy2/nobackup/data/%s/TRPTITLE.DAT", user, set);
}

static void orig_backup_path(const char *user, const char *set, char *out, size_t out_len) {
    snprintf(out, out_len, "%s/originals/%s/%s/TRPTITLE.DAT", STORAGE_BACKUP_ROOT, user, set);
}

static void ucp_path(const char *set, char *out, size_t out_len) {
    snprintf(out, out_len, "/user/trophy2/nobackup/conf/%s/TROPHY.UCP", set);
}

static int file_exists(const char *path) {
    struct stat st;
    return stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

static void sanitize_slug(const char *src, char *dst, size_t max_len) {
    size_t j = 0;
    int prev_us = 1;
    if (src) {
        for (size_t i = 0; src[i] && j + 1 < max_len; i++) {
            unsigned char c = (unsigned char)src[i];
            if (isalnum(c)) {
                dst[j++] = (char)c;
                prev_us = 0;
            } else if (!prev_us && j + 1 < max_len) {
                dst[j++] = '_';
                prev_us = 1;
            }
        }
    }
    while (j > 0 && dst[j - 1] == '_') j--;
    dst[j] = '\0';
}

static void write_backup_meta(const char *dir, const char *user, const char *set,
                              const char *title, const char *ppsa,
                              const uint8_t *data, size_t len) {
    int earned = 0, total = 0;
    trophy_file_t tf;
    if (trophy_file_parse(&tf, data, len) == 0) {
        total = (int)tf.count;
        for (size_t i = 0; i < tf.count; i++) if (tf.trophies[i].earned) earned++;
    }
    trophy_file_free(&tf);

    char ts[32] = "";
    format_time_str(time(NULL), ts, sizeof(ts));
    const char *use_title = (title && title[0]) ? title : set;

    strbuf_t jb;
    sb_init(&jb);
    sb_append(&jb, "{\"title\":");
    sb_append_json_str(&jb, use_title);
    sb_append(&jb, ",\"set\":");
    sb_append_json_str(&jb, set);
    sb_append(&jb, ",\"ppsa\":");
    sb_append_json_str(&jb, ppsa ? ppsa : "");
    sb_append(&jb, ",\"platform\":\"ps5\",\"user\":");
    sb_append_json_str(&jb, user);
    sb_appendf(&jb, ",\"earned\":%d,\"total\":%d,\"date\":", earned, total);
    sb_append_json_str(&jb, ts);
    sb_append(&jb, "}\n");

    char mp[640], gp[640];
    snprintf(mp, sizeof(mp), "%s/meta.json", dir);
    if (jb.data) storage_write_verified(mp, (const uint8_t *)jb.data, jb.len, 0);
    sb_free(&jb);

    char info[512];
    int n = snprintf(info, sizeof(info),
                     "Game: %s\r\nTrophy Set: %s\r\nTitle ID: %s\r\nUser: %s\r\nTrophies: %d / %d\r\nSaved: %s\r\n",
                     use_title, set, (ppsa && ppsa[0]) ? ppsa : "-", user, earned, total, ts);
    if (n > 0) {
        snprintf(gp, sizeof(gp), "%s/GAME_INFO.txt", dir);
        storage_write_verified(gp, (const uint8_t *)info, (size_t)n, 0);
    }
}

static int save_copy_to_dir(const char *base_dir, const char *user, const char *set,
                            const uint8_t *data, size_t len) {
    char dir[512], file[600];
    snprintf(dir, sizeof(dir), "%s/%s/%s", base_dir, user, set);
    if (mkdir_p(dir) != 0) return -1;
    snprintf(file, sizeof(file), "%s/TRPTITLE.DAT", dir);
    if (storage_write_verified(file, data, len, 0) != 0) return -2;

    size_t tmap_n = 0;
    title_map_entry_t *tmap = load_title_map(&tmap_n);
    const char *title = lookup_title(tmap, tmap_n, set);
    const char *ppsa = lookup_ppsa(tmap, tmap_n, set);
    write_backup_meta(dir, user, set, title, ppsa, data, len);
    free(tmap);
    return 0;
}

static void format_timestamp_dir(char *buf, size_t len) {
    time_t now = time(NULL);
    struct tm tmv;
#if defined(_WIN32)
    gmtime_s(&tmv, &now);
#else
    localtime_r(&now, &tmv);
#endif
    strftime(buf, len, "%Y-%m-%d_%H-%M-%S", &tmv);
}

static title_map_entry_t *load_title_map(size_t *out_count) {
    *out_count = 0;
    DIR *dir = opendir("/system_data/priv/appmeta");
    if (!dir) return NULL;

    size_t cap = 32, count = 0;
    title_map_entry_t *map = (title_map_entry_t *)calloc(cap, sizeof(title_map_entry_t));
    if (!map) { closedir(dir); return NULL; }

    struct dirent *de;
    while ((de = readdir(dir)) != NULL) {
        if (!is_valid_ppsa(de->d_name)) continue;

        char p[512];
        snprintf(p, sizeof(p), "/system_data/priv/appmeta/%s/trophy2/npbind.dat", de->d_name);
        size_t blen = 0;
        uint8_t *bind = storage_read_file(p, 1u << 16, &blen);
        if (!bind) continue;

        char set[16];
        int ok = npbind_extract_set(bind, blen, set);
        free(bind);
        if (ok != 0) continue;

        snprintf(p, sizeof(p), "/system_data/priv/appmeta/%s/param.json", de->d_name);
        size_t plen = 0;
        uint8_t *param = storage_read_file(p, 1u << 20, &plen);
        if (!param) {
            snprintf(p, sizeof(p), "/user/appmeta/%s/param.json", de->d_name);
            param = storage_read_file(p, 1u << 20, &plen);
        }

        char *title = NULL;
        if (param) {
            title = param_json_title(param, plen);
            free(param);
        }

        if (count == cap) {
            size_t ncap = cap * 2;
            title_map_entry_t *nm = (title_map_entry_t *)realloc(map, ncap * sizeof(title_map_entry_t));
            if (!nm) { free(title); break; }
            map = nm;
            cap = ncap;
        }
        snprintf(map[count].set, sizeof(map[count].set), "%s", set);
        snprintf(map[count].ppsa, sizeof(map[count].ppsa), "%s", de->d_name);
        snprintf(map[count].title, sizeof(map[count].title), "%s", title ? title : de->d_name);
        free(title);
        count++;
    }
    closedir(dir);
    *out_count = count;
    return map;
}

static const char *lookup_title(const title_map_entry_t *map, size_t n, const char *set) {
    for (size_t i = 0; i < n; i++) {
        if (strcmp(map[i].set, set) == 0) return map[i].title;
    }
    return set;
}

static const char *lookup_ppsa(const title_map_entry_t *map, size_t n, const char *set) {
    for (size_t i = 0; i < n; i++) {
        if (strcmp(map[i].set, set) == 0) return map[i].ppsa;
    }
    return "";
}

static int count_game_snapshots_quick(const char *user, const char *set) {
    DIR *dir = opendir(STORAGE_BACKUP_ROOT);
    if (!dir) return 0;
    int count = 0;
    struct dirent *de;
    while ((de = readdir(dir)) != NULL) {
        if (!storage_is_valid_snapshot(de->d_name)) continue;
        char fp[768];
        snprintf(fp, sizeof(fp), "%s/%s/%s/%s/TRPTITLE.DAT", STORAGE_BACKUP_ROOT, de->d_name, user, set);
        if (file_exists(fp)) count++;
    }
    closedir(dir);
    return count;
}

static int cmp_game_title(const void *a, const void *b) {
    const game_summary_t *ga = (const game_summary_t *)a;
    const game_summary_t *gb = (const game_summary_t *)b;
    return strcasecmp(ga->title, gb->title);
}

static int cmp_user_display(const void *a, const void *b) {
    const ps5_user_t *ua = (const ps5_user_t *)a;
    const ps5_user_t *ub = (const ps5_user_t *)b;
    if (ua->is_initial != ub->is_initial) return ub->is_initial - ua->is_initial;
    if (ua->game_count != ub->game_count && (ua->game_count == 0 || ub->game_count == 0)) {
        return (ub->game_count > 0) - (ua->game_count > 0);
    }
    return strcasecmp(ua->display_name, ub->display_name);
}

static void probe_user_trophies(ps5_user_t *u) {
    char p[512];
    snprintf(p, sizeof(p), "/user/home/%s/trophy2/nobackup/data", u->id_hex);
    DIR *dir = opendir(p);
    if (!dir) return;

    struct dirent *de;
    while ((de = readdir(dir)) != NULL) {
        if (!storage_is_valid_set(de->d_name)) continue;
        char fp[600];
        game_path(u->id_hex, de->d_name, fp, sizeof(fp));
        if (!file_exists(fp)) continue;
        u->game_count++;
        if (!u->has_psn_trophies) {
            size_t len = 0;
            uint8_t *raw = storage_read_file(fp, 2u << 20, &len);
            if (raw) {
                trophy_file_t tf;
                if (trophy_file_parse(&tf, raw, len) == 0 && tf.on_psn) {
                    u->has_psn_trophies = 1;
                }
                trophy_file_free(&tf);
                free(raw);
            }
        }
    }
    closedir(dir);
}

ps5_user_t *storage_list_users(size_t *out_count) {
    *out_count = 0;
    DIR *dir = opendir("/user/home");
    if (!dir) return NULL;

    size_t cap = 16, count = 0;
    ps5_user_t *users = (ps5_user_t *)calloc(cap, sizeof(ps5_user_t));
    if (!users) { closedir(dir); return NULL; }

    struct dirent *de;
    while ((de = readdir(dir)) != NULL) {
        if (!storage_is_valid_user(de->d_name)) continue;
        char hp[256];
        struct stat st;
        snprintf(hp, sizeof(hp), "/user/home/%s", de->d_name);
        if (stat(hp, &st) != 0 || !S_ISDIR(st.st_mode)) continue;

        if (count == cap) {
            size_t ncap = cap * 2;
            ps5_user_t *nu = (ps5_user_t *)realloc(users, ncap * sizeof(ps5_user_t));
            if (!nu) break;
            users = nu;
            cap = ncap;
        }
        ps5_env_resolve_user(de->d_name, &users[count]);
        probe_user_trophies(&users[count]);
        count++;
    }
    closedir(dir);

    if (count > 1) qsort(users, count, sizeof(ps5_user_t), cmp_user_display);
    *out_count = count;
    return users;
}

game_summary_t *storage_list_games(const char *user, size_t *out_count, int *out_user_linked) {
    *out_count = 0;
    if (out_user_linked) *out_user_linked = 0;
    if (!storage_is_valid_user(user)) return NULL;

    char base[256];
    snprintf(base, sizeof(base), "/user/home/%s/trophy2/nobackup/data", user);
    DIR *dir = opendir(base);

    size_t tmap_n = 0;
    title_map_entry_t *tmap = dir ? load_title_map(&tmap_n) : NULL;

    size_t cap = 32, count = 0;
    game_summary_t *list = (game_summary_t *)calloc(cap, sizeof(game_summary_t));
    if (!list) { free(tmap); if (dir) closedir(dir); return NULL; }

    struct dirent *de;
    while (dir && (de = readdir(dir)) != NULL) {
        if (!storage_is_valid_set(de->d_name)) continue;

        if (count == cap) {
            size_t ncap = cap * 2;
            game_summary_t *nl = (game_summary_t *)realloc(list, ncap * sizeof(game_summary_t));
            if (!nl) break;
            list = nl;
            cap = ncap;
        }

        game_summary_t *g = &list[count++];
        memset(g, 0, sizeof(*g));
        snprintf(g->user, sizeof(g->user), "%s", user);
        snprintf(g->set, sizeof(g->set), "%s", de->d_name);
        snprintf(g->platform, sizeof(g->platform), "ps5");
        snprintf(g->ppsa, sizeof(g->ppsa), "%s", lookup_ppsa(tmap, tmap_n, de->d_name));
        snprintf(g->title, sizeof(g->title), "%s", lookup_title(tmap, tmap_n, de->d_name));

        char gp[512], op[512];
        game_path(user, de->d_name, gp, sizeof(gp));
        orig_backup_path(user, de->d_name, op, sizeof(op));
        g->has_original = file_exists(op);
        g->snapshot_count = count_game_snapshots_quick(user, de->d_name);
        if (g->ppsa[0]) g->is_running = ps5_env_is_game_running(g->ppsa);

        struct stat st;
        if (stat(gp, &st) == 0) {
            g->file_size = (uint64_t)st.st_size;
            g->mtime = (int64_t)st.st_mtime;
        }

        size_t dlen = 0;
        uint8_t *raw = storage_read_file(gp, 2u << 20, &dlen);
        if (!raw) {
            snprintf(g->problem, sizeof(g->problem), "No trophy file");
            continue;
        }

        trophy_file_t tf;
        trophy_file_parse(&tf, raw, dlen);
        free(raw);

        g->understood = tf.understood;
        g->packs_fit = tf.packs_fit;
        g->on_psn = tf.on_psn;
        g->total = (int)tf.count;
        for (size_t i = 0; i < tf.count; i++) {
            int gr = tf.trophies[i].grade;
            int e = tf.trophies[i].earned;
            if (gr == 1) { g->total_plat++; g->has_platinum = 1; if (e) { g->earned_plat++; g->platinum_earned = 1; } }
            else if (gr == 2) { g->total_gold++; if (e) g->earned_gold++; }
            else if (gr == 3) { g->total_silver++; if (e) g->earned_silver++; }
            else if (gr == 4) { g->total_bronze++; if (e) g->earned_bronze++; }
            if (e) g->earned++;
        }
        if (tf.on_psn && out_user_linked) *out_user_linked = 1;
        if (!tf.understood) {
            snprintf(g->problem, sizeof(g->problem), "%s",
                     tf.count > 0 ? "Readable, but the layout differs" : "Not understood");
        }
        snprintf(g->report, sizeof(g->report), "%s", tf.report);
        trophy_file_free(&tf);
    }

    if (dir) closedir(dir);
    free(tmap);

    if (count > 1) qsort(list, count, sizeof(game_summary_t), cmp_game_title);
    *out_count = count;
    return list;
}

static int user_has_any_psn_trophy(const char *user) {
    char base[256];
    snprintf(base, sizeof(base), "/user/home/%s/trophy2/nobackup/data", user);
    DIR *dir = opendir(base);
    if (!dir) return 0;

    int linked = 0;
    struct dirent *de;
    while ((de = readdir(dir)) != NULL && !linked) {
        if (!storage_is_valid_set(de->d_name)) continue;
        char gp[512];
        game_path(user, de->d_name, gp, sizeof(gp));
        size_t len = 0;
        uint8_t *raw = storage_read_file(gp, 2u << 20, &len);
        if (!raw) continue;
        trophy_file_t tf;
        if (trophy_file_parse(&tf, raw, len) == 0 && tf.on_psn) linked = 1;
        trophy_file_free(&tf);
        free(raw);
    }
    closedir(dir);
    return linked;
}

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
                           char out_problem[128]) {
    memset(out_tf, 0, sizeof(*out_tf));
    out_title[0] = '\0';
    if (out_ppsa) out_ppsa[0] = '\0';
    out_sha256[0] = '\0';
    if (out_used_lang) out_used_lang[0] = '\0';
    if (out_lang_count) *out_lang_count = 0;
    out_problem[0] = '\0';
    if (out_has_original) *out_has_original = 0;
    if (out_snapshot_count) *out_snapshot_count = 0;
    if (out_file_size) *out_file_size = 0;
    if (out_mtime) *out_mtime = 0;

    if (!storage_is_valid_user(user) || !storage_is_valid_set(set)) {
        snprintf(out_problem, 128, "Invalid user or game id");
        return -1;
    }

    size_t tmap_n = 0;
    title_map_entry_t *tmap = load_title_map(&tmap_n);
    snprintf(out_title, 256, "%s", lookup_title(tmap, tmap_n, set));
    if (out_ppsa) snprintf(out_ppsa, 16, "%s", lookup_ppsa(tmap, tmap_n, set));
    free(tmap);

    char gp[512], op[512], up[512];
    game_path(user, set, gp, sizeof(gp));
    orig_backup_path(user, set, op, sizeof(op));
    ucp_path(set, up, sizeof(up));

    if (out_has_original) *out_has_original = file_exists(op);
    if (out_snapshot_count) *out_snapshot_count = count_game_snapshots_quick(user, set);

    struct stat st;
    if (stat(gp, &st) == 0) {
        if (out_file_size) *out_file_size = (uint64_t)st.st_size;
        if (out_mtime) *out_mtime = (int64_t)st.st_mtime;
    }

    size_t len = 0;
    uint8_t *raw = storage_read_file(gp, 2u << 20, &len);
    if (!raw) {
        snprintf(out_problem, 128, "No trophy file");
        return -2;
    }

    uint8_t digest[32];
    sha256_compute(raw, len, digest);
    bytes_to_hex(digest, 32, out_sha256);

    trophy_file_parse(out_tf, raw, len);
    free(raw);

    if (!out_tf->understood) {
        snprintf(out_problem, 128, "%s",
                 out_tf->count > 0 ? "Readable, but the layout differs" : "Not understood");
    }

    if (out_langs && max_langs > 0 && out_lang_count) {
        *out_lang_count = catalog_list_languages(up, out_langs, max_langs);
    }

    if (out_tf->count > 0) {
        catalog_load_names_lang(out_tf, up, lang, out_used_lang);
    }

    if (file_exists(op)) {
        size_t olen = 0;
        uint8_t *orig = storage_read_file(op, 2u << 20, &olen);
        if (orig) {
            trophy_file_mark_own(out_tf, orig, olen);
            free(orig);
        }
    }

    return 0;
}

int storage_load_game(const char *user, const char *set,
                      trophy_file_t *out_tf,
                      char out_title[256],
                      char out_sha256[65],
                      int *out_has_original,
                      char out_problem[128]) {
    return storage_load_game_lang(user, set, NULL, out_tf, out_title, NULL, out_sha256,
                                  NULL, NULL, 0, NULL, out_has_original, NULL, NULL, NULL, out_problem);
}

int storage_load_icon_platform(const char *set, const char *platform, int trophy_id,
                               uint8_t **out_data, size_t *out_len, const char **out_mime) {
    (void)platform;
    return storage_load_icon(set, trophy_id, out_data, out_len, out_mime);
}

int storage_load_icon(const char *set, int trophy_id,
                      uint8_t **out_data, size_t *out_len, const char **out_mime) {
    if (out_data) *out_data = NULL;
    if (out_len) *out_len = 0;
    if (out_mime) *out_mime = "image/png";
    if (!storage_is_valid_set(set) || !out_data || !out_len) return -1;

    if (trophy_id < 0) {
        /* Try game cover icon from appmeta first */
        size_t tmap_n = 0;
        title_map_entry_t *tmap = load_title_map(&tmap_n);
        char ppsa[16] = "";
        snprintf(ppsa, sizeof(ppsa), "%s", lookup_ppsa(tmap, tmap_n, set));
        free(tmap);

        if (ppsa[0]) {
            char paths[2][256];
            snprintf(paths[0], sizeof(paths[0]), "/system_data/priv/appmeta/%s/icon0.png", ppsa);
            snprintf(paths[1], sizeof(paths[1]), "/user/appmeta/%s/icon0.png", ppsa);
            for (int i = 0; i < 2; i++) {
                size_t len = 0;
                uint8_t *buf = storage_read_file(paths[i], 4u << 20, &len);
                if (buf && len >= 8) {
                    if (buf[0] == 0x89 && buf[1] == 'P' && buf[2] == 'N' && buf[3] == 'G') {
                        *out_data = buf; *out_len = len; *out_mime = "image/png"; return 0;
                    }
                    if (buf[0] == 0xFF && buf[1] == 0xD8 && buf[2] == 0xFF) {
                        *out_data = buf; *out_len = len; *out_mime = "image/jpeg"; return 0;
                    }
                    free(buf);
                } else {
                    free(buf);
                }
            }
        }
    }

    char up[512];
    ucp_path(set, up, sizeof(up));
    return catalog_extract_icon(up, trophy_id, out_data, out_len, out_mime);
}

static int replace_with_backup(const char *user, const char *set,
                               const uint8_t *now, size_t now_len,
                               const uint8_t *fresh, size_t fresh_len,
                               char errbuf[256]) {
    char gp[512], op[512], orig_root[512], before_root[512], ts[64];
    game_path(user, set, gp, sizeof(gp));
    orig_backup_path(user, set, op, sizeof(op));

    snprintf(orig_root, sizeof(orig_root), "%s/originals", STORAGE_BACKUP_ROOT);
    if (!file_exists(op)) {
        if (save_copy_to_dir(orig_root, user, set, now, now_len) != 0) {
            snprintf(errbuf, 256, "Failed to save original backup to %s.", orig_root);
            return -1;
        }
    }

    format_timestamp_dir(ts, sizeof(ts));
    size_t tmap_n = 0;
    title_map_entry_t *tmap = load_title_map(&tmap_n);
    char slug[48] = "";
    sanitize_slug(lookup_title(tmap, tmap_n, set), slug, sizeof(slug));
    free(tmap);
    if (slug[0]) snprintf(before_root, sizeof(before_root), "%s/before_%s_%s", STORAGE_BACKUP_ROOT, slug, ts);
    else snprintf(before_root, sizeof(before_root), "%s/before_%s_%s", STORAGE_BACKUP_ROOT, set, ts);
    if (save_copy_to_dir(before_root, user, set, now, now_len) != 0) {
        snprintf(errbuf, 256, "Failed to save pre-change backup to %s.", before_root);
        return -2;
    }

    int write_ok = 0;
    for (int n = 0; n < 3; n++) {
        if (storage_write_verified(gp, fresh, fresh_len, 1) == 0) {
            write_ok = 1;
            break;
        }
    }
    if (write_ok) return 0;

    int back_ok = 0;
    for (int n = 0; n < 3; n++) {
        if (storage_write_verified(gp, now, now_len, 1) == 0) {
            back_ok = 1;
            break;
        }
    }
    if (back_ok) {
        snprintf(errbuf, 256, "Write verification failed. The old file is back in place, nothing was changed.");
    } else {
        snprintf(errbuf, 256, "IMPORTANT: Write failed and the old file could not be restored. Do not start the game — press Restore original.");
    }
    return -3;
}

int storage_unlock_game(const char *user, const char *set,
                        const int *ids, size_t id_count,
                        int unlock_all,
                        const char *expected_sha256,
                        int *out_unlocked_count,
                        int *out_here_mode,
                        char errbuf[256]) {
    return storage_unlock_game_dates(user, set, ids, id_count, unlock_all,
                                     0, 0, 0, NULL, expected_sha256,
                                     out_unlocked_count, out_here_mode, errbuf);
}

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
                              char errbuf[256]) {
    if (out_unlocked_count) *out_unlocked_count = 0;
    if (out_here_mode) *out_here_mode = 0;
    errbuf[0] = '\0';

    if (!storage_is_valid_user(user) || !storage_is_valid_set(set)) {
        snprintf(errbuf, 256, "Invalid user or game id.");
        return -1;
    }

    char gp[512];
    game_path(user, set, gp, sizeof(gp));

    size_t now_len = 0;
    uint8_t *now = storage_read_file(gp, 2u << 20, &now_len);
    if (!now) {
        snprintf(errbuf, 256, "Could not read TRPTITLE.DAT.");
        return -2;
    }

    if (expected_sha256 && strlen(expected_sha256) == 64) {
        uint8_t digest[32];
        char hex[65];
        sha256_compute(now, now_len, digest);
        bytes_to_hex(digest, 32, hex);
        if (strcasecmp(hex, expected_sha256) != 0) {
            free(now);
            snprintf(errbuf, 256, "The trophy file changed on the PS5 since it was read. Close the game, refresh and try again.");
            return -3;
        }
    }

    trophy_file_t tf;
    trophy_file_parse(&tf, now, now_len);

    int all_ids[TRP_MAX_TROPHIES];
    uint64_t per_usec[TRP_MAX_TROPHIES];
    memset(per_usec, 0, sizeof(per_usec));
    size_t use_count = id_count;
    const int *use_ids = ids;
    const uint64_t *use_dates = NULL;
    static const uint64_t UNIX_EPOCH_USEC = 62135596800000000ULL;

    if (unlock_all) {
        use_count = 0;
        for (size_t i = 0; i < tf.count && use_count < TRP_MAX_TROPHIES; i++) {
            if (!tf.trophies[i].earned) all_ids[use_count++] = tf.trophies[i].id;
        }
        use_ids = all_ids;
        if (use_count == 0) {
            trophy_file_free(&tf);
            free(now);
            snprintf(errbuf, 256, "Everything in this game is already unlocked.");
            return -4;
        }
    } else if (id_count == 0) {
        trophy_file_free(&tf);
        free(now);
        snprintf(errbuf, 256, "Select at least one locked trophy first.");
        return -4;
    }

    if (randomize_dates) {
        uint64_t rstart = range_start_sec > 0 ? (UNIX_EPOCH_USEC + range_start_sec * 1000000ULL) : 0;
        uint64_t rend = range_end_sec > 0 ? (UNIX_EPOCH_USEC + range_end_sec * 1000000ULL) : 0;
        trophy_generate_random_dates(&tf, use_ids, use_count, rstart, rend, per_usec);
        use_dates = per_usec;
    } else if (!unlock_all && custom_unix_sec) {
        int any = 0;
        for (size_t i = 0; i < use_count && i < TRP_MAX_TROPHIES; i++) {
            if (custom_unix_sec[i] > 0) {
                per_usec[i] = UNIX_EPOCH_USEC + custom_unix_sec[i] * 1000000ULL;
                any = 1;
            }
        }
        if (any) use_dates = per_usec;
    }

    int here = user_has_any_psn_trophy(user);
    if (out_here_mode) *out_here_mode = here;

    uint8_t *fresh = NULL;
    size_t fresh_len = 0;
    int changed = trophy_file_unlock_dates(&tf, use_ids, use_count, use_dates,
                                           trophy_now_utc_usec(), here,
                                           &fresh, &fresh_len, errbuf, 256);
    trophy_file_free(&tf);

    if (changed <= 0 || !fresh) {
        free(fresh);
        free(now);
        return -5;
    }

    int rc = replace_with_backup(user, set, now, now_len, fresh, fresh_len, errbuf);
    free(now);
    free(fresh);
    if (rc != 0) return rc;

    if (out_unlocked_count) *out_unlocked_count = changed;
    return 0;
}

int storage_restore_game(const char *user, const char *set, char errbuf[256]) {
    errbuf[0] = '\0';
    if (!storage_is_valid_user(user) || !storage_is_valid_set(set)) {
        snprintf(errbuf, 256, "Invalid user or game id.");
        return -1;
    }

    char gp[512], op[512];
    game_path(user, set, gp, sizeof(gp));
    orig_backup_path(user, set, op, sizeof(op));

    size_t olen = 0;
    uint8_t *orig = storage_read_file(op, 2u << 20, &olen);
    if (!orig) {
        snprintf(errbuf, 256, "No saved original backup found for this game.");
        return -2;
    }

    trophy_file_t f;
    trophy_file_parse(&f, orig, olen);
    int ok = f.understood;
    trophy_file_free(&f);
    if (!ok) {
        free(orig);
        snprintf(errbuf, 256, "The saved original is damaged, so it was not used.");
        return -3;
    }

    size_t now_len = 0;
    uint8_t *now = storage_read_file(gp, 2u << 20, &now_len);
    if (!now) {
        free(orig);
        snprintf(errbuf, 256, "Could not read current TRPTITLE.DAT.");
        return -4;
    }

    int rc = replace_with_backup(user, set, now, now_len, orig, olen, errbuf);
    free(now);
    free(orig);
    return rc;
}

int storage_backup_all(const char *user, char out_folder[512], int *out_count, char errbuf[256]) {
    if (out_count) *out_count = 0;
    out_folder[0] = '\0';
    errbuf[0] = '\0';

    if (!storage_is_valid_user(user)) {
        snprintf(errbuf, 256, "Invalid user id.");
        return -1;
    }

    size_t gcount = 0;
    game_summary_t *games = storage_list_games(user, &gcount, NULL);
    if (!games || gcount == 0) {
        free(games);
        snprintf(errbuf, 256, "No trophy files found for this user.");
        return -2;
    }

    char ts[64];
    format_timestamp_dir(ts, sizeof(ts));
    snprintf(out_folder, 512, "%s/backup_%s", STORAGE_BACKUP_ROOT, ts);
    if (mkdir_p(out_folder) != 0) {
        free(games);
        snprintf(errbuf, 256, "Could not create backup folder %s.", out_folder);
        return -3;
    }

    ps5_user_t uinfo;
    ps5_env_resolve_user(user, &uinfo);

    strbuf_t report;
    sb_init(&report);
    sb_appendf(&report, "PS5 Trophy Unlocker Payload Backup\r\n");
    sb_appendf(&report, "User: %s (%s)\r\n", uinfo.display_name, uinfo.id_hex);
    sb_appendf(&report, "Timestamp: %s\r\n\r\n", ts);

    int saved = 0;
    for (size_t i = 0; i < gcount; i++) {
        if (strcmp(games[i].platform, "ps4") == 0) continue;
        char gp[512];
        game_path(user, games[i].set, gp, sizeof(gp));
        size_t len = 0;
        uint8_t *raw = storage_read_file(gp, 2u << 20, &len);
        if (!raw) continue;
        if (save_copy_to_dir(out_folder, user, games[i].set, raw, len) == 0) {
            saved++;
            sb_appendf(&report, "%s (%s): %s, %s\r\n",
                       games[i].set, games[i].title,
                       games[i].problem[0] ? games[i].problem : "OK",
                       games[i].report);
        }
        free(raw);
    }
    free(games);

    char rp[600];
    snprintf(rp, sizeof(rp), "%s/report.txt", out_folder);
    if (report.data) {
        storage_write_verified(rp, (const uint8_t *)report.data, report.len, 0);
    }
    sb_free(&report);

    if (out_count) *out_count = saved;
    return 0;
}

/* ==================== Backup Snapshot Manager ==================== */

static int cmp_snapshot_desc(const void *a, const void *b) {
    const backup_snapshot_t *sa = (const backup_snapshot_t *)a;
    const backup_snapshot_t *sb = (const backup_snapshot_t *)b;
    int oa = (strcmp(sa->kind, "original") == 0);
    int ob = (strcmp(sb->kind, "original") == 0);
    if (oa != ob) return ob - oa; /* originals first */
    if (sa->mtime != sb->mtime) return (sb->mtime > sa->mtime) ? 1 : -1;
    return strcasecmp(sb->name, sa->name);
}

static void fill_snapshot_file_info(backup_snapshot_t *s, const char *file_path) {
    struct stat st;
    if (stat(file_path, &st) == 0) {
        s->size = (uint64_t)st.st_size;
        s->mtime = (int64_t)st.st_mtime;
        format_time_str(st.st_mtime, s->date, sizeof(s->date));
    }

    size_t len = 0;
    uint8_t *raw = storage_read_file(file_path, 2u << 20, &len);
    if (!raw) return;

    uint8_t digest[32];
    sha256_compute(raw, len, digest);
    bytes_to_hex(digest, 32, s->sha256);

    trophy_file_t tf;
    trophy_file_parse(&tf, raw, len);
    free(raw);

    s->understood = tf.understood;
    s->on_psn = tf.on_psn;
    s->total = (int)tf.count;
    s->earned = 0;
    for (size_t i = 0; i < tf.count; i++) {
        if (tf.trophies[i].earned) s->earned++;
    }
    trophy_file_free(&tf);
}

static void read_meta_title(const char *dat_path, const title_map_entry_t *tmap, size_t tmap_n,
                            const char *set, char out_title[256], char out_ppsa[16]) {
    out_title[0] = '\0';
    if (out_ppsa) out_ppsa[0] = '\0';

    char mpath[800];
    snprintf(mpath, sizeof(mpath), "%s", dat_path);
    char *slash = strrchr(mpath, '/');
    if (slash) {
        snprintf(slash + 1, sizeof(mpath) - (size_t)(slash + 1 - mpath), "meta.json");
        size_t mlen = 0;
        uint8_t *mbuf = storage_read_file(mpath, 16384, &mlen);
        if (mbuf) {
            jval_t *root = json_parse((const char *)mbuf, mlen);
            if (root) {
                const char *t = json_str(json_get(root, "title"));
                const char *p = json_str(json_get(root, "ppsa"));
                if (t && t[0]) snprintf(out_title, 256, "%s", t);
                if (out_ppsa && p && p[0]) snprintf(out_ppsa, 16, "%s", p);
                json_free(root);
            }
            free(mbuf);
        }
    }
    if (!out_title[0] && tmap) {
        snprintf(out_title, 256, "%s", lookup_title(tmap, tmap_n, set));
    }
    if (out_ppsa && !out_ppsa[0] && tmap) {
        snprintf(out_ppsa, 16, "%s", lookup_ppsa(tmap, tmap_n, set));
    }
    if (!out_title[0] && set) snprintf(out_title, 256, "%s", set);
}

static void collect_snapshot_games_summary(const char *root, const title_map_entry_t *tmap, size_t tmap_n,
                                           int *out_files, uint64_t *out_bytes,
                                           char summary[256], int *shown, int depth) {
    if (depth > 4) return;
    DIR *dir = opendir(root);
    if (!dir) return;
    struct dirent *de;
    while ((de = readdir(dir)) != NULL) {
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) continue;
        char p[768];
        snprintf(p, sizeof(p), "%s/%s", root, de->d_name);
        struct stat st;
        if (stat(p, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            collect_snapshot_games_summary(p, tmap, tmap_n, out_files, out_bytes, summary, shown, depth + 1);
        } else if (S_ISREG(st.st_mode) && strcmp(de->d_name, "TRPTITLE.DAT") == 0) {
            if (out_files) (*out_files)++;
            if (out_bytes) (*out_bytes) += (uint64_t)st.st_size;
            if (summary && shown) {
                /* Extract NPWRxxxxx_xx parent dir name */
                char set[32] = "";
                const char *sl = strrchr(root, '/');
                if (sl) snprintf(set, sizeof(set), "%s", sl + 1);
                char title[256], ppsa[16];
                read_meta_title(p, tmap, tmap_n, set, title, ppsa);
                if (*shown < 3) {
                    size_t slen = strlen(summary);
                    if (slen > 0 && slen + 2 < 256) { strncat(summary, ", ", 255 - slen); slen += 2; }
                    if (slen + 4 < 256) strncat(summary, title, 255 - slen);
                }
                (*shown)++;
            }
        }
    }
    closedir(dir);
}

backup_snapshot_t *storage_list_game_snapshots(const char *user, const char *set, size_t *out_count) {
    *out_count = 0;
    if (!storage_is_valid_user(user) || !storage_is_valid_set(set)) return NULL;

    DIR *dir = opendir(STORAGE_BACKUP_ROOT);
    if (!dir) return NULL;

    size_t tmap_n = 0;
    title_map_entry_t *tmap = load_title_map(&tmap_n);

    size_t cap = 16, count = 0;
    backup_snapshot_t *list = (backup_snapshot_t *)calloc(cap, sizeof(backup_snapshot_t));
    if (!list) { free(tmap); closedir(dir); return NULL; }

    struct dirent *de;
    while ((de = readdir(dir)) != NULL) {
        if (!storage_is_valid_snapshot(de->d_name)) continue;
        char fp[768];
        snprintf(fp, sizeof(fp), "%s/%s/%s/%s/TRPTITLE.DAT", STORAGE_BACKUP_ROOT, de->d_name, user, set);
        if (!file_exists(fp)) continue;

        if (count == cap) {
            size_t ncap = cap * 2;
            backup_snapshot_t *nl = (backup_snapshot_t *)realloc(list, ncap * sizeof(backup_snapshot_t));
            if (!nl) break;
            list = nl;
            cap = ncap;
        }
        backup_snapshot_t *s = &list[count++];
        memset(s, 0, sizeof(*s));
        snprintf(s->name, sizeof(s->name), "%s", de->d_name);
        snprintf(s->kind, sizeof(s->kind), "%s", snapshot_kind_of(de->d_name));
        snprintf(s->user, sizeof(s->user), "%s", user);
        snprintf(s->set, sizeof(s->set), "%s", set);
        read_meta_title(fp, tmap, tmap_n, set, s->title, s->ppsa);
        snprintf(s->games_summary, sizeof(s->games_summary), "%s (%s)", s->title, set);
        s->file_count = 1;
        fill_snapshot_file_info(s, fp);
    }
    closedir(dir);
    free(tmap);

    if (count > 1) qsort(list, count, sizeof(backup_snapshot_t), cmp_snapshot_desc);
    *out_count = count;
    return list;
}

static void scan_dir_stats(const char *root, int *out_files, uint64_t *out_bytes, int depth) {
    if (depth > 4) return;
    DIR *dir = opendir(root);
    if (!dir) return;
    struct dirent *de;
    while ((de = readdir(dir)) != NULL) {
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) continue;
        char p[768];
        snprintf(p, sizeof(p), "%s/%s", root, de->d_name);
        struct stat st;
        if (stat(p, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            scan_dir_stats(p, out_files, out_bytes, depth + 1);
        } else if (S_ISREG(st.st_mode) && strcmp(de->d_name, "TRPTITLE.DAT") == 0) {
            if (out_files) (*out_files)++;
            if (out_bytes) (*out_bytes) += (uint64_t)st.st_size;
        }
    }
    closedir(dir);
}

static backup_snapshot_t *list_snapshots_in_root(const char *root_dir, size_t *out_count) {
    *out_count = 0;
    DIR *dir = opendir(root_dir);
    if (!dir) return NULL;

    size_t tmap_n = 0;
    title_map_entry_t *tmap = load_title_map(&tmap_n);

    size_t cap = 16, count = 0;
    backup_snapshot_t *list = (backup_snapshot_t *)calloc(cap, sizeof(backup_snapshot_t));
    if (!list) { free(tmap); closedir(dir); return NULL; }

    struct dirent *de;
    while ((de = readdir(dir)) != NULL) {
        if (!storage_is_valid_snapshot(de->d_name)) continue;
        char sp[768];
        snprintf(sp, sizeof(sp), "%s/%s", root_dir, de->d_name);
        struct stat st;
        if (stat(sp, &st) != 0 || !S_ISDIR(st.st_mode)) continue;

        if (count == cap) {
            size_t ncap = cap * 2;
            backup_snapshot_t *nl = (backup_snapshot_t *)realloc(list, ncap * sizeof(backup_snapshot_t));
            if (!nl) break;
            list = nl;
            cap = ncap;
        }

        backup_snapshot_t *s = &list[count++];
        memset(s, 0, sizeof(*s));
        snprintf(s->name, sizeof(s->name), "%s", de->d_name);
        snprintf(s->kind, sizeof(s->kind), "%s", snapshot_kind_of(de->d_name));
        s->mtime = (int64_t)st.st_mtime;
        format_time_str(st.st_mtime, s->date, sizeof(s->date));
        int shown = 0;
        collect_snapshot_games_summary(sp, tmap, tmap_n, &s->file_count, &s->size, s->games_summary, &shown, 0);
        if (shown > 3) {
            char more[32];
            snprintf(more, sizeof(more), " +%d more", shown - 3);
            size_t slen = strlen(s->games_summary);
            if (slen + strlen(more) < sizeof(s->games_summary)) strcat(s->games_summary, more);
        }

        char rp[800];
        snprintf(rp, sizeof(rp), "%s/report.txt", sp);
        s->has_report = file_exists(rp);
    }
    closedir(dir);
    free(tmap);

    if (count > 1) qsort(list, count, sizeof(backup_snapshot_t), cmp_snapshot_desc);
    *out_count = count;
    return list;
}

backup_snapshot_t *storage_list_all_snapshots(size_t *out_count) {
    return list_snapshots_in_root(STORAGE_BACKUP_ROOT, out_count);
}

void storage_backup_stats(uint64_t *out_total_bytes, int *out_snapshot_count, int *out_file_count, int *out_orig_count) {
    if (out_total_bytes) *out_total_bytes = 0;
    if (out_snapshot_count) *out_snapshot_count = 0;
    if (out_file_count) *out_file_count = 0;
    if (out_orig_count) *out_orig_count = 0;

    size_t n = 0;
    backup_snapshot_t *snaps = storage_list_all_snapshots(&n);
    if (!snaps) return;

    if (out_snapshot_count) *out_snapshot_count = (int)n;
    for (size_t i = 0; i < n; i++) {
        if (out_total_bytes) *out_total_bytes += snaps[i].size;
        if (out_file_count) *out_file_count += snaps[i].file_count;
        if (strcmp(snaps[i].kind, "original") == 0 && out_orig_count) {
            *out_orig_count += snaps[i].file_count;
        }
    }
    free(snaps);
}

int storage_restore_snapshot(const char *user, const char *set, const char *snapshot, char errbuf[256]) {
    errbuf[0] = '\0';
    if (!storage_is_valid_user(user) || !storage_is_valid_set(set) || !storage_is_valid_snapshot(snapshot)) {
        snprintf(errbuf, 256, "Invalid user, game id, or snapshot name.");
        return -1;
    }

    char gp[512], sp[768];
    game_path(user, set, gp, sizeof(gp));
    snprintf(sp, sizeof(sp), "%s/%s/%s/%s/TRPTITLE.DAT", STORAGE_BACKUP_ROOT, snapshot, user, set);

    size_t slen = 0;
    uint8_t *snap = storage_read_file(sp, 2u << 20, &slen);
    if (!snap) {
        snprintf(errbuf, 256, "Snapshot file not found: %s", snapshot);
        return -2;
    }

    trophy_file_t f;
    trophy_file_parse(&f, snap, slen);
    int ok = f.understood;
    trophy_file_free(&f);
    if (!ok) {
        free(snap);
        snprintf(errbuf, 256, "Snapshot '%s' failed SHA-256 / format validation and was not restored.", snapshot);
        return -3;
    }

    size_t now_len = 0;
    uint8_t *now = storage_read_file(gp, 2u << 20, &now_len);
    if (!now) {
        free(snap);
        snprintf(errbuf, 256, "Could not read current TRPTITLE.DAT.");
        return -4;
    }

    int rc = replace_with_backup(user, set, now, now_len, snap, slen, errbuf);
    free(now);
    free(snap);
    return rc;
}

static int remove_tree(const char *path, int depth) {
    if (depth > 5) return -1;
    struct stat st;
    if (stat(path, &st) != 0) return -1;
    if (!S_ISDIR(st.st_mode)) {
        return unlink(path);
    }

    DIR *dir = opendir(path);
    if (!dir) return -1;
    struct dirent *de;
    while ((de = readdir(dir)) != NULL) {
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) continue;
        char child[768];
        snprintf(child, sizeof(child), "%s/%s", path, de->d_name);
        remove_tree(child, depth + 1);
    }
    closedir(dir);
    return rmdir(path);
}

int storage_delete_snapshot(const char *snapshot, const char *user, const char *set, char errbuf[256]) {
    errbuf[0] = '\0';
    if (!storage_is_valid_snapshot(snapshot)) {
        snprintf(errbuf, 256, "Invalid snapshot name.");
        return -1;
    }
    if (strcmp(snapshot, "originals") == 0) {
        snprintf(errbuf, 256, "Deleting 'originals' backups is blocked for safety.");
        return -2;
    }

    char target[768];
    if (user && user[0] && set && set[0]) {
        if (!storage_is_valid_user(user) || !storage_is_valid_set(set)) {
            snprintf(errbuf, 256, "Invalid user or game id.");
            return -3;
        }
        snprintf(target, sizeof(target), "%s/%s/%s/%s", STORAGE_BACKUP_ROOT, snapshot, user, set);
        if (remove_tree(target, 0) != 0) {
            snprintf(errbuf, 256, "Could not delete game snapshot entry.");
            return -4;
        }
        /* Clean up empty parent folders */
        char udir[640], sdir[600];
        snprintf(udir, sizeof(udir), "%s/%s/%s", STORAGE_BACKUP_ROOT, snapshot, user);
        rmdir(udir);
        snprintf(sdir, sizeof(sdir), "%s/%s", STORAGE_BACKUP_ROOT, snapshot);
        rmdir(sdir);
    } else {
        snprintf(target, sizeof(target), "%s/%s", STORAGE_BACKUP_ROOT, snapshot);
        if (remove_tree(target, 0) != 0) {
            snprintf(errbuf, 256, "Could not delete snapshot folder '%s'.", snapshot);
            return -4;
        }
    }
    return 0;
}

static void verify_dir_recursive(const char *root, const char *rel_prefix,
                                 backup_verify_t *res, strbuf_t *log, int depth) {
    if (depth > 4) return;
    DIR *dir = opendir(root);
    if (!dir) return;
    struct dirent *de;
    while ((de = readdir(dir)) != NULL) {
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) continue;
        char p[768], rel[512];
        snprintf(p, sizeof(p), "%s/%s", root, de->d_name);
        if (rel_prefix[0]) snprintf(rel, sizeof(rel), "%s/%s", rel_prefix, de->d_name);
        else snprintf(rel, sizeof(rel), "%s", de->d_name);

        struct stat st;
        if (stat(p, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            verify_dir_recursive(p, rel, res, log, depth + 1);
        } else if (S_ISREG(st.st_mode) && strcmp(de->d_name, "TRPTITLE.DAT") == 0) {
            res->total_files++;
            res->total_bytes += (uint64_t)st.st_size;
            size_t len = 0;
            uint8_t *raw = storage_read_file(p, 2u << 20, &len);
            if (!raw) {
                res->corrupt_files++;
                sb_appendf(log, "UNREADABLE: %s\n", rel);
                continue;
            }
            trophy_file_t tf;
            trophy_file_parse(&tf, raw, len);
            free(raw);
            if (tf.understood) {
                res->valid_files++;
            } else {
                res->corrupt_files++;
                sb_appendf(log, "INVALID: %s (%s)\n", rel, tf.report);
            }
            trophy_file_free(&tf);
        }
    }
    closedir(dir);
}

int storage_verify_backups(const char *snapshot_or_null, backup_verify_t *out_res) {
    memset(out_res, 0, sizeof(*out_res));
    char root[768];
    if (snapshot_or_null && snapshot_or_null[0]) {
        if (!storage_is_valid_snapshot(snapshot_or_null)) {
            snprintf(out_res->details, sizeof(out_res->details), "Invalid snapshot name.");
            return -1;
        }
        snprintf(root, sizeof(root), "%s/%s", STORAGE_BACKUP_ROOT, snapshot_or_null);
    } else {
        snprintf(root, sizeof(root), "%s", STORAGE_BACKUP_ROOT);
    }

    strbuf_t log;
    sb_init(&log);
    verify_dir_recursive(root, (snapshot_or_null && snapshot_or_null[0]) ? snapshot_or_null : "",
                         out_res, &log, 0);
    if (log.data) {
        snprintf(out_res->details, sizeof(out_res->details), "%s", log.data);
    } else {
        snprintf(out_res->details, sizeof(out_res->details),
                 out_res->total_files > 0 ? "All backup files passed SHA-256 and structure verification." : "No TRPTITLE.DAT backup files found.");
    }
    sb_free(&log);
    return 0;
}

uint8_t *storage_read_snapshot_report(const char *snapshot, size_t *out_len, char errbuf[256]) {
    *out_len = 0;
    errbuf[0] = '\0';
    if (!storage_is_valid_snapshot(snapshot)) {
        snprintf(errbuf, 256, "Invalid snapshot name.");
        return NULL;
    }
    char rp[768];
    snprintf(rp, sizeof(rp), "%s/%s/report.txt", STORAGE_BACKUP_ROOT, snapshot);
    uint8_t *buf = storage_read_file(rp, 1u << 20, out_len);
    if (!buf) snprintf(errbuf, 256, "No report.txt found in snapshot '%s'.", snapshot);
    return buf;
}

/* ==================== Browser Download / Upload ==================== */

uint8_t *storage_read_game_file(const char *user, const char *set, const char *snapshot_or_null,
                                size_t *out_len, char errbuf[256]) {
    *out_len = 0;
    errbuf[0] = '\0';
    if (!storage_is_valid_user(user) || !storage_is_valid_set(set)) {
        snprintf(errbuf, 256, "Invalid user or game id.");
        return NULL;
    }
    char fp[768];
    if (snapshot_or_null && snapshot_or_null[0]) {
        if (!storage_is_valid_snapshot(snapshot_or_null)) {
            snprintf(errbuf, 256, "Invalid snapshot name.");
            return NULL;
        }
        snprintf(fp, sizeof(fp), "%s/%s/%s/%s/TRPTITLE.DAT",
                 STORAGE_BACKUP_ROOT, snapshot_or_null, user, set);
    } else {
        game_path(user, set, fp, sizeof(fp));
    }

    uint8_t *buf = storage_read_file(fp, 2u << 20, out_len);
    if (!buf) snprintf(errbuf, 256, "Could not read TRPTITLE.DAT.");
    return buf;
}

int storage_upload_game_file(const char *user, const char *set,
                             const uint8_t *data, size_t len,
                             const char *expected_sha256,
                             int save_only,
                             char out_saved_snapshot[96],
                             char errbuf[256]) {
    errbuf[0] = '\0';
    if (out_saved_snapshot) out_saved_snapshot[0] = '\0';
    if (!storage_is_valid_user(user) || !storage_is_valid_set(set)) {
        snprintf(errbuf, 256, "Invalid user or game id.");
        return -1;
    }
    if (!data || len == 0 || len > (2u << 20)) {
        snprintf(errbuf, 256, "Invalid uploaded file size.");
        return -2;
    }

    trophy_file_t up;
    trophy_file_parse(&up, data, len);
    int up_ok = up.understood;
    size_t up_count = up.count;
    char up_report[256];
    snprintf(up_report, sizeof(up_report), "%s", up.report);
    trophy_file_free(&up);

    if (!up_ok) {
        snprintf(errbuf, 256, "Uploaded file failed validation (%s).", up_report);
        return -3;
    }

    if (save_only) {
        char ts[64], sname[96], sroot[512];
        format_timestamp_dir(ts, sizeof(ts));
        snprintf(sname, sizeof(sname), "uploaded_%s", ts);
        snprintf(sroot, sizeof(sroot), "%s/%s", STORAGE_BACKUP_ROOT, sname);
        if (save_copy_to_dir(sroot, user, set, data, len) != 0) {
            snprintf(errbuf, 256, "Failed to save uploaded snapshot.");
            return -4;
        }
        if (out_saved_snapshot) snprintf(out_saved_snapshot, 96, "%s", sname);
        return 0;
    }

    char gp[512];
    game_path(user, set, gp, sizeof(gp));
    size_t now_len = 0;
    uint8_t *now = storage_read_file(gp, 2u << 20, &now_len);
    if (!now) {
        snprintf(errbuf, 256, "Could not read current TRPTITLE.DAT for this game.");
        return -5;
    }

    if (expected_sha256 && strlen(expected_sha256) == 64) {
        uint8_t digest[32];
        char hex[65];
        sha256_compute(now, now_len, digest);
        bytes_to_hex(digest, 32, hex);
        if (strcasecmp(hex, expected_sha256) != 0) {
            free(now);
            snprintf(errbuf, 256, "The trophy file changed on the PS5 since it was opened. Refresh and try again.");
            return -6;
        }
    }

    trophy_file_t cur;
    trophy_file_parse(&cur, now, now_len);
    size_t cur_count = cur.count;
    int cur_shape = cur.shape;
    trophy_file_free(&cur);

    if (cur_shape && up_count != cur_count) {
        free(now);
        snprintf(errbuf, 256, "Trophy count mismatch: uploaded file has %zu trophies, console game has %zu.",
                 up_count, cur_count);
        return -7;
    }

    /* Also archive uploaded file under uploaded_<ts> for audit trail */
    char ts[64], sname[96], sroot[512];
    format_timestamp_dir(ts, sizeof(ts));
    snprintf(sname, sizeof(sname), "uploaded_%s", ts);
    snprintf(sroot, sizeof(sroot), "%s/%s", STORAGE_BACKUP_ROOT, sname);
    save_copy_to_dir(sroot, user, set, data, len);
    if (out_saved_snapshot) snprintf(out_saved_snapshot, 96, "%s", sname);

    int rc = replace_with_backup(user, set, now, now_len, data, len, errbuf);
    free(now);
    return rc;
}

/* ==================== USB Backup & Restore ==================== */

static int is_usb_mounted(const char *path, int *out_writable, uint64_t *out_free, uint64_t *out_total) {
    if (out_writable) *out_writable = 0;
    if (out_free) *out_free = 0;
    if (out_total) *out_total = 0;

    struct stat st;
    if (stat(path, &st) != 0 || !S_ISDIR(st.st_mode)) return 0;

#ifndef _WIN32
    struct stat parent_st;
    if (stat("/mnt", &parent_st) == 0 && st.st_dev == parent_st.st_dev) {
        /* Empty mount point directory on rootfs, not a mounted USB volume */
        return 0;
    }
    struct statvfs vfs;
    if (statvfs(path, &vfs) == 0) {
        if (out_free) *out_free = (uint64_t)vfs.f_bavail * (uint64_t)vfs.f_frsize;
        if (out_total) *out_total = (uint64_t)vfs.f_blocks * (uint64_t)vfs.f_frsize;
    }
#endif

    if (out_writable) *out_writable = (access(path, W_OK) == 0) ? 1 : 0;
    return 1;
}

usb_drive_t *storage_list_usb_drives(size_t *out_count) {
    *out_count = 0;
    usb_drive_t *list = (usb_drive_t *)calloc(8, sizeof(usb_drive_t));
    if (!list) return NULL;

    size_t count = 0;
    for (int i = 0; i < 8; i++) {
        char path[32];
        snprintf(path, sizeof(path), "/mnt/usb%d", i);
        int writable = 0;
        uint64_t free_b = 0, total_b = 0;
        if (!is_usb_mounted(path, &writable, &free_b, &total_b)) continue;

        usb_drive_t *d = &list[count++];
        snprintf(d->path, sizeof(d->path), "%s", path);
        snprintf(d->label, sizeof(d->label), "USB%d", i);
        d->mounted = 1;
        d->writable = writable;
        d->free_bytes = free_b;
        d->total_bytes = total_b;

        char bdir[128];
        snprintf(bdir, sizeof(bdir), "%s/ps5_trophy_unlocker_backups", path);
        struct stat st;
        if (stat(bdir, &st) == 0 && S_ISDIR(st.st_mode)) {
            d->has_backups = 1;
            uint64_t tmp_b = 0;
            scan_dir_stats(bdir, &d->backup_files, &tmp_b, 0);
        }
    }

    *out_count = count;
    return list;
}

backup_snapshot_t *storage_usb_list_snapshots(const char *usb_path, size_t *out_count) {
    *out_count = 0;
    if (!storage_is_valid_usb_path(usb_path)) return NULL;
    char bdir[128];
    snprintf(bdir, sizeof(bdir), "%s/ps5_trophy_unlocker_backups", usb_path);
    return list_snapshots_in_root(bdir, out_count);
}

static int copy_backup_tree(const char *src_root, const char *dst_root,
                            int validate_trp, int skip_existing_originals,
                            const char *rel_prefix,
                            int *out_files, int *out_skipped, uint64_t *out_bytes, int depth) {
    if (depth > 5) return 0;
    DIR *dir = opendir(src_root);
    if (!dir) return -1;
    mkdir_p(dst_root);

    struct dirent *de;
    while ((de = readdir(dir)) != NULL) {
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) continue;
        char sp[768], dp[768], rel[512];
        snprintf(sp, sizeof(sp), "%s/%s", src_root, de->d_name);
        snprintf(dp, sizeof(dp), "%s/%s", dst_root, de->d_name);
        if (rel_prefix[0]) snprintf(rel, sizeof(rel), "%s/%s", rel_prefix, de->d_name);
        else snprintf(rel, sizeof(rel), "%s", de->d_name);

        struct stat st;
        if (stat(sp, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            copy_backup_tree(sp, dp, validate_trp, skip_existing_originals,
                             rel, out_files, out_skipped, out_bytes, depth + 1);
        } else if (S_ISREG(st.st_mode)) {
            if (skip_existing_originals && strncmp(rel, "originals/", 10) == 0 && file_exists(dp)) {
                if (out_skipped) (*out_skipped)++;
                continue;
            }
            size_t len = 0;
            uint8_t *raw = storage_read_file(sp, 2u << 20, &len);
            if (!raw) {
                if (out_skipped) (*out_skipped)++;
                continue;
            }
            if (validate_trp && strcmp(de->d_name, "TRPTITLE.DAT") == 0) {
                trophy_file_t tf;
                trophy_file_parse(&tf, raw, len);
                int ok = tf.understood;
                trophy_file_free(&tf);
                if (!ok) {
                    free(raw);
                    if (out_skipped) (*out_skipped)++;
                    continue;
                }
            }
            if (storage_write_verified(dp, raw, len, 0) == 0) {
                if (out_files) (*out_files)++;
                if (out_bytes) (*out_bytes) += (uint64_t)len;
            } else {
                if (out_skipped) (*out_skipped)++;
            }
            free(raw);
        }
    }
    closedir(dir);
    return 0;
}

int storage_usb_export(const char *usb_path, const char *mode,
                       const char *user, const char *snapshot,
                       char out_dest[512], int *out_files, uint64_t *out_bytes,
                       char errbuf[256]) {
    if (out_files) *out_files = 0;
    if (out_bytes) *out_bytes = 0;
    out_dest[0] = '\0';
    errbuf[0] = '\0';

    if (!storage_is_valid_usb_path(usb_path)) {
        snprintf(errbuf, 256, "Invalid USB path.");
        return -1;
    }
    int writable = 0;
    if (!is_usb_mounted(usb_path, &writable, NULL, NULL) || !writable) {
        snprintf(errbuf, 256, "USB drive %s is not mounted or not writable.", usb_path);
        return -2;
    }

    char usb_root[128];
    snprintf(usb_root, sizeof(usb_root), "%s/ps5_trophy_unlocker_backups", usb_path);
    if (mkdir_p(usb_root) != 0) {
        snprintf(errbuf, 256, "Could not create backup folder on %s.", usb_path);
        return -3;
    }

    int skipped = 0;
    if (mode && strcmp(mode, "live") == 0) {
        if (!storage_is_valid_user(user)) {
            snprintf(errbuf, 256, "Invalid user id for live USB backup.");
            return -4;
        }
        size_t gcount = 0;
        game_summary_t *games = storage_list_games(user, &gcount, NULL);
        if (!games || gcount == 0) {
            free(games);
            snprintf(errbuf, 256, "No trophy files found for this user.");
            return -5;
        }
        char ts[64];
        format_timestamp_dir(ts, sizeof(ts));
        snprintf(out_dest, 512, "%s/backup_%s", usb_root, ts);
        mkdir_p(out_dest);

        ps5_user_t uinfo;
        ps5_env_resolve_user(user, &uinfo);
        strbuf_t report;
        sb_init(&report);
        sb_appendf(&report, "PS5 Trophy Unlocker USB Live Backup\r\nUser: %s (%s)\r\nTimestamp: %s\r\n\r\n",
                   uinfo.display_name, uinfo.id_hex, ts);

        for (size_t i = 0; i < gcount; i++) {
            char gp[512];
            game_path(user, games[i].set, gp, sizeof(gp));
            size_t len = 0;
            uint8_t *raw = storage_read_file(gp, 2u << 20, &len);
            if (!raw) continue;
            if (save_copy_to_dir(out_dest, user, games[i].set, raw, len) == 0) {
                if (out_files) (*out_files)++;
                if (out_bytes) (*out_bytes) += (uint64_t)len;
                sb_appendf(&report, "%s (%s): %s, %s\r\n",
                           games[i].set, games[i].title,
                           games[i].problem[0] ? games[i].problem : "OK",
                           games[i].report);
            }
            free(raw);
        }
        free(games);

        char rp[600];
        snprintf(rp, sizeof(rp), "%s/report.txt", out_dest);
        if (report.data) storage_write_verified(rp, (const uint8_t *)report.data, report.len, 0);
        sb_free(&report);
        return 0;
    } else if (mode && strcmp(mode, "snapshot") == 0 && snapshot && snapshot[0]) {
        if (!storage_is_valid_snapshot(snapshot)) {
            snprintf(errbuf, 256, "Invalid snapshot name.");
            return -6;
        }
        char src[512];
        snprintf(src, sizeof(src), "%s/%s", STORAGE_BACKUP_ROOT, snapshot);
        snprintf(out_dest, 512, "%s/%s", usb_root, snapshot);
        if (copy_backup_tree(src, out_dest, 0, 0, snapshot, out_files, &skipped, out_bytes, 0) != 0) {
            snprintf(errbuf, 256, "Snapshot '%s' could not be copied to USB.", snapshot);
            return -7;
        }
        return 0;
    } else {
        snprintf(out_dest, 512, "%s", usb_root);
        if (copy_backup_tree(STORAGE_BACKUP_ROOT, usb_root, 0, 0, "", out_files, &skipped, out_bytes, 0) != 0) {
            snprintf(errbuf, 256, "No internal backups found in %s.", STORAGE_BACKUP_ROOT);
            return -8;
        }
        return 0;
    }
}

int storage_usb_import(const char *usb_path, const char *snapshot_or_null,
                       int *out_files, int *out_skipped, uint64_t *out_bytes,
                       char errbuf[256]) {
    if (out_files) *out_files = 0;
    if (out_skipped) *out_skipped = 0;
    if (out_bytes) *out_bytes = 0;
    errbuf[0] = '\0';

    if (!storage_is_valid_usb_path(usb_path)) {
        snprintf(errbuf, 256, "Invalid USB path.");
        return -1;
    }
    if (!is_usb_mounted(usb_path, NULL, NULL, NULL)) {
        snprintf(errbuf, 256, "USB drive %s is not mounted.", usb_path);
        return -2;
    }

    mkdir_p(STORAGE_BACKUP_ROOT);

    char src[512], dst[512], rel[128] = "";
    if (snapshot_or_null && snapshot_or_null[0]) {
        if (!storage_is_valid_snapshot(snapshot_or_null)) {
            snprintf(errbuf, 256, "Invalid snapshot name.");
            return -3;
        }
        snprintf(src, sizeof(src), "%s/ps5_trophy_unlocker_backups/%s", usb_path, snapshot_or_null);
        snprintf(dst, sizeof(dst), "%s/%s", STORAGE_BACKUP_ROOT, snapshot_or_null);
        snprintf(rel, sizeof(rel), "%s", snapshot_or_null);
    } else {
        snprintf(src, sizeof(src), "%s/ps5_trophy_unlocker_backups", usb_path);
        snprintf(dst, sizeof(dst), "%s", STORAGE_BACKUP_ROOT);
    }

    if (copy_backup_tree(src, dst, 1, 1, rel, out_files, out_skipped, out_bytes, 0) != 0) {
        snprintf(errbuf, 256, "Backup folder not found on %s.", usb_path);
        return -4;
    }
    return 0;
}
