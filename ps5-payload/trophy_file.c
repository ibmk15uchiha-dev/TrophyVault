#include "trophy_file.h"
#include "sha256.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>

#define TRP_HEAD         0x40
#define TRP_BLOCK        0x400
#define TRP_STRIDE       0x420
#define TRP_RECORDS_FROM 0x1C0

/* Microseconds between 0001-01-01T00:00:00Z and 1970-01-01T00:00:00Z */
#define UNIX_EPOCH_USEC  62135596800000000ULL

static inline uint32_t u32_be(const uint8_t *b, size_t o) {
    return ((uint32_t)b[o] << 24) |
           ((uint32_t)b[o + 1] << 16) |
           ((uint32_t)b[o + 2] << 8) |
           ((uint32_t)b[o + 3]);
}

static inline uint64_t u64_be(const uint8_t *b, size_t o) {
    return ((uint64_t)u32_be(b, o) << 32) | (uint64_t)u32_be(b, o + 4);
}

static inline void put32_be(uint8_t *b, size_t o, uint32_t v) {
    b[o]     = (uint8_t)(v >> 24);
    b[o + 1] = (uint8_t)(v >> 16);
    b[o + 2] = (uint8_t)(v >> 8);
    b[o + 3] = (uint8_t)(v);
}

static inline void put64_be(uint8_t *b, size_t o, uint64_t v) {
    put32_be(b, o, (uint32_t)(v >> 32));
    put32_be(b, o + 4, (uint32_t)(v));
}

static inline void later_be(uint8_t *b, size_t o, uint64_t v) {
    if (v > u64_be(b, o)) put64_be(b, o, v);
}

static inline int get_bit(const uint8_t *s, size_t at, int id) {
    return ((s[at + (size_t)(id / 8)] >> (id % 8)) & 1) != 0;
}

static char *dup_str(const char *s) {
    if (!s) return NULL;
    size_t n = strlen(s);
    char *p = (char *)malloc(n + 1);
    if (!p) return NULL;
    memcpy(p, s, n + 1);
    return p;
}

static int find_group_off(const trophy_file_t *tf, int group_id) {
    for (size_t i = 0; i < tf->group_count; i++) {
        if (tf->groups[i].id == group_id) return tf->groups[i].off;
    }
    return -1;
}

static int cmp_trophy_id(const void *a, const void *b) {
    const trophy_t *ta = (const trophy_t *)a;
    const trophy_t *tb = (const trophy_t *)b;
    return (ta->id > tb->id) - (ta->id < tb->id);
}

static size_t find_records(const uint8_t *s, size_t slen, uint32_t kind, uint32_t size,
                           int *out, size_t max_out) {
    size_t n = 0;
    for (size_t o = TRP_RECORDS_FROM; o + 0x20 <= slen; o += 16) {
        if (u32_be(s, o) == kind && u32_be(s, o + 4) == size) {
            if (out && n < max_out) out[n] = (int)o;
            n++;
        }
    }
    return n;
}

int trophy_file_parse(trophy_file_t *tf, const uint8_t *data, size_t len) {
    memset(tf, 0, sizeof(*tf));

    if (!data || len < TRP_HEAD + TRP_STRIDE || (len - TRP_HEAD) % TRP_STRIDE != 0 ||
        data[0] != 'T' || data[1] != '2' || data[2] != 'P' || data[3] != 'D') {
        if (data && len >= 4) {
            snprintf(tf->report, sizeof(tf->report),
                     "not the expected shape, size %zu, starts with %02X-%02X-%02X-%02X",
                     len, data[0], data[1], data[2], data[3]);
        } else {
            snprintf(tf->report, sizeof(tf->report), "not the expected shape, size %zu", len);
        }
        return -1;
    }

    tf->shape = 1;
    tf->raw_len = len;
    tf->blocks = (len - TRP_HEAD) / TRP_STRIDE;
    tf->stream_len = TRP_HEAD + tf->blocks * TRP_BLOCK;
    tf->stream = (uint8_t *)malloc(tf->stream_len);
    tf->summed = (uint8_t *)calloc(tf->blocks ? tf->blocks : 1, 1);
    if (!tf->stream || !tf->summed) {
        trophy_file_free(tf);
        snprintf(tf->report, sizeof(tf->report), "out of memory");
        return -1;
    }

    memcpy(tf->stream, data, TRP_HEAD);
    int wrong = 0;
    for (size_t k = 0; k < tf->blocks; k++) {
        size_t o = TRP_HEAD + k * TRP_STRIDE;
        memcpy(tf->stream + TRP_HEAD + k * TRP_BLOCK, data + o, TRP_BLOCK);

        int any = 0;
        for (size_t i = 0; i < TRP_BLOCK; i++) {
            if (data[o + i] != 0) { any = 1; break; }
        }
        int blank = 1;
        for (size_t i = 0; i < 32; i++) {
            if (data[o + TRP_BLOCK + i] != 0) { blank = 0; break; }
        }
        if (!any && blank) continue;
        if (!any) tf->summed[k] = 1;

        uint8_t want[32];
        sha256_compute(data + o, TRP_BLOCK, want);
        if (memcmp(want, data + o + TRP_BLOCK, 32) != 0) wrong++;
    }
    tf->hashes = (wrong == 0);

    /* Grades & packs from 0x500/0xC0 records */
    int grades[TRP_MAX_TROPHIES];
    int packs[TRP_MAX_TROPHIES];
    memset(grades, 0, sizeof(grades));
    memset(packs, 0, sizeof(packs));

    for (size_t o = TRP_RECORDS_FROM; o + 0xC0 <= tf->stream_len; o += 16) {
        if (u32_be(tf->stream, o) == 0x500u && u32_be(tf->stream, o + 4) == 0xC0u) {
            uint32_t tid = u32_be(tf->stream, o + 0x10);
            uint32_t gr  = u32_be(tf->stream, o + 0x14);
            uint32_t pk  = u32_be(tf->stream, o + 0x24);
            if (tid < TRP_MAX_TROPHIES && gr >= 1 && gr <= 4) {
                grades[tid] = (int)gr;
                packs[tid] = (pk == 0xFFFFFFFFu) ? 0 : (int)pk;
            }
        }
    }

    /* Trophies from 0x800/0x50 records */
    uint8_t seen[TRP_MAX_TROPHIES];
    memset(seen, 0, sizeof(seen));
    tf->trophies = (trophy_t *)calloc(TRP_MAX_TROPHIES, sizeof(trophy_t));
    if (!tf->trophies) {
        trophy_file_free(tf);
        return -1;
    }

    int odd = 0;
    size_t tcount = 0;
    for (size_t o = TRP_RECORDS_FROM; o + 0x50 <= tf->stream_len; o += 16) {
        if (u32_be(tf->stream, o) == 0x800u && u32_be(tf->stream, o + 4) == 0x50u) {
            uint32_t id = u32_be(tf->stream, o + 0x10);
            uint32_t flags = u32_be(tf->stream, o + 0x14);
            if (id >= TRP_MAX_TROPHIES || seen[id]) continue;
            if ((flags & ~0x11u) != 0) { odd++; continue; }
            seen[id] = 1;

            trophy_t *t = &tf->trophies[tcount++];
            t->id = (int)id;
            t->grade = grades[id];
            t->group = packs[id];
            t->when = u64_be(tf->stream, o + 0x20);
            t->earned = (flags & 1u) != 0;
            t->waiting = (flags & 0x10u) != 0;
            t->here = 0;
            t->state_off = (int)o;

            char nb[32];
            snprintf(nb, sizeof(nb), "Trophy %u", id);
            t->name = dup_str(nb);
            t->detail = dup_str("");
        }
    }
    tf->count = tcount;
    if (tcount > 1) qsort(tf->trophies, tcount, sizeof(trophy_t), cmp_trophy_id);

    /* Find head2 (0x2/0x60), title (0x600/0x1F0), groups (0x700/0xB0) */
    int h_pos[16], r6_pos[16], r7_pos[TRP_MAX_GROUPS];
    size_t hc  = find_records(tf->stream, tf->stream_len, 0x2u, 0x60u, h_pos, 16);
    size_t r6c = find_records(tf->stream, tf->stream_len, 0x600u, 0x1F0u, r6_pos, 16);
    size_t r7c = find_records(tf->stream, tf->stream_len, 0x700u, 0xB0u, r7_pos, TRP_MAX_GROUPS);

    tf->records = (hc > 0 && r6c > 0 && r7c > 0 &&
                   (size_t)r6_pos[0] + 0x190 <= tf->stream_len &&
                   (size_t)r7_pos[0] + 0x50 <= tf->stream_len);

    size_t r7_store = r7c < TRP_MAX_GROUPS ? r7c : TRP_MAX_GROUPS;
    for (size_t i = 0; i < r7_store; i++) {
        if ((size_t)r7_pos[i] + 0xB0 <= tf->stream_len) {
            int gid = (int)u32_be(tf->stream, (size_t)r7_pos[i] + 0x10);
            int idx = -1;
            for (size_t j = 0; j < tf->group_count; j++) {
                if (tf->groups[j].id == gid) { idx = (int)j; break; }
            }
            if (idx >= 0) tf->groups[idx].off = r7_pos[i];
            else if (tf->group_count < TRP_MAX_GROUPS) {
                tf->groups[tf->group_count].id = gid;
                tf->groups[tf->group_count].off = r7_pos[i];
                tf->group_count++;
            }
        }
    }

    if (tf->records) {
        tf->head2 = h_pos[0];
        tf->title = r6_pos[0];
    }

    int differ = 0;
    if (tf->records) {
        for (size_t i = 0; i < tf->count; i++) {
            trophy_t *t = &tf->trophies[i];
            if (t->id >= 128) { differ++; continue; }
            if (get_bit(tf->stream, (size_t)tf->title + 0x80, t->id) != t->earned ||
                get_bit(tf->stream, (size_t)tf->title + 0x180, t->id) != t->waiting) {
                differ++;
            }
        }
    }

    tf->masks = (tf->records && differ == 0 && odd == 0);
    tf->understood = (tf->shape && tf->hashes && tf->records && tf->masks && tf->count > 0);

    int earned = 0, waiting = 0, no_grade = 0;
    tf->packs_fit = tf->understood;
    for (size_t i = 0; i < tf->count; i++) {
        trophy_t *t = &tf->trophies[i];
        if (t->earned) earned++;
        if (t->waiting) waiting++;
        if (t->earned && !t->waiting) tf->on_psn = 1;
        if (t->grade == 0) no_grade++;
        if (tf->packs_fit) {
            int goff = find_group_off(tf, t->group);
            if (t->grade <= 0 || goff < 0 || t->id >= 128 ||
                (!t->earned && get_bit(tf->stream, (size_t)goff + 0x40, t->id))) {
                tf->packs_fit = 0;
            }
        }
    }

    char diff_str[16];
    if (tf->records) snprintf(diff_str, sizeof(diff_str), "%d", differ);
    else snprintf(diff_str, sizeof(diff_str), "-");

    snprintf(tf->report, sizeof(tf->report),
             "size %zu, bad hashes %d, trophies %zu, earned %d, waiting for PSN %d, no grade %d, odd states %d, records %zu/%zu/%zu, marks that differ %s",
             len, wrong, tf->count, earned, waiting, no_grade, odd, hc, r6c, r7c, diff_str);

    return 0;
}

void trophy_file_free(trophy_file_t *tf) {
    if (!tf) return;
    if (tf->trophies) {
        for (size_t i = 0; i < tf->count; i++) {
            free(tf->trophies[i].name);
            free(tf->trophies[i].detail);
        }
        free(tf->trophies);
    }
    free(tf->stream);
    free(tf->summed);
    memset(tf, 0, sizeof(*tf));
}

static int id_in_list(int id, const int *ids, size_t n) {
    for (size_t i = 0; i < n; i++) {
        if (ids[i] == id) return 1;
    }
    return 0;
}

static int find_id_index(int id, const int *ids, size_t n) {
    for (size_t i = 0; i < n; i++) {
        if (ids[i] == id) return (int)i;
    }
    return -1;
}

static int cmp_u64(const void *a, const void *b) {
    uint64_t x = *(const uint64_t *)a;
    uint64_t y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}

static uint64_t rng_state = 0;
static uint64_t rng_next(void) {
    if (rng_state == 0) {
        rng_state = trophy_now_utc_usec() ^ 0x9E3779B97F4A7C15ULL;
        if (rng_state == 0) rng_state = 0x123456789ABCDEFULL;
    }
    /* xorshift64* */
    uint64_t x = rng_state;
    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    rng_state = x;
    return x * 2685821657736338717ULL;
}

void trophy_generate_random_dates(const trophy_file_t *tf, const int *ids, size_t id_count,
                                  uint64_t range_start_usec, uint64_t range_end_usec,
                                  uint64_t *out_usec) {
    if (!tf || !ids || !out_usec || id_count == 0) return;
    memset(out_usec, 0, id_count * sizeof(uint64_t));

    int non_plat[TRP_MAX_TROPHIES];
    int plats[TRP_MAX_TROPHIES];
    size_t np = 0, pl = 0;
    uint64_t latest_earned = 0;

    for (size_t i = 0; i < tf->count; i++) {
        const trophy_t *t = &tf->trophies[i];
        if (t->earned && t->group == 0 && t->grade != 1 && t->when > latest_earned) {
            latest_earned = t->when;
        }
        int idx = find_id_index(t->id, ids, id_count);
        if (idx < 0 || t->earned) continue;
        if (t->grade == 1) plats[pl++] = idx;
        else non_plat[np++] = idx;
    }

    size_t n = np + pl;
    if (n == 0) return;

    uint64_t now_usec = trophy_now_utc_usec();
    uint64_t now_sec = now_usec / 1000000ULL;
    uint64_t end_sec = (range_end_usec > 0) ? (range_end_usec / 1000000ULL) : (now_sec > 300 ? now_sec - 300 : now_sec);
    if (end_sec > now_sec) end_sec = now_sec;
    uint64_t start_sec = (range_start_usec > 0) ? (range_start_usec / 1000000ULL) : (end_sec > 60ULL * 86400ULL ? end_sec - 60ULL * 86400ULL : 0);
    if (start_sec > end_sec) { uint64_t tmp = start_sec; start_sec = end_sec; end_sec = tmp; }

    if (np == 0 && pl > 0 && latest_earned > 0) {
        uint64_t le_sec = latest_earned / 1000000ULL;
        if (start_sec <= le_sec) {
            start_sec = le_sec + 1;
            if (end_sec < start_sec) end_sec = (start_sec + 60 <= now_sec) ? start_sec + 60 : now_sec;
            if (end_sec < start_sec) start_sec = end_sec;
        }
    }
    if (end_sec - start_sec < n) {
        start_sec = (end_sec > n) ? (end_sec - n) : 0;
    }

    uint64_t pool[TRP_MAX_TROPHIES];
    uint64_t span = (end_sec > start_sec) ? (end_sec - start_sec) : 0;
    for (size_t i = 0; i < n; i++) {
        uint64_t off = (span > 0) ? (rng_next() % (span + 1)) : 0;
        pool[i] = start_sec + off;
    }
    qsort(pool, n, sizeof(uint64_t), cmp_u64);

    for (size_t i = 1; i < n; i++) {
        if (pool[i] <= pool[i - 1]) pool[i] = pool[i - 1] + 1;
    }
    if (pool[n - 1] > now_sec) {
        uint64_t shift = pool[n - 1] - now_sec;
        for (size_t i = 0; i < n; i++) pool[i] = (pool[i] > shift) ? (pool[i] - shift) : 0;
    }

    /* Fisher-Yates shuffle non-platinum indices so unlock order isn't sequential by ID */
    for (size_t i = np; i > 1; i--) {
        size_t j = (size_t)(rng_next() % i);
        int tmp = non_plat[i - 1];
        non_plat[i - 1] = non_plat[j];
        non_plat[j] = tmp;
    }

    size_t k = 0;
    for (size_t i = 0; i < np; i++) out_usec[non_plat[i]] = pool[k++] * 1000000ULL;
    for (size_t i = 0; i < pl; i++) out_usec[plats[i]] = pool[k++] * 1000000ULL;
}

int trophy_file_unlock(const trophy_file_t *tf, const int *ids, size_t id_count,
                       uint64_t utc_usec, int here,
                       uint8_t **out_data, size_t *out_len,
                       char *errbuf, size_t errlen) {
    return trophy_file_unlock_dates(tf, ids, id_count, NULL, utc_usec, here,
                                    out_data, out_len, errbuf, errlen);
}

int trophy_file_unlock_dates(const trophy_file_t *tf, const int *ids, size_t id_count,
                             const uint64_t *per_id_usec,
                             uint64_t utc_usec, int here,
                             uint8_t **out_data, size_t *out_len,
                             char *errbuf, size_t errlen) {
    *out_data = NULL;
    *out_len = 0;

    if (!tf->packs_fit) {
        snprintf(errbuf, errlen, "This game's trophy file is not fully understood, so it is left alone.");
        return -1;
    }

    /* Check if any requested platinum requires base game trophies first */
    int has_plat = 0;
    for (size_t i = 0; i < tf->count; i++) {
        if (tf->trophies[i].grade == 1 && !tf->trophies[i].earned && id_in_list(tf->trophies[i].id, ids, id_count)) {
            has_plat = 1;
            break;
        }
    }
    if (has_plat) {
        for (size_t i = 0; i < tf->count; i++) {
            const trophy_t *t = &tf->trophies[i];
            if (t->group == 0 && t->grade != 1 && !t->earned && !id_in_list(t->id, ids, id_count)) {
                snprintf(errbuf, errlen, "The platinum needs all the other trophies of the base game first.");
                return -2;
            }
        }
    }

    uint8_t *s = (uint8_t *)malloc(tf->stream_len);
    if (!s) {
        snprintf(errbuf, errlen, "Out of memory.");
        return -3;
    }
    memcpy(s, tf->stream, tf->stream_len);

    static const uint8_t unlock_tag[16] = {
        0x55, 0, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 0, 0, 0, 1
    };

    uint64_t seq_when = utc_usec;
    uint64_t max_non_plat = 0;
    size_t changed = 0;

    /* Pass 0: non-platinum, Pass 1: platinum last */
    for (int pass = 0; pass < 2; pass++) {
        for (size_t i = 0; i < tf->count; i++) {
            const trophy_t *t = &tf->trophies[i];
            int idx = find_id_index(t->id, ids, id_count);
            if (t->earned || idx < 0) continue;
            if ((pass == 0 && t->grade == 1) || (pass == 1 && t->grade != 1)) continue;

            uint64_t when;
            if (per_id_usec && per_id_usec[idx] > 0) {
                when = per_id_usec[idx];
                if (t->grade == 1 && max_non_plat > 0 && when <= max_non_plat) {
                    when = max_non_plat + 1000000ULL;
                }
            } else {
                when = seq_when;
                seq_when += 1000000ULL;
            }
            if (t->grade != 1 && when > max_non_plat) max_non_plat = when;

            int o = t->state_off;
            int g = find_group_off(tf, t->group);
            if (g < 0) { free(s); snprintf(errbuf, errlen, "Missing trophy group."); return -4; }

            put32_be(s, (size_t)o + 0x14, here ? 0x01u : 0x11u);
            put32_be(s, (size_t)o + 0x18, 0x2000u);
            put64_be(s, (size_t)o + 0x20, when);
            put64_be(s, (size_t)o + 0x30, when);
            memcpy(s + o + 0x40, unlock_tag, 16);

            uint8_t bit = (uint8_t)(1u << (t->id % 8));
            s[(size_t)tf->title + 0x80 + (size_t)(t->id / 8)] |= bit;
            s[(size_t)g + 0x40 + (size_t)(t->id / 8)] |= bit;
            if (here) {
                s[(size_t)tf->title + 0x180 + (size_t)(t->id / 8)] &= (uint8_t)~bit;
            } else {
                s[(size_t)tf->title + 0x180 + (size_t)(t->id / 8)] |= bit;
            }

            later_be(s, (size_t)tf->title + 0x40, when);
            later_be(s, (size_t)tf->title + 0x70, when);
            later_be(s, (size_t)g + 0x20, when);

            if (!here && when > u64_be(s, (size_t)tf->head2 + 0x20)) {
                put64_be(s, (size_t)tf->head2 + 0x20, when);
                put64_be(s, (size_t)tf->head2 + 0x28, 0);
            }
            put64_be(s, (size_t)tf->head2 + 0x18, u64_be(s, (size_t)tf->head2 + 0x18) + 2);
            put64_be(s, (size_t)tf->title + 0x10, u64_be(s, (size_t)tf->title + 0x10) + 1);

            changed++;
        }
    }

    if (changed == 0) {
        free(s);
        snprintf(errbuf, errlen, "Nothing to unlock — selected trophies are already unlocked.");
        return -5;
    }

    /* Pack with SHA-256 checksums */
    size_t rlen = TRP_HEAD + tf->blocks * TRP_STRIDE;
    uint8_t *res = (uint8_t *)calloc(rlen, 1);
    if (!res) {
        free(s);
        snprintf(errbuf, errlen, "Out of memory.");
        return -3;
    }

    memcpy(res, s, TRP_HEAD);
    for (size_t k = 0; k < tf->blocks; k++) {
        size_t from = TRP_HEAD + k * TRP_BLOCK;
        size_t to = TRP_HEAD + k * TRP_STRIDE;
        memcpy(res + to, s + from, TRP_BLOCK);
        int any = 0;
        for (size_t i = 0; i < TRP_BLOCK; i++) {
            if (s[from + i] != 0) { any = 1; break; }
        }
        if (any || tf->summed[k]) {
            sha256_compute(s + from, TRP_BLOCK, res + to + TRP_BLOCK);
        }
    }
    free(s);

    /* Self-check by re-parsing the result */
    trophy_file_t check;
    trophy_file_parse(&check, res, rlen);
    int ok = (check.packs_fit && rlen == tf->raw_len && check.count == tf->count);
    for (size_t i = 0; ok && i < tf->count; i++) {
        const trophy_t *old_t = &tf->trophies[i];
        const trophy_t *new_t = &check.trophies[i];
        int req = id_in_list(old_t->id, ids, id_count);
        int exp_earned = old_t->earned || req;
        int exp_waiting = (old_t->earned || !req) ? old_t->waiting : !here;
        if (new_t->id != old_t->id || new_t->earned != exp_earned || new_t->waiting != exp_waiting) {
            ok = 0;
        }
    }
    trophy_file_free(&check);

    if (!ok) {
        free(res);
        snprintf(errbuf, errlen, "The changed file did not pass the self-verification check.");
        return -6;
    }

    *out_data = res;
    *out_len = rlen;
    return (int)changed;
}

void trophy_file_mark_own(trophy_file_t *tf, const uint8_t *orig_data, size_t orig_len) {
    if (!tf || !orig_data || orig_len == 0) return;
    trophy_file_t old;
    trophy_file_parse(&old, orig_data, orig_len);
    if (!old.shape) { trophy_file_free(&old); return; }

    for (size_t i = 0; i < tf->count; i++) {
        trophy_t *t = &tf->trophies[i];
        t->here = 0;
        for (size_t j = 0; j < old.count; j++) {
            if (old.trophies[j].id == t->id) {
                t->here = (!old.trophies[j].earned && t->earned && !t->waiting);
                break;
            }
        }
    }
    trophy_file_free(&old);
}

const char *trophy_grade_name(int grade) {
    switch (grade) {
        case 1: return "Platinum";
        case 2: return "Gold";
        case 3: return "Silver";
        case 4: return "Bronze";
        default: return "?";
    }
}

const char *trophy_status_name(const trophy_t *t) {
    if (!t->earned) return t->waiting ? "In progress" : "Locked";
    if (t->here)    return "Only on this PS5";
    if (t->waiting) return "Not on PSN yet";
    return "On PSN";
}

void trophy_format_date(uint64_t when_usec, char *buf, size_t len) {
    if (when_usec == 0) {
        snprintf(buf, len, "No date");
        return;
    }
    if (when_usec < UNIX_EPOCH_USEC) {
        buf[0] = '\0';
        return;
    }
    time_t sec = (time_t)((when_usec - UNIX_EPOCH_USEC) / 1000000ULL);
    struct tm tmv;
#if defined(_WIN32)
    gmtime_s(&tmv, &sec);
#else
    localtime_r(&sec, &tmv);
#endif
    strftime(buf, len, "%Y-%m-%d %H:%M", &tmv);
}

uint64_t trophy_now_utc_usec(void) {
    struct timeval tv;
    if (gettimeofday(&tv, NULL) != 0) {
        return UNIX_EPOCH_USEC + (uint64_t)time(NULL) * 1000000ULL;
    }
    return UNIX_EPOCH_USEC + (uint64_t)tv.tv_sec * 1000000ULL + (uint64_t)tv.tv_usec;
}
