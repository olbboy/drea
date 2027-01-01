/* block_max.c — see block_max.h. */
#include "block_max.h"
#include "bytes.h"
#include "cm.h"
#include "codec_cm.h"
#include "codec_csv.h"
#include "codec_mp3.h"
#include "codec_pack.h"
#include "codec_ts.h"
#include "ts_table.h"
#include "codec_tsx.h"
#include "codec_vidx.h"
#include <stdlib.h>
#include <string.h>

/* On disk: never renumber. */
enum { M_RAW, M_TS, M_CM, M_TSX, M_VID, M_VIDX, M_MP3, M_PACK, M_CSV, M_TABLE,
       M_JOINED /* a column in a table, see ts_table.h */, M_PARTS, M_MIXED, M_BF16,
       M_BF16_ONE /* one table a block, only read */, M_BF16_FAST,
       M_DELTA /* needs another file, see codec_delta.h */ };

void bm_init(void) { cm_init(); mp3c_init(); bf16_init(); delta_init(); }

typedef struct { uint8_t *best, *spare; size_t len; } race_t;

static void offer(race_t *r, int method, size_t len) {
    if (len == 0 || len + 1 >= r->len) return;
    r->spare[0] = (uint8_t)method;
    uint8_t *t = r->best; r->best = r->spare; r->spare = t;
    r->len = len + 1;
}

/* One column of a table goes through here again, by itself: 0 columns. */
static size_t col_room(size_t n) { return bm_max_size(n * 8); }
static size_t col_encode(const double *s, size_t n, tsg_column_t *c, size_t len, uint8_t *out, size_t cap);
static int decode_turned(const uint8_t *in, size_t inlen, double *out, size_t n, tsj_from_t *from);
static void tell_bytes(void *arg, size_t done) { tsj_from_t *from = arg; from->tell(from, done / 8); }
static void tell_numbers(void *arg, size_t done) { tsj_from_t *from = arg; from->tell(from, done); }
static int col_decode(const uint8_t *in, size_t inlen, double *out, size_t n, tsj_from_t *from) {
    /* the slow ones, if someone may be waiting for them */
    if (DREA_BIG_ENDIAN && from && from->tell && inlen && in[0] == M_CM) return decode_turned(in + 1, inlen - 1, out, n, from);
    if (from && from->tell && inlen && in[0] == M_CM) return cmc_decode_told(in + 1, inlen - 1, (uint8_t *)out, n * 8, tell_bytes, from);
    if (from && from->tell && inlen && in[0] == M_TSX) return tsx_decode_told(in + 1, inlen - 1, out, n, tell_numbers, from);
    int rc = bm_decode(CODEC_TS, in, inlen, (uint8_t *)out, n * 8, NULL, 1);
    le_doubles(out, n);
    return rc;
}
/* One that is all there is. */
static size_t mix_encode(const double *s, size_t n, uint8_t *out, size_t cap) {
    tsg_column_t *c = tsg_take(s, n);
    size_t r = c ? tsg_write_mixed(c, NULL, out, cap) : 0;
    tsg_drop(c);
    return r;
}
static const tst_coder_t one_column = {col_room, col_encode, col_decode, M_TABLE, M_JOINED, M_PARTS, M_MIXED};

/* `num` is the same as `in`, for CODEC_TS: see bytes.h. */
static size_t encode(int codec, const uint8_t *in, const double *num, size_t n, const vid_geom_t *g,
                     vid_scratch_t *vs, int cols, uint8_t *out, size_t cap, int threads) {
    if (cap < n + 1) return 0;
    /* A codec's own fallback may need a few bytes more than the block. */
    size_t room = n + 64;
    uint8_t *a = malloc(room + 1), *b = malloc(room + 1);
    if (!a || !b) { free(a); free(b); return 0; }
    race_t r = {a, b, n + 1};
    int stored = 1;                           /* until something beats it */
#define TRY(method, call) do { size_t was = r.len; uint8_t *to = r.spare + 1; \
        offer(&r, method, (call)); if (r.len < was) stored = 0; } while (0)
    switch (codec) {
    case CODEC_TS:
        if (cols > 1) TRY(M_TABLE, tst_encode(&one_column, num, n / 8, cols, to, room, threads));
        if (cols > 1 && !stored) break;
        TRY(M_TS, ts_encode_f64(num, n / 8, to, room));
        TRY(M_TS, ts_encode_v1(num, n / 8, to, room));
        TRY(M_TSX, tsx_encode_f64(num, n / 8, to, room));
        if (cols) TRY(M_PARTS, tst_encode_parts(num, n / 8, NULL, to, room));
        if (cols) TRY(M_MIXED, mix_encode(num, n / 8, to, room));
        /* not decimal underneath: bytes with a period of eight, then */
        if (stored || r.best[0] != M_TSX) TRY(M_CM, cmc_encode(in, n, to, room));
        break;
    case CODEC_VID:
        TRY(M_VID, vid_encode(vs, in, n, g, to, room));
        TRY(M_VIDX, vidx_encode(in, n, g, to, room));
        break;
    case CODEC_MP3:
        TRY(M_MP3, mp3c_encode(in, n, to, room));
        if (stored) TRY(M_CM, cmc_encode(in, n, to, room));
        break;
    case CODEC_JPG: case CODEC_ZIP:
        TRY(M_PACK, pack_encode(in, n, to, room, 1));
        break;
    default:
        /* whatever lies around the finds goes through the same model */
        TRY(M_PACK, pack_encode(in, n, to, room, 0));
        if (stored) {
            int table = csv_probe(in, n);
            if (table) TRY(M_CSV, csv_encode(in, n, to, room));
            if (stored || table < 2) TRY(M_CM, cmc_encode(in, n, to, room));
        }
    }
#undef TRY
    if (stored) { out[0] = M_RAW; memcpy(out + 1, in, n); }
    else memcpy(out, r.best, r.len);
    free(a); free(b);
    return r.len;
}

/* n bytes from the file as doubles, or the other way round, in memory of its own. */
static void *turned(const void *p, size_t n) {
    void *t = malloc(n + 1);
    if (t) { memcpy(t, p, n); le_doubles(t, n / 8); }
    return t;
}
size_t bm_encode(int codec, const uint8_t *in, size_t n, const vid_geom_t *g,
                 vid_scratch_t *vs, int cols, uint8_t *out, size_t cap, int threads) {
    void *t = DREA_BIG_ENDIAN && codec == CODEC_TS ? turned(in, n) : NULL;
    if (DREA_BIG_ENDIAN && codec == CODEC_TS && !t) return 0;
    size_t r = encode(codec, in, t ? t : (const void *)in, n, g, vs, cols, out, cap, threads);
    free(t);
    return r;
}
/* How many of the n bytes at `in` come again: lie in a stretch of 16 bytes or more
 * that the block held before, an even number of bytes back. Weights that do are
 * noise to the two ways of coding weights, and no noise to the models for bytes.
 * A stretch is looked up where a sum of its first 16 bytes begins with four zero
 * bits, one place in 16, so that it is found again wherever it lies. BM_NO_MEMORY. */
#define BM_NO_MEMORY ((size_t)-1)
static size_t repeats(const uint8_t *in, size_t n) {
    enum { BITS = 16, STRETCH = 16 };
    uint32_t *seen = calloc((size_t)1 << BITS, sizeof *seen);      /* where a sum was seen last, + 1 */
    size_t found = 0;
    if (!seen) return BM_NO_MEMORY;
    for (size_t p = 0; p + STRETCH <= n; p += 2) {
        const uint64_t h = (get_u64(in + p) * 0x9E3779B97F4A7C15ull ^ get_u64(in + p + 8)) * 0xC2B2AE3D27D4EB4Full;
        if (h >> 60) continue;
        uint32_t *slot = &seen[h >> 44 & ((1u << BITS) - 1)];
        const size_t q = *slot;
        *slot = (uint32_t)p + 1;
        if (!q || memcmp(in + q - 1, in + p, STRETCH)) continue;
        size_t len = STRETCH;
        while (p + len < n && in[q - 1 + len] == in[p + len]) len++;
        found += len;
        p += (len & ~(size_t)1) - 2;
    }
    free(seen);
    return found;
}

size_t bm_encode_bf16(const bf16_map_t *m, uint64_t at, const uint8_t *in, size_t n,
                      uint8_t *out, size_t cap, int deep) {
    if (cap < n + 1) return 0;
    int method = M_BF16_FAST;
    size_t plain = 0;
    /* n - 1 at most, so that with its method it is less than the block stored */
    size_t r = n ? bf16_encode_fast(m, at, in, n, out + 1, n - 1) : 0;
    if (r == BF16_NO_MEMORY) return 0;
    if (n && (!r || deep)) {                       /* the model: where the table does not serve, or is larger */
        uint8_t *other = r ? malloc(n) : out + 1;
        const size_t s = other ? bf16_encode(m, at, in, n, other, n - 1, &plain) : BF16_NO_MEMORY;
        if (s != BF16_NO_MEMORY && s && (!r || s < r)) {
            if (r) memcpy(out + 1, other, s);
            r = s; method = M_BF16;
        }
        if (other != out + 1) free(other);
        if (s == BF16_NO_MEMORY) return 0;
    }
    /* The models for bytes take 80 times as long and lose to these two on weights
     * that were trained: only where a sixteenth of the block is something else,
     * or a quarter of it comes again. Measured on six models: no block has more
     * than a fifth that comes again; with a sixteenth for that as well, -x takes
     * 2.4 times as long and five times the memory, and is 0.035% smaller. */
    const size_t again = deep && plain <= n / 16 ? repeats(in, n) : 0;
    if (again == BM_NO_MEMORY) return 0;
    if (deep && (plain > n / 16 || again > n / 4)) {
        uint8_t *other = malloc(n + 1);
        const size_t o = other ? encode(CODEC_LZ, in, (const void *)in, n, NULL, NULL, 1, other, n + 1, 1) : 0;
        const int smaller = o < (r ? r : n) + 1;
        if (o && smaller) memcpy(out, other, o);
        free(other);
        if (!o || smaller) return o;               /* 0: memory ran out */
    }
    out[0] = (uint8_t)(r ? method : M_RAW);
    if (!r) memcpy(out + 1, in, n);
    return (r ? r : n) + 1;
}

size_t bm_encode_given(const delta_map_t *from, const delta_base_t *base, const bf16_map_t *m, uint64_t at,
                       const uint8_t *in, size_t n, uint8_t *out, size_t cap, int deep) {
    if (cap < n + 1) return 0;
    const size_t r = n ? delta_encode(from, base, at, in, n, out + 1, n - 1, deep) : 0;
    if (r == DELTA_FAILED) return 0;
    if (!r) return bm_encode_bf16(m, at, in, n, out, cap, deep);
    out[0] = M_DELTA;
    /* Always both: weights of few values are less on their own, whatever the base. */
    uint8_t *other = malloc(n + 1);
    const size_t s = other ? bm_encode_bf16(m, at, in, n, other, n + 1, deep) : 0;
    if (s && s < r + 1) memcpy(out, other, s);
    free(other);
    return !s ? 0 : s < r + 1 ? s : r + 1;
}
int bm_needs_base(const uint8_t *in, size_t inlen) { return inlen && in[0] == M_DELTA; }

static size_t col_encode(const double *s, size_t n, tsg_column_t *c, size_t len, uint8_t *out, size_t cap) {
    (void)c; (void)len;
    void *t = DREA_BIG_ENDIAN ? turned(s, n * 8) : NULL;
    if (DREA_BIG_ENDIAN && !t) return 0;
    size_t r = encode(CODEC_TS, t ? t : (const void *)s, s, n * 8, NULL, NULL, 0, out, cap, 1);
    free(t);
    return r;
}

/* The numbers so far, for a model that goes on looking at the bytes. */
typedef struct { const uint8_t *bytes; double *out; size_t done; tsj_from_t *from; } turn_t;
static void tell_turned(void *arg, size_t done) {
    turn_t *t = arg;
    memcpy(t->out + t->done, t->bytes + t->done * 8, (done / 8 - t->done) * 8);
    le_doubles(t->out + t->done, done / 8 - t->done);
    t->done = done / 8;
    t->from->tell(t->from, t->done);
}
static int decode_turned(const uint8_t *in, size_t inlen, double *out, size_t n, tsj_from_t *from) {
    uint8_t *b = malloc(n * 8 + 1);
    turn_t t = {b, out, 0, from};
    int rc = b ? cmc_decode_told(in, inlen, b, n * 8, tell_turned, &t) : -1;
    if (!rc) tell_turned(&t, n * 8);
    free(b);
    return rc;
}

static int decode_numbers(int method, const uint8_t *in, size_t inlen, double *out, size_t n, int threads) {
    switch (method) {
    case M_TS:    return ts_decode_f64(in, inlen, out, n);
    case M_TABLE: return tst_decode(&one_column, in, inlen, out, n, threads);
    case M_PARTS: return tst_decode_parts(in, inlen, out, n, NULL);
    case M_MIXED: return tsg_decode_mixed(in, inlen, out, n, NULL);
    case M_TSX:   return tsx_decode_f64(in, inlen, out, n);
    }
    return -1;
}
int bm_block_cols(const uint8_t *in, size_t inlen) {
    return inlen && in[0] == M_TABLE ? tst_width(in + 1, inlen - 1) : 0;
}

int bm_decode(int codec, const uint8_t *in, size_t inlen, uint8_t *out, size_t n,
              const vid_geom_t *g, int threads) {
    if (inlen < 1) return n == 0 ? 0 : -1;
    int method = in[0];
    in++; inlen--;
    if (codec == CODEC_TS && n % 8) return -1;
    if (codec == CODEC_TS && method != M_RAW && method != M_CM && method != M_PACK && method != M_CSV) {
        int rc = decode_numbers(method, in, inlen, (double *)(void *)out, n / 8, threads);
        le_doubles(out, n / 8);
        return rc;
    }
    switch (method) {
    case M_RAW:
        if (inlen != n) return -1;
        memcpy(out, in, n);
        return 0;
    case M_CM:   return cmc_decode(in, inlen, out, n);
    case M_PACK: return pack_decode(in, inlen, out, n);
    case M_CSV:  return csv_decode(in, inlen, out, n);
    case M_VID:  return codec == CODEC_VID ? vid_decode(in, inlen, out, n, g) : -1;
    case M_VIDX: return codec == CODEC_VID ? vidx_decode(in, inlen, out, n, g) : -1;
    case M_MP3:  return codec == CODEC_MP3 ? mp3c_decode(in, inlen, out, n) : -1;
    case M_BF16: return bf16_decode(in, inlen, out, n);
    case M_BF16_ONE:  return bf16_decode_one(in, inlen, out, n);
    case M_BF16_FAST: return bf16_decode_fast(in, inlen, out, n);
    }
    return -1;
}

int bm_decode_given(const delta_base_t *base, const uint8_t *in, size_t inlen, uint8_t *out, size_t n) {
    return bm_needs_base(in, inlen) ? delta_decode(in + 1, inlen - 1, base, out, n)
                                    : bm_decode(CODEC_LZ, in, inlen, out, n, NULL, 1);
}
