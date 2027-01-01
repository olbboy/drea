/* codec_delta.c — see codec_delta.h.
 *
 * A block, after its method byte (numbers are 7 bits a byte, the low ones first):
 *   runs, then for each: length * 2 + kind; kind 0 is so many plain bytes, kind 1
 *     so many weights, followed by eight bytes: where in the base those begin that
 *     they came from
 *   the CRC-32 of these stretches of the base, one after the other: four bytes
 *   bytes * 2 + how, then the plain bytes of all runs in so many: as they are, or
 *     with how = 1 as codec_lz.h writes them
 *   for each of the tables: how many symbols it lists, then for each of these, from
 *     0 on, how many of its 2048 parts are its own; a table that is not used
 *     lists none
 *   the bytes that the low bits take, and these bits, from the low end of each byte
 *   the four states the encoder ended in, four bytes each; the number of words in
 *     the stream; the stream, in words of two bytes
 *
 * Weights are numbered in the order of what they stand for: 0 and up by magnitude,
 * and -1 and down likewise for those with a sign. That is one to one, whatever the
 * bits, zeros and what is no number included. What is coded is the number of the
 * weight less that of its base, turned round if the base has a sign, so that up is
 * away from zero; and folded: 0, -1, 1, -2, 2 become 0, 1, 2, 3, 4. Up to 15 that
 * is the symbol. Beyond, the symbol says where the highest bit is and what the two
 * below it are, and the bits below these are copied.
 *
 * The magnitude of the base chooses the table, in quarters of an exponent. The
 * coder is rANS: a state of 32 bits, from which the low 11 tell the symbol, and
 * which takes a word from the stream when it falls below 1 << 16. Four of them by
 * turns, so that the processor can work on several at once. */
#include "codec_delta.h"
#include "bf16_table.h"
#include "bytes.h"
#include "codec_lz.h"
#include "crc32.h"
#include <stdlib.h>
#include <string.h>

/* Part of the format, all but MIN_WORDS. */
enum { LOG = 11, PARTS = 1 << LOG,
       TABLES = 128, NEAREST = 400,       /* what the first table is for: below 2^-26 or so */
       PLAIN = 16, SYMBOLS = PLAIN + 13 * 4,
       STATES = 4,
       MIN_WORDS = 16 };                  /* fewer weights are not worth a run */
#define LOWEST (1u << 16)                 /* a state is never less */

#define num_put bft_num_put
#define num_get bft_num_get

void delta_init(void) { drea_crc32_init_table(); }

/* ---------------- one weight ---------------- */

static inline uint32_t table_of(uint32_t base) {
    const int t = (int)((base & 32767) >> 5) - NEAREST;
    return (uint32_t)(t < 0 ? 0 : t > TABLES - 1 ? TABLES - 1 : t);
}
static inline int32_t number_of(uint32_t w) {
    const int32_t m = (int32_t)(w & 32767);
    return w >> 15 ? -1 - m : m;
}
static inline uint32_t moved(uint32_t base, uint32_t w) {
    int32_t d = number_of(w) - number_of(base);
    if (base >> 15) d = -d;
    return d < 0 ? (uint32_t)-d * 2 - 1 : (uint32_t)d * 2;
}
/* `by` is below 1 << 17. What no encoder writes gives some weight or other. */
static inline uint16_t move(uint32_t base, uint32_t by) {
    int32_t d = by & 1 ? -(int32_t)((by + 1) / 2) : (int32_t)(by / 2);
    if (base >> 15) d = -d;
    const int32_t to = number_of(base) + d;
    return (uint16_t)(to < 0 ? 32768u | (uint32_t)(-1 - to) : (uint32_t)to);
}
/* The symbol of a distance, and how many bits below it are copied. */
static inline uint32_t symbol_of(uint32_t by, int *low) {
    if (by < PLAIN) { *low = 0; return by; }
    const int top = 31 - __builtin_clz(by);
    *low = top - 2;
    return (uint32_t)(PLAIN + (top - 4) * 4) + (by >> *low & 3);
}

/* ---------------- which came from which ---------------- */

static int by_key(const void *a, const void *b) {
    const bf16_tensor_t *x = a, *y = b;
    return x->key != y->key ? (x->key < y->key ? -1 : 1) : x->at != y->at ? (x->at < y->at ? -1 : 1) : 0;
}

int delta_map_make(const bf16_map_t *file, const bf16_map_t *base, delta_map_t *m) {
    m->n = 0;
    m->s = malloc((file->n + 1) * sizeof *m->s);
    bf16_tensor_t *t = malloc((base->n + 1) * sizeof *t);
    if (!m->s || !t) { free(t); delta_map_free(m); return -1; }
    if (base->n) { memcpy(t, base->t, base->n * sizeof *t); qsort(t, base->n, sizeof *t, by_key); }
    for (size_t i = 0; i < file->n; i++) {
        const bf16_tensor_t *x = &file->t[i];
        size_t lo = 0, hi = base->n;
        while (lo < hi) {
            const size_t mid = lo + (hi - lo) / 2;
            if (t[mid].key < x->key) lo = mid + 1; else hi = mid;
        }
        if (lo == base->n || t[lo].key != x->key) continue;
        const uint64_t has = t[lo].end - t[lo].at, len = x->end - x->at;
        m->s[m->n++] = (delta_span_t){x->at, x->at + (has < len ? has : len), t[lo].at};
    }
    free(t);
    return 0;
}

void delta_map_free(delta_map_t *m) {
    free(m->s);
    m->s = NULL; m->n = 0;
}

/* ---------------- a block, out of the map ---------------- */

typedef struct { size_t at, len; uint64_t base; int weights; } run_t;

/* What bytes at..at+n of the file are, to r, which has room for two runs a span and
 * one more; how many. */
static size_t runs_of(const delta_map_t *m, size_t first, uint64_t at, size_t n, run_t *r) {
    size_t k = 0, done = 0;
    for (size_t i = first; i < m->n && m->s[i].at < at + n; i++) {
        const delta_span_t *s = &m->s[i];
        uint64_t a = s->at > at ? s->at : at, b = s->end < at + n ? s->end : at + n;
        a += (a - s->at) & 1;                      /* a block may begin or end inside a weight */
        b -= (b - s->at) & 1;
        if (b < a + 2 * MIN_WORDS) continue;
        const size_t from = (size_t)(a - at), len = (size_t)(b - a);
        if (from > done) r[k++] = (run_t){done, from - done, 0, 0};
        r[k++] = (run_t){from, len, s->base + (a - s->at), 1};
        done = from + len;
    }
    if (n > done) r[k++] = (run_t){done, n - done, 0, 0};
    return k;
}

/* What the weights of a block came from, one run after the other. */
static int base_get(const delta_base_t *base, const run_t *r, uint8_t *to) {
    return r->base > base->size || r->len > base->size - r->base ? -1 : base->read(base->from, r->base, to, r->len);
}

/* ---------------- there ---------------- */

typedef struct { uint32_t count[SYMBOLS]; uint16_t part[SYMBOLS], first[SYMBOLS]; } table_t;

/* The parts of each symbol, in proportion to its count and one at least. What
 * rounding leaves over goes to the one with the most, which also gives back what it
 * takes too much. */
static void share_out(table_t *t) {
    uint64_t n = 0;
    uint32_t sum = 0;
    int most = 0;
    for (int s = 0; s < SYMBOLS; s++) n += t->count[s];
    if (!n) return;
    for (int s = 0; s < SYMBOLS; s++) {
        if (!t->count[s]) continue;
        const uint64_t x = ((uint64_t)t->count[s] * PARTS + n / 2) / n;
        t->part[s] = (uint16_t)(x ? x : 1);
        sum += t->part[s];
        if (t->part[s] > t->part[most]) most = s;
    }
    if (sum < PARTS) t->part[most] = (uint16_t)(t->part[most] + PARTS - sum);
    for (; sum > PARTS; sum--) {
        for (int s = 0; s < SYMBOLS; s++)
            if (t->part[s] > t->part[most]) most = s;
        t->part[most]--;
    }
    for (int s = 0, at = 0; s < SYMBOLS; at += t->part[s++]) t->first[s] = (uint16_t)at;
}

/* `words` weights at w, and at b those they came from. Bytes written, 0 if they do
 * not fit in cap, or DELTA_FAILED. */
static size_t weights_put(const uint8_t *w, const uint8_t *b, size_t words, uint8_t *out, size_t cap) {
    table_t *t = calloc(TABLES, sizeof *t);
    size_t pos = 0, r = 0;
    uint64_t bits = 0;
    if (!t) return DELTA_FAILED;
    for (size_t i = 0; i < words; i++) {
        const uint32_t base = get_u16(b + 2 * i);
        int low;
        t[table_of(base)].count[symbol_of(moved(base, get_u16(w + 2 * i)), &low)]++;
        bits += (uint32_t)low;
    }
    const size_t lows = (size_t)((bits + 7) / 8);
    for (int k = 0; k < TABLES; k++) {
        int list = SYMBOLS;
        share_out(&t[k]);
        while (list && !t[k].part[list - 1]) list--;
        if (cap - pos < 1 + 2 * (size_t)list) goto done;
        out[pos++] = (uint8_t)list;
        for (int s = 0; s < list; s++) pos += num_put(out + pos, t[k].part[s]);
    }
    if (cap - pos < 10 + 4 * STATES || cap - pos - 10 - 4 * STATES < lows) goto done;     /* a number is 5 bytes at most */
    pos += num_put(out + pos, (uint32_t)lows);
    uint8_t *const low_end = out + pos + lows, *p = out + pos;

    /* The stream is written from the end of out towards the start, as the decoder
     * goes forwards, and moved down afterwards. The low bits go the other way. */
    uint64_t acc = 0;
    int have = 0;
    for (size_t i = 0; i < words; i++) {
        const uint32_t by = moved(get_u16(b + 2 * i), get_u16(w + 2 * i));
        int low;
        symbol_of(by, &low);
        acc |= (uint64_t)(by & ((1u << low) - 1)) << have;
        for (have += low; have >= 8; have -= 8, acc >>= 8) *p++ = (uint8_t)acc;
    }
    if (have) *p = (uint8_t)acc;
    uint8_t *const floor = low_end + 4 * STATES + 5, *const end = out + cap;
    uint32_t x[STATES] = {LOWEST, LOWEST, LOWEST, LOWEST};
    p = end;
    for (size_t i = words; i-- > 0;) {
        const uint32_t base = get_u16(b + 2 * i);
        const table_t *const by = &t[table_of(base)];
        int low;
        const uint32_t s = symbol_of(moved(base, get_u16(w + 2 * i)), &low), part = by->part[s];
        uint32_t v = x[i % STATES];
        if (v >= (uint64_t)part << (32 - LOG)) {
            if (p - floor < 2) goto done;
            p -= 2; put_u16(p, (uint16_t)v);
            v >>= 16;
        }
        x[i % STATES] = (v / part << LOG) + v % part + by->first[s];
    }
    const size_t stream = (size_t)(end - p);
    pos += lows;
    for (int k = 0; k < STATES; k++, pos += 4) put_u32(out + pos, x[k]);
    pos += num_put(out + pos, (uint32_t)(stream / 2));
    memmove(out + pos, p, stream);
    r = pos + stream;
done:
    free(t);
    return r;
}

size_t delta_encode(const delta_map_t *m, const delta_base_t *base, uint64_t at,
                    const uint8_t *in, size_t n, uint8_t *out, size_t cap, int deep) {
    size_t first = 0, hi = m->n, some = 0;
    if (!n || n > UINT32_MAX / 2) return 0;
    while (first < hi) {                           /* the first span that ends after `at` */
        const size_t mid = first + (hi - first) / 2;
        if (m->s[mid].end > at) hi = mid; else first = mid + 1;
    }
    while (first + some < m->n && m->s[first + some].at < at + n) some++;
    if (!some) return 0;
    run_t *r = malloc((2 * some + 1) * sizeof *r);
    uint8_t *b = malloc(n), *w = malloc(n);
    size_t pos = 0, res = DELTA_FAILED, weights = 0, plain = 0;
    if (!r || !b || !w) goto done;
    const size_t runs = runs_of(m, first, at, n, r);
    for (size_t i = 0; i < runs; i++) plain += r[i].weights ? 0 : r[i].len;
    if (plain == n || (!deep && plain > n / 4)) { res = 0; goto done; }
    plain = 0;
    for (size_t i = 0; i < runs; i++) {            /* the weights to the start of w, what is plain behind them */
        if (!r[i].weights) continue;
        if (base_get(base, &r[i], b + weights)) goto done;
        memcpy(w + weights, in + r[i].at, r[i].len);
        weights += r[i].len;
    }
    res = 0;
    if (cap < 9 || (cap - 9) / 13 < runs) goto done;
    for (size_t i = 0; i < runs; i++)
        if (!r[i].weights) { memcpy(w + weights + plain, in + r[i].at, r[i].len); plain += r[i].len; }
    pos = num_put(out, (uint32_t)runs);
    for (size_t i = 0; i < runs; i++) {
        pos += num_put(out + pos, (uint32_t)(r[i].len * 2 + (size_t)r[i].weights));
        if (r[i].weights) { put_u64(out + pos, r[i].base); pos += 8; }
    }
    put_u32(out + pos, drea_crc32(0, b, weights)); pos += 4;
    size_t took = bf16_plain_put(w + weights, plain, out + pos, cap - pos);
    if (!took || took == BF16_NO_MEMORY) { res = took ? DELTA_FAILED : 0; goto done; }
    pos += took;
    took = weights_put(w, b, weights / 2, out + pos, cap - pos);
    res = took && took != DELTA_FAILED ? pos + took : took;
done:
    free(r); free(b); free(w);
    return res;
}

/* ---------------- and back ---------------- */

/* One table at *p, to part[PARTS]: symbol, its parts less one << 8, how far into
 * them this one is << 20. 0, or -1 if it is no table. */
static int table_get(const uint8_t **p, const uint8_t *end, uint32_t *part) {
    uint32_t sum = 0;
    if (*p >= end) return -1;
    const uint32_t list = *(*p)++;
    if (list > SYMBOLS) return -1;
    if (!list) { memset(part, 0, PARTS * sizeof *part); return 0; }   /* no weight may go by it */
    for (uint32_t s = 0; s < list; s++) {
        uint32_t own;
        if (num_get(p, end, &own) || own > PARTS - sum) return -1;
        for (uint32_t k = 0; k < own; k++) part[sum + k] = s | (own - 1) << 8 | k << 20;
        sum += own;
    }
    return sum == PARTS ? 0 : -1;
}

/* `words` weights to w from all of p..end, given at b those they came from. */
static int weights_get(const uint8_t *p, const uint8_t *end, const uint8_t *b, uint8_t *w, size_t words) {
    uint32_t *const part = malloc((size_t)TABLES * PARTS * sizeof *part);
    uint32_t lows, left, x[STATES];
    int rc = -1;
    if (!part) return -1;
    for (int k = 0; k < TABLES; k++)
        if (table_get(&p, end, part + (size_t)k * PARTS)) goto done;
    if (num_get(&p, end, &lows) || (size_t)(end - p) < lows || (size_t)(end - p) - lows < 4 * STATES) goto done;
    const uint8_t *const low = p;
    const uint64_t bits = (uint64_t)lows * 8;
    uint64_t at = 0;
    p += lows;
    for (int k = 0; k < STATES; k++, p += 4) x[k] = get_u32(p);
    if (num_get(&p, end, &left) || (size_t)(end - p) % 2 || (size_t)(end - p) / 2 != left) goto done;
    for (size_t i = 0; i < words; i++) {
        const uint32_t base = get_u16(b + 2 * i), v = x[i % STATES];
        const uint32_t e = part[(size_t)table_of(base) * PARTS + (v & (PARTS - 1))];
        uint32_t next = ((e >> 8 & 4095) + 1) * (v >> LOG) + (e >> 20), by = e & 255;
        if (next < LOWEST) {
            if (p == end) goto done;
            next = next << 16 | get_u16(p); p += 2;
        }
        x[i % STATES] = next;
        if (by >= PLAIN) {
            const uint32_t n = (by - PLAIN) / 4 + 2;
            if (bits - at < n) goto done;
            /* 14 bits and 7 at most, and the states follow what is read here */
            by = (4 | (by & 3)) << n | (get_u32(low + (at >> 3)) >> (at & 7) & ((1u << n) - 1));
            at += n;
        }
        put_u16(w + 2 * i, move(base, by));
    }
    /* all of it used, and the coder back where the encoder began */
    rc = p == end && bits - at < 8 && x[0] == LOWEST && x[1] == LOWEST && x[2] == LOWEST && x[3] == LOWEST ? 0 : -1;
done:
    free(part);
    return rc;
}

/* One run at *p. 0, or -1 if it is not one that fits in `left` bytes. */
static int run_get(const uint8_t **p, const uint8_t *end, size_t left, run_t *r) {
    uint32_t v;
    if (num_get(p, end, &v) || v < 2) return -1;
    *r = (run_t){0, v & 1 ? (size_t)(v / 2) : v / 2, 0, (int)(v & 1)};
    if (r->len > left || (r->weights && (r->len % 2 || end - *p < 8))) return -1;
    if (r->weights) { r->base = get_u64(*p); *p += 8; }
    return 0;
}

int delta_decode(const uint8_t *in, size_t inlen, const delta_base_t *base, uint8_t *out, size_t n) {
    const uint8_t *p = in, *const end = in + inlen, *runs;
    uint32_t count, how;
    size_t total = 0, weights = 0;
    run_t r;
    if (num_get(&p, end, &count) || !count || count > n) return -1;
    runs = p;
    for (uint32_t i = 0; i < count; i++) {         /* all of it, before anything is read, written or asked for */
        if (run_get(&p, end, n - total, &r) ||
            (r.weights && (r.base > base->size || r.len > base->size - r.base))) return -1;
        total += r.len;
        weights += r.weights ? r.len : 0;
    }
    if (total != n || !weights || end - p < 4) return -1;
    const uint32_t crc = get_u32(p);
    p += 4;
    if (num_get(&p, end, &how)) return -1;
    const size_t plain = n - weights, packed = how / 2;
    if ((how & 1 ? !packed || packed >= plain : packed != plain) || (size_t)(end - p) < packed) return -1;
    const uint8_t *from = p, *q = runs;
    uint8_t *held = NULL, *w = out + plain, *b = malloc(weights);
    int rc = -1;
    if (!b) return -1;
    if (how & 1) {
        from = held = malloc(plain);
        if (!held || lz_decode(p, packed, held, plain)) goto done;
    }
    p += packed;
    for (size_t i = 0, at = 0; i < count; i++) {
        run_get(&q, end, n, &r);
        if (!r.weights) continue;
        if (base_get(base, &r, b + at)) { rc = DELTA_UNREAD; goto done; }
        at += r.len;
    }
    if (drea_crc32(0, b, weights) != crc) { rc = DELTA_OTHER; goto done; }
    /* The weights go to the end of the block, and from there each run to its place,
     * as in codec_bf16.c. */
    if (weights_get(p, end, b, w, weights / 2)) goto done;
    for (uint32_t i = 0; i < count; i++) {
        run_get(&runs, end, n, &r);
        if (r.weights) { memmove(out, w, r.len); w += r.len; }
        else { memcpy(out, from, r.len); from += r.len; }
        out += r.len;
    }
    rc = 0;
done:
    free(held); free(b);
    return rc;
}
