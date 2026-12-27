#ifndef TROPHY_FILE_H
#define TROPHY_FILE_H

#include <stddef.h>
#include <stdint.h>

#define TRP_MAX_TROPHIES 1024
#define TRP_MAX_GROUPS   128

typedef struct {
    int id;
    int grade;      /* 1 platinum, 2 gold, 3 silver, 4 bronze */
    int group;      /* 0 base game, >0 DLC */
    int hidden;     /* 1 if hidden/secret trophy in TROPHY.UCP */
    int earned;
    int waiting;    /* marked to be sent to PSN */
    int here;       /* unlocked locally by this tool (vs original) */
    uint64_t when;  /* microseconds since 0001-01-01 UTC */
    char *name;
    char *detail;
    int state_off;  /* offset in stream[] */
} trophy_t;

typedef struct {
    int id;
    int off;
} trp_group_t;

typedef struct {
    trophy_t *trophies;
    size_t count;

    int shape;
    int hashes;
    int records;
    int masks;
    int understood;
    int packs_fit;
    int on_psn;

    uint8_t *stream;
    size_t stream_len;
    size_t raw_len;
    uint8_t *summed;  /* bit-per-block array (1 byte per block) for empty blocks with SHA-256 */
    size_t blocks;

    int head2;
    int title;
    trp_group_t groups[TRP_MAX_GROUPS];
    size_t group_count;

    char report[256];
} trophy_file_t;

int trophy_file_parse(trophy_file_t *tf, const uint8_t *data, size_t len);
void trophy_file_free(trophy_file_t *tf);

/* Generates a new TRPTITLE.DAT buffer in *out_data / *out_len.
 * utc_usec is microseconds since 0001-01-01 00:00:00 UTC (same as C# DateTime.UtcNow.Ticks / 10).
 * Returns 0 on success, negative on failure, with errbuf populated. */
int trophy_file_unlock(const trophy_file_t *tf, const int *ids, size_t id_count,
                       uint64_t utc_usec, int here,
                       uint8_t **out_data, size_t *out_len,
                       char *errbuf, size_t errlen);

/* Same as trophy_file_unlock, with optional per-trophy timestamps (parallel to ids[]; 0 uses seq). */
int trophy_file_unlock_dates(const trophy_file_t *tf, const int *ids, size_t id_count,
                             const uint64_t *per_id_usec,
                             uint64_t utc_usec, int here,
                             uint8_t **out_data, size_t *out_len,
                             char *errbuf, size_t errlen);

/* Fills out_usec (parallel to ids[]) with shuffled chronological random UTC timestamps in
 * [range_start_usec, range_end_usec] (0 defaults to [now-60d, now-5m]), Platinum always last. */
void trophy_generate_random_dates(const trophy_file_t *tf, const int *ids, size_t id_count,
                                  uint64_t range_start_usec, uint64_t range_end_usec,
                                  uint64_t *out_usec);

void trophy_file_mark_own(trophy_file_t *tf, const uint8_t *orig_data, size_t orig_len);
const char *trophy_grade_name(int grade);
const char *trophy_status_name(const trophy_t *t);
void trophy_format_date(uint64_t when_usec, char *buf, size_t len);
uint64_t trophy_now_utc_usec(void);

#endif
