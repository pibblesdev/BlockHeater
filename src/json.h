// For the two pool clients.
#pragma once
#include "btc.h"
#include <stdbool.h>
#include <string.h>
// ---- Just enough JSON: one message per line, no nested surprises ----
struct token { char kind; const char *s; size_t n; };     // kind: " string, 0 other value, or the bracket or comma itself
static inline const char *next(const char *p, struct token *t) {
    while (*p == ' ' || *p == '\t' || *p == '\r') p++;
    if (!*p) return NULL;
    if (*p == '"') {
        const char *s = ++p;
        while (*p && *p != '"') p += *p == '\\' && p[1] ? 2 : 1;
        if (!*p) return NULL;
        *t = (struct token){'"', s, (size_t)(p - s)};
        return p + 1;
    }
    if (strchr("{}[],:", *p)) { *t = (struct token){*p, p, 1}; return p + 1; }
    const char *s = p;
    while (*p && !strchr("{}[],: \t\r", *p)) p++;
    *t = (struct token){0, s, (size_t)(p - s)};
    return p;
}
// Where the value of a key of the outer object starts.
static inline const char *field(const char *line, const char *key) {
    struct token t, after;
    int depth = 0;
    for (const char *p = line; (p = next(p, &t));) {
        if (t.kind == '{' || t.kind == '[') depth++;
        else if (t.kind == '}' || t.kind == ']') depth--;
        else if (t.kind == '"' && depth == 1 && t.n == strlen(key) && !memcmp(t.s, key, t.n)) {
            const char *q = next(p, &after);
            if (q && after.kind == ':') return q;
        }
    }
    return NULL;
}
static inline bool is_hex(const struct token *t) {
    if (t->kind != '"' || t->n % 2) return false;
    for (size_t i = 0; i < t->n; i++) if (!strchr("0123456789abcdefABCDEF", t->s[i])) return false;
    return true;
}
static inline bool bytes(const struct token *t, uint8_t *out, size_t most, size_t *len) {
    if (!is_hex(t) || t->n / 2 > most) return false;
    *len = t->n / 2;
    return unhex(t->s, out, *len);
}
static inline bool exactly(const struct token *t, uint8_t *out, size_t len) { size_t n; return bytes(t, out, len, &n) && n == len; }
static inline bool text(const struct token *t, char *out, size_t room) {
    if (t->kind != '"' || t->n >= room) return false;
    for (size_t i = 0; i < t->n; i++) if (t->s[i] == '\\' || (unsigned char)t->s[i] < 32) return false;
    memcpy(out, t->s, t->n); out[t->n] = 0;
    return true;
}
