#include "json_util.h"
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void sb_init(strbuf_t *sb) {
    sb->data = NULL;
    sb->len = 0;
    sb->cap = 0;
}

void sb_free(strbuf_t *sb) {
    free(sb->data);
    sb->data = NULL;
    sb->len = 0;
    sb->cap = 0;
}

static int sb_reserve(strbuf_t *sb, size_t extra) {
    size_t need = sb->len + extra + 1;
    if (need <= sb->cap) return 0;
    size_t ncap = sb->cap ? sb->cap : 256;
    while (ncap < need) {
        if (ncap > (SIZE_MAX / 2)) return -1;
        ncap *= 2;
    }
    char *p = (char *)realloc(sb->data, ncap);
    if (!p) return -1;
    sb->data = p;
    sb->cap = ncap;
    return 0;
}

int sb_append_mem(strbuf_t *sb, const char *s, size_t n) {
    if (sb_reserve(sb, n) != 0) return -1;
    if (n > 0) memcpy(sb->data + sb->len, s, n);
    sb->len += n;
    sb->data[sb->len] = '\0';
    return 0;
}

int sb_append(strbuf_t *sb, const char *s) {
    if (!s) return 0;
    return sb_append_mem(sb, s, strlen(s));
}

int sb_append_char(strbuf_t *sb, char c) {
    return sb_append_mem(sb, &c, 1);
}

int sb_appendf(strbuf_t *sb, const char *fmt, ...) {
    va_list ap, ap2;
    va_start(ap, fmt);
    va_copy(ap2, ap);
    int n = vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);
    if (n < 0) {
        va_end(ap2);
        return -1;
    }
    if (sb_reserve(sb, (size_t)n) != 0) {
        va_end(ap2);
        return -1;
    }
    vsnprintf(sb->data + sb->len, (size_t)n + 1, fmt, ap2);
    va_end(ap2);
    sb->len += (size_t)n;
    return 0;
}

int sb_append_json_str(strbuf_t *sb, const char *s) {
    if (sb_append_char(sb, '"') != 0) return -1;
    if (s) {
        for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
            unsigned char c = *p;
            switch (c) {
                case '"':  if (sb_append_mem(sb, "\\\"", 2) != 0) return -1; break;
                case '\\': if (sb_append_mem(sb, "\\\\", 2) != 0) return -1; break;
                case '\b': if (sb_append_mem(sb, "\\b", 2) != 0) return -1; break;
                case '\f': if (sb_append_mem(sb, "\\f", 2) != 0) return -1; break;
                case '\n': if (sb_append_mem(sb, "\\n", 2) != 0) return -1; break;
                case '\r': if (sb_append_mem(sb, "\\r", 2) != 0) return -1; break;
                case '\t': if (sb_append_mem(sb, "\\t", 2) != 0) return -1; break;
                default:
                    if (c < 0x20) {
                        if (sb_appendf(sb, "\\u%04x", (unsigned)c) != 0) return -1;
                    } else {
                        if (sb_append_char(sb, (char)c) != 0) return -1;
                    }
                    break;
            }
        }
    }
    return sb_append_char(sb, '"');
}

/* ---- Parser ---- */

typedef struct {
    const char *s;
    size_t len;
    size_t pos;
    int depth;
} jparser_t;

static void skip_ws(jparser_t *p) {
    while (p->pos < p->len) {
        char c = p->s[p->pos];
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') p->pos++;
        else break;
    }
}

static int hex_val(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static int parse_hex4(jparser_t *p, uint32_t *out) {
    if (p->pos + 4 > p->len) return -1;
    uint32_t v = 0;
    for (int i = 0; i < 4; i++) {
        int h = hex_val(p->s[p->pos + (size_t)i]);
        if (h < 0) return -1;
        v = (v << 4) | (uint32_t)h;
    }
    p->pos += 4;
    *out = v;
    return 0;
}

static int append_utf8(strbuf_t *sb, uint32_t cp) {
    char b[4];
    if (cp <= 0x7F) {
        b[0] = (char)cp;
        return sb_append_mem(sb, b, 1);
    } else if (cp <= 0x7FF) {
        b[0] = (char)(0xC0 | (cp >> 6));
        b[1] = (char)(0x80 | (cp & 0x3F));
        return sb_append_mem(sb, b, 2);
    } else if (cp <= 0xFFFF) {
        b[0] = (char)(0xE0 | (cp >> 12));
        b[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        b[2] = (char)(0x80 | (cp & 0x3F));
        return sb_append_mem(sb, b, 3);
    } else if (cp <= 0x10FFFF) {
        b[0] = (char)(0xF0 | (cp >> 18));
        b[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
        b[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
        b[3] = (char)(0x80 | (cp & 0x3F));
        return sb_append_mem(sb, b, 4);
    }
    return 0;
}

static char *parse_string_raw(jparser_t *p) {
    if (p->pos >= p->len || p->s[p->pos] != '"') return NULL;
    p->pos++;
    strbuf_t sb;
    sb_init(&sb);
    sb_reserve(&sb, 16);
    if (!sb.data) return NULL;
    sb.data[0] = '\0';

    while (p->pos < p->len) {
        unsigned char c = (unsigned char)p->s[p->pos++];
        if (c == '"') return sb.data;
        if (c == '\\') {
            if (p->pos >= p->len) goto fail;
            char esc = p->s[p->pos++];
            switch (esc) {
                case '"':  if (sb_append_char(&sb, '"') != 0) goto fail; break;
                case '\\': if (sb_append_char(&sb, '\\') != 0) goto fail; break;
                case '/':  if (sb_append_char(&sb, '/') != 0) goto fail; break;
                case 'b':  if (sb_append_char(&sb, '\b') != 0) goto fail; break;
                case 'f':  if (sb_append_char(&sb, '\f') != 0) goto fail; break;
                case 'n':  if (sb_append_char(&sb, '\n') != 0) goto fail; break;
                case 'r':  if (sb_append_char(&sb, '\r') != 0) goto fail; break;
                case 't':  if (sb_append_char(&sb, '\t') != 0) goto fail; break;
                case 'u': {
                    uint32_t cp = 0;
                    if (parse_hex4(p, &cp) != 0) goto fail;
                    if (cp >= 0xD800 && cp <= 0xDBFF && p->pos + 2 <= p->len && p->s[p->pos] == '\\' && p->s[p->pos + 1] == 'u') {
                        size_t save = p->pos;
                        p->pos += 2;
                        uint32_t lo = 0;
                        if (parse_hex4(p, &lo) == 0 && lo >= 0xDC00 && lo <= 0xDFFF) {
                            cp = 0x10000 + (((cp - 0xD800) << 10) | (lo - 0xDC00));
                        } else {
                            p->pos = save;
                        }
                    }
                    if (append_utf8(&sb, cp) != 0) goto fail;
                    break;
                }
                default:
                    if (sb_append_char(&sb, esc) != 0) goto fail;
                    break;
            }
        } else {
            if (sb_append_char(&sb, (char)c) != 0) goto fail;
        }
    }
fail:
    sb_free(&sb);
    return NULL;
}

static jval_t *parse_value(jparser_t *p);

static jval_t *jval_new(jtype_t t) {
    jval_t *v = (jval_t *)calloc(1, sizeof(jval_t));
    if (v) v->type = t;
    return v;
}

static jval_t *parse_array(jparser_t *p) {
    p->pos++; /* '[' */
    jval_t *v = jval_new(J_ARR);
    if (!v) return NULL;
    size_t cap = 0;
    skip_ws(p);
    if (p->pos < p->len && p->s[p->pos] == ']') {
        p->pos++;
        return v;
    }
    while (p->pos < p->len) {
        jval_t *item = parse_value(p);
        if (!item) goto fail;
        if (v->u.arr.len == cap) {
            size_t ncap = cap ? cap * 2 : 8;
            jval_t **ni = (jval_t **)realloc(v->u.arr.items, ncap * sizeof(jval_t *));
            if (!ni) { json_free(item); goto fail; }
            v->u.arr.items = ni;
            cap = ncap;
        }
        v->u.arr.items[v->u.arr.len++] = item;
        skip_ws(p);
        if (p->pos < p->len && p->s[p->pos] == ',') { p->pos++; continue; }
        if (p->pos < p->len && p->s[p->pos] == ']') { p->pos++; return v; }
        goto fail;
    }
fail:
    json_free(v);
    return NULL;
}

static jval_t *parse_object(jparser_t *p) {
    p->pos++; /* '{' */
    jval_t *v = jval_new(J_OBJ);
    if (!v) return NULL;
    size_t cap = 0;
    skip_ws(p);
    if (p->pos < p->len && p->s[p->pos] == '}') {
        p->pos++;
        return v;
    }
    while (p->pos < p->len) {
        skip_ws(p);
        char *key = parse_string_raw(p);
        if (!key) goto fail;
        skip_ws(p);
        if (p->pos >= p->len || p->s[p->pos] != ':') { free(key); goto fail; }
        p->pos++;
        jval_t *val = parse_value(p);
        if (!val) { free(key); goto fail; }
        if (v->u.obj.len == cap) {
            size_t ncap = cap ? cap * 2 : 8;
            jpair_t *np = (jpair_t *)realloc(v->u.obj.pairs, ncap * sizeof(jpair_t));
            if (!np) { free(key); json_free(val); goto fail; }
            v->u.obj.pairs = np;
            cap = ncap;
        }
        v->u.obj.pairs[v->u.obj.len].key = key;
        v->u.obj.pairs[v->u.obj.len].val = val;
        v->u.obj.len++;
        skip_ws(p);
        if (p->pos < p->len && p->s[p->pos] == ',') { p->pos++; continue; }
        if (p->pos < p->len && p->s[p->pos] == '}') { p->pos++; return v; }
        goto fail;
    }
fail:
    json_free(v);
    return NULL;
}

static jval_t *parse_number(jparser_t *p) {
    size_t start = p->pos;
    if (p->s[p->pos] == '-') p->pos++;
    while (p->pos < p->len && isdigit((unsigned char)p->s[p->pos])) p->pos++;
    if (p->pos < p->len && p->s[p->pos] == '.') {
        p->pos++;
        while (p->pos < p->len && isdigit((unsigned char)p->s[p->pos])) p->pos++;
    }
    if (p->pos < p->len && (p->s[p->pos] == 'e' || p->s[p->pos] == 'E')) {
        p->pos++;
        if (p->pos < p->len && (p->s[p->pos] == '+' || p->s[p->pos] == '-')) p->pos++;
        while (p->pos < p->len && isdigit((unsigned char)p->s[p->pos])) p->pos++;
    }
    size_t n = p->pos - start;
    if (n == 0 || n >= 64) return NULL;
    char buf[64];
    memcpy(buf, p->s + start, n);
    buf[n] = '\0';
    jval_t *v = jval_new(J_NUM);
    if (v) v->u.num = strtod(buf, NULL);
    return v;
}

static jval_t *parse_value(jparser_t *p) {
    if (++p->depth > 64) { p->depth--; return NULL; }
    skip_ws(p);
    jval_t *res = NULL;
    if (p->pos >= p->len) goto done;
    char c = p->s[p->pos];
    if (c == '"') {
        char *s = parse_string_raw(p);
        if (!s) goto done;
        res = jval_new(J_STR);
        if (!res) { free(s); goto done; }
        res->u.str = s;
    } else if (c == '{') {
        res = parse_object(p);
    } else if (c == '[') {
        res = parse_array(p);
    } else if (c == 't' && p->pos + 4 <= p->len && memcmp(p->s + p->pos, "true", 4) == 0) {
        p->pos += 4;
        res = jval_new(J_BOOL);
        if (res) res->u.boolean = 1;
    } else if (c == 'f' && p->pos + 5 <= p->len && memcmp(p->s + p->pos, "false", 5) == 0) {
        p->pos += 5;
        res = jval_new(J_BOOL);
        if (res) res->u.boolean = 0;
    } else if (c == 'n' && p->pos + 4 <= p->len && memcmp(p->s + p->pos, "null", 4) == 0) {
        p->pos += 4;
        res = jval_new(J_NULL);
    } else if (c == '-' || isdigit((unsigned char)c)) {
        res = parse_number(p);
    }
done:
    p->depth--;
    return res;
}

jval_t *json_parse(const char *src, size_t len) {
    if (!src) return NULL;
    /* Strip UTF-8 BOM and trailing NULs like Console.cs */
    if (len >= 3 && (unsigned char)src[0] == 0xEF && (unsigned char)src[1] == 0xBB && (unsigned char)src[2] == 0xBF) {
        src += 3;
        len -= 3;
    }
    while (len > 0 && src[len - 1] == '\0') len--;
    jparser_t p = { src, len, 0, 0 };
    return parse_value(&p);
}

void json_free(jval_t *v) {
    if (!v) return;
    if (v->type == J_STR) {
        free(v->u.str);
    } else if (v->type == J_ARR) {
        for (size_t i = 0; i < v->u.arr.len; i++) json_free(v->u.arr.items[i]);
        free(v->u.arr.items);
    } else if (v->type == J_OBJ) {
        for (size_t i = 0; i < v->u.obj.len; i++) {
            free(v->u.obj.pairs[i].key);
            json_free(v->u.obj.pairs[i].val);
        }
        free(v->u.obj.pairs);
    }
    free(v);
}

jval_t *json_get(const jval_t *obj, const char *key) {
    if (!obj || obj->type != J_OBJ || !key) return NULL;
    for (size_t i = 0; i < obj->u.obj.len; i++) {
        if (strcmp(obj->u.obj.pairs[i].key, key) == 0) return obj->u.obj.pairs[i].val;
    }
    return NULL;
}

const char *json_str(const jval_t *v) {
    return (v && v->type == J_STR) ? v->u.str : NULL;
}

int json_int(const jval_t *v, int def) {
    if (!v) return def;
    if (v->type == J_NUM) return (int)v->u.num;
    if (v->type == J_STR && v->u.str) {
        char *end = NULL;
        long r = strtol(v->u.str, &end, 10);
        if (end && end != v->u.str) return (int)r;
    }
    return def;
}

int json_bool(const jval_t *v, int def) {
    if (!v) return def;
    if (v->type == J_BOOL) return v->u.boolean ? 1 : 0;
    if (v->type == J_NUM) return v->u.num != 0 ? 1 : 0;
    if (v->type == J_STR && v->u.str) {
        if (strcasecmp(v->u.str, "true") == 0 || strcmp(v->u.str, "1") == 0) return 1;
        if (strcasecmp(v->u.str, "false") == 0 || strcmp(v->u.str, "0") == 0) return 0;
    }
    return def;
}
