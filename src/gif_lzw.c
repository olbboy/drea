/* gif_lzw.c — see gif_lzw.h.
 *
 * What `side` holds: bits of a pixel; bytes in a block; whether there is a code for
 * the end, whether the table is thrown away before it, and how many zeros follow, as
 * there is + 2 * thrown + 4 * zeros; the number of times
 * that the table is thrown away after the first, and before each how many codes
 * there were, 0 for as many as before the last; the number of codes that stand for
 * less than they could, and for each how many did not in between and its pixels. */
#include "gif_lzw.h"
#include <stdlib.h>
#include <string.h>

#define CODES     4096
#define MOST_ZEROS 16

size_t gif_blocks(const uint8_t *p, size_t n) {
    for (size_t at = 0; at < n; at += (size_t)p[at] + 1) if (!p[at]) return at + 1;
    return 0;
}

/* ---------------- the codes as bytes, in blocks ---------------- */

typedef struct { uint8_t *p; size_t n, cap, start; int block, bad; uint32_t acc; int nacc; } sink_t;

static void put_byte(sink_t *s, uint8_t b) {
    const int fresh = !s->n || s->p[s->start] == s->block;
    if (s->bad || s->cap - s->n < (size_t)fresh + 1) { s->bad = 1; return; }
    if (fresh) { s->start = s->n; s->p[s->n++] = 0; }
    s->p[s->n++] = b; s->p[s->start]++;
}
static void put_code(sink_t *s, int code, int width) {
    s->acc |= (uint32_t)code << s->nacc;
    for (s->nacc += width; s->nacc >= 8; s->nacc -= 8) { put_byte(s, (uint8_t)s->acc); s->acc >>= 8; }
}

/* ---------------- the table, as the encoder has it ---------------- */

typedef struct {
    uint16_t down[CODES], next[CODES];    /* the first string longer by a pixel; others of that length */
    uint8_t  last[CODES];                 /* its last pixel */
} tree_t;

static int longer(const tree_t *t, int code, uint8_t px) {
    int c = t->down[code];
    while (c && t->last[c] != px) c = t->next[c];
    return c;
}

/* Goes over the pixels as an encoder would. With `lens`, the pixels of each code
 * and 0 where the table is thrown away, it notes in `clears` and `odd` what the
 * other way round is read from there. */
typedef struct { uint32_t *v; size_t n, cap; } list_t;
static int note(list_t *l, uint32_t v) {
    if (l->n == l->cap) {
        uint32_t *q = realloc(l->v, (l->cap = l->cap * 2 + 64) * sizeof *q);
        if (!q) return -1;
        l->v = q;
    }
    l->v[l->n++] = v;
    return 0;
}

static int encode(sink_t *s, int bits, int ends, const uint8_t *px, size_t count, const uint16_t *lens, list_t *clears, list_t *odd) {
    const int stop = (1 << bits) + 1;
    tree_t *t = malloc(sizeof *t);
    size_t at = 0, k = 0, nclear = 0, nodd = 0;
    uint32_t codes = 0, usual = 0;                   /* since the table is new; since the last odd one */
    int made = stop + 1, told = stop, width = bits + 1, rc = -1;
    if (!t) return -1;
    memset(t->down, 0, sizeof t->down);
    put_code(s, stop - 1, width);
    while (at < count && !s->bad) {
        if (lens ? !lens[k] : nclear < clears->n && clears->v[nclear] == codes) {
            if (lens && note(clears, codes)) goto done;
            put_code(s, stop - 1, width);
            memset(t->down, 0, sizeof *t->down << bits);
            made = stop + 1; told = stop; width = bits + 1;
            codes = 0; nclear++; k++;
        }
        if (px[at] >> bits) goto done;
        const size_t left = count - at, most = !lens ? nodd < odd->n && odd->v[nodd] == usual ? odd->v[nodd + 1] : CODES : lens[k];
        size_t l = 1;
        int code = px[at], c;
        while (l < most && l < left && (c = longer(t, code, px[at + l])) != 0) { code = c; l++; }
        if (lens) {
            if (l != most) goto done;
            if (l < left && longer(t, code, px[at + l])) {
                if (note(odd, usual) || note(odd, (uint32_t)l) || odd->n > 2 * s->cap) goto done;      /* so the plan stays in proportion */
                usual = 0;
            } else usual++;
        } else if (most < CODES) {
            if (l != most) goto done;
            nodd += 2; usual = 0;
        } else usual++;
        put_code(s, code, width);
        at += l; k++; codes++;
        if (codes > 1 && told < CODES) told++;       /* a decoder is one behind */
        if (codes == 1) told = stop + 1;
        if (told == 1 << width && width < 12) width++;
        if (at < count && made < CODES) {
            const uint8_t p = px[at];
            if (!longer(t, code, p)) { t->last[made] = p; t->down[made] = 0; t->next[made] = t->down[code]; t->down[code] = (uint16_t)made; }
            made++;
        }
    }
    if (ends & 2) { put_code(s, stop - 1, width); width = bits + 1; }
    if (ends & 1) put_code(s, stop, width);
    if (s->nacc) put_code(s, 0, 8 - s->nacc);
    rc = s->bad || nclear != clears->n || (!lens && nodd != odd->n) ? -1 : 0;
done:
    free(t);
    return rc;
}

/* ---------------- reading ---------------- */

typedef struct { const uint8_t *p; size_t at, left, end; uint32_t acc; int nacc; } source_t;

static int get_code(source_t *s, int width) {
    while (s->nacc < width) {
        if (!s->left) { if (s->at >= s->end || !(s->left = s->p[s->at++])) return -1; }
        s->acc |= (uint32_t)s->p[s->at++] << s->nacc;
        s->nacc += 8; s->left--;
    }
    const int code = (int)(s->acc & ((1u << width) - 1));
    s->acc >>= width; s->nacc -= width;
    return code;
}

size_t gif_read(const uint8_t *p, size_t n, uint8_t *px, size_t count, jpg_buf_t *side) {
    if (n < 4 || !count || p[0] < 2 || p[0] > 8) return 0;
    const size_t size = gif_blocks(p + 1, n - 1);
    if (size < 3) return 0;
    const int bits = p[0], clear = 1 << bits, stop = clear + 1;
    source_t s = {p + 1, 0, 0, size - 1, 0, 0};
    uint16_t *lens = malloc((size / 3 * 8 + 16) * sizeof *lens), long_[CODES];     /* a code has three bits or more */
    uint32_t from[CODES];                            /* where in the image a code's pixels are */
    int next = stop + 1, width = bits + 1, code, before = 0, ends = 0;
    size_t at = 0, k = 0, r = 0;
    list_t clears = {0}, odd = {0};
    uint8_t *again = NULL;
    if (!lens || get_code(&s, width) != clear) goto done;
    while (at < count) {
        if ((code = get_code(&s, width)) < 0) goto done;
        if (code == stop) goto done;
        if (code == clear) {
            if (!before) goto done;
            lens[k++] = 0;
            next = stop + 1; width = bits + 1; before = 0;
            continue;
        }
        size_t l = 1;
        if (before && next < CODES) {                /* the string of the last code, and a pixel */
            from[next] = (uint32_t)(at - lens[k - 1]); long_[next] = (uint16_t)(lens[k - 1] + 1);
            next++;
        }
        if (code < clear) px[at] = (uint8_t)code;
        else {
            if (code >= next || (l = long_[code]) > count - at) goto done;
            for (size_t i = 0; i < l; i++) px[at + i] = px[from[code] + i];
        }
        if (next == 1 << width && width < 12) width++;
        at += l; lens[k++] = (uint16_t)l; before = 1;
    }
    code = get_code(&s, width);
    if (code == clear) { ends = 2; code = get_code(&s, bits + 1); }
    ends += code == stop;
    /* now the other way round, and only what comes out the same counts */
    const int block = p[1] + (size_t)2 == size ? 255 : p[1];
    if (!(again = malloc(size))) goto done;
    sink_t o = {again, 0, size - 1, 0, block, 0, 0, 0};
    if (encode(&o, bits, ends, px, count, lens, &clears, &odd)) goto done;
    size_t zeros = 0;
    while (o.n + 1 < size && zeros < MOST_ZEROS && !o.bad) { put_byte(&o, 0); zeros++; }
    if (o.bad || o.n + 1 != size) goto done;
    again[o.n] = 0;
    if (memcmp(again, p + 1, size)) goto done;
    jpg_put_num(side, (uint64_t)bits); jpg_put_num(side, (uint64_t)block); jpg_put_num(side, 4 * zeros + (uint64_t)ends);
    jpg_put_num(side, clears.n);
    for (size_t i = 0; i < clears.n; i++) jpg_put_num(side, i && clears.v[i] == clears.v[i - 1] ? 0 : clears.v[i]);
    jpg_put_num(side, odd.n / 2);
    for (size_t i = 0; i < odd.n; i++) jpg_put_num(side, odd.v[i]);
    r = size + 1;
done:
    free(lens); free(clears.v); free(odd.v); free(again);
    return r;
}

/* ---------------- writing ---------------- */

static int num(const uint8_t **p, const uint8_t *end, uint64_t most, uint32_t *v) {
    uint64_t x;
    if (jpg_get_num(p, end, &x) || x > most) return -1;
    *v = (uint32_t)x;
    return 0;
}

size_t gif_write(const uint8_t **side, const uint8_t *end, const uint8_t *px, size_t count, uint8_t *out, size_t cap) {
    uint32_t bits, block, tail, n, v, last = 0;
    list_t clears = {0}, odd = {0};
    size_t r = 0;
    if (cap < 4 || num(side, end, 8, &bits) || bits < 2 || num(side, end, 255, &block) || !block ||
        num(side, end, 4 * MOST_ZEROS + 3, &tail) || num(side, end, count, &n)) return 0;
    /* a number takes a byte, so there is an end to what these ask for */
    while (n--) {
        if (num(side, end, count, &v) || !(last = v ? v : last) || note(&clears, last)) goto done;
    }
    if (num(side, end, count, &n)) goto done;
    while (n--) {
        if (num(side, end, count, &v) || note(&odd, v) || num(side, end, CODES - 1, &v) || !v || note(&odd, v)) goto done;
    }
    out[0] = (uint8_t)bits;
    sink_t o = {out + 1, 0, cap - 2, 0, (int)block, 0, 0, 0};
    if (encode(&o, (int)bits, (int)(tail & 3), px, count, NULL, &clears, &odd)) goto done;
    for (tail /= 4; tail; tail--) put_byte(&o, 0);
    if (o.bad) goto done;
    out[1 + o.n] = 0;
    r = o.n + 2;
done:
    free(clears.v); free(odd.v);
    return r;
}
