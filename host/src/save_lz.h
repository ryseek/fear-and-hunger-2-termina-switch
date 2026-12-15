#pragma once

/* Encoder for MV's old LZString web-storage format. The dictionary stores
 * (prefix code, UTF-16 unit) edges rather than allocating phrase strings.
 * A NULL result requests the original JavaScript path. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

enum { SLZ_LIMIT = 1u << 20, SLZ_NEW = 1u << 30 };
typedef struct {
    uint64_t *table;
    uint32_t *leaf;
    char *text;
    size_t bits;
    uint32_t capacity, next, phrase, unit, width, left;
    unsigned phrase_len, pending;
} SaveLz;

static uint64_t *slz_slot(uint64_t *table, uint32_t cap, uint64_t key) {
    uint32_t hash = (uint32_t)(key >> 16) * 0x9e3779b1u + (uint16_t)key * 0x85ebca77u;
    uint32_t i = (hash ^ (hash >> 16)) & (cap - 1);
    while (table[i] && (table[i] >> 20) != key) i = (i + 1) & (cap - 1);
    return table + i;
}

static int slz_grow(SaveLz *s) {
    uint32_t cap = s->capacity * 2;
    uint64_t *table = calloc(cap, sizeof *table);
    if (!table) return 0;
    for (uint32_t i = 0; i < s->capacity; i++) {
        uint64_t edge = s->table[i];
        if (edge) *slz_slot(table, cap, edge >> 20) = edge;
    }
    free(s->table);
    s->table = table;
    s->capacity = cap;
    return 1;
}

/* Codes arrive least-significant bit first. Assemble the stream directly
 * as Base64 digits, most significant bit first within each digit. */
static void slz_put(SaveLz *s, uint32_t value, unsigned count) {
    static const char digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    for (unsigned i = 0; i < count; ++i) {
        s->pending = (s->pending << 1) | (value & 1);
        value >>= 1;
    }
    size_t used = s->bits / 6;
    unsigned n = s->bits % 6 + count;
    s->bits += count;
    while (n >= 6) {
        n -= 6;
        s->text[used++] = digits[(s->pending >> n) & 63];
    }
}

static void slz_advance(SaveLz *s) {
    if (!--s->left) {
        s->left = 1u << s->width;
        ++s->width;
    }
}

static void slz_emit(SaveLz *s) {
    if (s->phrase & SLZ_NEW) {
        int wide = s->unit > 255;
        slz_put(s, wide, s->width);
        slz_put(s, s->unit, wide ? 16 : 8);
        s->leaf[s->unit] &= ~SLZ_NEW;
        slz_advance(s);
    } else {
        slz_put(s, s->phrase, s->width);
    }
    slz_advance(s);
}

static int slz_unit(SaveLz *s, uint16_t ch, const uint8_t *end) {
    if (!s->leaf[ch]) {
        if (s->next == SLZ_LIMIT) return 0;
        s->leaf[ch] = s->next++ | SLZ_NEW;
    }
    if (s->phrase) {
        uint64_t key = ((uint64_t)(s->phrase & ~SLZ_NEW) << 16) | ch;
        uint64_t *slot = slz_slot(s->table, s->capacity, key);
        if (*slot) {
            s->phrase = *slot & (SLZ_LIMIT - 1);
            ++s->phrase_len;
            return 1;
        }
        if (s->next == SLZ_LIMIT) return 0;
        slz_emit(s);
        /* MV's plain JS object consumes a code but cannot store this key. */
        if (!(ch == '_' && s->phrase_len == 8 && !memcmp(end - 9, "__proto__", 9)))
            *slot = (key << 20) | s->next;
        ++s->next;
        if (s->next * 3 > s->capacity * 2 && !slz_grow(s)) return 0;
    }
    s->phrase = s->leaf[ch];
    s->unit = ch;
    s->phrase_len = 1;
    return 1;
}

static char *save_lz_base64(const char *utf8, size_t length) {
    if (!utf8 || length > 32u * 1024 * 1024) return NULL;
    SaveLz s = {.capacity = 512, .next = 3, .width = 2, .left = 2};
    while (s.capacity < length / 16 && s.capacity < 2 * SLZ_LIMIT) s.capacity *= 2;
    s.table = calloc(s.capacity, sizeof *s.table);
    s.leaf = calloc(65536, sizeof *s.leaf);
    /* At most one code per unit (bounded by the dictionary), one 16-bit
     * payload per distinct literal, one end code and the final padding. */
    size_t codes = length < SLZ_LIMIT ? length : SLZ_LIMIT;
    size_t literals = length < 65536 ? length : 65536;
    s.text = malloc((codes * 21 + literals * 16) / 6 + 16);
    if (!s.table || !s.leaf || !s.text) goto fail;

    const uint8_t *p = (const uint8_t *)utf8, *end = p + length;
    while (p < end) {
        uint32_t c = *p++;
        if (c >= 128) {
            if (c < 0xc2 || c > 0xf4) goto fail;
            unsigned n = c < 0xe0 ? 1 : c < 0xf0 ? 2 : 3;
            if ((size_t)(end - p) < n) goto fail;
            c &= 63u >> n;
            for (unsigned i = 0; i < n; ++i) {
                if ((*p & 0xc0) != 0x80) goto fail;
                c = (c << 6) | (*p++ & 63);
            }
            if ((n == 2 && c < 0x800) || (n == 3 && c < 0x10000) || c > 0x10ffff ||
                (c >= 0xd800 && c <= 0xdfff)) goto fail;
            if (c > 0xffff) {
                c -= 0x10000;
                if (!slz_unit(&s, 0xd800 + (c >> 10), p)) goto fail;
                c = 0xdc00 + (c & 1023);
            }
        }
        if (!slz_unit(&s, (uint16_t)c, p)) goto fail;
    }
    if (s.phrase) slz_emit(&s);
    slz_put(&s, 2, s.width);
    /* This variant always flushes another 16-bit word on exact alignment. */
    slz_put(&s, 0, 16 - s.bits % 16);
    if (s.bits % 6) slz_put(&s, 0, 6 - s.bits % 6);
    size_t size = s.bits / 6;
    while (size % 4) s.text[size++] = '=';
    s.text[size] = 0;
    free(s.table);
    free(s.leaf);
    return s.text;
fail:
    free(s.table);
    free(s.leaf);
    free(s.text);
    return NULL;
}
