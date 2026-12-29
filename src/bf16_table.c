/* bf16_table.c — see bf16_table.h. */
#include "bf16_table.h"
#include "bytes.h"
#include <stdlib.h>

enum { LOG = 14, STATES = 1 << LOG,       /* part of the format */
       SYMBOLS = 1024 };

/* A coder state is STATES..2 * STATES - 1; tables are indexed without the STATES. */

static int log2_of(uint32_t v) { return 31 - __builtin_clz(v); }

static uint32_t symbol_of(const uint8_t *w) { return (uint32_t)(w[1] & 127) << 3 | w[0] >> 5; }
static uint32_t six_of(const uint8_t *w) { return (uint32_t)(w[0] & 31) | (uint32_t)(w[1] >> 7) << 5; }

/* Which symbol each state stands for: those of one symbol lie spread over all of
 * them. share[] adds up to STATES, and the step has no factor in common with it. */
enum { STEP = STATES / 2 + STATES / 8 + 3 };      /* part of the format, as is the order below */
static void spread(const uint16_t *share, uint16_t *slot) {
    uint32_t at = 0;
    for (int s = 0; s < SYMBOLS; s++)
        for (uint32_t k = 0; k < share[s]; k++) { slot[at] = (uint16_t)s; at = (at + STEP) & (STATES - 1); }
}

typedef struct {
    uint32_t count[SYMBOLS], first[SYMBOLS], limit[SYMBOLS];
    uint16_t share[SYMBOLS];
    uint8_t  bits[SYMBOLS];
    uint16_t slot[STATES], state[STATES];
} enc_t;

/* The states of each symbol, in proportion to its count and one at least. Returns
 * how many symbols occur. What rounding leaves over goes to the most frequent
 * one. What it takes too much, where many symbols are rare, the most frequent
 * one of the moment gives back a state at a time: that is where a state matters
 * least, and there are always more states than symbols. */
static int shares(enc_t *t, size_t words) {
    uint32_t sum = 0;
    int live = 0, most = 0;
    for (int s = 0; s < SYMBOLS; s++) {
        t->share[s] = 0;
        if (!t->count[s]) continue;
        const uint64_t x = ((uint64_t)t->count[s] * STATES + words / 2) / words;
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

size_t bft_encode(const uint8_t *w, size_t words, uint8_t *out, size_t cap) {
    const size_t six = (words * 6 + 7) / 8;
    if (!words || words > UINT32_MAX / 2 || cap < six) return 0;
    enc_t *t = calloc(1, sizeof *t);
    if (!t) return BFT_NO_MEMORY;
    for (size_t i = 0; i < words; i++) t->count[symbol_of(w + 2 * i)]++;
    const int live = shares(t, words);
    size_t pos = 0, r = 0;
    /* a number is 5 bytes at most: the table, then what stands before the stream */
    if (!live || cap - six < 5 + (size_t)live * 10 + 10) goto done;
    pos = bft_num_put(out, (uint32_t)live);
    for (int s = 0, last = -1; s < SYMBOLS; s++) {
        if (!t->share[s]) continue;
        pos += bft_num_put(out + pos, (uint32_t)(s - last - 1));
        pos += bft_num_put(out + pos, t->share[s]);
        last = s;
    }
    spread(t->share, t->slot);
    for (uint32_t s = 0, at = 0; s < SYMBOLS; at += t->share[s++]) {
        t->first[s] = at;
        if (!t->share[s]) continue;
        t->bits[s] = (uint8_t)(LOG - log2_of(t->share[s]));
        t->limit[s] = (uint32_t)t->share[s] << t->bits[s];
    }
    for (uint32_t u = 0; u < STATES; u++) t->state[t->first[t->slot[u]]++] = (uint16_t)u;
    for (int s = 0; s < SYMBOLS; s++) t->first[s] -= t->share[s];

    /* From the last weight to the first, so that the decoder goes forwards; two
     * states by turns, so that it can work on two weights at once. The bits are
     * written from the end of out towards the start, and moved down afterwards. */
    uint8_t *const low = out + pos + 10 + six, *const end = out + cap, *p = end;
    uint64_t acc = 0;
    int k = 0;
    uint32_t x[2] = {STATES, STATES};
    for (size_t i = words; i-- > 0;) {
        const uint32_t s = symbol_of(w + 2 * i), was = x[i & 1];
        const int nb = t->bits[s] - (was < t->limit[s]);
        acc = acc << nb | (was & ((1u << nb) - 1));
        k += nb;
        if (k >= 32) {
            if (p - low < 4) goto done;
            k -= 32;
            p -= 4; put_u32(p, (uint32_t)(acc >> k));
            acc &= ((uint64_t)1 << k) - 1;
        }
        x[i & 1] = STATES + t->state[t->first[s] + (was >> nb) - t->share[s]];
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
    pos += stream;

    uint8_t *o = out + pos;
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
    r = pos + six;
done:
    free(t);
    return r;
}

typedef struct {
    uint16_t share[SYMBOLS], slot[STATES];
    uint32_t next[SYMBOLS];
    uint32_t step[STATES];        /* symbol, bits to read << 10, state to add them to << 14 */
} dec_t;

int bft_decode(const uint8_t *in, size_t inlen, uint8_t *w, size_t words) {
    const uint8_t *p = in, *const end = in + inlen;
    const size_t six = (words * 6 + 7) / 8;
    uint32_t live, stream;
    if (!words || words > UINT32_MAX / 2 || bft_num_get(&p, end, &live) || !live || live > SYMBOLS) return -1;
    dec_t *t = calloc(1, sizeof *t);
    if (!t) return -1;
    int rc = -1;
    uint32_t sum = 0;
    for (uint32_t k = 0, s = 0; k < live; k++, s++) {
        uint32_t gap, share;
        if (bft_num_get(&p, end, &gap) || bft_num_get(&p, end, &share) || gap >= SYMBOLS - s || !share || share > STATES - sum) goto done;
        s += gap;
        t->share[s] = (uint16_t)share;
        sum += share;
    }
    if (sum != STATES || end - p < 5) goto done;
    uint32_t x[2] = {get_u16(p), get_u16(p + 2)};
    const int pad = p[4];
    p += 5;
    if (x[0] < STATES || x[0] >= 2 * STATES || x[1] < STATES || x[1] >= 2 * STATES || pad > 7 ||
        bft_num_get(&p, end, &stream) || (pad && !stream) || (size_t)(end - p) < stream || (size_t)(end - p) - stream != six) goto done;
    x[0] -= STATES; x[1] -= STATES;

    spread(t->share, t->slot);
    for (int s = 0; s < SYMBOLS; s++) t->next[s] = t->share[s];
    for (uint32_t u = 0; u < STATES; u++) {
        const uint32_t s = t->slot[u], v = t->next[s]++, nb = (uint32_t)(LOG - log2_of(v));
        t->step[u] = s | nb << 10 | ((v << nb) - STATES) << 14;
    }

    /* buf holds `have` bits not yet used, the next one lowest. What it holds above
     * them is of the bytes that follow, so that these can be put there again. */
    const uint8_t *const bits = p, *const bits_end = p + stream, *sp = bits_end;
    const uint32_t *const step = t->step;
    uint64_t buf = 0;
    int have = 0;
#define CAREFUL() do { while (have < 56 && p < bits_end) { buf |= (uint64_t)*p++ << have; have += 8; } } while (0)
#define STEP(e, which) do { e = step[x[which]]; const uint32_t nb = e >> 10 & 15; \
        x[which] = (e >> 14) + (uint32_t)(buf & ((1u << nb) - 1)); buf >>= nb; have -= (int)nb; } while (0)
#define WORD(e, q) (uint16_t)((e & 1023) << 5 | ((q) & 31) | ((q) & 32) << 10)
    CAREFUL();
    buf >>= pad; have -= pad;
    size_t i = 0;
    /* Four weights are 56 bits at most. Eight bytes are read wherever the stream
     * is: those past its end are the six bits, and never used as anything else
     * unless the input is damaged, which the checks below then find. */
    for (; i + 4 <= words && end - p >= 8; i += 4, sp += 3) {
        uint32_t e0, e1, e2, e3;
        buf |= get_u64(p) << have;
        p += (63 - have) >> 3;
        have |= 56;
        STEP(e0, 0); STEP(e1, 1); STEP(e2, 0); STEP(e3, 1);
        const uint32_t four = (uint32_t)(sp[0] | sp[1] << 8 | sp[2] << 16);
        put_u16(w + 2 * i, WORD(e0, four));
        put_u16(w + 2 * i + 2, WORD(e1, four >> 6));
        put_u16(w + 2 * i + 4, WORD(e2, four >> 12));
        put_u16(w + 2 * i + 6, WORD(e3, four >> 18));
    }
    uint32_t rest = 0;
    int left = 0;
    for (; i < words; i++) {
        uint32_t e;
        CAREFUL();
        STEP(e, i & 1);
        if (have < 0) goto done;
        for (; left < 6; left += 8) {
            if (sp == end) goto done;
            rest |= (uint32_t)*sp++ << left;
        }
        put_u16(w + 2 * i, WORD(e, rest));
        rest >>= 6; left -= 6;
    }
#undef CAREFUL
#undef STEP
#undef WORD
    /* every bit of the stream used and no more, every byte of the six bits, and
     * the coder back where the encoder began */
    rc = (int64_t)(p - bits) * 8 - have != (int64_t)stream * 8 || sp != end || x[0] || x[1] ? -1 : 0;
done:
    free(t);
    return rc;
}
