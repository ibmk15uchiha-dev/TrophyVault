#ifndef JSON_UTIL_H
#define JSON_UTIL_H

#include <stddef.h>
#include <stdint.h>

/* Growable string buffer */
typedef struct {
    char *data;
    size_t len;
    size_t cap;
} strbuf_t;

void sb_init(strbuf_t *sb);
void sb_free(strbuf_t *sb);
int sb_append_mem(strbuf_t *sb, const char *s, size_t n);
int sb_append(strbuf_t *sb, const char *s);
int sb_append_char(strbuf_t *sb, char c);
int sb_appendf(strbuf_t *sb, const char *fmt, ...);
int sb_append_json_str(strbuf_t *sb, const char *s);

/* Minimal JSON DOM */
typedef enum {
    J_NULL = 0,
    J_BOOL,
    J_NUM,
    J_STR,
    J_ARR,
    J_OBJ
} jtype_t;

typedef struct jval jval_t;

typedef struct {
    char *key;
    jval_t *val;
} jpair_t;

struct jval {
    jtype_t type;
    union {
        int boolean;
        double num;
        char *str;
        struct {
            jval_t **items;
            size_t len;
        } arr;
        struct {
            jpair_t *pairs;
            size_t len;
        } obj;
    } u;
};

jval_t *json_parse(const char *src, size_t len);
void json_free(jval_t *v);
jval_t *json_get(const jval_t *obj, const char *key);
const char *json_str(const jval_t *v);
int json_int(const jval_t *v, int def);
int json_bool(const jval_t *v, int def);

#endif
