#include "catalog.h"
#include "json_util.h"
#include "sha256.h"
#include "trophy_file.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void put32(uint8_t *b, size_t o, uint32_t v) {
    b[o] = (uint8_t)(v >> 24); b[o+1] = (uint8_t)(v >> 16);
    b[o+2] = (uint8_t)(v >> 8); b[o+3] = (uint8_t)v;
}
static void put64(uint8_t *b, size_t o, uint64_t v) {
    put32(b, o, (uint32_t)(v >> 32)); put32(b, o + 4, (uint32_t)v);
}
static void to_hex(const uint8_t d[32], char out[65]) {
    static const char h[] = "0123456789abcdef";
    for (int i = 0; i < 32; i++) { out[i*2] = h[d[i]>>4]; out[i*2+1] = h[d[i]&15]; }
    out[64] = '\0';
}

static uint8_t *build_synthetic_trptitle(size_t *out_len, int include_earned_psn) {
    const size_t blocks = 6; /* 6 * 0x400 = 0x1800 bytes stream */
    const size_t slen = 0x40 + blocks * 0x400;
    uint8_t *s = (uint8_t *)calloc(slen, 1);
    memcpy(s, "T2PD", 4);

    /* Record 1: head2 (kind 0x2, size 0x60) at 0x1C0 */
    size_t h2 = 0x1C0;
    put32(s, h2, 0x2); put32(s, h2 + 4, 0x60);

    /* Record 2: title (kind 0x600, size 0x1F0) at 0x220 */
    size_t r6 = 0x220;
    put32(s, r6, 0x600); put32(s, r6 + 4, 0x1F0);

    /* Record 3: group 0 (kind 0x700, size 0xB0) at 0x410 */
    size_t r7 = 0x410;
    put32(s, r7, 0x700); put32(s, r7 + 4, 0xB0);
    put32(s, r7 + 0x10, 0);

    /* Record 4..6: grades (kind 0x500, size 0xC0) at 0x4C0, 0x580, 0x640 */
    int grades[3] = {1, 2, 4}; /* 0=Plat, 1=Gold, 2=Bronze */
    for (int i = 0; i < 3; i++) {
        size_t o = 0x4C0 + (size_t)i * 0xC0;
        put32(s, o, 0x500); put32(s, o + 4, 0xC0);
        put32(s, o + 0x10, (uint32_t)i);
        put32(s, o + 0x14, (uint32_t)grades[i]);
        put32(s, o + 0x24, 0xFFFFFFFFu); /* base game group 0 */
    }

    /* Record 7..9: states (kind 0x800, size 0x50) at 0x700, 0x750, 0x7A0 */
    for (int i = 0; i < 3; i++) {
        size_t o = 0x700 + (size_t)i * 0x50;
        put32(s, o, 0x800); put32(s, o + 4, 0x50);
        put32(s, o + 0x10, (uint32_t)i);
        if (include_earned_psn && i == 2) {
            put32(s, o + 0x14, 0x01); /* earned & on PSN */
            put64(s, o + 0x20, 63800000000000000ULL);
            s[r6 + 0x80] |= (uint8_t)(1u << i);
            s[r7 + 0x40] |= (uint8_t)(1u << i);
        }
    }

    /* Leave block 4 empty with checksum, block 5 empty without checksum */
    size_t rlen = 0x40 + blocks * 0x420;
    uint8_t *raw = (uint8_t *)calloc(rlen, 1);
    memcpy(raw, s, 0x40);
    for (size_t k = 0; k < blocks; k++) {
        size_t from = 0x40 + k * 0x400;
        size_t to = 0x40 + k * 0x420;
        memcpy(raw + to, s + from, 0x400);
        int any = 0;
        for (size_t i = 0; i < 0x400; i++) if (s[from + i] != 0) { any = 1; break; }
        if (any || k == 4) {
            sha256_compute(s + from, 0x400, raw + to + 0x400);
        }
    }
    free(s);
    *out_len = rlen;
    return raw;
}

static void test_sha256(void) {
    uint8_t d[32]; char hex[65];
    sha256_compute((const uint8_t *)"", 0, d); to_hex(d, hex);
    assert(strcmp(hex, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855") == 0);
    sha256_compute((const uint8_t *)"abc", 3, d); to_hex(d, hex);
    assert(strcmp(hex, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad") == 0);
    printf("[PASS] sha256\n");
}

static void test_json_catalog_param(void) {
    const uint8_t npbind[] = "\x00\x01\x02NPWR12345_00\x00\x00";
    char set[16];
    assert(npbind_extract_set(npbind, sizeof(npbind), set) == 0);
    assert(strcmp(set, "NPWR12345_00") == 0);

    const char *param = "\xEF\xBB\xBF{\"localizedParameters\":{\"defaultLanguage\":\"en-GB\",\"en-GB\":{\"titleName\":\"Test \\u2605 Game\"}}}";
    char *t = param_json_title((const uint8_t *)param, strlen(param));
    assert(t && strcmp(t, "Test \xE2\x98\x85 Game") == 0);
    free(t);

    /* Write synthetic TROPHY.UCP with 2 languages, hidden flag, and a minimal PNG trophy icon */
    const char *meta_us = "{\"metadata\":{\"trophyMetadata\":["
        "{\"id\":0,\"name\":\"Master\",\"detail\":\"Unlock all\",\"hidden\":false},"
        "{\"id\":1,\"name\":\"Hero\",\"detail\":\"Beat the boss\",\"hidden\":true},"
        "{\"id\":2,\"name\":\"Starter\",\"detail\":\"Begin\"}"
        "]}}";
    const char *meta_fr = "{\"metadata\":{\"trophyMetadata\":["
        "{\"id\":0,\"name\":\"Maitre\",\"detail\":\"Tout debloquer\",\"hidden\":false},"
        "{\"id\":1,\"name\":\"Heros\",\"detail\":\"Battre le boss\",\"hidden\":true},"
        "{\"id\":2,\"name\":\"Debut\",\"detail\":\"Commencer\"}"
        "]}}";
    const uint8_t fake_png[] = {0x89,'P','N','G',0x0D,0x0A,0x1A,0x0A,0,0,0,0};
    size_t jlen_us = strlen(meta_us), jlen_fr = strlen(meta_fr), plen = sizeof(fake_png);
    size_t off0 = 0x60 + 3 * 64;
    size_t off1 = off0 + jlen_us;
    size_t off2 = off1 + jlen_fr;
    size_t ulen = off2 + plen;
    uint8_t *ucp = (uint8_t *)calloc(ulen, 1);
    put32(ucp, 0, 0xB228C60Au);
    put32(ucp, 0x10, 3);
    memcpy(ucp + 0x60, "tropmeta_en-US.json", 19);
    put64(ucp, 0x60 + 32, off0); put64(ucp, 0x60 + 40, jlen_us);
    memcpy(ucp + 0x60 + 64, "tropmeta_fr-FR.json", 19);
    put64(ucp, 0x60 + 64 + 32, off1); put64(ucp, 0x60 + 64 + 40, jlen_fr);
    memcpy(ucp + 0x60 + 128, "trop001.png", 11);
    put64(ucp, 0x60 + 128 + 32, off2); put64(ucp, 0x60 + 128 + 40, plen);
    memcpy(ucp + off0, meta_us, jlen_us);
    memcpy(ucp + off1, meta_fr, jlen_fr);
    memcpy(ucp + off2, fake_png, plen);
    FILE *fp = fopen("test_trophy.ucp", "wb");
    assert(fp); fwrite(ucp, 1, ulen, fp); fclose(fp);
    free(ucp);

    char langs[8][32];
    size_t nl = catalog_list_languages("test_trophy.ucp", langs, 8);
    assert(nl == 2);
    assert(strcmp(langs[0], "en-US") == 0 && strcmp(langs[1], "fr-FR") == 0);

    size_t rlen = 0;
    uint8_t *raw = build_synthetic_trptitle(&rlen, 0);
    trophy_file_t tf;
    assert(trophy_file_parse(&tf, raw, rlen) == 0);
    char used_lang[32];
    assert(catalog_load_names_lang(&tf, "test_trophy.ucp", NULL, used_lang) == 0);
    assert(strcmp(used_lang, "en-US") == 0);
    assert(strcmp(tf.trophies[0].name, "Master") == 0);
    assert(tf.trophies[0].hidden == 0);
    assert(strcmp(tf.trophies[1].detail, "Beat the boss") == 0);
    assert(tf.trophies[1].hidden == 1);

    assert(catalog_load_names_lang(&tf, "test_trophy.ucp", "fr-FR", used_lang) == 0);
    assert(strcmp(used_lang, "fr-FR") == 0);
    assert(strcmp(tf.trophies[0].name, "Maitre") == 0);
    assert(tf.trophies[1].hidden == 1);

    uint8_t *icon = NULL; size_t icon_len = 0; const char *mime = NULL;
    assert(catalog_extract_icon("test_trophy.ucp", 1, &icon, &icon_len, &mime) == 0);
    assert(icon && icon_len == plen && strcmp(mime, "image/png") == 0);
    free(icon);
    assert(catalog_extract_icon("test_trophy.ucp", 99, &icon, &icon_len, &mime) != 0);

    trophy_file_free(&tf);
    free(raw);
    remove("test_trophy.ucp");
    printf("[PASS] json / param.json / npbind / TROPHY.UCP (langs, hidden, icons)\n");
}

static void test_trophy_file_unlock(void) {
    size_t rlen = 0;
    uint8_t *orig = build_synthetic_trptitle(&rlen, 1);
    trophy_file_t tf;
    assert(trophy_file_parse(&tf, orig, rlen) == 0);
    assert(tf.shape && tf.hashes && tf.records && tf.masks && tf.understood && tf.packs_fit);
    assert(tf.on_psn == 1);
    assert(tf.count == 3);

    char err[256];
    uint8_t *fresh = NULL;
    size_t flen = 0;

    /* Platinum alone must fail */
    int plat_only[] = {0};
    assert(trophy_file_unlock(&tf, plat_only, 1, trophy_now_utc_usec(), 1, &fresh, &flen, err, sizeof(err)) < 0);

    /* Unlock Gold + Platinum in console-only mode (here=1) */
    int both[] = {0, 1};
    uint64_t t0 = 63900000000000000ULL;
    int changed = trophy_file_unlock(&tf, both, 2, t0, 1, &fresh, &flen, err, sizeof(err));
    assert(changed == 2 && fresh && flen == rlen);

    trophy_file_t tf2;
    assert(trophy_file_parse(&tf2, fresh, flen) == 0);
    assert(tf2.understood && tf2.packs_fit);
    /* Platinum must be unlocked AFTER Gold (1 second later) */
    assert(tf2.trophies[1].when == t0);
    assert(tf2.trophies[0].when == t0 + 1000000ULL);
    assert(tf2.trophies[0].earned && !tf2.trophies[0].waiting);
    assert(tf2.trophies[1].earned && !tf2.trophies[1].waiting);
    assert(tf2.trophies[2].earned && !tf2.trophies[2].waiting);

    /* MarkOwn should flag 0 and 1 as "Only on this PS5", NOT 2 */
    trophy_file_mark_own(&tf2, orig, rlen);
    assert(tf2.trophies[0].here == 1 && strcmp(trophy_status_name(&tf2.trophies[0]), "Only on this PS5") == 0);
    assert(tf2.trophies[1].here == 1);
    assert(tf2.trophies[2].here == 0 && strcmp(trophy_status_name(&tf2.trophies[2]), "On PSN") == 0);

    trophy_file_free(&tf2);
    free(fresh);
    trophy_file_free(&tf);
    free(orig);

    /* Test offline waiting-for-PSN mode (here=0) */
    orig = build_synthetic_trptitle(&rlen, 0);
    assert(trophy_file_parse(&tf, orig, rlen) == 0);
    assert(tf.on_psn == 0);
    int one[] = {2};
    changed = trophy_file_unlock(&tf, one, 1, t0, 0, &fresh, &flen, err, sizeof(err));
    assert(changed == 1);
    assert(trophy_file_parse(&tf2, fresh, flen) == 0);
    assert(tf2.trophies[2].earned && tf2.trophies[2].waiting);
    assert(strcmp(trophy_status_name(&tf2.trophies[2]), "Not on PSN yet") == 0);
    trophy_file_free(&tf2);
    trophy_file_free(&tf);
    free(fresh);
    free(orig);

    /* Test randomized dates: Platinum strictly last, custom dates respected */
    orig = build_synthetic_trptitle(&rlen, 0);
    assert(trophy_file_parse(&tf, orig, rlen) == 0);
    int all3[] = {0, 1, 2};
    uint64_t rdates[3] = {0};
    uint64_t rstart = 63850000000000000ULL;
    uint64_t rend   = 63855000000000000ULL;
    trophy_generate_random_dates(&tf, all3, 3, rstart, rend, rdates);
    assert(rdates[0] > 0 && rdates[1] > 0 && rdates[2] > 0);
    assert(rdates[0] > rdates[1] && rdates[0] > rdates[2]); /* id 0 is Platinum -> strictly last */
    assert(rdates[1] != rdates[2]);
    assert(rdates[1] >= rstart && rdates[2] >= rstart && rdates[0] <= rend + 10000000ULL);
    changed = trophy_file_unlock_dates(&tf, all3, 3, rdates, t0, 0, &fresh, &flen, err, sizeof(err));
    assert(changed == 3 && fresh && flen == rlen);
    assert(trophy_file_parse(&tf2, fresh, flen) == 0);
    assert(tf2.understood && tf2.packs_fit);
    assert(tf2.trophies[0].when == rdates[0]);
    assert(tf2.trophies[1].when == rdates[1]);
    assert(tf2.trophies[2].when == rdates[2]);
    trophy_file_free(&tf2);
    trophy_file_free(&tf);
    free(fresh);
    free(orig);

    printf("[PASS] trophy_file parse / unlock / platinum-order / random-dates / mark_own\n");
}

int main(void) {
    test_sha256();
    test_json_catalog_param();
    test_trophy_file_unlock();
    printf("ALL TESTS PASSED\n");
    return 0;
}
