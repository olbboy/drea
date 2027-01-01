/* codec_icc.c — see codec_icc.h.
 *
 * A number of a grid is foretold from those next to it that are known already:
 * one step back along every set of dimensions, two steps back along each, the
 * numbers before it at the same point, and the table of the same shape that came
 * last, for profiles hold three that differ little. How much each of them counts
 * is fitted by least squares as the table goes by, once over a long stretch and
 * once over a short one. What is left is coded by cm_num.h. */
#include "codec_icc.h"
#define NUM_MAXC 16
#include "cm_num.h"
#include "cm_ols.h"

#define KEEP    32             /* tables that are remembered */
#define OUTS    4              /* numbers at a point of a grid, at most */
#define CURVES  16
#define NC      16             /* contexts */
#define WARM    20             /* points before the fit is trusted */
#define LEAST   32             /* fewer numbers are not worth the trouble */
#define MOST    ((size_t)8 << 20)            /* more are not to be had from one table, whatever it says */

struct iccc {
    cm_num_t *num;
    cm_ols_t  fit[2][OUTS];
    cm_slot_t same[KEEP];      /* whether a table is the one this many before it, of its shape */
    struct { icc_table_t t; uint8_t *p; int32_t *v; } kept[KEEP];
    uint32_t  count;
};

static uint32_t be(const uint8_t *p, int n) { uint32_t v = 0; while (n--) v = v << 8 | *p++; return v; }

size_t icc_count(const icc_table_t *t, size_t n) {
    if (t->wide < 1 || t->wide > 2 || t->side < 2 || t->side > 65535 || !t->outs) return 0;
    if (t->dims == 1 ? t->outs > CURVES : (t->dims != 3 && t->dims != 4) || t->outs > OUTS) return 0;
    size_t c = t->outs;
    for (uint32_t d = 0; d < t->dims; d++) { if (t->side > n / c) return 0; c *= t->side; }
    return c >= LEAST && c <= MOST && c <= n / t->wide ? c : 0;
}

int icc_tables(const uint8_t *p, size_t n, icc_table_t out[ICC_TABLES]) {
    if (n < 144 || memcmp(p + 36, "acsp", 4)) return 0;
    const size_t size = be(p, 4), tags = be(p + 128, 4);
    if (size < n) n = size;
    int count = 0;
    for (size_t i = 0; i < tags && i < 256 && 144 + 12 * i <= n; i++) {
        const uint8_t *tag = p + 132 + 12 * i;
        const size_t from = be(tag + 4, 4), room = from < n ? n - from : 0;
        const uint8_t *q = p + from;
        icc_table_t t[3];
        int k = 0;
        if (room > 12 && !memcmp(q, "curv", 4)) t[k++] = (icc_table_t){from + 12, 2, 1, be(q + 8, 4), 1};
        else if (room > 52 && !memcmp(q, "mft", 3) && (q[3] == '1' || q[3] == '2')) {
            const uint32_t w = q[3] - '0', in = q[8], outs = q[9];
            t[0] = (icc_table_t){from + (w == 1 ? 48 : 52), w, 1, w == 1 ? 256 : be(q + 48, 2), in};
            t[1] = (icc_table_t){0, w, in, q[10], outs};
            t[2] = (icc_table_t){0, w, 1, w == 1 ? 256 : be(q + 50, 2), outs};
            const size_t grid = in > 2 ? icc_count(&t[1], room) : 0;
            if (!grid) continue;
            t[1].at = t[0].at + (size_t)in * t[0].side * w;
            t[2].at = t[1].at + grid * w;
            k = 3;
        }
        for (int j = 0; j < k && count < ICC_TABLES; j++) {
            const size_t c = t[j].at < n ? icc_count(&t[j], n - t[j].at) : 0;
            if (!c) continue;
            int to = count;
            while (to && out[to - 1].at > t[j].at) to--;
            /* tags may share their data, and damaged ones may do so in part */
            if (to && out[to - 1].at + icc_count(&out[to - 1], n) * out[to - 1].wide > t[j].at) continue;
            if (to < count && t[j].at + c * t[j].wide > out[to].at) continue;
            memmove(out + to + 1, out + to, (size_t)(count - to) * sizeof *out);
            out[to] = t[j];
            count++;
        }
    }
    return count;
}

iccc_t *iccc_new(void) {
    iccc_t *m = calloc(1, sizeof *m);
    if (m && !(m->num = cm_num_new(NC, 16))) { free(m); m = NULL; }
    if (m) cm_slots_init(m->same, KEEP);
    return m;
}

void iccc_free(iccc_t *m) {
    if (!m) return;
    for (int i = 0; i < KEEP; i++) { free(m->kept[i].p); free(m->kept[i].v); }
    cm_num_free(m->num);
    free(m);
}

CM_INLINE int32_t size_of(int32_t v) { return v < 0 ? -v : v; }
CM_INLINE uint32_t two(int64_t a, int64_t b) { return cm_hash((uint32_t)a, (uint32_t)b); }

/* The number is the guess and what was `off`. A damaged archive may say anything
 * there; then the rest of the table is not worth reading. */
CM_INLINE int put_right(cm_ac_t *ac, int32_t *v, int32_t guess, int64_t off, int most) {
    if (off < -(int64_t)guess || off > (int64_t)most - guess) ac->overflow = 1;
    if (ac->overflow) return 0;
    *v = guess + (int32_t)off;
    return 1;
}

/* A curve goes on as it went: the last step once more, and what that got wrong before. */
static void code_curves(cm_num_t *m, const icc_table_t *t, size_t n, int32_t *v, const int32_t *old) {
    const int most = t->wide == 2 ? 65535 : 255;
    for (size_t i = 0; i < n; i++) {
        const size_t x = i % t->side;
        int32_t w[5];
        w[0] = 0;
        for (size_t k = 1; k < 5; k++) w[k] = x >= k ? v[i - k] : w[k - 1];
        const int32_t guess = x > 1 ? 2 * w[1] - w[2] : w[1];
        const int32_t bend = w[1] - 2 * w[2] + w[3], before = w[2] - 2 * w[3] + w[4];
        const int32_t other = i >= t->side ? v[i - t->side] - guess : old ? old[i] - guess : 0;
        const int same = i >= t->side && x && v[i - 1] == v[i - 1 - t->side];
        uint32_t c[NC] = {
            1, two(bend, 1), two(bend, bend - before), two(bend, before), two(other, same), two(other, bend), (uint32_t)(x < 40 ? x : 40),
            two(w[1] - w[2], 7), two(num_qsgn(bend), num_qsgn(bend - before)), two(guess & 255, t->wide), two((int)(x & 7), bend),
            two((int)(x & 3), bend) + 1, two(other, bend - before) + 3, (uint32_t)same, two(guess, 2), two(before, 5),
        };
        for (int k = 0; k < NC; k++) c[k] = cm_hash(c[k], 0x777u + (uint32_t)k);
        const int sel[NUM_SETS] = {same, num_qsgn(bend) & 255, (int)(x < 60 ? x : 60), num_qsgn(bend - before) & 255};
        if (!put_right(&m->ac, &v[i], guess, cm_num_code(m, NC, c, sel, (int64_t)v[i] - guess, 250), most)) return;
    }
}

/* The numbers that one of a grid is foretold from, a constant taken off all of them. */
typedef struct {
    int32_t x[OLS_MAX], base;
    int     n;
    int32_t W, N, NW, U;       /* one step back along the last dimension, the one before it, both; the third */
} near_t;

typedef struct {
    size_t  step[4];           /* along each dimension, the last one first */
    int     dims, outs, shift;
    uint32_t side;
} grid_t;

/* `v` and `old` are at the number itself, `ix` says where that is, `wrong` what was
 * got wrong so far. A neighbour that is not there gives way to one that is. */
CM_INLINE void look_around(near_t *a, const grid_t *g, const int32_t *v, const int32_t *old, const int32_t *wrong, const uint32_t *ix, int c) {
    const int all = 1 << g->dims, up = g->shift;
    int32_t corner[16];
    size_t nearest = 0;
    for (int d = 0; d < g->dims && !nearest; d++) if (ix[d]) nearest = g->step[d];
    const int32_t lone = (nearest ? v[-(ptrdiff_t)nearest] : old ? *old : c ? v[-1] : 0) * (1 << up);
    a->n = 0;
    for (int s = 1; s < all; s++) {
        size_t back = 0;
        for (int d = 0; d < g->dims; d++) if (s >> d & 1 && ix[d]) back += g->step[d];
        corner[s] = back ? v[-(ptrdiff_t)back] * (1 << up) : lone;
        if (s < 15) a->x[a->n++] = corner[s];
    }
    a->W = corner[1]; a->N = corner[2]; a->NW = corner[3]; a->U = corner[4];
    for (int d = 0; d < g->dims; d++)
        a->x[a->n++] = ix[d] ? v[-(ptrdiff_t)(g->step[d] * (ix[d] > 1 ? 2 : 1))] * (1 << up) : a->W;
    /* one back along a dimension and one on along a later one */
    static const uint8_t pair[3][2] = {{1, 0}, {2, 0}, {2, 1}};
    for (int k = 0; k < 3; k++) {
        const int d = pair[k][0], e = pair[k][1];
        a->x[a->n++] = ix[d] && ix[e] + 1 < g->side ? v[-(ptrdiff_t)(g->step[d] - g->step[e])] * (1 << up) : corner[1 << d];
    }
    a->base = (a->W + a->N + a->U) / 3;
    for (int k = 0; k < a->n; k++) a->x[k] -= a->base;
    for (int k = 1; k < g->outs && k <= 3; k++) a->x[a->n++] = c >= k ? wrong[-k] : 0;
    if (old && g->dims == 3)
        for (int k = 0; k < 3; k++) a->x[a->n++] = old[-(ptrdiff_t)(k && ix[k - 1] ? g->step[k - 1] : 0)] * (1 << up) - a->base;
}

static void code_grid(iccc_t *m, const icc_table_t *t, size_t n, int32_t *v, const int32_t *old, int32_t *wrong) {
    grid_t g = {{t->outs}, (int)t->dims, (int)t->outs, t->wide == 2 ? 0 : 4, t->side};
    for (int d = 1; d < g.dims; d++) g.step[d] = g.step[d - 1] * t->side;
    const int most = t->wide == 2 ? 65535 : 255, up = g.shift, outs = g.outs;
    const int64_t top = (int64_t)most << (up + 4);
    uint32_t ix[4] = {0}, tick = 0;
    memset(m->fit, 0, sizeof m->fit);
    for (size_t i = 0; i < n; i++) {
        const int c = (int)(i % t->outs);
        cm_ols_t *slow = &m->fit[0][c], *fast = &m->fit[1][c];
        near_t a;
        look_around(&a, &g, v + i, old ? old + i : NULL, wrong + i, ix, c);
        slow->n = fast->n = a.n;
        /* the guesses are in sixteenths of what the fit works with */
        const int32_t slope = a.W + a.N - a.NW;
        int64_t guess = (int64_t)slope * 16, quick = guess;
        if (tick > WARM) {
            quick = cm_ols_predict(fast, a.x) + (int64_t)a.base * 16;
            guess = (3 * (cm_ols_predict(slow, a.x) + (int64_t)a.base * 16) + quick) / 4;
        }
        if (guess < 0) guess = 0;
        if (guess > top) guess = top;
        const int32_t whole = (int32_t)((guess + (8 << up)) >> (4 + up)), part = (int32_t)(guess >> (2 + up) & 3);

        const int32_t e1 = ix[0] ? wrong[i - g.step[0]] : 0, e2 = ix[1] ? wrong[i - g.step[1]] : 0, e3 = ix[2] ? wrong[i - g.step[2]] : 0;
        const int32_t p1 = c ? wrong[i - 1] : 0, p2 = c > 1 ? wrong[i - 2] : 0;
        const int rough = num_qmag((uint64_t)size_of(e1) + (uint64_t)size_of(e2) + (uint64_t)size_of(e3));
        const int here = num_qmag(2 * (uint64_t)size_of(p1) + (uint64_t)size_of(p2));
        const int edge = whole < 2 ? whole : most - whole < 2 ? 3 + most - whole : 5;
        const int flat = (a.W == a.N) + 2 * (a.W == a.NW) + 4 * (a.U == a.W);
        const int by_slope = num_qsgn((slope >> up) - whole), by_old = num_qsgn(old ? old[i] - whole : 0), q1 = num_qsgn(p1 >> up);
        const int apart = num_qsgn((quick - guess) >> (up + 2));
        uint32_t x[NC] = {
            (uint32_t)c, two(rough, here), two(num_qsgn(e1 >> up), num_qsgn(e2 >> up)), two(num_qsgn(e3 >> up), q1), two(edge * 8 + flat, rough),
            two(by_slope, part), two(by_old, part), two(whole, part), two(rough * 4 + part, edge), two(ix[0], ix[1]), two(flat * 8 + edge, by_slope),
            two(here * 4 + part, q1), two((a.W >> up) - whole, (a.N >> up) - whole), two(p1, p2), two(apart, part), two(apart, rough),
        };
        for (int k = 0; k < NC; k++) x[k] = cm_hash(x[k], 0x1000u + (uint32_t)(k * 64 + c) + (t->wide == 2 ? 32 : 0));
        const int s0 = c * 40 + (rough < 39 ? rough : 39), s2 = here * 4 + part;
        const int sel[NUM_SETS] = {s0, edge * 32 + flat * 4 + part, s2 < 255 ? s2 : 255, 64 + (q1 & 127)};
        if (!put_right(&m->num->ac, &v[i], whole, cm_num_code(m->num, NC, x, sel, (int64_t)v[i] - whole, 250), most)) return;
        const int32_t is = v[i] * (1 << up);
        wrong[i] = is - (int32_t)(guess >> 4);
        cm_ols_add(slow, a.x, is - a.base, 9);
        cm_ols_add(fast, a.x, is - a.base, 5);
        if (tick % 2 || tick < 64) { cm_ols_solve(slow, 18); cm_ols_solve(fast, 18); }
        if (c + 1 == outs) {
            tick++;
            for (int d = 0; d < g.dims && ++ix[d] == t->side; d++) ix[d] = 0;
        }
    }
}

static int same_shape(const icc_table_t *a, const icc_table_t *b) {
    return a->wide == b->wide && a->dims == b->dims && a->side == b->side && a->outs == b->outs;
}

int iccc_code(iccc_t *m, cm_ac_t *ac, const icc_table_t *t, uint8_t *p) {
    const size_t n = icc_count(t, (size_t)-1);
    const int32_t *old = NULL;
    if (!n) return -1;
    int32_t *v = calloc(n, sizeof *v), *wrong = calloc(n, sizeof *wrong);
    uint8_t *copy = malloc(n * t->wide);
    int known = 0;
    if (!v || !wrong || !copy) { free(v); free(wrong); free(copy); return -1; }
    /* one seen before, as in files with several images, is not told again */
    for (uint32_t back = 1, k = 0; back <= KEEP && back <= m->count && !known; back++) {
        const int at = (int)((m->count - back) % KEEP);
        if (!same_shape(&m->kept[at].t, t)) continue;
        if (!old) old = m->kept[at].v;
        cm_slot_t *s = &m->same[k++];
        const uint32_t q = *s >> 16;
        known = cm_ac_code(ac, !ac->dec && !memcmp(m->kept[at].p, p, n * t->wide), q < 64 ? 64 : q > 65472 ? 65472 : q);
        cm_slot_update(s, known, 30);
        if (known) { memcpy(v, m->kept[at].v, n * sizeof *v); if (ac->dec) memcpy(p, m->kept[at].p, n * t->wide); }
    }
    if (!known) {
        if (!ac->dec) for (size_t i = 0; i < n; i++) v[i] = (int32_t)be(p + i * t->wide, (int)t->wide);
        m->num->ac = *ac;
        if (t->dims == 1) code_curves(m->num, t, n, v, old); else code_grid(m, t, n, v, old, wrong);
        *ac = m->num->ac;
        if (ac->dec) for (size_t i = 0; i < n; i++) {
            if (t->wide == 2) *p++ = (uint8_t)(v[i] >> 8);
            *p++ = (uint8_t)v[i];
        }
        if (ac->dec) p -= n * t->wide;
    }
    memcpy(copy, p, n * t->wide);
    const uint32_t to = m->count++ % KEEP;
    free(m->kept[to].p); free(m->kept[to].v); free(wrong);
    m->kept[to].t = *t; m->kept[to].p = copy; m->kept[to].v = v;
    return ac->overflow ? -1 : 0;
}
