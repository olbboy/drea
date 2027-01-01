/* codec_bf16.c — see codec_bf16.h.
 *
 * A block, after its method byte (numbers are 7 bits a byte, the low ones first):
 *   runs, then for each: length * 2 + kind; kind 0 is so many plain bytes, kind 1
 *     so many weights, followed by the width of their rows, the column the first
 *     one is in, and a byte that is 1 if the columns have scales
 *   the bytes that the noise takes
 *   bytes * 2 + how, then the plain bytes of all runs in so many: as they are, or
 *     with how = 1 as codec_lz.h writes them
 *   the noise: six bits a weight, one after the other from the low end of each
 *     byte, the sign and the five low bits of the fraction
 *   one stream of the arithmetic coder: for a run with them, the scales of its
 *     columns; for each row, or part of one, its scale; for each weight, how far
 *     its exponent is from where the two scales put it, and its two top fraction
 *     bits
 * A weight with an exponent of all zeros or all ones is zero, or no number: its
 * six bits are no noise, and go into the stream instead, and no scale counts it.
 * Weights that were never trained (a constant, a mask, values brought up from
 * fewer bits) have no noise either: the encoder leaves such a run as plain bytes.
 * A scale is the mean of the weights without their signs, in sixteenths of an
 * exponent; of a column, it is how far that lies from the mean of the run.
 *
 * The fast way writes a block otherwise:
 *   runs, as above
 *   bytes * 2 + how, then the plain bytes, as above
 *   the scales of all rows, or parts of one, that the runs have, one after the
 *     other: each less the one before it in its run, the first less 1024, and 512
 *     added
 *   if a run has them, the scales of its columns, 512 added; all runs in one
 *   the weights of all runs, one after the other
 * the last three as bf16_table.h writes them. Scales here are in eighths of an
 * exponent, those of rows modulo 2048. The scale of the row and that of the column
 * add up to where the exponent should be. Whole exponents of that are taken from
 * the symbol, 512 being added so that it lies in the middle, and quarters of one
 * choose the table.
 *
 * Until 31/12/2026 the fast way had no scales: length * 2 + kind for a run and no
 * more, the plain bytes, and the weights by one table. That is still read. */
#include "codec_bf16.h"
#include "bf16_table.h"
#include "bytes.h"
#include "codec_lz.h"
#include "cm.h"
#include <stdlib.h>
#include <string.h>

enum { STEPS = 24, PHASES = 16 };
enum { MIN_COLS = 128,              /* narrower than this, a scale a row costs more than it saves */
       FLAT_COLS = 1024,            /* rows for what has none: a vector, or a tensor of narrow rows */
       MAX_COLS = 1 << 26,
       MIN_WORDS = 16,              /* fewer weights are not worth a run */
       MIN_LZ = 64,                 /* nor fewer plain bytes worth looking for repeats in */
       COLUMN_ROWS = 256,           /* rows a run needs before a scale a column pays: measured */
       FEW_ROWS = 8,                /* rows below which the fast way does not look at columns */
       SEEN_ROWS = 65535,           /* rows beyond which it does not look: so many times 32767 fit an int32_t */
       RARE = 1024 };               /* one weight in so many that is zero or no number: the fast way still serves */

enum { MIDDLE = 512,                /* added to what is written of a scale, so that it is not negative */
       HALF = 255,                  /* how far the scale of a column goes */
       SCALES = 2048, FIRST = 1024 };   /* those of rows are below the one; the other is what stands before the first */

/* Exponent minus the one foreseen, the likeliest first. Part of the format. */
static const int8_t ORDER[STEPS] = {-1, 0, -2, -3, 1, -4, -5, -6, -7, 2, -8, -9, 3, -10, -11, -12,
                                    -13, -14, 4, -15, -16, -17, 5, 6};
static uint8_t rank_of[64];         /* that difference + 32 -> its place in ORDER, or 255 */

void bf16_init(void) {
    memset(rank_of, 255, sizeof rank_of);
    for (int i = 0; i < STEPS; i++) rank_of[ORDER[i] + 32] = (uint8_t)i;
}

typedef struct {
    cm_slot_t step[PHASES][STEPS];              /* is the exponent the next one in ORDER? */
    cm_slot_t frac[PHASES][STEPS + 1][4];       /* the two top fraction bits, given which it was */
    cm_slot_t far[256];                         /* the exponent itself, if it was none of them */
    cm_slot_t rest[2][4][64];                   /* the other six bits of a zero, and of what is no number */
    cm_slot_t row[256], col[256];               /* the scales themselves */
} model_t;

CM_INLINE int bit_code(cm_ac_t *a, cm_slot_t *s, int bit) {
    uint32_t p = *s >> 16;
    p = p < 32 ? 32 : p > 65503 ? 65503 : p;
    bit = cm_ac_code(a, bit, p);
    cm_slot_update(s, bit, 1000);
    return bit;
}
/* So many bits, each with what the ones before it were; t has 1 << bits slots. */
CM_INLINE int tree_code(cm_ac_t *a, cm_slot_t *t, int v, int bits) {
    int node = 1;
    for (int b = bits - 1; b >= 0; b--) node = node * 2 + bit_code(a, &t[node], v >> b & 1);
    return node & ((1 << bits) - 1);
}
CM_INLINE int is_special(int e) { return e == 0 || e == 255; }

/* Six bits at a time, to or from bytes. Past the end there are zeros, and `over`. */
typedef struct { uint8_t *p; const uint8_t *end; uint64_t acc; int n, over; } bits_t;
CM_INLINE void bits_put(bits_t *z, uint32_t v) {
    z->acc |= (uint64_t)v << z->n;
    for (z->n += 6; z->n >= 8; z->n -= 8, z->acc >>= 8) *z->p++ = (uint8_t)z->acc;
}
CM_INLINE uint32_t bits_get(bits_t *z) {
    for (; z->n < 6; z->n += 8) {
        if (z->p == z->end) z->over = 1;
        else z->acc |= (uint64_t)*z->p++ << z->n;
    }
    uint32_t v = (uint32_t)z->acc & 63;
    z->acc >>= 6; z->n -= 6;
    return v;
}

/* `words` weights at w, the first of them in column col0 of rows `cols` wide, with
 * the scales of the columns in cs, or without. One function for both directions,
 * as in cm.h: with a->dec set, w is written. */
CM_HOT static void code_run(cm_ac_t *a, model_t *m, bits_t *z, uint8_t *w, size_t words,
                            uint32_t cols, uint32_t col0, const int16_t *cs) {
    const int dec = a->dec;
    for (size_t left = words, j = col0; left; j = 0) {
        const size_t len = cols - j < left ? cols - j : left;
        uint32_t rs = 0;
        if (!dec) {
            uint64_t sum = 0, of = 0;
            for (size_t k = 0; k < len; k++) {
                const uint32_t v = (uint32_t)(w[2 * k] | (w[2 * k + 1] & 127) << 8);
                if (!is_special((int)(v >> 7))) { sum += v; of++; }
            }
            if (of) rs = (uint32_t)((sum + 4 * of) / (8 * of));
        }
        rs = (uint32_t)tree_code(a, m->row, (int)(rs >> 4), 8) << 4 | (uint32_t)cm_ac_raw(a, rs & 15, 4);
        for (size_t k = 0; k < len; k++, w += 2) {
            /* 128 keeps it above zero; a scale of 16 is one exponent */
            const int t = (int)rs + (cs ? cs[j + k] : 0) + 128, ph = t & 15, base = (t >> 4) - 8;
            int e = 0, q = STEPS, f = 0;
            uint32_t x, v = 0;
            if (!dec) {
                x = (uint32_t)(w[0] | w[1] << 8);
                e = (int)(x >> 7 & 255);
                const int o = e - base + 32;
                if (o >= 0 && o < 64) q = rank_of[o];
                f = (int)(x >> 5 & 3);
                v = (x >> 10 & 32) | (x & 31);
            }
            int s = 0;
            while (s < STEPS && !bit_code(a, &m->step[ph][s], s == q)) s++;
            if (s == STEPS) e = tree_code(a, m->far, e, 8);
            else e = (int)((unsigned)(base + ORDER[s]) & 255);
            int node = 1;
            node = node * 2 + bit_code(a, &m->frac[ph][s][node], f >> 1);
            node = node * 2 + bit_code(a, &m->frac[ph][s][node], f & 1);
            if (is_special(e)) v = (uint32_t)tree_code(a, m->rest[e != 0][node & 3], (int)v, 6);
            else if (dec) v = bits_get(z);
            else bits_put(z, v);
            if (dec) {
                x = (v & 32) << 10 | (uint32_t)e << 7 | ((uint32_t)node & 3) << 5 | (v & 31);
                w[0] = (uint8_t)x; w[1] = (uint8_t)(x >> 8);
            }
        }
        left -= len;
    }
}

/* The scales of the columns, to or from the stream. */
static void code_columns(cm_ac_t *a, model_t *m, int16_t *cs, uint32_t cols) {
    for (uint32_t j = 0; j < cols; j++) cs[j] = (int16_t)(tree_code(a, m->col, a->dec ? 0 : cs[j] + 127, 8) - 127);
}

/* ---------------- numbers of 7 bits a byte ---------------- */

#define num_put bft_num_put        /* numbers: see bf16_table.h */
#define num_get bft_num_get

/* ---------------- a block, out of the map ---------------- */

/* words 0: plain bytes. matrix: a column means something; columns: it has a scale */
typedef struct { size_t at, len; uint32_t words, cols, col0; int matrix, columns; } run_t;

typedef struct { run_t *r; size_t n, cap; } runs_t;
static int run_add(runs_t *l, size_t at, size_t len, uint32_t words, const bf16_tensor_t *t, uint32_t col0) {
    if (!len) return 0;
    if (l->n == l->cap) {
        size_t cap = l->cap ? l->cap * 2 : 16;
        run_t *r = realloc(l->r, cap * sizeof *r);
        if (!r) return -1;
        l->r = r; l->cap = cap;
    }
    run_t *x = &l->r[l->n++];
    x->at = at; x->len = len; x->words = words; x->col0 = col0;
    x->cols = t ? t->cols : 0;
    x->matrix = t && t->columns;
    x->columns = x->matrix && words / t->cols >= COLUMN_ROWS;
    return 0;
}

/* What bytes at..at+n of the file are. 0, or -1 if memory ran out. */
static int runs_of(const bf16_map_t *m, uint64_t at, size_t n, runs_t *l) {
    size_t lo = 0, hi = m->n, done = 0;
    while (lo < hi) {                              /* the first tensor that ends after `at` */
        const size_t mid = lo + (hi - lo) / 2;
        if (m->t[mid].end > at) hi = mid; else lo = mid + 1;
    }
    for (; lo < m->n && m->t[lo].at < at + n; lo++) {
        const bf16_tensor_t *t = &m->t[lo];
        uint64_t a = t->at > at ? t->at : at, b = t->end < at + n ? t->end : at + n;
        a += (a - t->at) & 1;                      /* a block may begin or end inside a weight */
        b -= (b - t->at) & 1;
        if (b < a + 2 * MIN_WORDS) continue;
        if (run_add(l, done, (size_t)(a - at) - done, 0, NULL, 0) ||
            run_add(l, (size_t)(a - at), (size_t)(b - a), (uint32_t)((b - a) / 2), t,
                    (uint32_t)((a - t->at) / 2 % t->cols))) return -1;
        done = (size_t)(b - at);
    }
    return run_add(l, done, n - done, 0, NULL, 0);
}

/* Scales of the columns of a run: how far the mean of each lies from the mean of all. */
static void columns_of(const uint8_t *w, const run_t *x, uint64_t *sum, uint32_t *count, int16_t *cs) {
    uint64_t all = 0, of = 0;
    memset(sum, 0, x->cols * sizeof *sum);
    memset(count, 0, x->cols * sizeof *count);
    for (size_t i = 0, j = x->col0; i < x->words; i++, j = j + 1 == x->cols ? 0 : j + 1) {
        const uint32_t v = (uint32_t)(w[2 * i] | (w[2 * i + 1] & 127) << 8);
        if (!is_special((int)(v >> 7))) { sum[j] += v; count[j]++; all += v; of++; }
    }
    const int64_t mean = of ? (int64_t)((all * 16 + of / 2) / of) : 0;
    for (uint32_t j = 0; j < x->cols; j++) {
        const int64_t d = count[j] ? (int64_t)((sum[j] * 16 + count[j] / 2) / count[j]) - mean : 0;
        const int64_t s = d < 0 ? -((64 - d) / 128) : (d + 64) / 128;
        cs[j] = (int16_t)(s < -127 ? -127 : s > 127 ? 127 : s);
    }
}

/* Whether the weights of a run are worth coding as weights: some of them are
 * numbers, and the six bits written as they are look like noise. Two weights
 * drawn from noise have the same six bits one time in 64; three times as often
 * is no noise. Also counts those that are zero or no number. */
static int is_noise(const uint8_t *w, uint32_t words, size_t *special) {
    uint32_t hist[64] = {0};
    for (uint32_t i = 0; i < words; i++) {
        const uint32_t v = (uint32_t)(w[2 * i] | w[2 * i + 1] << 8);
        if (!is_special((int)(v >> 7 & 255))) hist[(v >> 10 & 32) | (v & 31)]++;
    }
    uint64_t of = 0, pairs = 0;
    for (int b = 0; b < 64; b++) {
        of += hist[b];
        if (hist[b]) pairs += (uint64_t)hist[b] * (hist[b] - 1);
    }
    *special += words - of;
    return of && 64 * pairs <= 3 * of * (of - 1);
}

/* The plain bytes of a block, n of them in `from`, to `out`: after bytes * 2 + how,
 * as they are or as codec_lz.h writes them, whichever is less. Returns what that
 * took and sets *lz to whether it was the latter; 0 if it does not fit, or
 * BF16_NO_MEMORY. */
static size_t plain_put(const uint8_t *from, size_t n, uint8_t *out, size_t cap, int *lz) {
    uint8_t *coded = NULL;
    size_t len = 0;
    *lz = 0;
    if (n >= MIN_LZ) {
        lz_scratch_t sc;
        coded = malloc(lz_max_comp_size(n));
        if (!coded || lz_scratch_init(&sc, n)) { free(coded); return BF16_NO_MEMORY; }
        len = lz_encode(&sc, from, n, coded, lz_max_comp_size(n));
        lz_scratch_free(&sc);
    }
    *lz = len && len < n;
    if (!*lz) len = n;
    size_t r = 0;
    if (cap >= 5 && cap - 5 >= len) {
        r = num_put(out, (uint32_t)(len * 2 + (size_t)*lz));
        memcpy(out + r, *lz ? coded : from, len);
        r += len;
    }
    free(coded);
    return r;
}

size_t bf16_plain_put(const uint8_t *from, size_t n, uint8_t *out, size_t cap) {
    int lz;
    return plain_put(from, n, out, cap, &lz);
}

/* What a block holds: plain bytes, weights, those of them that are zero or no
 * number, and the widest of its runs with scales for their columns. */
typedef struct { size_t plain, words, special, widest; } tally_t;

/* The runs of bytes at..at+n of the file, those of weights that are no noise
 * turned into plain bytes. 0, or -1 if memory ran out. */
static int block_runs(const bf16_map_t *m, uint64_t at, const uint8_t *in, size_t n, runs_t *l, tally_t *c) {
    memset(c, 0, sizeof *c);
    if (runs_of(m, at, n, l)) return -1;
    for (size_t i = 0; i < l->n; i++) {
        run_t *x = &l->r[i];
        size_t none = 0;
        if (x->words && !is_noise(in + x->at, x->words, &none)) x->words = 0;
        if (!x->words) { c->plain += x->len; continue; }
        c->words += x->words; c->special += none;
        if (x->columns && x->cols > c->widest) c->widest = x->cols;
    }
    return 0;
}

/* The runs of one kind, one after the other: plain bytes, or weights. NULL if
 * memory ran out. With one run in the block there is nothing to put together,
 * and it is `in` itself: *held is what to free. */
static const uint8_t *together(const runs_t *l, const uint8_t *in, int weights, size_t bytes, uint8_t **held) {
    *held = NULL;
    if (l->n == 1) return in;
    uint8_t *to = *held = malloc(bytes ? bytes : 1);
    for (size_t i = 0; to && i < l->n; i++)
        if (!l->r[i].words == !weights) { memcpy(to, in + l->r[i].at, l->r[i].len); to += l->r[i].len; }
    return *held;
}

/* The plain bytes of a block to `out`, if it has any: see plain_put, whose
 * answers these are. */
static size_t plain_runs(const runs_t *l, const uint8_t *in, size_t plain, uint8_t *out, size_t cap, int *lz) {
    uint8_t *held;
    *lz = 0;
    if (!plain) { if (cap) out[0] = 0; return cap ? 1 : 0; }
    const uint8_t *from = together(l, in, 0, plain, &held);
    const size_t took = from ? plain_put(from, plain, out, cap, lz) : BF16_NO_MEMORY;
    free(held);
    return took;
}

/* How many runs, and each of them: 5 + 16 * l->n bytes at most. */
static size_t runs_put(const runs_t *l, uint8_t *out) {
    size_t pos = num_put(out, (uint32_t)l->n);
    for (size_t i = 0; i < l->n; i++) {
        const run_t *x = &l->r[i];
        pos += num_put(out + pos, x->words ? x->words * 2 + 1 : (uint32_t)x->len * 2);
        if (!x->words) continue;
        pos += num_put(out + pos, x->cols);
        pos += num_put(out + pos, x->col0);
        out[pos++] = (uint8_t)x->columns;
    }
    return pos;
}

size_t bf16_encode(const bf16_map_t *m, uint64_t at, const uint8_t *in, size_t n, uint8_t *out, size_t cap, size_t *plain) {
    runs_t l = {NULL, 0, 0};
    tally_t c;
    size_t pos = 0, r = 0;
    int lz = 0;
    model_t *md = NULL;
    uint64_t *sum = NULL; uint32_t *count = NULL; int16_t *cs = NULL;
    *plain = n;
    if (n > UINT32_MAX / 2) return 0;
    if (block_runs(m, at, in, n, &l, &c)) { r = BF16_NO_MEMORY; goto done; }
    *plain = c.plain;
    const size_t words = c.words, widest = c.widest, noise = ((c.words - c.special) * 6 + 7) / 8;
    if (cap < 10 + l.n * 16 || cap - 10 - l.n * 16 < noise) goto done;        /* a number is 5 bytes at most */
    pos = runs_put(&l, out);
    pos += num_put(out + pos, (uint32_t)noise);
    const size_t took = plain_runs(&l, in, c.plain, out + pos, cap - pos - noise, &lz);
    if (took == BF16_NO_MEMORY) r = BF16_NO_MEMORY;
    if (!took || took == BF16_NO_MEMORY) goto done;
    pos += took;
    if (!words) { r = lz ? pos : 0; goto done; }   /* nothing but plain bytes: worth it if they shrank */
    md = malloc(sizeof *md);
    if (widest) { sum = malloc(widest * sizeof *sum); count = malloc(widest * sizeof *count); cs = malloc(widest * sizeof *cs); }
    if (!md || (widest && (!sum || !count || !cs))) { r = BF16_NO_MEMORY; goto done; }
    cm_slots_init((cm_slot_t *)md, sizeof *md / sizeof(cm_slot_t));
    bits_t z = {out + pos, NULL, 0, 0, 0};
    cm_ac_t a;
    cm_enc_init(&a, out + pos + noise, cap - pos - noise);
    for (size_t i = 0; i < l.n; i++) {
        const run_t *x = &l.r[i];
        if (!x->words) continue;
        if (x->columns) { columns_of(in + x->at, x, sum, count, cs); code_columns(&a, md, cs, x->cols); }
        /* not written to: the coder is an encoder */
        code_run(&a, md, &z, (uint8_t *)in + x->at, x->words, x->cols, x->col0, x->columns ? cs : NULL);
    }
    if (z.n) *z.p = (uint8_t)z.acc;
    const size_t coded = cm_enc_flush(&a);
    if (coded) r = pos + noise + coded;
done:
    free(l.r); free(md); free(sum); free(count); free(cs);
    return r;
}

/* The length and kind of a run at *p. 0, or -1 if it does not fit in `left` bytes. */
static int span_get(const uint8_t **p, const uint8_t *end, size_t left, run_t *x) {
    uint32_t v;
    if (num_get(p, end, &v) || v < 2) return -1;
    memset(x, 0, sizeof *x);
    x->words = v & 1 ? v / 2 : 0;
    x->len = v & 1 ? (size_t)x->words * 2 : v / 2;
    return x->len <= left ? 0 : -1;
}

/* One run of the table at *p. 0, or -1 if it is not one that fits in `left` bytes. */
static int run_get(const uint8_t **p, const uint8_t *end, size_t left, run_t *x) {
    uint32_t flag;
    if (span_get(p, end, left, x)) return -1;
    if (!x->words) return 0;
    if (num_get(p, end, &x->cols) || num_get(p, end, &x->col0) || *p >= end) return -1;
    flag = *(*p)++;
    x->columns = (int)flag;
    /* scales for more columns than there are weights would be memory for nothing */
    return flag > 1 || !x->cols || x->cols > MAX_COLS || x->col0 >= x->cols || (flag && x->cols > x->words) ? -1 : 0;
}

int bf16_decode(const uint8_t *in, size_t inlen, uint8_t *out, size_t n) {
    const uint8_t *p = in, *end = in + inlen, *table;
    uint32_t count, noise, how;
    size_t total = 0, plain = 0, words = 0, widest = 0;
    run_t x;
    if (num_get(&p, end, &count) || !count || count > n) return -1;
    table = p;
    for (uint32_t i = 0; i < count; i++) {         /* all of it, before anything is written or asked for */
        if (run_get(&p, end, n - total, &x)) return -1;
        total += x.len;
        if (x.words) words += x.words; else plain += x.len;
        if (x.columns && x.cols > widest) widest = x.cols;
    }
    if (total != n || num_get(&p, end, &noise) || num_get(&p, end, &how)) return -1;
    const size_t packed = how / 2;
    if (how & 1 ? !packed || packed >= plain : packed != plain) return -1;
    if (noise > (words * 6 + 7) / 8 || (size_t)(end - p) < packed || (size_t)(end - p) - packed < noise) return -1;
    const uint8_t *from = p;
    uint8_t *held = NULL;
    model_t *md = NULL;
    int16_t *cs = NULL;
    int rc = -1;
    if (how & 1) {
        from = held = malloc(plain);
        if (!held || lz_decode(p, packed, held, plain)) goto done;
    }
    p += packed;
    if (words) md = malloc(sizeof *md);
    if (widest) cs = malloc(widest * sizeof *cs);
    if ((words && !md) || (widest && !cs)) goto done;
    if (md) cm_slots_init((cm_slot_t *)md, sizeof *md / sizeof(cm_slot_t));
    /* read only: the coder is a decoder */
    bits_t z = {(uint8_t *)p, p + noise, 0, 0, 0};
    cm_ac_t a;
    cm_dec_init(&a, p + noise, (size_t)(end - p) - noise);
    for (uint32_t i = 0; i < count; i++) {
        run_get(&table, end, n, &x);
        if (!x.words) { memcpy(out, from, x.len); from += x.len; out += x.len; continue; }
        if (x.columns) code_columns(&a, md, cs, x.cols);
        code_run(&a, md, &z, out, x.words, x.cols, x.col0, x.columns ? cs : NULL);
        out += x.len;
    }
    /* every bit of the noise has its weight */
    rc = a.overflow || z.over || z.p != z.end ? -1 : 0;
done:
    free(held); free(md); free(cs);
    return rc;
}

/* ---------------- the fast way ---------------- */

static size_t rows_of(const run_t *x) { return ((size_t)x->col0 + x->words + x->cols - 1) / x->cols; }

/* Hands out the weights of a block in order, with the table of each and what its
 * symbol was moved by. Both directions use it, and both from the runs as written. */
typedef struct {
    const uint8_t *runs, *end;           /* the runs still to come */
    const uint16_t *row, *col;           /* the scales still to come */
    const uint16_t *cs;                  /* those of the columns of this run, or NULL */
    size_t left, in_row;                 /* weights still to come of the run, and of the row */
    uint32_t cols, at, scale;            /* the column of the next one, and the scale of its row */
} walk_t;

static void walk(void *from, uint8_t *table, uint16_t *lift, size_t n) {
    walk_t *k = from;
    while (n) {
        while (!k->left) {
            run_t x;
            if (run_get(&k->runs, k->end, SIZE_MAX, &x)) return;     /* not so: they were looked at */
            if (!x.words) continue;
            k->left = x.words; k->cols = x.cols; k->at = x.col0;
            k->in_row = 0; k->scale = FIRST;
            k->cs = x.columns ? k->col : NULL;
            if (x.columns) k->col += x.cols;
        }
        if (!k->in_row) {
            k->in_row = k->cols - k->at < k->left ? k->cols - k->at : k->left;
            k->scale = (k->scale + *k->row++ - MIDDLE) % SCALES;
        }
        const size_t m = k->in_row < n ? k->in_row : n;
        const uint32_t scale = k->scale;
        if (k->cs) {
            const uint16_t *cs = k->cs + k->at;
            for (size_t j = 0; j < m; j++) {
                const uint32_t t = scale + cs[j];
                table[j] = (uint8_t)(t >> 1 & 3);
                lift[j] = (uint16_t)((t >> 3) * 4 - (MIDDLE / 8 * 4 + 512));
            }
        } else {
            const uint32_t t = scale + MIDDLE;
            const uint16_t up = (uint16_t)((t >> 3) * 4 - (MIDDLE / 8 * 4 + 512));
            memset(table, (int)(t >> 1 & 3), m);
            for (size_t j = 0; j < m; j++) lift[j] = up;
        }
        table += m; lift += m; n -= m;
        k->left -= m; k->in_row -= m;
        k->at = k->in_row ? k->at + (uint32_t)m : 0;
    }
}

/* The scales of a run to row[], one for each of rows_of(x), and to col[] those of
 * its columns: how far a column lies from the rows it crosses. Whether the latter
 * save more than they take goes to x->columns. dev has room for a column each. */
static void scales_of(const uint8_t *w, run_t *x, uint16_t *row, uint16_t *col, int32_t *dev) {
    const uint32_t cols = x->cols;
    const size_t rows = rows_of(x);
    const int look = x->matrix && rows >= FEW_ROWS;
    int32_t last = FIRST;
    x->columns = 0;
    if (look) memset(dev, 0, cols * sizeof *dev);
    for (size_t r = 0, left = x->words, j = x->col0; left; r++, j = 0) {
        const size_t len = cols - j < left ? cols - j : left;
        uint64_t sum = 0;
        size_t of = 0;
        for (size_t k = 0; k < len; k++) {
            const uint32_t v = get_u16(w + 2 * k) & 32767u, counts = !is_special((int)(v >> 7));
            sum += counts ? v : 0; of += counts;
        }
        const int32_t mean = of ? (int32_t)((sum + of / 2) / of) : 0;
        /* 2040 at most. A step too long for ten bits is made in several rows */
        int32_t step = (mean + 8) / 16 - last;
        step = step < -MIDDLE ? -MIDDLE : step > MIDDLE - 1 ? MIDDLE - 1 : step;
        row[r] = (uint16_t)(step + MIDDLE);
        last += step;
        if (look && r < SEEN_ROWS)
            for (size_t k = 0; k < len; k++) {
                const int32_t v = get_u16(w + 2 * k) & 32767;
                dev[j + k] += is_special(v >> 7) ? 0 : v - mean;
            }
        w += 2 * len; left -= len;
    }
    if (!look) return;
    const int32_t seen = rows < SEEN_ROWS ? (int32_t)rows : SEEN_ROWS;
    const uint32_t stop = rows > SEEN_ROWS ? cols : (uint32_t)(((size_t)x->col0 + x->words - 1) % cols + 1);
    uint64_t gain = 0;
    for (uint32_t j = 0; j < cols; j++) {
        const int32_t of = seen - (j < x->col0) - (j >= stop), d = dev[j];      /* the first row and the last may be parts */
        int32_t s = d < 0 ? -((8 * of - d) / (16 * of)) : (d + 8 * of) / (16 * of);
        s = s < -HALF ? -HALF : s > HALF ? HALF : s;
        col[j] = (uint16_t)(s + MIDDLE);
        gain += (uint64_t)(s * s) * (uint32_t)of;
    }
    /* A table that is off by s eighths costs about s * s / 92 bits a weight; noise
     * alone puts a column off by some, and its scale takes four or five bits. */
    x->columns = gain > (uint64_t)cols * 600 + 75000;
}

size_t bf16_encode_fast(const bf16_map_t *m, uint64_t at, const uint8_t *in, size_t n, uint8_t *out, size_t cap) {
    runs_t l = {NULL, 0, 0};
    tally_t c;
    size_t pos = 0, r = 0, rows = 0, cols = 0, widest = 0;
    int lz;
    uint8_t *held = NULL;
    uint16_t *row = NULL, *sym = NULL;
    int32_t *dev = NULL;
    if (n > UINT32_MAX / 2) return 0;
    if (block_runs(m, at, in, n, &l, &c)) { r = BF16_NO_MEMORY; goto done; }
    const size_t rest = (c.words * 6 + 7) / 8;
    /* six bits of a zero, or of what is no number, are no noise: the tables would
     * copy them all the same */
    if (!c.words || c.special > c.words / RARE || cap < 5 + l.n * 16 || cap - 5 - l.n * 16 < rest) goto done;
    for (size_t i = 0; i < l.n; i++) {
        const run_t *x = &l.r[i];
        if (!x->words) continue;
        rows += rows_of(x);
        if (!x->matrix || rows_of(x) < FEW_ROWS) continue;
        cols += x->cols;
        if (x->cols > widest) widest = x->cols;
    }
    row = malloc((rows + cols) * sizeof *row);
    dev = malloc((widest + 1) * sizeof *dev);
    sym = malloc(c.words * sizeof *sym);
    if (!row || !dev || !sym) { r = BF16_NO_MEMORY; goto done; }
    uint16_t *const col = row + rows;
    rows = cols = 0;
    for (size_t i = 0; i < l.n; i++) {
        run_t *x = &l.r[i];
        if (!x->words) continue;
        scales_of(in + x->at, x, row + rows, col + cols, dev);
        rows += rows_of(x);
        if (x->columns) cols += x->cols;
    }
    pos = runs_put(&l, out);
    walk_t k = {out, out + pos, row, col, NULL, 0, 0, 0, 0, 0};
    uint32_t count;
    num_get(&k.runs, k.end, &count);
    cap -= rest;
    size_t took = plain_runs(&l, in, c.plain, out + pos, cap - pos, &lz);
    if (took == BF16_NO_MEMORY) r = BF16_NO_MEMORY;
    if (!took || took == BF16_NO_MEMORY) goto done;
    pos += took;
    const uint8_t *w = together(&l, in, 1, c.words * 2, &held);
    if (!w) { r = BF16_NO_MEMORY; goto done; }
    for (size_t i = 0; i < c.words;) {
        uint8_t table[1024];
        uint16_t lift[1024];
        const size_t some = c.words - i < 1024 ? c.words - i : 1024;
        walk(&k, table, lift, some);
        for (size_t j = 0; j < some; j++)
            sym[i + j] = (uint16_t)((bft_symbol(w + 2 * (i + j)) - lift[j]) % BFT_SYMBOLS + table[j] * (uint32_t)BFT_SYMBOLS);
        i += some;
    }
    const struct { const uint16_t *of; size_t n; int tables; } part[3] = {{row, rows, 1}, {col, cols, 1}, {sym, c.words, BFT_TABLES}};
    for (int i = 0; i < 3; i++) {
        if (!part[i].n) continue;
        took = bft_encode(part[i].of, part[i].n, part[i].tables, out + pos, cap - pos);
        if (took == BFT_NO_MEMORY) r = BF16_NO_MEMORY;
        if (!took || took == BFT_NO_MEMORY) goto done;
        pos += took;
    }
    bft_rest_put(w, c.words, out + pos);
    r = pos + rest;
done:
    free(l.r); free(held); free(row); free(sym); free(dev);
    return r;
}

/* `scaled`: runs with rows, and the scales of these. */
static int decode_fast(const uint8_t *in, size_t inlen, uint8_t *out, size_t n, int scaled) {
    const uint8_t *p = in, *end = in + inlen, *runs;
    uint32_t count, how;
    size_t total = 0, plain = 0, words = 0, rows = 0, cols = 0;
    run_t x;
    if (num_get(&p, end, &count) || !count || count > n) return -1;
    runs = p;
    for (uint32_t i = 0; i < count; i++) {         /* all of it, before anything is written or asked for */
        if (scaled ? run_get(&p, end, n - total, &x) : span_get(&p, end, n - total, &x)) return -1;
        total += x.len;
        if (!x.words) { plain += x.len; continue; }
        words += x.words;
        if (scaled) rows += rows_of(&x);           /* no more than words, and nor are the columns */
        if (x.columns) cols += x.cols;
    }
    const uint8_t *const runs_end = p;
    if (total != n || !words || num_get(&p, end, &how)) return -1;
    const size_t packed = how / 2;
    if ((how & 1 ? !packed || packed >= plain : packed != plain) || (size_t)(end - p) < packed) return -1;
    const uint8_t *from = p;
    uint8_t *held = NULL, *w = out + plain;
    uint16_t *scales = NULL;
    int rc = -1;
    if (how & 1) {
        from = held = malloc(plain);
        if (!held || lz_decode(p, packed, held, plain)) goto done;
    }
    p += packed;
    /* The weights go to the end of the block, and from there each run to its place:
     * that lies before where the run is by the plain bytes still to come, so a run
     * never lands on weights not yet moved, and the block needs no room but its own. */
    if (scaled) {
        scales = malloc((rows + cols) * sizeof *scales);
        if (!scales || bft_decode_symbols(&p, end, scales, rows) ||
            (cols && bft_decode_symbols(&p, end, scales + rows, cols))) goto done;
        walk_t k = {runs, runs_end, scales, scales + rows, NULL, 0, 0, 0, 0, 0};
        if (bft_decode(p, (size_t)(end - p), w, words, walk, &k)) goto done;
    } else if (bft_decode_one(p, (size_t)(end - p), w, words)) goto done;
    for (uint32_t i = 0; count > 1 && i < count; i++) {
        if (scaled) run_get(&runs, end, n, &x); else span_get(&runs, end, n, &x);
        if (x.words) { memmove(out, w, x.len); w += x.len; }
        else { memcpy(out, from, x.len); from += x.len; }
        out += x.len;
    }
    rc = 0;
done:
    free(held); free(scales);
    return rc;
}

int bf16_decode_fast(const uint8_t *in, size_t inlen, uint8_t *out, size_t n) { return decode_fast(in, inlen, out, n, 1); }
int bf16_decode_one(const uint8_t *in, size_t inlen, uint8_t *out, size_t n) { return decode_fast(in, inlen, out, n, 0); }

/* ---------------- the header of a safetensors file ----------------
 * Eight bytes that say how long it is, then JSON: an object with one member a
 * tensor, each an object with "dtype", "shape" and "data_offsets", the latter
 * counted from the end of the header. Read here as far as that goes and no
 * further: what else is in it is stepped over, whatever it is. */

typedef struct { const uint8_t *p, *end; } json_t;

static int is_blank(int c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }
/* Whether c ends a number or a word such as true. */
static int ends_word(int c) { return is_blank(c) || c == ',' || c == ':' || c == '{' || c == '}' || c == '[' || c == ']' || c == '"'; }
static void blank(json_t *j) {
    while (j->p < j->end && is_blank(*j->p)) j->p++;
}
/* Whether c comes next, after blanks; steps over it if so. */
static int next_is(json_t *j, int c) {
    blank(j);
    if (j->p >= j->end || *j->p != c) return 0;
    j->p++;
    return 1;
}
/* A string: 0 and what is between its quotes, as written, or -1. */
static int string(json_t *j, const uint8_t **s, size_t *len) {
    if (!next_is(j, '"')) return -1;
    *s = j->p;
    for (; j->p < j->end && *j->p != '"'; j->p++)
        if (*j->p == '\\' && ++j->p >= j->end) return -1;
    if (j->p >= j->end) return -1;
    *len = (size_t)(j->p++ - *s);
    return 0;
}
static int is(const uint8_t *s, size_t len, const char *name) {
    return len == strlen(name) && !memcmp(s, name, len);
}
/* Steps over one value of any kind and depth. 0, or -1 if it does not end. */
static int skip(json_t *j) {
    const uint8_t *s;
    size_t len, depth = 0;
    do {
        blank(j);
        if (j->p >= j->end) return -1;
        const int c = *j->p;
        if (c == '"') { if (string(j, &s, &len)) return -1; }
        else if (c == '{' || c == '[') { depth++; j->p++; }
        else if (c == '}' || c == ']' || c == ',' || c == ':') { if (!depth) return -1; depth -= c == '}' || c == ']'; j->p++; }
        else do j->p++; while (j->p < j->end && !ends_word(*j->p));                    /* a number or a word */
    } while (depth);
    return 0;
}
/* A whole number that is not negative. 0; 1 if it is some other value, stepped over; -1. */
static int number(json_t *j, uint64_t *v) {
    blank(j);
    if (j->p >= j->end || *j->p < '0' || *j->p > '9') return skip(j) ? -1 : 1;
    for (*v = 0; j->p < j->end && *j->p >= '0' && *j->p <= '9'; j->p++) {
        if (*v > (UINT64_MAX - 9) / 10) return skip(j) ? -1 : 1;
        *v = *v * 10 + (uint64_t)(*j->p - '0');
    }
    /* 2e2, or 256.0: not what a writer of these files puts there */
    if (j->p < j->end && !ends_word(*j->p)) return skip(j) ? -1 : 1;
    return 0;
}
/* A list of such numbers: their count, how many of the first two were kept in v,
 * their product, 0 if it is beyond `most`, and a sum of all but the first that tells
 * lists apart. 0; 1 if it is not such a list; -1. */
static int numbers(json_t *j, uint64_t *v, size_t *count, uint64_t *product, uint64_t most, uint64_t *sum) {
    int odd = 0;
    if (!next_is(j, '[')) return skip(j) ? -1 : 1;
    *count = 0; *product = 1; *sum = 0;
    if (next_is(j, ']')) return 0;
    do {
        uint64_t x = 0;
        const int rc = number(j, &x);
        if (rc < 0) return -1;
        odd |= rc;
        if (*count < 2) v[*count] = x;
        if (*count) *sum = (*sum ^ (x + 1)) * 0x9E3779B97F4A7C15ull;
        ++*count;
        *product = x && *product > most / x ? 0 : *product * x;
    } while (next_is(j, ','));
    return next_is(j, ']') ? odd : -1;
}

/* FNV-1a, going on from h. */
static uint64_t hashed(uint64_t h, const uint8_t *s, size_t len) {
    while (len--) h = (h ^ *s++) * 0x100000001B3ull;
    return h;
}

static int by_place(const void *a, const void *b) {
    const bf16_tensor_t *x = a, *y = b;
    return x->at != y->at ? (x->at < y->at ? -1 : 1) : x->end != y->end ? (x->end < y->end ? -1 : 1)
         : x->cols != y->cols ? (x->cols < y->cols ? -1 : 1) : x->columns != y->columns ? x->columns - y->columns
         : x->key != y->key ? (x->key < y->key ? -1 : 1) : 0;
}

/* One member of the header, after its name, of which `key` is a sum. 0 and *t, with t->cols 0 if it is not
 * a tensor of bfloat16 that lies in `room` bytes of data; -1 if it cannot be read. */
static int tensor(json_t *j, uint64_t key, uint64_t room, bf16_tensor_t *t) {
    const uint8_t *s;
    size_t len, rank = 0;
    uint64_t shape[2] = {0, 0}, place[2] = {0, 0}, weights = 0, two = 0, tail = 0, none;
    int bf16 = 0, shaped = 0, placed = 0;
    t->cols = 0;
    if (!next_is(j, '{')) return skip(j);
    if (next_is(j, '}')) return 0;
    do {
        if (string(j, &s, &len) || !next_is(j, ':')) return -1;
        if (is(s, len, "dtype")) {
            const uint8_t *d;
            size_t dl;
            blank(j);
            if (j->p < j->end && *j->p == '"') { if (string(j, &d, &dl)) return -1; bf16 = is(d, dl, "BF16"); }
            else { if (skip(j)) return -1; bf16 = 0; }
        } else if (is(s, len, "shape")) {
            const int rc = numbers(j, shape, &rank, &weights, room / 2, &tail);
            if (rc < 0) return -1;
            shaped = !rc;
        } else if (is(s, len, "data_offsets")) {
            size_t k;
            const int rc = numbers(j, place, &k, &two, UINT64_MAX, &none);
            if (rc < 0) return -1;
            placed = !rc && k == 2;
        } else if (skip(j)) return -1;
    } while (next_is(j, ','));
    if (!next_is(j, '}')) return -1;
    if (!bf16 || !shaped || !placed || weights < MIN_WORDS || place[0] > place[1] || place[1] > room ||
        place[1] - place[0] != weights * 2) return 0;
    t->at = place[0]; t->end = place[1];
    const uint64_t cols = rank < 2 ? 0 : weights / shape[0];
    t->columns = cols >= MIN_COLS && cols <= MAX_COLS;
    t->cols = t->columns ? (uint32_t)cols : FLAT_COLS;
    t->key = (key ^ tail) * 0x9E3779B97F4A7C15ull + rank;
    return 0;
}

uint64_t bf16_head_len(const uint8_t *first, size_t have, uint64_t size) {
    uint64_t len = 0;
    if (have < 9 || size < 10 || (first[8] != '{' && !is_blank(first[8]))) return 0;
    for (int k = 7; k >= 0; k--) len = len << 8 | first[k];
    return len >= 2 && len <= BF16_HEAD_LIMIT && len <= size - 8 ? len + 8 : 0;
}

void bf16_map_free(bf16_map_t *m) {
    free(m->t);
    m->t = NULL; m->n = 0; m->bytes = 0;
}

int bf16_map_read(const uint8_t *head, size_t len, uint64_t size, bf16_map_t *m) {
    json_t j = {head + 8, head + len};
    size_t cap = 0;
    m->t = NULL; m->n = 0; m->bytes = 0;
    if (len < 10 || len > size || bf16_head_len(head, len, size) != len || !next_is(&j, '{')) return -1;
    if (!next_is(&j, '}')) {
        do {
            const uint8_t *s;
            size_t sl;
            bf16_tensor_t t;
            if (string(&j, &s, &sl) || !next_is(&j, ':')) goto bad;
            if (is(s, sl, "__metadata__")) { if (skip(&j)) goto bad; continue; }
            if (tensor(&j, hashed(0xCBF29CE484222325ull, s, sl), size - len, &t)) goto bad;
            if (!t.cols) continue;
            if (m->n == cap) {
                cap = cap ? cap * 2 : 64;
                bf16_tensor_t *grown = realloc(m->t, cap * sizeof *grown);
                if (!grown) goto bad;
                m->t = grown;
            }
            t.at += len; t.end += len;             /* from the start of the file */
            m->t[m->n++] = t;
        } while (next_is(&j, ','));
        if (!next_is(&j, '}')) goto bad;
    }
    blank(&j);
    if (j.p != j.end) goto bad;
    if (m->n) qsort(m->t, m->n, sizeof *m->t, by_place);
    size_t kept = 0;
    for (size_t i = 0; i < m->n; i++) {            /* a header may say that two lie over each other */
        if (kept && m->t[i].at < m->t[kept - 1].end) continue;
        m->t[kept++] = m->t[i];
        m->bytes += m->t[i].end - m->t[i].at;
    }
    m->n = kept;
    return 0;
bad:
    bf16_map_free(m);
    return -1;
}
