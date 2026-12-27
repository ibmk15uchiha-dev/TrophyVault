#include "catalog.h"
#include "json_util.h"
#include "ps5_env.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static inline uint32_t u32_be(const uint8_t *b, size_t o) {
    return ((uint32_t)b[o] << 24) |
           ((uint32_t)b[o + 1] << 16) |
           ((uint32_t)b[o + 2] << 8) |
           ((uint32_t)b[o + 3]);
}

static char *dup_str(const char *s) {
    if (!s) return NULL;
    size_t n = strlen(s);
    char *p = (char *)malloc(n + 1);
    if (!p) return NULL;
    memcpy(p, s, n + 1);
    return p;
}

static int is_valid_image_header(const uint8_t *b, size_t len, const char **out_mime) {
    if (len >= 8 && b[0] == 0x89 && b[1] == 'P' && b[2] == 'N' && b[3] == 'G' &&
        b[4] == 0x0D && b[5] == 0x0A && b[6] == 0x1A && b[7] == 0x0A) {
        if (out_mime) *out_mime = "image/png";
        return 1;
    }
    if (len >= 3 && b[0] == 0xFF && b[1] == 0xD8 && b[2] == 0xFF) {
        if (out_mime) *out_mime = "image/jpeg";
        return 1;
    }
    if (len >= 12 && memcmp(b, "RIFF", 4) == 0 && memcmp(b + 8, "WEBP", 4) == 0) {
        if (out_mime) *out_mime = "image/webp";
        return 1;
    }
    return 0;
}

static int has_img_ext(const char *name) {
    size_t n = strlen(name);
    if (n >= 4 && strcasecmp(name + n - 4, ".png") == 0) return 1;
    if (n >= 4 && strcasecmp(name + n - 4, ".jpg") == 0) return 1;
    if (n >= 5 && strcasecmp(name + n - 5, ".jpeg") == 0) return 1;
    if (n >= 5 && strcasecmp(name + n - 5, ".webp") == 0) return 1;
    return 0;
}

static int is_group_or_bg_name(const char *name) {
    return strncasecmp(name, "group", 5) == 0 ||
           strncasecmp(name, "grp", 3) == 0 ||
           strncasecmp(name, "gr0", 3) == 0 ||
           strncasecmp(name, "gr1", 3) == 0 ||
           strncasecmp(name, "bg", 2) == 0 ||
           strncasecmp(name, "back", 4) == 0 ||
           strcasecmp(name, "icon0.png") == 0 ||
           strcasecmp(name, "icon.png") == 0;
}

/* Extracts trailing integer before file extension (e.g. "trop_007.png" -> 7). Returns -1 if none. */
static int trailing_img_id(const char *name) {
    if (!has_img_ext(name)) return -1;
    const char *dot = strrchr(name, '.');
    if (!dot || dot == name) return -1;
    const char *p = dot;
    while (p > name && isdigit((unsigned char)p[-1])) p--;
    if (p == dot) return -1;
    long v = strtol(p, NULL, 10);
    return (v >= 0 && v < 4096) ? (int)v : -1;
}

static uint8_t *ucp_read_index(FILE *fp, uint32_t *out_count, size_t *out_need) {
    uint8_t head[0x20];
    if (fread(head, 1, sizeof(head), fp) != sizeof(head) || u32_be(head, 0) != 0xB228C60Au) {
        return NULL;
    }
    uint32_t n = u32_be(head, 0x10);
    if (n == 0 || n > 1024) return NULL;

    size_t need = 0x60 + (size_t)n * 64;
    if (need > (2u << 20)) return NULL;

    uint8_t *idx = (uint8_t *)malloc(need);
    if (!idx) return NULL;
    fseek(fp, 0, SEEK_SET);
    if (fread(idx, 1, need, fp) != need) {
        free(idx);
        return NULL;
    }
    if (out_count) *out_count = n;
    if (out_need) *out_need = need;
    return idx;
}

static void ucp_entry_name(const uint8_t *entry, char name[33]) {
    size_t l = 0;
    while (l < 32 && entry[l] != 0) {
        name[l] = (char)entry[l];
        l++;
    }
    name[l] = '\0';
}

size_t catalog_list_languages(const char *ucp_path, char langs[][32], size_t max_langs) {
    if (!ucp_path || !langs || max_langs == 0) return 0;
    FILE *fp = fopen(ucp_path, "rb");
    if (!fp) return 0;

    size_t need = 0;
    uint8_t *idx = ucp_read_index(fp, NULL, &need);
    fclose(fp);
    if (!idx) return 0;

    size_t count = 0;
    for (size_t o = 0x60; o + 64 <= need && count < max_langs; o += 64) {
        char name[33];
        ucp_entry_name(idx + o, name);
        size_t nlen = strlen(name);
        if (nlen > 14 && strncmp(name, "tropmeta_", 9) == 0 &&
            strcmp(name + nlen - 5, ".json") == 0) {
            size_t llen = nlen - 9 - 5;
            if (llen == 0 || llen >= 32) continue;
            char code[32];
            memcpy(code, name + 9, llen);
            code[llen] = '\0';
            int dup = 0;
            for (size_t j = 0; j < count; j++) {
                if (strcmp(langs[j], code) == 0) { dup = 1; break; }
            }
            if (!dup) {
                snprintf(langs[count], 32, "%s", code);
                count++;
            }
        }
    }
    free(idx);
    return count;
}

int catalog_load_names_lang(trophy_file_t *tf, const char *ucp_path, const char *lang,
                            char out_used_lang[32]) {
    if (out_used_lang) out_used_lang[0] = '\0';
    if (!tf || tf->count == 0 || !ucp_path) return -1;

    FILE *fp = fopen(ucp_path, "rb");
    if (!fp) return -1;

    size_t need = 0;
    uint8_t *idx = ucp_read_index(fp, NULL, &need);
    if (!idx) {
        fclose(fp);
        return -1;
    }

    char want_file[64] = "";
    if (lang && lang[0] && strlen(lang) < 28) {
        snprintf(want_file, sizeof(want_file), "tropmeta_%s.json", lang);
    }

    int best_rank = 999;
    uint64_t best_off = 0, best_size = 0;
    char best_name[33] = "";

    for (size_t o = 0x60; o + 64 <= need; o += 64) {
        char name[33];
        ucp_entry_name(idx + o, name);

        int rank = 999;
        if (want_file[0] && strcasecmp(name, want_file) == 0) rank = 0;
        else if (strcmp(name, "tropmeta_en-US.json") == 0) rank = 1;
        else if (strcmp(name, "tropmeta_en-GB.json") == 0) rank = 2;
        else if (strncmp(name, "tropmeta_", 9) == 0) rank = 3;

        if (rank < best_rank) {
            best_rank = rank;
            best_off = ((uint64_t)u32_be(idx, o + 32) << 32) | u32_be(idx, o + 36);
            best_size = ((uint64_t)u32_be(idx, o + 40) << 32) | u32_be(idx, o + 44);
            snprintf(best_name, sizeof(best_name), "%s", name);
        }
    }
    free(idx);

    if (best_rank == 999 || best_size == 0 || best_size > (2u << 20)) {
        fclose(fp);
        return -1;
    }

    if (out_used_lang) {
        size_t blen = strlen(best_name);
        if (blen > 14 && strncmp(best_name, "tropmeta_", 9) == 0 && strcmp(best_name + blen - 5, ".json") == 0) {
            size_t llen = blen - 14;
            if (llen >= 32) llen = 31;
            memcpy(out_used_lang, best_name + 9, llen);
            out_used_lang[llen] = '\0';
        }
    }

    uint8_t *jbuf = (uint8_t *)malloc((size_t)best_size + 1);
    if (!jbuf) { fclose(fp); return -1; }
    if (fseek(fp, (long)best_off, SEEK_SET) != 0 || fread(jbuf, 1, (size_t)best_size, fp) != (size_t)best_size) {
        free(jbuf);
        fclose(fp);
        return -1;
    }
    fclose(fp);
    jbuf[best_size] = '\0';

    jval_t *root = json_parse((const char *)jbuf, (size_t)best_size);
    free(jbuf);
    if (!root) return -1;

    jval_t *meta = json_get(root, "metadata");
    jval_t *list = json_get(meta, "trophyMetadata");
    if (list && list->type == J_ARR) {
        for (size_t i = 0; i < list->u.arr.len; i++) {
            jval_t *item = list->u.arr.items[i];
            int id = json_int(json_get(item, "id"), -1);
            if (id < 0) continue;
            for (size_t k = 0; k < tf->count; k++) {
                if (tf->trophies[k].id == id) {
                    const char *tname = json_str(json_get(item, "name"));
                    const char *tdetail = json_str(json_get(item, "detail"));
                    int hidden = json_bool(json_get(item, "hidden"), 0);
                    if (tname && tname[0]) {
                        free(tf->trophies[k].name);
                        tf->trophies[k].name = dup_str(tname);
                    }
                    if (tdetail) {
                        free(tf->trophies[k].detail);
                        tf->trophies[k].detail = dup_str(tdetail);
                    }
                    tf->trophies[k].hidden = hidden;
                    break;
                }
            }
        }
    }

    json_free(root);
    return 0;
}

int catalog_load_names(trophy_file_t *tf, const char *ucp_path) {
    return catalog_load_names_lang(tf, ucp_path, NULL, NULL);
}

static int name_matches_icon(const char *entry, const char *const *cands, size_t ncands) {
    for (size_t i = 0; i < ncands; i++) {
        if (strcasecmp(entry, cands[i]) == 0) return (int)i;
    }
    return -1;
}

int catalog_extract_icon(const char *ucp_path, int trophy_id,
                         uint8_t **out_data, size_t *out_len,
                         const char **out_mime) {
    if (out_data) *out_data = NULL;
    if (out_len) *out_len = 0;
    if (out_mime) *out_mime = "image/png";
    if (!ucp_path || !out_data || !out_len) return -1;

    FILE *fp = fopen(ucp_path, "rb");
    if (!fp) return -1;

    size_t need = 0;
    uint8_t *idx = ucp_read_index(fp, NULL, &need);
    if (!idx) {
        fclose(fp);
        return -1;
    }

    char c0[33], c1[33], c2[33], c3[33], c4[33], c5[33], c6[33], c7[33], c8[33];
    const char *cands[9];
    size_t ncands = 0;

    if (trophy_id < 0) {
        cands[ncands++] = "icon0.png";
        cands[ncands++] = "group000.png";
        cands[ncands++] = "gr000.png";
        cands[ncands++] = "grp000.png";
        cands[ncands++] = "icon.png";
        cands[ncands++] = "ICON0.PNG";
    } else {
        snprintf(c0, sizeof(c0), "trop%03d.png", trophy_id);
        snprintf(c1, sizeof(c1), "trophy%03d.png", trophy_id);
        snprintf(c2, sizeof(c2), "trophy_%03d.png", trophy_id);
        snprintf(c3, sizeof(c3), "trop_%03d.png", trophy_id);
        snprintf(c4, sizeof(c4), "t_%03d.png", trophy_id);
        snprintf(c5, sizeof(c5), "icon%03d.png", trophy_id);
        snprintf(c6, sizeof(c6), "icon_%03d.png", trophy_id);
        snprintf(c7, sizeof(c7), "trop%d.png", trophy_id);
        snprintf(c8, sizeof(c8), "trophy%d.png", trophy_id);
        cands[ncands++] = c0; cands[ncands++] = c1; cands[ncands++] = c2;
        cands[ncands++] = c3; cands[ncands++] = c4; cands[ncands++] = c5;
        cands[ncands++] = c6; cands[ncands++] = c7; cands[ncands++] = c8;
    }

    int best_rank = 999;
    uint64_t best_off = 0, best_size = 0;

    for (size_t o = 0x60; o + 64 <= need; o += 64) {
        char name[33];
        ucp_entry_name(idx + o, name);
        int rank = name_matches_icon(name, cands, ncands);
        if (rank < 0 && trophy_id >= 0 && has_img_ext(name) && !is_group_or_bg_name(name)) {
            /* Flexible patterns: TROP0000.PNG, 000.png, icon-000.png, etc. */
            if (trailing_img_id(name) == trophy_id) {
                /* Prefer entries containing "trop" or "icon" over generic names */
                if (strncasecmp(name, "trop", 4) == 0) rank = 10;
                else if (strncasecmp(name, "icon", 4) == 0) rank = 11;
                else if (name[0] == 't' || name[0] == 'T') rank = 12;
                else rank = 20;
            }
        }
        if (rank >= 0 && rank < best_rank) {
            uint64_t sz = ((uint64_t)u32_be(idx, o + 40) << 32) | u32_be(idx, o + 44);
            if (sz > 8 && sz <= (4u << 20)) {
                best_rank = rank;
                best_off = ((uint64_t)u32_be(idx, o + 32) << 32) | u32_be(idx, o + 36);
                best_size = sz;
            }
        }
    }

    if (best_rank == 999 && trophy_id >= 0) {
#ifdef __PS5__
        static char last_logged[128] = "";
        if (strcmp(last_logged, ucp_path) != 0) {
            snprintf(last_logged, sizeof(last_logged), "%s", ucp_path);
            size_t total = (need - 0x60) / 64;
            ps5_env_log("No icon match in %s (%zu entries, wanted id=%d). First entries:", ucp_path, total, trophy_id);
            for (size_t o = 0x60, i = 0; o + 64 <= need && i < 20; o += 64, i++) {
                char nm[33];
                ucp_entry_name(idx + o, nm);
                uint64_t sz = ((uint64_t)u32_be(idx, o + 40) << 32) | u32_be(idx, o + 44);
                ps5_env_log("  UCP[%zu]: '%s' (%llu bytes)", i, nm, (unsigned long long)sz);
            }
        }
#endif
    }
    free(idx);

    if (best_rank == 999 || best_size == 0 || best_size > (4u << 20)) {
        fclose(fp);
        return -1;
    }

    uint8_t *buf = (uint8_t *)malloc((size_t)best_size);
    if (!buf) { fclose(fp); return -1; }
    if (fseek(fp, (long)best_off, SEEK_SET) != 0 || fread(buf, 1, (size_t)best_size, fp) != (size_t)best_size) {
        free(buf);
        fclose(fp);
        return -1;
    }
    fclose(fp);

    const char *mime = "image/png";
    if (!is_valid_image_header(buf, (size_t)best_size, &mime)) {
        free(buf);
        return -1;
    }

    *out_data = buf;
    *out_len = (size_t)best_size;
    if (out_mime) *out_mime = mime;
    return 0;
}

char *param_json_title(const uint8_t *data, size_t len) {
    if (!data || len == 0) return NULL;
    jval_t *root = json_parse((const char *)data, len);
    if (!root) return NULL;

    jval_t *lp = json_get(root, "localizedParameters");
    const char *title = NULL;

    if (lp && lp->type == J_OBJ) {
        title = json_str(json_get(json_get(lp, "en-US"), "titleName"));
        if (!title || !title[0]) {
            const char *def_lang = json_str(json_get(lp, "defaultLanguage"));
            if (def_lang && def_lang[0]) {
                title = json_str(json_get(json_get(lp, def_lang), "titleName"));
            }
        }
        if (!title || !title[0]) {
            for (size_t i = 0; i < lp->u.obj.len; i++) {
                const char *cand = json_str(json_get(lp->u.obj.pairs[i].val, "titleName"));
                if (cand && cand[0]) { title = cand; break; }
            }
        }
    }

    char *res = (title && title[0]) ? dup_str(title) : NULL;
    json_free(root);
    return res;
}

int npbind_extract_set(const uint8_t *data, size_t len, char out_set[16]) {
    if (!data || len < 12) return -1;
    for (size_t i = 0; i + 12 <= len; i++) {
        if (data[i] == 'N' && data[i + 1] == 'P' && data[i + 2] == 'W' && data[i + 3] == 'R' &&
            isdigit(data[i + 4]) && isdigit(data[i + 5]) && isdigit(data[i + 6]) &&
            isdigit(data[i + 7]) && isdigit(data[i + 8]) &&
            data[i + 9] == '_' && isdigit(data[i + 10]) && isdigit(data[i + 11])) {
            memcpy(out_set, data + i, 12);
            out_set[12] = '\0';
            return 0;
        }
    }
    return -1;
}
