/* bf16_table.c — see bf16_table.h. */
#include "bf16_table.h"
#include "bytes.h"
#include <stdlib.h>

/* Part of the format: how many states there are, and how they are spread. */
enum { LOG = 12, STATES = 1 << LOG,
       LOG_ONE = 14,                      /* of a block of one table */
       SYMBOLS = BFT_SYMBOLS };
#define STEP_OF(log) ((1u << (log)) / 2 + (1u << (log)) / 8 + 3)

enum { AHEAD = 4096 };                    /* weights the caller is asked for at a time: a multiple of 4 */

#define ALWAYS_INLINE static inline __attribute__((always_inline))

/* A coder state is STATES..2 * STATES - 1; tables are indexed without the STATES. */

static int log2_of(uint32_t v) { return 31 - __builtin_clz(v); }

static uint32_t six_of(const uint8_t *w) { return (uint32_t)(w[0] & 31) | (uint32_t)(w[1] >> 7) << 5; }

/* Which symbol each state stands for: those of one symbol lie spread over all of
 * them. share[] adds up to 1 << log, and the step has no factor in common with it. */
static void spread(const uint16_t *share, uint16_t *slot, int log) {
    uint32_t at = 0;
    for (int s = 0; s < SYMBOLS; s++)
        for (uint32_t k = 0; k < share[s]; k++) { slot[at] = (uint16_t)s; at = (at + STEP_OF(log)) & ((1u << log) - 1); }
}

typedef struct {
    uint32_t count[SYMBOLS], first[SYMBOLS], limit[SYMBOLS];
    uint16_t share[SYMBOLS];
    uint8_t  bits[SYMBOLS];
    uint16_t state[STATES];
} table_t;

/* The states of each symbol, in proportion to its count and one at least. Returns
 * how many symbols occur. What rounding leaves over goes to the most frequent
 * one. What it takes too much, where many symbols are rare, the most frequent
 * one of the moment gives back a state at a time: that is where a state matters
 * least, and there are always more states than symbols. */
static int shares(table_t *t) {
    uint64_t n = 0;
    uint32_t sum = 0;
    int live = 0, most = 0;
    for (int s = 0; s < SYMBOLS; s++) n += t->count[s];
    for (int s = 0; s < SYMBOLS; s++) {
        t->share[s] = 0;
        if (!t->count[s]) continue;
        const uint64_t x = ((uint64_t)t->count[s] * STATES + n / 2) / n;
        t->share[s] = (uint16_t)(x ? x : 1);
        sum += t->share[s];
        if (!live++ || t->share[s] > t->share[most]) most = s;
    }
    if (live && sum <= STATES) t->share[most] = (uint16_t)(t->share[most] + STATES - sum);
    for (; sum > STATES; sum--) {
        for (int s = 0; s < SYMBOLS; s++)
            if (t->share[s] > t->share[most]) most = s;
        t->share[most]--;
    }
    return live;
}

/* A table from its counts, and what the decoder builds the same from. Returns the
 * bytes that took, or 0 if they do not fit in cap. */
static size_t table_put(table_t *t, uint8_t *out, size_t cap) {
    uint16_t slot[STATES];
    const int live = shares(t);
    if (cap < 5 + (size_t)live * 10) return 0;                 /* a number is 5 bytes at most */
    size_t pos = bft_num_put(out, (uint32_t)live);
    if (!live) return pos;
    for (int s = 0, last = -1; s < SYMBOLS; s++) {
        if (!t->share[s]) continue;
        pos += bft_num_put(out + pos, (uint32_t)(s - last - 1));
        pos += bft_num_put(out + pos, t->share[s]);
        last = s;
    }
    spread(t->share, slot, LOG);
    for (uint32_t s = 0, at = 0; s < SYMBOLS; at += t->share[s++]) {
        t->first[s] = at;
        if (!t->share[s]) continue;
        t->bits[s] = (uint8_t)(LOG - log2_of(t->share[s]));
        t->limit[s] = (uint32_t)t->share[s] << t->bits[s];
    }
    for (uint32_t u = 0; u < STATES; u++) t->state[t->first[slot[u]]++] = (uint16_t)u;
    for (int s = 0; s < SYMBOLS; s++) t->first[s] -= t->share[s];
    return pos;
}

size_t bft_encode(const uint16_t *sym, size_t n, int tables, uint8_t *out, size_t cap) {
    if (!n || n > UINT32_MAX / 2) return 0;
    table_t *t = calloc((size_t)tables, sizeof *t);
    if (!t) return BFT_NO_MEMORY;
    size_t pos = 0, r = 0;
    for (size_t i = 0; i < n; i++) t[sym[i] / SYMBOLS].count[sym[i] % SYMBOLS]++;
    for (int k = 0; k < tables; k++) {
        const size_t took = table_put(&t[k], out + pos, cap - pos);
        if (!took) goto done;
        pos += took;
    }
    if (cap - pos < 10) goto done;                             /* what stands before the stream */

    /* From the last symbol to the first, so that the decoder goes forwards; two
     * states by turns, so that it can work on two at once. The bits are written
     * from the end of out towards the start, and moved down afterwards. */
    uint8_t *const low = out + pos + 10, *const end = out + cap, *p = end;
    uint64_t acc = 0;
    int k = 0;
    uint32_t x[2] = {STATES, STATES};
    for (size_t i = n; i-- > 0;) {
        const table_t *const by = &t[sym[i] / SYMBOLS];
        const uint32_t s = sym[i] % SYMBOLS, was = x[i & 1];
        const int nb = by->bits[s] - (was < by->limit[s]);
        acc = acc << nb | (was & ((1u << nb) - 1));
        k += nb;
        if (k >= 32) {
            if (p - low < 4) goto done;
            k -= 32;
            p -= 4; put_u32(p, (uint32_t)(acc >> k));
            acc &= ((uint64_t)1 << k) - 1;
        }
        x[i & 1] = STATES + by->state[by->first[s] + (was >> nb) - by->share[s]];
    }
    const int pad = -k & 7;
    if (p - low < (k + pad) / 8) goto done;
    acc <<= pad;
    for (int b = (k + pad) / 8; b-- > 0;) *--p = (uint8_t)(acc >> (8 * b));
    const size_t stream = (size_t)(end - p);
    put_u16(out + pos, (uint16_t)x[0]); put_u16(out + pos + 2, (uint16_t)x[1]);
    out[pos + 4] = (uint8_t)pad;
    pos += 5;
    pos += bft_num_put(out + pos, (uint32_t)stream);
    memmove(out + pos, p, stream);
    r = pos + stream;
done:
    free(t);
    return r;
}

void bft_rest_put(const uint8_t *w, size_t words, uint8_t *o) {
    size_t i = 0;
    for (; i + 4 <= words; i += 4, o += 3) {
        const uint8_t *v = w + 2 * i;
        const uint32_t four = six_of(v) | six_of(v + 2) << 6 | six_of(v + 4) << 12 | six_of(v + 6) << 18;
        o[0] = (uint8_t)four; o[1] = (uint8_t)(four >> 8); o[2] = (uint8_t)(four >> 16);
    }
    uint32_t rest = 0;
    int have = 0;
    for (; i < words; i++, have += 6) rest |= six_of(w + 2 * i) << have;
    for (; have > 0; have -= 8, rest >>= 8) *o++ = (uint8_t)rest;
}

/* ---------------- back ---------------- */

/* One table at *p, to step[1 << log]: symbol, bits to read << 10, state to add
 * them to << 14. How many symbols it has, or -1 if it is no table. */
static int table_get(const uint8_t **p, const uint8_t *end, uint32_t *step, int log) {
    const uint32_t states = 1u << log;
    uint16_t share[SYMBOLS] = {0}, slot[1 << LOG_ONE];
    uint32_t live, sum = 0;
    if (bft_num_get(p, end, &live) || live > SYMBOLS) return -1;
    if (!live) { memset(step, 0, states * sizeof *step); return 0; }   /* no weight may go by it */
    for (uint32_t k = 0, s = 0; k < live; k++, s++) {
        uint32_t gap, own;
        if (bft_num_get(p, end, &gap) || bft_num_get(p, end, &own) || gap >= SYMBOLS - s || !own || own > states - sum) return -1;
        s += gap;
        share[s] = (uint16_t)own;
        sum += own;
    }
    if (sum != states) return -1;
    spread(share, slot, log);
    for (uint32_t u = 0; u < states; u++) {
        const uint32_t s = slot[u], v = share[s]++, nb = (uint32_t)(log - log2_of(v));
        step[u] = s | nb << 10 | ((v << nb) - states) << 14;
    }
    return (int)live;
}

/* The bits of a stream. buf holds `have` bits not yet used, the next one lowest.
 * What it holds above them is of the bytes that follow, so that these can be put
 * there again. */
typedef struct {
    const uint8_t *p, *bits, *end;        /* the next byte, the first and the end */
    uint64_t buf;
    int have;
    uint32_t x[2];
} stream_t;

ALWAYS_INLINE void careful(stream_t *z) {
    while (z->have < 56 && z->p < z->end) { z->buf |= (uint64_t)*z->p++ << z->have; z->have += 8; }
}
/* What stands before a stream, at p, and its first bits. 0, or -1. */
static int stream_get(const uint8_t *p, const uint8_t *end, int log, stream_t *z) {
    const uint32_t states = 1u << log;
    uint32_t len;
    if (end - p < 5) return -1;
    z->x[0] = get_u16(p); z->x[1] = get_u16(p + 2);
    const int pad = p[4];
    p += 5;
    if (z->x[0] < states || z->x[0] >= 2 * states || z->x[1] < states || z->x[1] >= 2 * states || pad > 7 ||
        bft_num_get(&p, end, &len) || (pad && !len) || (size_t)(end - p) < len) return -1;
    z->x[0] -= states; z->x[1] -= states;
    z->p = z->bits = p; z->end = p + len;
    z->buf = 0; z->have = 0;
    careful(z);
    z->buf >>= pad; z->have -= pad;
    return 0;
}
/* Whether every bit of it was used and no more, and the coder is back where the
 * encoder began. */
static int stream_done(const stream_t *z) {
    return (int64_t)(z->p - z->bits) * 8 - z->have == (int64_t)(z->end - z->bits) * 8 && !z->x[0] && !z->x[1];
}
/* The next symbol, by the table at step; `which` of the states has its turn. */
ALWAYS_INLINE uint32_t next_symbol(stream_t *z, const uint32_t *step, int which) {
    const uint32_t e = step[z->x[which]], nb = e >> 10 & 15;
    z->x[which] = (e >> 14) + (uint32_t)(z->buf & ((1u << nb) - 1));
    z->buf >>= nb; z->have -= (int)nb;
    return e;
}

int bft_decode_symbols(const uint8_t **p, const uint8_t *end, uint16_t *sym, size_t n) {
    uint32_t step[STATES];
    stream_t z;
    if (table_get(p, end, step, LOG) < 1 || stream_get(*p, end, LOG, &z)) return -1;
    for (size_t i = 0; i < n; i++) {
        careful(&z);
        sym[i] = next_symbol(&z, step, i & 1) & (SYMBOLS - 1);
        if (z.have < 0) return -1;
    }
    *p = z.end;
    return stream_done(&z) ? 0 : -1;
}

ALWAYS_INLINE int decode(const uint8_t *in, size_t inlen, uint8_t *w, size_t words, int log, int tables,
                         bft_next_t *next, void *from) {
    const uint8_t *p = in, *const end = in + inlen;
    if (!words || words > UINT32_MAX / 2) return -1;
    uint8_t table[AHEAD] = {0};
    uint16_t lift[AHEAD] = {0};
    stream_t z;
    int rc = -1;
    uint32_t *const step = malloc(((size_t)tables << log) * sizeof *step);
    if (!step) return -1;
    int live = 0;
    for (int k = 0; k < tables; k++) {
        const int has = table_get(&p, end, step + ((size_t)k << log), log);
        if (has < 0) goto done;
        live |= has;
    }
    if (!live) goto done;
    if (stream_get(p, end, log, &z) || (size_t)(end - z.end) != (words * 6 + 7) / 8) goto done;
#define WORD(e, up, q) (uint16_t)(((e) + (up)) % SYMBOLS << 5 | ((q) & 31) | ((q) & 32) << 10)
#define BY(j) (step + ((size_t)table[j] << log))
    const uint8_t *sp = z.end;
    uint32_t rest = 0;
    int left = 0;
    for (size_t i = 0; i < words;) {
        const size_t n = words - i < AHEAD ? words - i : AHEAD;
        size_t j = 0;
        if (next) next(from, table, lift, n);
        /* Four weights are 56 bits at most. Eight bytes are read wherever the
         * stream is: those past its end are the six bits, and never used as
         * anything else unless the input is damaged, which the checks below then
         * find. Once there are no eight left, there are none for the next either. */
        stream_t y = z;
        for (; j + 4 <= n && end - y.p >= 8; j += 4, sp += 3) {
            y.buf |= get_u64(y.p) << y.have;
            y.p += (63 - y.have) >> 3;
            y.have |= 56;
            const uint32_t e0 = next_symbol(&y, BY(j), 0), e1 = next_symbol(&y, BY(j + 1), 1),
                           e2 = next_symbol(&y, BY(j + 2), 0), e3 = next_symbol(&y, BY(j + 3), 1);
            const uint32_t four = (uint32_t)(sp[0] | sp[1] << 8 | sp[2] << 16);
            uint8_t *const v = w + 2 * (i + j);
            put_u16(v, WORD(e0, lift[j], four));
            put_u16(v + 2, WORD(e1, lift[j + 1], four >> 6));
            put_u16(v + 4, WORD(e2, lift[j + 2], four >> 12));
            put_u16(v + 6, WORD(e3, lift[j + 3], four >> 18));
        }
        z = y;
        for (; j < n; j++) {
            careful(&z);
            const uint32_t e = next_symbol(&z, BY(j), j & 1);
            if (z.have < 0) goto done;
            for (; left < 6; left += 8) {
                if (sp == end) goto done;
                rest |= (uint32_t)*sp++ << left;
            }
            put_u16(w + 2 * (i + j), WORD(e, lift[j], rest));
            rest >>= 6; left -= 6;
        }
        i += n;
    }
#undef WORD
#undef BY
    rc = stream_done(&z) && sp == end ? 0 : -1;
done:
    free(step);
    return rc;
}

int bft_decode(const uint8_t *in, size_t inlen, uint8_t *w, size_t words, bft_next_t *next, void *from) {
    return decode(in, inlen, w, words, LOG, BFT_TABLES, next, from);
}
int bft_decode_one(const uint8_t *in, size_t inlen, uint8_t *w, size_t words) {
    return decode(in, inlen, w, words, LOG_ONE, 1, NULL, NULL);
}
