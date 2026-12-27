#include "http_server.h"
#include "app_icon.h"
#include "json_util.h"
#include "ps5_app.h"
#include "ps5_env.h"
#include "storage.h"
#include "trophy_file.h"
#include "web_ui.h"
#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

static volatile int g_running = 1;

static int send_all(int fd, const char *buf, size_t len);

void http_server_stop(void) {
    g_running = 0;
}

int http_server_request_shutdown(uint16_t port) {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;

    struct timeval tv;
    tv.tv_sec = 1;
    tv.tv_usec = 0;
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
#ifdef __PS5__
    addr.sin_len = sizeof(addr);
#endif
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons(port);

    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        close(fd);
        return -1;
    }

    static const char req[] =
        "POST /api/shutdown HTTP/1.1\r\n"
        "Host: 127.0.0.1\r\n"
        "Content-Length: 0\r\n"
        "Connection: close\r\n\r\n";
    int rc = send_all(fd, req, sizeof(req) - 1);
    if (rc == 0) {
        char buf[256];
        recv(fd, buf, sizeof(buf), 0);
    }
    close(fd);
    return rc;
}

static int send_all(int fd, const char *buf, size_t len) {
    size_t sent = 0;
    while (sent < len) {
        ssize_t n = send(fd, buf + sent, len - sent, 0);
        if (n <= 0) return -1;
        sent += (size_t)n;
    }
    return 0;
}

static void send_response_ex(int fd, int status, const char *status_text,
                             const char *content_type, const char *cache_ctrl,
                             const char *extra_hdr,
                             const char *body, size_t body_len) {
    char hdr[1024];
    int hlen = snprintf(hdr, sizeof(hdr),
                        "HTTP/1.1 %d %s\r\n"
                        "Content-Type: %s\r\n"
                        "Content-Length: %zu\r\n"
                        "Cache-Control: %s\r\n"
                        "%s"
                        "Connection: close\r\n"
                        "\r\n",
                        status, status_text, content_type, body_len,
                        cache_ctrl ? cache_ctrl : "no-store",
                        extra_hdr ? extra_hdr : "");
    if (hlen > 0) send_all(fd, hdr, (size_t)hlen);
    if (body && body_len > 0) send_all(fd, body, body_len);
}

static void send_response(int fd, int status, const char *status_text,
                          const char *content_type, const char *body, size_t body_len) {
    send_response_ex(fd, status, status_text, content_type, "no-store", NULL, body, body_len);
}

static void append_csv_field(strbuf_t *sb, const char *s) {
    sb_append_char(sb, '"');
    if (s) {
        for (const char *p = s; *p; p++) {
            if (*p == '"') sb_append_mem(sb, "\"\"", 2);
            else if (*p == '\r' || *p == '\n') sb_append_char(sb, ' ');
            else sb_append_char(sb, *p);
        }
    }
    sb_append_char(sb, '"');
}

static void send_json(int fd, int status, const char *status_text, const strbuf_t *sb) {
    const char *body = sb->data ? sb->data : "{}";
    size_t len = sb->data ? sb->len : 2;
    send_response(fd, status, status_text, "application/json; charset=utf-8", body, len);
}

static void send_json_error(int fd, int status, const char *status_text, const char *msg) {
    strbuf_t sb;
    sb_init(&sb);
    sb_append(&sb, "{\"ok\":false,\"error\":");
    sb_append_json_str(&sb, msg ? msg : "Error");
    sb_append(&sb, "}");
    send_json(fd, status, status_text, &sb);
    sb_free(&sb);
}

static int hex_digit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static void url_decode(const char *src, size_t slen, char *dst, size_t dlen) {
    size_t di = 0;
    for (size_t i = 0; i < slen && di + 1 < dlen; i++) {
        if (src[i] == '+') {
            dst[di++] = ' ';
        } else if (src[i] == '%' && i + 2 < slen) {
            int h1 = hex_digit(src[i + 1]);
            int h2 = hex_digit(src[i + 2]);
            if (h1 >= 0 && h2 >= 0) {
                dst[di++] = (char)((h1 << 4) | h2);
                i += 2;
            } else {
                dst[di++] = src[i];
            }
        } else {
            dst[di++] = src[i];
        }
    }
    dst[di] = '\0';
}

static int query_get(const char *query, const char *key, char *out, size_t out_len) {
    out[0] = '\0';
    if (!query || !key) return -1;
    size_t klen = strlen(key);
    const char *p = query;
    while (*p) {
        const char *amp = strchr(p, '&');
        size_t part_len = amp ? (size_t)(amp - p) : strlen(p);
        const char *eq = memchr(p, '=', part_len);
        if (eq && (size_t)(eq - p) == klen && memcmp(p, key, klen) == 0) {
            url_decode(eq + 1, part_len - klen - 1, out, out_len);
            return 0;
        }
        if (!amp) break;
        p = amp + 1;
    }
    return -1;
}

static void handle_api_status(int fd, const char *ip, uint16_t port) {
    char fw[32];
    uint32_t fwv = ps5_env_fw_version();
    if (fwv) {
        snprintf(fw, sizeof(fw), "%02x.%02x", (fwv >> 24) & 0xFFu, (fwv >> 16) & 0xFFu);
    } else {
        snprintf(fw, sizeof(fw), "PS5");
    }

    char run_ppsa[16] = "", run_name[64] = "";
    int any_running = ps5_env_get_running_game(run_ppsa, run_name);

    uint64_t b_bytes = 0;
    int b_snaps = 0, b_files = 0, b_orig = 0;
    storage_backup_stats(&b_bytes, &b_snaps, &b_files, &b_orig);

    strbuf_t sb;
    sb_init(&sb);
    sb_append(&sb, "{\"ok\":true,\"version\":\"3.0-elf\",\"brand\":\"TrophyVault\",\"ip\":");
    sb_append_json_str(&sb, ip);
    sb_appendf(&sb, ",\"port\":%u,\"fw\":", (unsigned)port);
    sb_append_json_str(&sb, fw);
    sb_appendf(&sb, ",\"userServiceReady\":%s,\"mediaShortcut\":%s,\"backupRoot\":",
               ps5_env_users_ready() ? "true" : "false",
               ps5_app_is_installed() ? "true" : "false");
    sb_append_json_str(&sb, STORAGE_BACKUP_ROOT);
    sb_appendf(&sb, ",\"anyGameRunning\":%s,\"runningPpsa\":", any_running ? "true" : "false");
    sb_append_json_str(&sb, run_ppsa);
    sb_append(&sb, ",\"runningApp\":");
    sb_append_json_str(&sb, run_name);
    sb_appendf(&sb, ",\"backupBytes\":%llu,\"backupSnapshots\":%d,\"backupFiles\":%d,\"backupOriginals\":%d}",
               (unsigned long long)b_bytes, b_snaps, b_files, b_orig);
    send_json(fd, 200, "OK", &sb);
    sb_free(&sb);
}

static void handle_api_users(int fd) {
    size_t count = 0;
    ps5_user_t *users = storage_list_users(&count);
    strbuf_t sb;
    sb_init(&sb);
    sb_append(&sb, "{\"ok\":true,\"users\":[");
    for (size_t i = 0; i < count; i++) {
        if (i > 0) sb_append_char(&sb, ',');
        ps5_user_t *u = &users[i];
        sb_append(&sb, "{\"id\":");
        sb_append_json_str(&sb, u->id_hex);
        sb_appendf(&sb, ",\"userId\":%d,\"displayName\":", (int)u->user_id);
        sb_append_json_str(&sb, u->display_name);
        sb_appendf(&sb, ",\"hasDisplayName\":%s,\"isInitial\":%s,\"hasNpAccount\":%s,\"hasPsnTrophies\":%s,\"gameCount\":%d}",
                   u->has_display_name ? "true" : "false",
                   u->is_initial ? "true" : "false",
                   u->has_np_account ? "true" : "false",
                   u->has_psn_trophies ? "true" : "false",
                   u->game_count);
    }
    sb_append(&sb, "]}");
    free(users);
    send_json(fd, 200, "OK", &sb);
    sb_free(&sb);
}

static void handle_api_games(int fd, const char *query) {
    char user[32];
    if (query_get(query, "user", user, sizeof(user)) != 0 || !storage_is_valid_user(user)) {
        send_json_error(fd, 400, "Bad Request", "Missing or invalid user parameter.");
        return;
    }

    ps5_user_t uinfo;
    ps5_env_resolve_user(user, &uinfo);

    size_t count = 0;
    int linked = 0;
    game_summary_t *games = storage_list_games(user, &count, &linked);

    char run_ppsa[16] = "", run_name[64] = "";
    int any_running = ps5_env_get_running_game(run_ppsa, run_name);

    uint64_t b_bytes = 0;
    int b_snaps = 0, b_files = 0, b_orig = 0;
    storage_backup_stats(&b_bytes, &b_snaps, &b_files, &b_orig);

    strbuf_t sb;
    sb_init(&sb);
    sb_append(&sb, "{\"ok\":true,\"user\":{\"id\":");
    sb_append_json_str(&sb, uinfo.id_hex);
    sb_append(&sb, ",\"displayName\":");
    sb_append_json_str(&sb, uinfo.display_name);
    sb_appendf(&sb, ",\"hasDisplayName\":%s,\"hasNpAccount\":%s,\"linked\":%s}",
               uinfo.has_display_name ? "true" : "false",
               uinfo.has_np_account ? "true" : "false",
               linked ? "true" : "false");
    sb_appendf(&sb, ",\"anyGameRunning\":%s,\"runningPpsa\":", any_running ? "true" : "false");
    sb_append_json_str(&sb, run_ppsa);
    sb_append(&sb, ",\"runningApp\":");
    sb_append_json_str(&sb, run_name);
    sb_appendf(&sb, ",\"backupBytes\":%llu,\"backupSnapshots\":%d,\"backupFiles\":%d,\"backupOriginals\":%d,\"games\":[",
               (unsigned long long)b_bytes, b_snaps, b_files, b_orig);

    for (size_t i = 0; i < count; i++) {
        if (i > 0) sb_append_char(&sb, ',');
        game_summary_t *g = &games[i];
        sb_append(&sb, "{\"set\":");
        sb_append_json_str(&sb, g->set);
        sb_append(&sb, ",\"platform\":");
        sb_append_json_str(&sb, g->platform[0] ? g->platform : "ps5");
        sb_append(&sb, ",\"ppsa\":");
        sb_append_json_str(&sb, g->ppsa);
        sb_append(&sb, ",\"title\":");
        sb_append_json_str(&sb, g->title);
        sb_appendf(&sb, ",\"earned\":%d,\"total\":%d,\"earnedPlat\":%d,\"earnedGold\":%d,\"earnedSilver\":%d,\"earnedBronze\":%d,\"totalPlat\":%d,\"totalGold\":%d,\"totalSilver\":%d,\"totalBronze\":%d,\"understood\":%s,\"packsFit\":%s,\"onPsn\":%s,\"hasOriginal\":%s,\"snapshotCount\":%d,\"isRunning\":%s,\"hasPlatinum\":%s,\"platinumEarned\":%s,\"fileSize\":%llu,\"mtime\":%lld,\"problem\":",
                   g->earned, g->total,
                   g->earned_plat, g->earned_gold, g->earned_silver, g->earned_bronze,
                   g->total_plat, g->total_gold, g->total_silver, g->total_bronze,
                   g->understood ? "true" : "false",
                   g->packs_fit ? "true" : "false",
                   g->on_psn ? "true" : "false",
                   g->has_original ? "true" : "false",
                   g->snapshot_count,
                   g->is_running ? "true" : "false",
                   g->has_platinum ? "true" : "false",
                   g->platinum_earned ? "true" : "false",
                   (unsigned long long)g->file_size,
                   (long long)g->mtime);
        sb_append_json_str(&sb, g->problem);
        sb_append(&sb, ",\"report\":");
        sb_append_json_str(&sb, g->report);
        sb_append_char(&sb, '}');
    }
    sb_append(&sb, "]}");
    free(games);
    send_json(fd, 200, "OK", &sb);
    sb_free(&sb);
}

static void handle_api_game(int fd, const char *query) {
    char user[32], set[32], lang[32] = "";
    if (query_get(query, "user", user, sizeof(user)) != 0 ||
        query_get(query, "set", set, sizeof(set)) != 0) {
        send_json_error(fd, 400, "Bad Request", "Missing user or set parameter.");
        return;
    }
    query_get(query, "lang", lang, sizeof(lang));

    trophy_file_t tf;
    char title[256], ppsa[16], sha[65], used_lang[32], problem[128];
    char langs[32][32];
    size_t lang_count = 0;
    int has_orig = 0, snap_count = 0;
    uint64_t fsize = 0;
    int64_t mtime = 0;
    sha[0] = '\0'; used_lang[0] = '\0';

    int load_rc = storage_load_game_lang(user, set, lang[0] ? lang : NULL, &tf, title, ppsa, sha,
                                         used_lang, langs, 32, &lang_count,
                                         &has_orig, &snap_count, &fsize, &mtime, problem);
    if (load_rc != 0) {
        trophy_file_free(&tf);
        send_json_error(fd, 404, "Not Found", problem[0] ? problem : "Game not found.");
        return;
    }

    int is_running = ppsa[0] ? ps5_env_is_game_running(ppsa) : 0;
    char run_ppsa[16] = "", run_name[64] = "";
    int any_running = ps5_env_get_running_game(run_ppsa, run_name);

    strbuf_t sb;
    sb_init(&sb);
    sb_append(&sb, "{\"ok\":true,\"user\":");
    sb_append_json_str(&sb, user);
    sb_append(&sb, ",\"set\":");
    sb_append_json_str(&sb, set);
    sb_append(&sb, ",\"platform\":\"ps5\"");
    sb_append(&sb, ",\"ppsa\":");
    sb_append_json_str(&sb, ppsa);
    sb_append(&sb, ",\"title\":");
    sb_append_json_str(&sb, title);
    sb_append(&sb, ",\"sha256\":");
    sb_append_json_str(&sb, sha);
    sb_append(&sb, ",\"activeLang\":");
    sb_append_json_str(&sb, used_lang);
    sb_append(&sb, ",\"languages\":[");
    for (size_t i = 0; i < lang_count; i++) {
        if (i > 0) sb_append_char(&sb, ',');
        sb_append_json_str(&sb, langs[i]);
    }
    sb_appendf(&sb, "],\"understood\":%s,\"packsFit\":%s,\"onPsn\":%s,\"hasOriginal\":%s,\"snapshotCount\":%d,\"isRunning\":%s,\"anyGameRunning\":%s,\"runningPpsa\":",
               tf.understood ? "true" : "false",
               tf.packs_fit ? "true" : "false",
               tf.on_psn ? "true" : "false",
               has_orig ? "true" : "false",
               snap_count,
               is_running ? "true" : "false",
               any_running ? "true" : "false");
    sb_append_json_str(&sb, run_ppsa);
    sb_append(&sb, ",\"runningApp\":");
    sb_append_json_str(&sb, run_name);
    sb_appendf(&sb, ",\"fileSize\":%llu,\"mtime\":%lld,\"problem\":",
               (unsigned long long)fsize, (long long)mtime);
    sb_append_json_str(&sb, problem);
    sb_append(&sb, ",\"report\":");
    sb_append_json_str(&sb, tf.report);
    sb_append(&sb, ",\"trophies\":[");

    for (size_t i = 0; i < tf.count; i++) {
        if (i > 0) sb_append_char(&sb, ',');
        const trophy_t *t = &tf.trophies[i];
        char date[32];
        if (t->earned) trophy_format_date(t->when, date, sizeof(date));
        else date[0] = '\0';

        sb_appendf(&sb, "{\"id\":%d,\"grade\":%d,\"gradeName\":", t->id, t->grade);
        sb_append_json_str(&sb, trophy_grade_name(t->grade));
        sb_appendf(&sb, ",\"group\":%d,\"hidden\":%s,\"earned\":%s,\"waiting\":%s,\"here\":%s,\"status\":",
                   t->group,
                   t->hidden ? "true" : "false",
                   t->earned ? "true" : "false",
                   t->waiting ? "true" : "false",
                   t->here ? "true" : "false");
        sb_append_json_str(&sb, trophy_status_name(t));
        sb_append(&sb, ",\"date\":");
        sb_append_json_str(&sb, date);
        sb_append(&sb, ",\"name\":");
        sb_append_json_str(&sb, t->name ? t->name : "");
        sb_append(&sb, ",\"detail\":");
        sb_append_json_str(&sb, t->detail ? t->detail : "");
        sb_append_char(&sb, '}');
    }
    sb_append(&sb, "]}");
    trophy_file_free(&tf);
    send_json(fd, 200, "OK", &sb);
    sb_free(&sb);
}

static void handle_api_unlock(int fd, const char *body, size_t body_len) {
    jval_t *root = json_parse(body, body_len);
    if (!root) {
        send_json_error(fd, 400, "Bad Request", "Invalid JSON body.");
        return;
    }

    const char *user = json_str(json_get(root, "user"));
    const char *set = json_str(json_get(root, "set"));
    const char *sha = json_str(json_get(root, "sha256"));
    jval_t *all_v = json_get(root, "all");
    int unlock_all = (all_v && all_v->type == J_BOOL && all_v->u.boolean);
    int randomize = json_bool(json_get(root, "randomizeDates"), 0);

    jval_t *rs_v = json_get(root, "rangeStart");
    jval_t *re_v = json_get(root, "rangeEnd");
    uint64_t range_start = (rs_v && rs_v->type == J_NUM && rs_v->u.num > 0) ? (uint64_t)rs_v->u.num : 0;
    uint64_t range_end   = (re_v && re_v->type == J_NUM && re_v->u.num > 0) ? (uint64_t)re_v->u.num : 0;

    int ids[TRP_MAX_TROPHIES];
    uint64_t custom_sec[TRP_MAX_TROPHIES];
    memset(custom_sec, 0, sizeof(custom_sec));
    size_t id_count = 0;
    int has_custom = 0;
    jval_t *arr = json_get(root, "ids");
    if (arr && arr->type == J_ARR) {
        for (size_t i = 0; i < arr->u.arr.len && id_count < TRP_MAX_TROPHIES; i++) {
            int tid = json_int(arr->u.arr.items[i], -1);
            if (tid >= 0) ids[id_count++] = tid;
        }
    }
    jval_t *dates_obj = json_get(root, "customDates");
    if (dates_obj && dates_obj->type == J_OBJ && id_count > 0) {
        for (size_t i = 0; i < id_count; i++) {
            char k[16];
            snprintf(k, sizeof(k), "%d", ids[i]);
            jval_t *dv = json_get(dates_obj, k);
            if (dv && dv->type == J_NUM && dv->u.num > 0) {
                custom_sec[i] = (uint64_t)dv->u.num;
                has_custom = 1;
            }
        }
    }

    int unlocked = 0, here_mode = 0;
    char errbuf[256];
    int rc = storage_unlock_game_dates(user, set, ids, id_count, unlock_all,
                                       randomize, range_start, range_end,
                                       has_custom ? custom_sec : NULL,
                                       sha, &unlocked, &here_mode, errbuf);
    if (rc != 0) {
        json_free(root);
        send_json_error(fd, 400, "Bad Request", errbuf[0] ? errbuf : "Unlock failed.");
        return;
    }

    ps5_user_t uinfo;
    ps5_env_resolve_user(user, &uinfo);
    ps5_env_notify("Unlocked %d troph%s for %s (%s)",
                   unlocked, unlocked == 1 ? "y" : "ies", uinfo.display_name, set);

    strbuf_t sb;
    sb_init(&sb);
    sb_appendf(&sb, "{\"ok\":true,\"unlocked\":%d,\"consoleOnly\":%s}",
               unlocked, here_mode ? "true" : "false");
    json_free(root);
    send_json(fd, 200, "OK", &sb);
    sb_free(&sb);
}

static void handle_api_restore(int fd, const char *body, size_t body_len) {
    jval_t *root = json_parse(body, body_len);
    if (!root) {
        send_json_error(fd, 400, "Bad Request", "Invalid JSON body.");
        return;
    }

    const char *user = json_str(json_get(root, "user"));
    const char *set = json_str(json_get(root, "set"));
    char errbuf[256];
    int rc = storage_restore_game(user, set, errbuf);
    if (rc != 0) {
        json_free(root);
        send_json_error(fd, 400, "Bad Request", errbuf[0] ? errbuf : "Restore failed.");
        return;
    }

    ps5_user_t uinfo;
    ps5_env_resolve_user(user, &uinfo);
    ps5_env_notify("Restored original trophies for %s (%s)", uinfo.display_name, set);

    json_free(root);
    strbuf_t sb;
    sb_init(&sb);
    sb_append(&sb, "{\"ok\":true}");
    send_json(fd, 200, "OK", &sb);
    sb_free(&sb);
}

static void handle_api_backup(int fd, const char *body, size_t body_len) {
    jval_t *root = json_parse(body, body_len);
    if (!root) {
        send_json_error(fd, 400, "Bad Request", "Invalid JSON body.");
        return;
    }
    const char *user = json_str(json_get(root, "user"));
    char folder[512], errbuf[256];
    int saved = 0;
    int rc = storage_backup_all(user, folder, &saved, errbuf);
    json_free(root);
    if (rc != 0) {
        send_json_error(fd, 400, "Bad Request", errbuf[0] ? errbuf : "Backup failed.");
        return;
    }

    ps5_env_notify("Backed up %d trophy files to %s", saved, folder);

    strbuf_t sb;
    sb_init(&sb);
    sb_appendf(&sb, "{\"ok\":true,\"count\":%d,\"folder\":", saved);
    sb_append_json_str(&sb, folder);
    sb_append(&sb, "}");
    send_json(fd, 200, "OK", &sb);
    sb_free(&sb);
}

static void handle_api_icon(int fd, const char *query) {
    char set[32], tid_str[16] = "", plat[16] = "ps5";
    if (query_get(query, "set", set, sizeof(set)) != 0 || !storage_is_valid_set(set)) {
        send_response(fd, 404, "Not Found", "text/plain", "", 0);
        return;
    }
    query_get(query, "platform", plat, sizeof(plat));
    int trophy_id = -1;
    if (query_get(query, "trophyId", tid_str, sizeof(tid_str)) == 0 && tid_str[0]) {
        trophy_id = (int)strtol(tid_str, NULL, 10);
    }

    uint8_t *data = NULL;
    size_t len = 0;
    const char *mime = "image/png";
    if (storage_load_icon_platform(set, plat, trophy_id, &data, &len, &mime) != 0 || !data || len == 0) {
        free(data);
        send_response(fd, 404, "Not Found", "text/plain", "", 0);
        return;
    }
    send_response_ex(fd, 200, "OK", mime, "public, max-age=3600", NULL, (const char *)data, len);
    free(data);
}

static void handle_api_backups(int fd, const char *query) {
    char user[32] = "", set[32] = "";
    query_get(query, "user", user, sizeof(user));
    query_get(query, "set", set, sizeof(set));

    size_t count = 0;
    backup_snapshot_t *snaps = NULL;
    int per_game = (user[0] && set[0]);
    if (per_game) snaps = storage_list_game_snapshots(user, set, &count);
    else snaps = storage_list_all_snapshots(&count);

    uint64_t total_bytes = 0;
    int snap_count = 0, file_count = 0, orig_count = 0;
    storage_backup_stats(&total_bytes, &snap_count, &file_count, &orig_count);

    strbuf_t sb;
    sb_init(&sb);
    sb_appendf(&sb, "{\"ok\":true,\"backupRoot\":");
    sb_append_json_str(&sb, STORAGE_BACKUP_ROOT);
    sb_appendf(&sb, ",\"totalBytes\":%llu,\"snapshotCount\":%d,\"fileCount\":%d,\"originalCount\":%d,\"snapshots\":[",
               (unsigned long long)total_bytes, snap_count, file_count, orig_count);

    for (size_t i = 0; i < count; i++) {
        if (i > 0) sb_append_char(&sb, ',');
        const backup_snapshot_t *s = &snaps[i];
        sb_append(&sb, "{\"name\":");
        sb_append_json_str(&sb, s->name);
        sb_append(&sb, ",\"kind\":");
        sb_append_json_str(&sb, s->kind);
        sb_append(&sb, ",\"date\":");
        sb_append_json_str(&sb, s->date);
        sb_append(&sb, ",\"title\":");
        sb_append_json_str(&sb, s->title);
        sb_append(&sb, ",\"ppsa\":");
        sb_append_json_str(&sb, s->ppsa);
        sb_append(&sb, ",\"gamesSummary\":");
        sb_append_json_str(&sb, s->games_summary);
        sb_appendf(&sb, ",\"size\":%llu,\"mtime\":%lld,\"fileCount\":%d,\"hasReport\":%s,\"earned\":%d,\"total\":%d,\"understood\":%s,\"onPsn\":%s,\"sha256\":",
                   (unsigned long long)s->size,
                   (long long)s->mtime,
                   s->file_count,
                   s->has_report ? "true" : "false",
                   s->earned, s->total,
                   s->understood ? "true" : "false",
                   s->on_psn ? "true" : "false");
        sb_append_json_str(&sb, s->sha256);
        sb_append_char(&sb, '}');
    }
    sb_append(&sb, "]}");
    free(snaps);
    send_json(fd, 200, "OK", &sb);
    sb_free(&sb);
}

static void handle_api_backup_report(int fd, const char *query) {
    char snap[128] = "";
    if (query_get(query, "snapshot", snap, sizeof(snap)) != 0 || !storage_is_valid_snapshot(snap)) {
        send_json_error(fd, 400, "Bad Request", "Missing or invalid snapshot parameter.");
        return;
    }
    size_t len = 0;
    char err[256];
    uint8_t *buf = storage_read_snapshot_report(snap, &len, err);
    if (!buf) {
        send_json_error(fd, 404, "Not Found", err[0] ? err : "Report not found.");
        return;
    }
    strbuf_t sb;
    sb_init(&sb);
    sb_append(&sb, "{\"ok\":true,\"snapshot\":");
    sb_append_json_str(&sb, snap);
    sb_append(&sb, ",\"report\":");
    sb_append_json_str(&sb, (const char *)buf);
    sb_append(&sb, "}");
    free(buf);
    send_json(fd, 200, "OK", &sb);
    sb_free(&sb);
}

static void handle_api_backup_restore(int fd, const char *body, size_t body_len) {
    jval_t *root = json_parse(body, body_len);
    if (!root) { send_json_error(fd, 400, "Bad Request", "Invalid JSON body."); return; }

    const char *user = json_str(json_get(root, "user"));
    const char *set = json_str(json_get(root, "set"));
    const char *snap = json_str(json_get(root, "snapshot"));
    char errbuf[256];
    int rc = storage_restore_snapshot(user, set, snap, errbuf);
    if (rc != 0) {
        json_free(root);
        send_json_error(fd, 400, "Bad Request", errbuf[0] ? errbuf : "Snapshot restore failed.");
        return;
    }

    ps5_env_notify("Restored snapshot '%s' for %s", snap ? snap : "", set ? set : "");
    json_free(root);
    strbuf_t sb; sb_init(&sb); sb_append(&sb, "{\"ok\":true}");
    send_json(fd, 200, "OK", &sb); sb_free(&sb);
}

static void handle_api_backup_delete(int fd, const char *body, size_t body_len) {
    jval_t *root = json_parse(body, body_len);
    if (!root) { send_json_error(fd, 400, "Bad Request", "Invalid JSON body."); return; }

    const char *snap = json_str(json_get(root, "snapshot"));
    const char *user = json_str(json_get(root, "user"));
    const char *set = json_str(json_get(root, "set"));
    char errbuf[256];
    int rc = storage_delete_snapshot(snap, user, set, errbuf);
    json_free(root);
    if (rc != 0) {
        send_json_error(fd, 400, "Bad Request", errbuf[0] ? errbuf : "Delete failed.");
        return;
    }
    strbuf_t sb; sb_init(&sb); sb_append(&sb, "{\"ok\":true}");
    send_json(fd, 200, "OK", &sb); sb_free(&sb);
}

static void handle_api_backup_verify(int fd, const char *body, size_t body_len) {
    const char *snap = NULL;
    jval_t *root = (body && body_len > 0) ? json_parse(body, body_len) : NULL;
    if (root) snap = json_str(json_get(root, "snapshot"));

    backup_verify_t res;
    storage_verify_backups(snap, &res);
    if (root) json_free(root);

    strbuf_t sb;
    sb_init(&sb);
    sb_appendf(&sb, "{\"ok\":true,\"totalFiles\":%d,\"validFiles\":%d,\"corruptFiles\":%d,\"totalBytes\":%llu,\"details\":",
               res.total_files, res.valid_files, res.corrupt_files, (unsigned long long)res.total_bytes);
    sb_append_json_str(&sb, res.details);
    sb_append(&sb, "}");
    send_json(fd, 200, "OK", &sb);
    sb_free(&sb);
}

static void handle_api_download(int fd, const char *query) {
    char user[32] = "", set[32] = "", snap[128] = "";
    if (query_get(query, "user", user, sizeof(user)) != 0 ||
        query_get(query, "set", set, sizeof(set)) != 0) {
        send_json_error(fd, 400, "Bad Request", "Missing user or set parameter.");
        return;
    }
    query_get(query, "snapshot", snap, sizeof(snap));

    size_t len = 0;
    char err[256];
    uint8_t *buf = storage_read_game_file(user, set, snap[0] ? snap : NULL, &len, err);
    if (!buf) {
        send_json_error(fd, 404, "Not Found", err[0] ? err : "File not found.");
        return;
    }

    char disp[320];
    trophy_file_t tmp_tf; char gtitle[256] = "", gppsa[16] = "", gsha[65] = "", glang[32] = "", gprob[128] = "";
    int ho = 0;
    if (storage_load_game_lang(user, set, NULL, &tmp_tf, gtitle, gppsa, gsha, glang, NULL, 0, NULL, &ho, NULL, NULL, NULL, gprob) == 0) {
        /* sanitize filename */
        char safe[64]; size_t j = 0;
        for (size_t i = 0; gtitle[i] && j + 1 < sizeof(safe); i++) {
            char c = gtitle[i];
            if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) safe[j++] = c;
            else if (j > 0 && safe[j - 1] != '_') safe[j++] = '_';
        }
        while (j > 0 && safe[j - 1] == '_') j--;
        safe[j] = '\0';
        if (safe[0] && snap[0]) snprintf(disp, sizeof(disp), "Content-Disposition: attachment; filename=\"%s_%s_%s.DAT\"\r\n", safe, set, snap);
        else if (safe[0]) snprintf(disp, sizeof(disp), "Content-Disposition: attachment; filename=\"%s_%s_TRPTITLE.DAT\"\r\n", safe, set);
        else if (snap[0]) snprintf(disp, sizeof(disp), "Content-Disposition: attachment; filename=\"%s_%s_TRPTITLE.DAT\"\r\n", set, snap);
        else snprintf(disp, sizeof(disp), "Content-Disposition: attachment; filename=\"%s_TRPTITLE.DAT\"\r\n", set);
    } else {
        if (snap[0]) snprintf(disp, sizeof(disp), "Content-Disposition: attachment; filename=\"%s_%s_TRPTITLE.DAT\"\r\n", set, snap);
        else snprintf(disp, sizeof(disp), "Content-Disposition: attachment; filename=\"%s_TRPTITLE.DAT\"\r\n", set);
    }
    trophy_file_free(&tmp_tf);

    send_response_ex(fd, 200, "OK", "application/octet-stream", "no-store", disp, (const char *)buf, len);
    free(buf);
}

static void handle_api_inspect(int fd, const char *body, size_t body_len) {
    if (!body || body_len == 0) {
        send_json_error(fd, 400, "Bad Request", "Empty file payload.");
        return;
    }

    trophy_file_t tf;
    trophy_file_parse(&tf, (const uint8_t *)body, body_len);
    int earned = 0, plat_earned = 0;
    for (size_t i = 0; i < tf.count; i++) {
        if (tf.trophies[i].earned) {
            earned++;
            if (tf.trophies[i].grade == 1) plat_earned = 1;
        }
    }

    strbuf_t sb;
    sb_init(&sb);
    sb_appendf(&sb, "{\"ok\":true,\"size\":%zu,\"shape\":%s,\"hashes\":%s,\"records\":%s,\"masks\":%s,\"understood\":%s,\"packsFit\":%s,\"onPsn\":%s,\"earned\":%d,\"total\":%zu,\"platinumEarned\":%s,\"report\":",
               body_len,
               tf.shape ? "true" : "false",
               tf.hashes ? "true" : "false",
               tf.records ? "true" : "false",
               tf.masks ? "true" : "false",
               tf.understood ? "true" : "false",
               tf.packs_fit ? "true" : "false",
               tf.on_psn ? "true" : "false",
               earned, tf.count,
               plat_earned ? "true" : "false");
    sb_append_json_str(&sb, tf.report);
    sb_append(&sb, "}");
    trophy_file_free(&tf);
    send_json(fd, 200, "OK", &sb);
    sb_free(&sb);
}

static void handle_api_upload(int fd, const char *query, const char *body, size_t body_len) {
    char user[32] = "", set[32] = "", exp_sha[80] = "", save_str[16] = "";
    if (query_get(query, "user", user, sizeof(user)) != 0 ||
        query_get(query, "set", set, sizeof(set)) != 0) {
        send_json_error(fd, 400, "Bad Request", "Missing user or set parameter.");
        return;
    }
    query_get(query, "expectedSha256", exp_sha, sizeof(exp_sha));
    query_get(query, "saveOnly", save_str, sizeof(save_str));
    int save_only = (strcmp(save_str, "1") == 0 || strcasecmp(save_str, "true") == 0);

    char saved_snap[96] = "", errbuf[256];
    int rc = storage_upload_game_file(user, set, (const uint8_t *)body, body_len,
                                      exp_sha[0] ? exp_sha : NULL, save_only, saved_snap, errbuf);
    if (rc != 0) {
        send_json_error(fd, 400, "Bad Request", errbuf[0] ? errbuf : "Upload failed.");
        return;
    }

    ps5_env_notify(save_only ? "Saved uploaded snapshot %s (%s)" : "Restored uploaded TRPTITLE.DAT for %s",
                   save_only ? saved_snap : set, set);

    strbuf_t sb;
    sb_init(&sb);
    sb_appendf(&sb, "{\"ok\":true,\"saveOnly\":%s,\"snapshot\":", save_only ? "true" : "false");
    sb_append_json_str(&sb, saved_snap);
    sb_append(&sb, "}");
    send_json(fd, 200, "OK", &sb);
    sb_free(&sb);
}

static void handle_api_usb(int fd) {
    size_t count = 0;
    usb_drive_t *drives = storage_list_usb_drives(&count);
    strbuf_t sb;
    sb_init(&sb);
    sb_append(&sb, "{\"ok\":true,\"drives\":[");
    for (size_t i = 0; i < count; i++) {
        if (i > 0) sb_append_char(&sb, ',');
        const usb_drive_t *d = &drives[i];
        sb_append(&sb, "{\"path\":");
        sb_append_json_str(&sb, d->path);
        sb_append(&sb, ",\"label\":");
        sb_append_json_str(&sb, d->label);
        sb_appendf(&sb, ",\"writable\":%s,\"hasBackups\":%s,\"backupFiles\":%d,\"freeBytes\":%llu,\"totalBytes\":%llu}",
                   d->writable ? "true" : "false",
                   d->has_backups ? "true" : "false",
                   d->backup_files,
                   (unsigned long long)d->free_bytes,
                   (unsigned long long)d->total_bytes);
    }
    sb_append(&sb, "]}");
    free(drives);
    send_json(fd, 200, "OK", &sb);
    sb_free(&sb);
}

static void handle_api_usb_snapshots(int fd, const char *query) {
    char path[64] = "";
    if (query_get(query, "path", path, sizeof(path)) != 0 || !storage_is_valid_usb_path(path)) {
        send_json_error(fd, 400, "Bad Request", "Missing or invalid USB path.");
        return;
    }
    size_t count = 0;
    backup_snapshot_t *snaps = storage_usb_list_snapshots(path, &count);
    strbuf_t sb;
    sb_init(&sb);
    sb_append(&sb, "{\"ok\":true,\"snapshots\":[");
    for (size_t i = 0; i < count; i++) {
        if (i > 0) sb_append_char(&sb, ',');
        const backup_snapshot_t *s = &snaps[i];
        sb_append(&sb, "{\"name\":");
        sb_append_json_str(&sb, s->name);
        sb_append(&sb, ",\"kind\":");
        sb_append_json_str(&sb, s->kind);
        sb_append(&sb, ",\"date\":");
        sb_append_json_str(&sb, s->date);
        sb_appendf(&sb, ",\"size\":%llu,\"fileCount\":%d,\"hasReport\":%s}",
                   (unsigned long long)s->size, s->file_count,
                   s->has_report ? "true" : "false");
    }
    sb_append(&sb, "]}");
    free(snaps);
    send_json(fd, 200, "OK", &sb);
    sb_free(&sb);
}

static void handle_api_usb_export(int fd, const char *body, size_t body_len) {
    jval_t *root = json_parse(body, body_len);
    if (!root) { send_json_error(fd, 400, "Bad Request", "Invalid JSON body."); return; }

    const char *path = json_str(json_get(root, "path"));
    const char *mode = json_str(json_get(root, "mode"));
    const char *user = json_str(json_get(root, "user"));
    const char *snap = json_str(json_get(root, "snapshot"));

    char dest[512], errbuf[256];
    int files = 0;
    uint64_t bytes = 0;
    int rc = storage_usb_export(path, mode ? mode : "all", user, snap, dest, &files, &bytes, errbuf);
    json_free(root);
    if (rc != 0) {
        send_json_error(fd, 400, "Bad Request", errbuf[0] ? errbuf : "USB export failed.");
        return;
    }

    ps5_env_notify("Exported %d trophy files to %s", files, dest);

    strbuf_t sb;
    sb_init(&sb);
    sb_appendf(&sb, "{\"ok\":true,\"files\":%d,\"bytes\":%llu,\"destination\":",
               files, (unsigned long long)bytes);
    sb_append_json_str(&sb, dest);
    sb_append(&sb, "}");
    send_json(fd, 200, "OK", &sb);
    sb_free(&sb);
}

static void handle_api_usb_import(int fd, const char *body, size_t body_len) {
    jval_t *root = json_parse(body, body_len);
    if (!root) { send_json_error(fd, 400, "Bad Request", "Invalid JSON body."); return; }

    const char *path = json_str(json_get(root, "path"));
    const char *snap = json_str(json_get(root, "snapshot"));

    int files = 0, skipped = 0;
    uint64_t bytes = 0;
    char errbuf[256];
    int rc = storage_usb_import(path, snap, &files, &skipped, &bytes, errbuf);
    json_free(root);
    if (rc != 0) {
        send_json_error(fd, 400, "Bad Request", errbuf[0] ? errbuf : "USB import failed.");
        return;
    }

    ps5_env_notify("Imported %d trophy files from USB (%d skipped)", files, skipped);

    strbuf_t sb;
    sb_init(&sb);
    sb_appendf(&sb, "{\"ok\":true,\"files\":%d,\"skipped\":%d,\"bytes\":%llu}",
               files, skipped, (unsigned long long)bytes);
    send_json(fd, 200, "OK", &sb);
    sb_free(&sb);
}

static void handle_api_export(int fd, const char *query) {
    char user[32] = "", fmt[16] = "json";
    if (query_get(query, "user", user, sizeof(user)) != 0 || !storage_is_valid_user(user)) {
        send_json_error(fd, 400, "Bad Request", "Missing or invalid user parameter.");
        return;
    }
    query_get(query, "format", fmt, sizeof(fmt));

    ps5_user_t uinfo;
    ps5_env_resolve_user(user, &uinfo);

    size_t gcount = 0;
    int linked = 0;
    game_summary_t *games = storage_list_games(user, &gcount, &linked);

    strbuf_t sb;
    sb_init(&sb);
    int is_csv = (strcasecmp(fmt, "csv") == 0);

    if (is_csv) {
        sb_append(&sb, "User,UserID,Game,NPWR,PPSA,TrophyID,TrophyName,Grade,Group,Hidden,Status,UnlockedDate,Detail\r\n");
    } else {
        sb_append(&sb, "{\"user\":");
        sb_append_json_str(&sb, uinfo.display_name);
        sb_append(&sb, ",\"userId\":");
        sb_append_json_str(&sb, uinfo.id_hex);
        sb_appendf(&sb, ",\"linked\":%s,\"gameCount\":%zu,\"games\":[", linked ? "true" : "false", gcount);
    }

    for (size_t i = 0; i < gcount; i++) {
        trophy_file_t tf;
        char title[256], ppsa[16], sha[65], used_lang[32], problem[128];
        int has_orig = 0;
        storage_load_game_lang(user, games[i].set, NULL, &tf, title, ppsa, sha,
                               used_lang, NULL, 0, NULL, &has_orig, NULL, NULL, NULL, problem);

        if (!is_csv) {
            if (i > 0) sb_append_char(&sb, ',');
            sb_append(&sb, "{\"set\":");
            sb_append_json_str(&sb, games[i].set);
            sb_append(&sb, ",\"platform\":\"ps5\"");
            sb_append(&sb, ",\"ppsa\":");
            sb_append_json_str(&sb, ppsa);
            sb_append(&sb, ",\"title\":");
            sb_append_json_str(&sb, title);
            sb_appendf(&sb, ",\"earned\":%d,\"total\":%d,\"hasOriginal\":%s,\"onPsn\":%s,\"trophies\":[",
                       games[i].earned, games[i].total,
                       has_orig ? "true" : "false",
                       tf.on_psn ? "true" : "false");
        }

        for (size_t k = 0; k < tf.count; k++) {
            const trophy_t *t = &tf.trophies[k];
            char date[32];
            if (t->earned) trophy_format_date(t->when, date, sizeof(date));
            else date[0] = '\0';

            if (is_csv) {
                append_csv_field(&sb, uinfo.display_name); sb_append_char(&sb, ',');
                append_csv_field(&sb, uinfo.id_hex); sb_append_char(&sb, ',');
                append_csv_field(&sb, title); sb_append_char(&sb, ',');
                append_csv_field(&sb, games[i].set); sb_append_char(&sb, ',');
                append_csv_field(&sb, ppsa); sb_appendf(&sb, ",%d,", t->id);
                append_csv_field(&sb, t->name ? t->name : ""); sb_append_char(&sb, ',');
                append_csv_field(&sb, trophy_grade_name(t->grade)); sb_appendf(&sb, ",%d,%s,", t->group, t->hidden ? "Yes" : "No");
                append_csv_field(&sb, trophy_status_name(t)); sb_append_char(&sb, ',');
                append_csv_field(&sb, date); sb_append_char(&sb, ',');
                append_csv_field(&sb, t->detail ? t->detail : "");
                sb_append(&sb, "\r\n");
            } else {
                if (k > 0) sb_append_char(&sb, ',');
                sb_appendf(&sb, "{\"id\":%d,\"name\":", t->id);
                sb_append_json_str(&sb, t->name ? t->name : "");
                sb_append(&sb, ",\"grade\":");
                sb_append_json_str(&sb, trophy_grade_name(t->grade));
                sb_appendf(&sb, ",\"group\":%d,\"hidden\":%s,\"earned\":%s,\"waiting\":%s,\"onlyOnThisPs5\":%s,\"status\":",
                           t->group,
                           t->hidden ? "true" : "false",
                           t->earned ? "true" : "false",
                           t->waiting ? "true" : "false",
                           t->here ? "true" : "false");
                sb_append_json_str(&sb, trophy_status_name(t));
                sb_append(&sb, ",\"date\":");
                sb_append_json_str(&sb, date);
                sb_append(&sb, ",\"detail\":");
                sb_append_json_str(&sb, t->detail ? t->detail : "");
                sb_append_char(&sb, '}');
            }
        }
        if (!is_csv) sb_append(&sb, "]}");
        trophy_file_free(&tf);
    }
    free(games);
    if (!is_csv) sb_append(&sb, "]}");

    char disp[160];
    snprintf(disp, sizeof(disp), "Content-Disposition: attachment; filename=\"ps5_trophies_%s.%s\"\r\n",
             user, is_csv ? "csv" : "json");
    send_response_ex(fd, 200, "OK",
                     is_csv ? "text/csv; charset=utf-8" : "application/json; charset=utf-8",
                     "no-store", disp, sb.data ? sb.data : "", sb.len);
    sb_free(&sb);
}

static void handle_api_logs(int fd) {
    char *logs = (char *)malloc(16385);
    if (!logs) { send_json_error(fd, 500, "Internal Server Error", "Out of memory."); return; }
    ps5_env_read_logs(logs, 16385);

    char run_ppsa[16] = "", run_name[64] = "";
    int any_running = ps5_env_get_running_game(run_ppsa, run_name);

    strbuf_t sb;
    sb_init(&sb);
    sb_append(&sb, "{\"ok\":true,\"logs\":");
    sb_append_json_str(&sb, logs);
    sb_appendf(&sb, ",\"anyGameRunning\":%s,\"runningPpsa\":", any_running ? "true" : "false");
    sb_append_json_str(&sb, run_ppsa);
    sb_append(&sb, ",\"runningApp\":");
    sb_append_json_str(&sb, run_name);
    sb_append(&sb, "}");
    free(logs);
    send_json(fd, 200, "OK", &sb);
    sb_free(&sb);
}

static size_t parse_content_length(const char *headers) {
    const char *p = headers;
    while (p && *p) {
        const char *eol = strstr(p, "\r\n");
        size_t len = eol ? (size_t)(eol - p) : strlen(p);
        if (len >= 15 && strncasecmp(p, "Content-Length:", 15) == 0) {
            return (size_t)strtoul(p + 15, NULL, 10);
        }
        if (!eol) break;
        p = eol + 2;
    }
    return 0;
}

static void handle_client(int fd, const char *ip, uint16_t port) {
    struct timeval tv;
    tv.tv_sec = 10;
    tv.tv_usec = 0;
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    size_t cap = 65536, used = 0;
    char *req = (char *)malloc(cap);
    if (!req) return;

    char *hdr_end = NULL;
    while (used + 1 < cap) {
        ssize_t n = recv(fd, req + used, cap - used - 1, 0);
        if (n <= 0) { free(req); return; }
        used += (size_t)n;
        req[used] = '\0';
        hdr_end = strstr(req, "\r\n\r\n");
        if (hdr_end) break;
    }
    if (!hdr_end) { free(req); return; }

    *hdr_end = '\0';
    char *body = hdr_end + 4;
    size_t body_have = used - (size_t)(body - req);
    size_t content_len = parse_content_length(req);
    if (content_len > (2u << 20)) {
        send_json_error(fd, 413, "Payload Too Large", "Request body too large.");
        free(req);
        return;
    }

    size_t total_need = (size_t)(body - req) + content_len;
    if (total_need + 1 > cap) {
        char *nr = (char *)realloc(req, total_need + 1);
        if (!nr) { free(req); return; }
        size_t boff = (size_t)(body - req);
        req = nr;
        body = req + boff;
        cap = total_need + 1;
    }
    while (body_have < content_len) {
        ssize_t n = recv(fd, body + body_have, content_len - body_have, 0);
        if (n <= 0) break;
        body_have += (size_t)n;
    }
    body[body_have] = '\0';

    /* Parse request line: METHOD TARGET HTTP/1.x */
    char method[16] = "", target[1024] = "";
    if (sscanf(req, "%15s %1023s", method, target) != 2) {
        send_json_error(fd, 400, "Bad Request", "Malformed HTTP request.");
        free(req);
        return;
    }

    char *q = strchr(target, '?');
    const char *query = "";
    if (q) { *q = '\0'; query = q + 1; }

    if (strcmp(method, "GET") == 0 && (strcmp(target, "/") == 0 || strcmp(target, "/index.html") == 0)) {
        send_response(fd, 200, "OK", "text/html; charset=utf-8", WEB_UI_HTML, strlen(WEB_UI_HTML));
    } else if (strcmp(method, "GET") == 0 && strcmp(target, "/logo.png") == 0) {
        send_response(fd, 200, "OK", "image/png", (const char *)APP_ICON_PNG, APP_ICON_PNG_LEN);
    } else if (strcmp(method, "GET") == 0 && strcmp(target, "/api/status") == 0) {
        handle_api_status(fd, ip, port);
    } else if (strcmp(method, "GET") == 0 && strcmp(target, "/api/users") == 0) {
        handle_api_users(fd);
    } else if (strcmp(method, "GET") == 0 && strcmp(target, "/api/games") == 0) {
        handle_api_games(fd, query);
    } else if (strcmp(method, "GET") == 0 && strcmp(target, "/api/game") == 0) {
        handle_api_game(fd, query);
    } else if (strcmp(method, "GET") == 0 && strcmp(target, "/api/icon") == 0) {
        handle_api_icon(fd, query);
    } else if (strcmp(method, "GET") == 0 && strcmp(target, "/api/backups") == 0) {
        handle_api_backups(fd, query);
    } else if (strcmp(method, "GET") == 0 && strcmp(target, "/api/backup/report") == 0) {
        handle_api_backup_report(fd, query);
    } else if (strcmp(method, "GET") == 0 && strcmp(target, "/api/download") == 0) {
        handle_api_download(fd, query);
    } else if (strcmp(method, "GET") == 0 && strcmp(target, "/api/usb") == 0) {
        handle_api_usb(fd);
    } else if (strcmp(method, "GET") == 0 && strcmp(target, "/api/usb/snapshots") == 0) {
        handle_api_usb_snapshots(fd, query);
    } else if (strcmp(method, "GET") == 0 && strcmp(target, "/api/export") == 0) {
        handle_api_export(fd, query);
    } else if (strcmp(method, "GET") == 0 && strcmp(target, "/api/logs") == 0) {
        handle_api_logs(fd);
    } else if (strcmp(method, "POST") == 0 && strcmp(target, "/api/unlock") == 0) {
        handle_api_unlock(fd, body, body_have);
    } else if (strcmp(method, "POST") == 0 && strcmp(target, "/api/restore") == 0) {
        handle_api_restore(fd, body, body_have);
    } else if (strcmp(method, "POST") == 0 && strcmp(target, "/api/backup") == 0) {
        handle_api_backup(fd, body, body_have);
    } else if (strcmp(method, "POST") == 0 && strcmp(target, "/api/backup/restore") == 0) {
        handle_api_backup_restore(fd, body, body_have);
    } else if (strcmp(method, "POST") == 0 && strcmp(target, "/api/backup/delete") == 0) {
        handle_api_backup_delete(fd, body, body_have);
    } else if (strcmp(method, "POST") == 0 && strcmp(target, "/api/backup/verify") == 0) {
        handle_api_backup_verify(fd, body, body_have);
    } else if (strcmp(method, "POST") == 0 && strcmp(target, "/api/inspect") == 0) {
        handle_api_inspect(fd, body, body_have);
    } else if (strcmp(method, "POST") == 0 && strcmp(target, "/api/upload") == 0) {
        handle_api_upload(fd, query, body, body_have);
    } else if (strcmp(method, "POST") == 0 && strcmp(target, "/api/usb/export") == 0) {
        handle_api_usb_export(fd, body, body_have);
    } else if (strcmp(method, "POST") == 0 && strcmp(target, "/api/usb/import") == 0) {
        handle_api_usb_import(fd, body, body_have);
    } else if (strcmp(method, "POST") == 0 && strcmp(target, "/api/shutdown") == 0) {
        strbuf_t sb;
        sb_init(&sb);
        sb_append(&sb, "{\"ok\":true}");
        send_json(fd, 200, "OK", &sb);
        sb_free(&sb);
        g_running = 0;
    } else {
        send_json_error(fd, 404, "Not Found", "Endpoint not found.");
    }

    free(req);
}

int http_server_bind(uint16_t port) {
    int srv = socket(AF_INET, SOCK_STREAM, 0);
    if (srv < 0) {
        ps5_env_log("socket() failed: errno=%d", errno);
        return -1;
    }

    int yes = 1;
    setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
#ifdef __PS5__
    addr.sin_len = sizeof(addr);
#endif
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(port);

    if (bind(srv, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        ps5_env_log("bind(0.0.0.0:%u) failed: errno=%d", (unsigned)port, errno);
        close(srv);
        return -2;
    }
    if (listen(srv, 16) != 0) {
        ps5_env_log("listen() failed: errno=%d", errno);
        close(srv);
        return -3;
    }
    ps5_env_log("HTTP server listening on 0.0.0.0:%u (fd=%d)", (unsigned)port, srv);
    return srv;
}

int http_server_serve(int srv, const char *ip, uint16_t port) {
    g_running = 1;
    while (g_running) {
        fd_set rfds;
        FD_ZERO(&rfds);
        FD_SET(srv, &rfds);
        struct timeval tv;
        tv.tv_sec = 1;
        tv.tv_usec = 0;

        int sel = select(srv + 1, &rfds, NULL, NULL, &tv);
        if (sel == 0) continue;
        if (sel < 0) {
            if (errno == EINTR) continue;
            ps5_env_log("select() failed: errno=%d", errno);
            break;
        }

        struct sockaddr_in cli;
        socklen_t clen = sizeof(cli);
        int fd = accept(srv, (struct sockaddr *)&cli, &clen);
        if (fd < 0) {
            if (errno == EINTR) continue;
            ps5_env_log("accept() failed: errno=%d", errno);
            break;
        }
        handle_client(fd, ip, port);
        close(fd);
    }

    close(srv);
    return 0;
}
