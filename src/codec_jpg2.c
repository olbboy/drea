/* codec_jpg2.c — see codec_jpg2.h. What it says about a coefficient is part of the format. */
#include "codec_jpg2.h"
#include "cm_ols.h"
#include "jpg_dct.h"
#include <stdlib.h>
#include <string.h>

#define NMAG    22             /* contexts per magnitude decision */
#define NNODE   11             /* decisions a magnitude may take before its lower bits */
#define NSETS   8
#define SETMAX  1024
#define NIN     (2 * NMAG + 1)
#define NLOW    10             /* contexts per lower bit */
#define NLOWIN  (2 * NLOW + 1)
#define NSIGN   15
#define NSIGNIN (2 * NSIGN + 5)
#define NCNT    13             /* contexts per bit of a count */
#define NCNTIN  (2 * NCNT + 1)
#define NFIT    13             /* inputs of the fitted predictors */
#define NLEV    14             /* inputs of the magnitude estimate */
#ifndef FUZZING_BUILD_MODE_UNSAFE_FOR_PRODUCTION
#define SMALLBITS 16           /* tables for signs, counts and lower bits */
#define MAGBITS  16            /* at least; more for larger files */
#define MAGMOST  20
#define SEENBITS 18
#else                          /* small tables: more tries a second */
#define SMALLBITS 8
#define MAGBITS  8
#define MAGMOST  8
#define SEENBITS 8
#endif

/* how far to look for a place like this one, and how much around it has to fit */
#define REACH_X 48
#define REACH_Y 40
#define RIM     4

/* One estimate for each history, and the histories themselves: how many zeros and
 * ones came lately, four bits each. */
typedef struct { cm_slot_t p[256]; } story_t;
typedef struct { cm_slot_t *s; uint8_t *h; } table_t;

struct jpg2_model {
    cm_slot_t *mag;            /* lines of 16: NNODE estimates, then their histories */
    int        bits;
    table_t    low, sign, cnt;
    story_t    imag[NMAG][NNODE], ilow[NLOW], isign[NSIGN], icnt[NCNT];
    int32_t    trust[256];
    /* magnitudes */
    int32_t    w[NSETS][SETMAX * 16][NIN];
    int32_t    wf[SETMAX * 16][NSETS];
    uint8_t    wn[NSETS][SETMAX * 16];     /* how often each weight set has been used */
    uint16_t   apm[2][SETMAX * 16 * CM_APM_N];
    /* lower bits, signs, counts */
    int32_t    wlow[2][24 * 16][NLOWIN];
    int32_t    wsign[3][SETMAX][NSIGNIN];
    int32_t    wcnt[2][12 * 64][NCNTIN];
    /* Signed value from the surroundings, by a fit that follows quickly and one that
     * forgets slowly, and how far off each has been lately, Q8. */
    cm_ols_t   fit[2][3][64];
    int32_t    err[2][3][64];
    int32_t    lev[3][64][NLEV];
    int32_t    seen[(size_t)1 << SEENBITS];        /* block that went on from a state like this */
    cm_ac_t   *ac;
#ifdef JPG_STATS
    double cost[8]; int cat;
#endif
};

/* With JPG_STATS, what each kind of decision costs, for experiments. */
#ifdef JPG_STATS
#include <math.h>
#define STAT(m, p, bit) ((m)->cost[(m)->cat] -= log2((bit) ? (p) / 65536.0 : 1 - (p) / 65536.0) / 8)
#define CAT(m, c) ((m)->cat = (c))
#else
#define STAT(m, p, bit) ((void)0)
#define CAT(m, c) ((void)0)
#endif

void jpg2_free(jpg2_model_t *m) {
    if (!m) return;
    free(m->mag);
    free(m->low.s); free(m->sign.s); free(m->cnt.s);
    free(m->low.h); free(m->sign.h); free(m->cnt.h);
    free(m);
}

/* `parts` tables of 2^SMALLBITS each */
static int table_new(table_t *t, size_t parts) {
    t->s = cm_slots_new(parts << SMALLBITS);
    t->h = calloc(parts << SMALLBITS, 1);
    return t->s && t->h ? 0 : -1;
}

jpg2_model_t *jpg2_new(size_t bytes) {
    cm_init();
    jpg2_model_t *m = calloc(1, sizeof *m);
    if (!m) return NULL;
    m->bits = MAGBITS;
    while (m->bits < MAGMOST && ((size_t)1 << m->bits) / 4 < bytes) m->bits++;
    const size_t nm = (size_t)NMAG << m->bits;
    m->mag = cm_slots_new(nm);
    if (!m->mag || table_new(&m->low, NLOW) || table_new(&m->sign, NSIGN) || table_new(&m->cnt, NCNT)) { jpg2_free(m); return NULL; }
    for (size_t i = 0; i < nm; i += 16) memset(m->mag + i + NNODE, 0, (16 - NNODE) * sizeof *m->mag);

    story_t fresh;
    for (uint32_t h = 0; h < 256; h++) {
        const uint32_t zeros = h & 15, ones = h >> 4;
        fresh.p[h] = (uint32_t)((uint64_t)(2 * ones + 1) * 4194303 / (2 * (zeros + ones) + 2)) << 10 | 6;
    }
    for (int k = 0; k < NMAG; k++) for (int n = 0; n < NNODE; n++) m->imag[k][n] = fresh;
    for (int k = 0; k < NLOW; k++) m->ilow[k] = fresh;
    for (int k = 0; k < NSIGN; k++) m->isign[k] = fresh;
    for (int k = 0; k < NCNT; k++) m->icnt[k] = fresh;

    for (int k = 0; k < 256; k++) m->trust[k] = (2 * k + 1) * 4096 / (2 * k + 4);
    for (int i = 0; i < SETMAX * 16; i++)
        for (int s = 0; s < NSETS; s++) {
            for (int k = 0; k < 2 * NMAG; k++) m->w[s][i][k] = CM_W_ONE * 3 / 4 / NMAG;
            m->wf[i][s] = CM_W_ONE / NSETS;
        }
    for (int a = 0; a < 2; a++) cm_apm_init(m->apm[a], SETMAX * 16);
    for (int s = 0; s < 2; s++) {
        for (int i = 0; i < 24 * 16; i++) for (int k = 0; k < 2 * NLOW; k++) m->wlow[s][i][k] = CM_W_ONE / NLOW;
        for (int i = 0; i < 12 * 64; i++) for (int k = 0; k < NCNT; k++) m->wcnt[s][i][k] = CM_W_ONE * 3 / 2 / NCNT;
    }
    for (int s = 0; s < 3; s++)
        for (int i = 0; i < SETMAX; i++) {
            for (int k = 0; k < NSIGN; k++) m->wsign[s][i][k] = CM_W_ONE / 6;
            m->wsign[s][i][2 * NSIGN] = CM_W_ONE / 2;
        }
    for (int c = 0; c < 3; c++)
        for (int i = 0; i < 64; i++) {
            for (int f = 0; f < 2; f++) { m->fit[f][c][i].n = NFIT; m->err[f][c][i] = 256; }
            for (int k = 0; k < NLEV; k++) m->lev[c][i][k] = 65536 / NLEV;
        }
    return m;
}

/* What came last counts most: of the other kind, more than two are soon forgotten. */
CM_INLINE uint8_t history(uint8_t h, int bit) {
    int same = bit ? h >> 4 : h & 15, other = bit ? h & 15 : h >> 4;
    if (same < 15) same++;
    if (other > 2) other = other == 3 ? 2 : (other + 3) / 2;
    return (uint8_t)(bit ? other | same << 4 : same | other << 4);
}

/* an estimate as an input: the less it has seen, the less it says */
CM_INLINE int32_t said(const jpg2_model_t *m, cm_slot_t s) { return cm_slot_st(s) * m->trust[s & 255] / 4096; }

CM_INLINE int sure(int p) { return p < 1 ? 1 : p > 65535 ? 65535 : p; }

/* n contexts looked up in one of the small tables, with their two inputs each */
typedef struct { cm_slot_t *s, *i; uint8_t *h; } look_t;
CM_INLINE void look(const jpg2_model_t *m, look_t *l, table_t *t, story_t *story, int k, uint32_t hash, int32_t *x, int n) {
    const size_t at = ((size_t)k << SMALLBITS) + (hash >> (32 - SMALLBITS));
    l->s = t->s + at; l->h = t->h + at; l->i = &story[k].p[*l->h];
    x[k] = said(m, *l->s); x[n + k] = cm_slot_st(*l->i);
}
CM_INLINE void learn(look_t *l, int n, int bit) {
    for (int k = 0; k < n; k++) {
        cm_slot_update(l[k].s, bit, 250);
        cm_slot_update(l[k].i, bit, 255);
        *l[k].h = history(*l[k].h, bit);
    }
}

/* ---------------- one decision about a magnitude ---------------- */

typedef struct {
    cm_slot_t *base[NMAG];
    int sel[NSETS], apmc[2];
    int fit, lev, err;         /* what is expected, two ways, and how far off that was lately; Q5 */
    int id;                    /* frequency and plane */
    uint32_t echo, like, last; /* what stood here in the block seen before, in the place alike, and just before */
} mctx_t;

CM_INLINE void mag_lines(jpg2_model_t *m, mctx_t *c, const uint32_t *h) {
    for (int k = 0; k < NMAG; k++) {
        c->base[k] = m->mag + ((size_t)k << m->bits) + ((cm_hash(h[k], (uint32_t)k) >> (32 - m->bits)) & ~15u);
#ifdef __GNUC__
        __builtin_prefetch(c->base[k], 1);
#endif
    }
}

CM_INLINE int mag_bit(jpg2_model_t *m, mctx_t *c, int bit, int node) {
    int32_t x[NIN], o[NSETS], *w[NSETS];
    cm_slot_t *is[NMAG];
    uint8_t *hs[NMAG];
    for (int k = 0; k < NMAG; k++) {
        hs[k] = (uint8_t *)(c->base[k] + NNODE) + node;
        is[k] = &m->imag[k][node].p[*hs[k]];
        x[k] = said(m, c->base[k][node]);
        x[NMAG + k] = cm_slot_st(*is[k]);
    }
    x[NIN - 1] = 256;
    for (int s = 0; s < NSETS; s++) {
        w[s] = m->w[s][c->sel[s] * 16 + node];
        o[s] = cm_dot(x, w[s], NIN);
    }
    int32_t *wf = m->wf[c->sel[0] * 16 + node];
    const int st = cm_dot(o, wf, NSETS), p = cm_squash(st);
    cm_apm_t a0, a1;
    const int q0 = cm_apm_p(&a0, m->apm[0], st, c->apmc[0] * 16 + node);
    const int q1 = cm_apm_p(&a1, m->apm[1], st, c->apmc[1] * 16 + node);
    const int pf = sure((2 * p + q0 + q1 + 2) >> 2);
    bit = cm_ac_code(m->ac, bit, (uint32_t)pf);
    STAT(m, pf, bit);
    const int t = bit ? 65535 : 0;
    for (int s = 0; s < NSETS; s++) {
        /* bold at first, steadier with experience */
        uint8_t *n = &m->wn[s][c->sel[s] * 16 + node];
        cm_train(w[s], x, NIN, (t - cm_squash(o[s])) * (32 + 384 / (*n + 8)) / 64);
        if (*n < 255) ++*n;
    }
    cm_train(wf, o, NSETS, (t - p) >> 6);
    cm_apm_update(&a0, bit, 5);
    cm_apm_update(&a1, bit, 5);
    for (int k = 0; k < NMAG; k++) {
        cm_slot_update(&c->base[k][node], bit, 250);
        cm_slot_update(is[k], bit, 255);
        *hs[k] = history(*hs[k], bit);
    }
    return bit;
}

/* Bit b of a large value, of which the bits above say that it is at least `from`: on
 * which side of the middle is what was expected, and which values came otherwise? A
 * picture that was a JPEG before prefers some to others. */
CM_INLINE int low_bit(jpg2_model_t *m, mctx_t *c, int bit, int from, int b) {
    const int half = 32 << b, mid = from * 32 + half;
    const int t0 = clampi((int64_t)(c->fit - mid) * 4 / half, 19) + 20, t1 = clampi((int64_t)(c->lev - mid) * 4 / half, 19) + 20;
    const int sc = cap(qlog(c->err * 8 / half), 23);
    const uint32_t at = (uint32_t)from << 4 | (uint32_t)b, id = (uint32_t)c->id;
    const uint32_t h[NLOW] = {
        (uint32_t)(t0 * 32 + sc), (uint32_t)(t1 * 32 + sc), (uint32_t)(t0 * 64 + t1),
        cm_hash(at, id), cm_hash(at, (id >> 6) + 1000u),
        cm_hash(at, id * 64 + (uint32_t)qlog(c->lev) + 5000u), cm_hash(at, id * 64 + (uint32_t)qlog(c->fit) + 900000u),
        cm_hash(at, c->echo + 7000000u), cm_hash(at, c->like + 8000000u), cm_hash(at, c->last + 9000000u),
    };
    look_t l[NLOW];
    int32_t x[NLOWIN], *w0 = m->wlow[0][sc * 16 + b], *w1 = m->wlow[1][c->id];
    for (int k = 0; k < NLOW; k++) look(m, &l[k], &m->low, m->ilow, k, cm_hash(h[k], (uint32_t)k), x, NLOW);
    x[NLOWIN - 1] = 128;
    const int o0 = cm_dot(x, w0, NLOWIN), o1 = cm_dot(x, w1, NLOWIN), p = sure(cm_squash((o0 + o1) / 2));
    bit = cm_ac_code(m->ac, bit, (uint32_t)p);
    STAT(m, p, bit);
    const int t = bit ? 65535 : 0;
    cm_train(w0, x, NLOWIN, (t - cm_squash(o0)) >> 5);
    cm_train(w1, x, NLOWIN, (t - cm_squash(o1)) >> 5);
    learn(l, NLOW, bit);
    return bit;
}

/* Codes v >= `from`, which is all that is known about it. */
CM_INLINE int code_mag(jpg2_model_t *m, mctx_t *c, int v, int from) {
    int node = from;
    for (; node < 5; node++) if (!mag_bit(m, c, v > node, node)) return node;
    int r = v - 5, k = 0;                            /* bucket k: 2^k - 1 .. 2^(k+1) - 2 */
    while (k < 15 && mag_bit(m, c, r > (2 << k) - 2, node < NNODE ? node : NNODE - 1)) { k++; node++; }
    const int lo = (1 << k) - 1;
    int out = 0;
    for (int b = k - 1; b >= 0; b--)
        out = out * 2 + low_bit(m, c, ((r - lo) >> b) & 1, 5 + lo + (out << (b + 1)), b);
    return 5 + lo + out;
}

/* ---------------- signs ---------------- */

/* odds: what the two fits say, as log-odds, each with regard to its error and without */
CM_INLINE int code_sign(jpg2_model_t *m, int bit, const uint32_t *ctx, int s0, int s1, int s2, const int32_t odds[4]) {
    int32_t x[NSIGNIN], *w[3] = {m->wsign[0][s0], m->wsign[1][s1], m->wsign[2][s2]};
    look_t l[NSIGN];
    int o[3], sum = 0;
    for (int k = 0; k < NSIGN; k++) look(m, &l[k], &m->sign, m->isign, k, cm_hash(ctx[k], (uint32_t)k + 77), x, NSIGN);
    for (int k = 0; k < 4; k++) x[2 * NSIGN + k] = odds[k];
    x[NSIGNIN - 1] = 128;
    for (int i = 0; i < 3; i++) { o[i] = cm_dot(x, w[i], NSIGNIN); sum += o[i]; }
    const int p = sure(cm_squash(sum / 3));
    bit = cm_ac_code(m->ac, bit, (uint32_t)p);
    STAT(m, p, bit);
    const int t = bit ? 65535 : 0;
    for (int i = 0; i < 3; i++) cm_train(w[i], x, NSIGNIN, (t - cm_squash(o[i])) >> 6);
    learn(l, NSIGN, bit);
    return bit;
}

/* ---------------- counts ---------------- */

CM_HOT
static int code_cnt(jpg2_model_t *m, int v, int nbits, int id, const uint32_t *ctx) {
    int node = 1;
    for (int b = nbits - 1; b >= 0; b--) {
        int bit = (v >> b) & 1;
        int32_t x[NCNTIN], *w0 = m->wcnt[0][id * 64 + node], *w1 = m->wcnt[1][id * 64 + b];
        look_t l[NCNT];
        for (int k = 0; k < NCNT; k++)
            look(m, &l[k], &m->cnt, m->icnt, k, cm_hash(ctx[k] * 64 + (uint32_t)node, (uint32_t)(id * 64 + k)), x, NCNT);
        x[NCNTIN - 1] = 256;
        const int o0 = cm_dot(x, w0, NCNTIN), o1 = cm_dot(x, w1, NCNTIN), p = sure(cm_squash((o0 + o1) / 2));
        bit = cm_ac_code(m->ac, bit, (uint32_t)p);
        STAT(m, p, bit);
        const int t = bit ? 65535 : 0;
        cm_train(w0, x, NCNTIN, (t - cm_squash(o0)) >> 4);
        cm_train(w1, x, NCNTIN, (t - cm_squash(o1)) >> 5);
        learn(l, NCNT, bit);
        node = node * 2 + bit;
    }
    return node - (1 << nbits);
}

/* ---------------- one plane ---------------- */

typedef struct {
    int bw, bh, cls;
    const uint16_t *q;
    int16_t *c;
    uint8_t *nz;               /* three counts per block: inside, top row, left column */
    int16_t *ed;               /* per block: 8 + 8 values along the bottom and right edge, two flavours, Q3 */
    int16_t *dce;              /* last DC surprise, per block */
    int16_t *px;               /* the picture so far, Q4, */
    uint8_t *px8;              /* and as it is seen */
    const int16_t *lum;        /* the brightness plane in this plane's grid and DCT, or NULL */
    const int16_t *other;      /* Cb while coding Cr */
    const uint16_t *oq;
} plane_t;

CM_INLINE int apart(const uint8_t *a, const uint8_t *b, int n) {
    int d = 0;
    for (int i = 0; i < n; i++) d += iabs(a[i] - b[i]);
    return d;
}

/* Where nearby does the rim above and to the left look like the one of block (bx, by)?
 * Leaves the coefficients of what is inside there, Q4, and returns how much the rims
 * differ, Q6 per sample. */
CM_HOT
static int look_alike(const plane_t *p, int bx, int by, int32_t out[64]) {
    enum { NOWHERE_LIKE = 1 << 20, ACROSS = RIM + 8 + RIM };
    const int pw = p->bw * 8, X = bx * 8, Y = by * 8;
    const int l = bx ? RIM : 0, t = by ? RIM : 0, r = by && bx + 1 < p->bw ? RIM : 0, full = l && t && r;
    int best = 1 << 30;
    size_t where = 0;
    uint8_t rim[RIM * ACROSS + 8 * RIM] = {0};
    memset(out, 0, 64 * sizeof *out);
    if (!l && !t) return NOWHERE_LIKE;
    const uint8_t *here = p->px8 + (size_t)Y * (size_t)pw + X - l;
    for (int y = 0; y < t; y++) memcpy(rim + y * ACROSS, here - (ptrdiff_t)(t - y) * pw, (size_t)(l + 8 + r));
    for (int y = 0; y < 8; y++) memcpy(rim + RIM * ACROSS + y * RIM, here + (ptrdiff_t)y * pw, (size_t)l);

    const int top = Y - REACH_Y > t ? Y - REACH_Y : t, left = X - REACH_X > l ? X - REACH_X : l;
    for (int y = Y; y >= top && best; y--) {
        /* what overlaps the rows of this block has to be to the left of it */
        const int far = Y - y >= 8 ? X + REACH_X : X - 8, right = far < pw - 8 - r ? far : pw - 8 - r;
        for (int x = right; x >= left && best; x--) {
            const size_t at = (size_t)y * (size_t)pw + (size_t)x;
            const uint8_t *a = p->px8 + at - l, *up = a - (ptrdiff_t)t * pw;
            uint8_t side[8 * RIM] = {0};
            int d = 0;
            if (full) {                              /* lengths known beforehand are quicker */
                d = apart(up, rim, ACROSS) + apart(up + 3 * (ptrdiff_t)pw, rim + 3 * ACROSS, ACROSS);
                if (d >= best) continue;
                d += apart(up + pw, rim + ACROSS, ACROSS) + apart(up + 2 * (ptrdiff_t)pw, rim + 2 * ACROSS, ACROSS);
            } else
                for (int i = 0; i < t; i++) d += apart(up + (ptrdiff_t)i * pw, rim + i * ACROSS, l + 8 + r);
            if (d >= best) continue;
            if (l) {
                for (int i = 0; i < 8; i++) memcpy(side + i * RIM, a + (ptrdiff_t)i * pw, RIM);
                d += apart(side, rim + RIM * ACROSS, 8 * RIM);
            }
            if (d < best) { best = d; where = at; }
        }
    }
    if (best == 1 << 30) return NOWHERE_LIKE;
    int32_t s[64];
    for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) s[y * 8 + x] = p->px[where + (size_t)y * (size_t)pw + (size_t)x];
    jpg_fdct(s, out);
    return best * 64 / (t * (l + 8 + r) + 8 * l);
}

/* A block that began like this one, and whose next values are therefore expected here.
 * `was` is given up at the first value that differs, and looked for again from there. */
typedef struct {
    int64_t was;               /* its number, or -1 */
    int     run;               /* this many blocks before went the same way from end to end */
    int     fits;              /* this many values have, and a few for the blocks before */
    int     whole;             /* nothing differed so far in this block */
} echo_t;

CM_INLINE uint32_t stir(uint32_t h, uint32_t v) { h = (h ^ v) * 0x2C9277B5u; return h ^ (h >> 15); }
CM_INLINE int32_t *seen(jpg2_model_t *m, uint32_t h) { return &m->seen[h * 0x9E3779B1u >> (32 - SEENBITS)]; }

static uint32_t block_hash(uint32_t h, const int16_t *c) {
    for (int i = 0; i < 64; i++) h = stir(h, (uint16_t)c[i] + 1u);
    return h;
}

CM_INLINE void echo_lost(echo_t *e) { e->was = -1; e->fits = e->whole = 0; }

static void echo_start(jpg2_model_t *m, echo_t *e, size_t at, const int16_t *left, const int16_t *above) {
    const uint32_t hl = left ? block_hash(7, left) : 7, hb = above ? block_hash(hl, above) : hl;
    int32_t *both = seen(m, hb ^ 0x55u), *one = seen(m, hl ^ 0x99u);
    if (e->was >= 0 && e->run) {
        if ((size_t)++e->was >= at) e->was = -1;
    } else {
        e->run = 0;
        e->was = *both >= 0 ? *both : *one;
    }
    *both = *one = (int32_t)at;
    e->fits = e->was >= 0 ? 1 + cap(e->run, 6) : 0;
    e->whole = e->was >= 0;
}

/* From what there is of the block so far, as a hash: what came after it before? */
CM_INLINE void echo_look(jpg2_model_t *m, echo_t *e, size_t at, uint32_t h, int may) {
    int32_t *s = seen(m, h);
    if (e->was < 0 && may) {
        echo_lost(e);
        if ((size_t)*s < at) e->was = *s;
    }
    *s = (int32_t)at;
}

CM_INLINE void echo_end(echo_t *e) {
    if (e->whole && e->was >= 0) { e->run++; return; }
    if (e->fits <= 3) e->was = -1;
    e->run = e->was >= 0;
}

CM_INLINE int sgn(int v) { return (v > 0) - (v < 0); }

#define K(a, b, c, d) ((uint32_t)((a) & 255) | (uint32_t)((b) & 255) << 8 | (uint32_t)((c) & 255) << 16 | (uint32_t)((d) & 255) << 24)

CM_HOT
static int code_plane(jpg2_model_t *m, plane_t *p) {
    const int cls = p->cls, bw = p->bw, dec = m->ac->dec;
    int ew[2][2][8];
    for (int f = 0; f < 2; f++) for (int l = 0; l < 2; l++) for (int v = 0; v < 8; v++) ew[f][l][v] = jpg_edge_w(v, f, l);
    static const int16_t none[64] = {0};
    static const uint8_t none3[3] = {0};
    static const int16_t noed[32] = {0};
    /* order of coding: inside by rising frequency, then the two edges */
    uint8_t order[63]; int no = 0;
    for (int i = 0; i < 64; i++) { int z = jpg_zigzag[i]; if ((z & 7) && (z >> 3)) order[no++] = (uint8_t)z; }
    for (int i = 1; i < 8; i++) order[no++] = (uint8_t)i;
    for (int i = 1; i < 8; i++) order[no++] = (uint8_t)(i * 8);
    echo_t e = {-1, 0, 0, 0};
    memset(m->seen, 255, sizeof m->seen);

    for (int by = 0; by < p->bh; by++)
        for (int bx = 0; bx < bw; bx++) {
            size_t at = (size_t)by * (size_t)bw + (size_t)bx;
            int16_t *real = p->c + at * 64;
            int16_t c[64] = {0};                 /* only what is known on both sides */
            int hl = bx > 0, ha = by > 0, hr = ha && bx + 1 < bw;
            const int16_t *L = hl ? real - 64 : ha ? real - 64 * bw : none, *A = ha ? real - 64 * bw : L;
            const int16_t *D = hl && ha ? real - 64 * bw - 64 : A, *R = hr ? real - 64 * bw + 64 : A;
            const int16_t *LL = bx > 1 ? real - 128 : L, *AA = by > 1 ? real - 128 * bw : A;
            const uint8_t *nl = hl ? p->nz + 3 * (at - 1) : ha ? p->nz + 3 * (at - bw) : none3;
            const uint8_t *na = ha ? p->nz + 3 * (at - bw) : nl;
            const uint8_t *nd = hl && ha ? p->nz + 3 * (at - bw - 1) : na, *nr = hr ? p->nz + 3 * (at - bw + 1) : na;
            const int16_t *el = hl ? p->ed + 32 * (at - 1) + 16 : noed, *ea = ha ? p->ed + 32 * (at - bw) : noed;
            const int16_t *lum = p->lum ? p->lum + at * 64 : none, *oth = p->other ? p->other + at * 64 : none;
            int edge = (hl ? 0 : 1) | (ha ? 0 : 2);

            int lumz = 0, othz = 0;
            for (int i = 1; i < 64; i++) { lumz += iabs(lum[i]) * 2 > p->q[i]; othz += oth[i] != 0; }

            int32_t alike[64];
            const int ql_ = cap(qlog(look_alike(p, bx, by, alike) / 4), 30);      /* how little alike */
            uint32_t sofar = 0x12345u + (uint32_t)cls;
            echo_start(m, &e, at, hl ? L : NULL, ha ? A : NULL);

            /* what is known so far of this block's own edges, in Q3 */
            int32_t top[2][8] = {{0}}, left[2][8] = {{0}};
            int count[3] = {0}, sumabs = 0;
            uint8_t *nz = p->nz + 3 * at;
            int32_t f[64][NFIT];
            uint8_t idle[64];
            int last1 = 0, last2 = 0, last3 = 0;
            for (int part = 0, k = 0; part < 3; part++) {
                int len = part ? 7 : 49;
                if (!dec) for (int i = 0; i < len; i++) count[part] += real[order[k + i]] != 0;
                CAT(m, 0);
                int sum = nl[part] + na[part], mean = (3 * (nl[part] + na[part]) + nd[part] + nr[part]);
                int got = part == 2 ? count[1] : 0, in = part ? count[0] : 0;
                const uint32_t cc[NCNT] = {
                    K(cls, 1, edge, 0), K(sum, in, 0, cls), K(nl[part], na[part], cls, 0), K(mean / 2, cls, in / 2, got),
                    K(mean / 4, nd[part], cls, in / 4), K(lumz, cls, sum / 2, 1), K(othz, cls, sum / 2, 2),
                    K(nl[part], na[part], nr[part], cls), K(in, got, cls, 3), K(in, nl[part], na[part], got),
                    K(lumz, othz, cls, 4), K((nl[0] + na[0]) / 4, (nl[1] + na[1]), (nl[2] + na[2]), cls),
                    K(e.was >= 0 ? p->nz[3 * e.was + part] + 1 : 0, cap(e.fits, 15), 5, cls),
                };
                count[part] = code_cnt(m, count[part], part ? 3 : 6, part * 4 + cls, cc);
                if (count[part] > len) return -1;
                int rem = count[part];
                nz[part] = (uint8_t)rem;
                sofar = cm_hash(sofar, (uint32_t)rem + 1000);
                if (e.was >= 0 && p->nz[3 * e.was + part] != rem) echo_lost(&e);

                for (int i = 0; i < len; i++, k++) {
                    int z = order[k], u = z & 7, v = z >> 3, q = p->q[z] ? p->q[z] : 1;
                    int32_t *x = f[z];
                    int n = 0;
                    /* past the last coefficient, with none next door either */
                    idle[z] = !rem && !(A[z] | L[z] | D[z] | R[z]);
                    if (idle[z]) continue;
                    /* what the neighbours' edges leave for this coefficient, Q5 steps */
                    for (int l = 0; l < 2; l++) {
                        x[n++] = ha ? clampi((int64_t)(ea[l * 8 + u] - top[l][u]) * (32 * 512) / (ew[0][l][v] * q), 1 << 15) : 0;
                        x[n++] = hl ? clampi((int64_t)(el[l * 8 + v] - left[l][v]) * (32 * 512) / (ew[0][l][u] * q), 1 << 15) : 0;
                    }
                    x[n++] = A[z] * 32; x[n++] = L[z] * 32; x[n++] = D[z] * 32; x[n++] = R[z] * 32;
                    x[n++] = clampi((int64_t)lum[z] * 32 / q, 1 << 15);
                    x[n++] = p->other ? clampi((int64_t)oth[z] * p->oq[z] * 32 / q, 1 << 15) : 0;
                    x[n++] = LL[z] * 32; x[n++] = AA[z] * 32;
                    x[n++] = alike[z] * 2 / q;
                    for (int a = 0; a < n; a++) x[a] = clampi(x[a], 1 << 15);
                    if (!rem) continue;

                    int fit = clampi(cm_ols_predict(&m->fit[0][cls][z], x) >> 4, 1 << 15);     /* Q5 */
                    int slow = clampi(cm_ols_predict(&m->fit[1][cls][z], x) >> 4, 1 << 15);
                    int an = iabs(A[z]), ln = iabs(L[z]), dn = iabs(D[z]), rn = iabs(R[z]);
                    int near = 13 * (an + ln) + 6 * (dn + rn);                              /* Q5-ish */
                    int i1 = u > 1 || (u && !v) ? iabs(c[z - 1]) : 0, i2 = v > 1 || (v && !u) ? iabs(c[z - 8]) : 0;
                    if (part && u == 1) i1 = 0;
                    if (part && v == 1 && !u) i2 = 0;
                    int i3 = u > 1 && v > 1 ? iabs(c[z - 9]) : part == 1 ? iabs(c[z + 8]) : part == 2 ? iabs(c[z + 1]) : 0;
                    int far = 0;                                         /* same detail, one step finer */
                    if (u < 7) far += iabs(A[z + 1]) + iabs(L[z + 1]);
                    if (v < 7) far += iabs(A[z + 8]) + iabs(L[z + 8]);
                    int lm = iabs(x[8]), om = iabs(x[9]), there = x[12];
                    const int32_t lx[NLEV] = {
                        an * 32, ln * 32, dn * 32, rn * 32, i1 * 32, i2 * 32, i3 * 32, far * 8, lm, om, iabs(fit),
                        iabs(LL[z]) * 32, iabs(AA[z]) * 32, 16,
                    };
                    int64_t lv = 0;
                    for (int a = 0; a < NLEV; a++) lv += (int64_t)lx[a] * m->lev[cls][z][a];
                    int lev = (int)(lv < 0 ? 0 : lv >> 16 > 1 << 15 ? 1 << 15 : lv >> 16);

                    echo_look(m, &e, at, sofar + (uint32_t)k, k > 0);
                    const int ev = e.was >= 0 ? p->c[(size_t)e.was * 64 + (size_t)z] : 0, ef = e.was >= 0 ? 1 + cap(e.fits, 14) : 0;
                    int qn = qlog(near), qf = qlog(iabs(fit)), ql = qlog(lev), left_ = len - i, qt = qlog(iabs(there));
                    int id = z + 64 * cls, e1 = qsgn(x[0]), e2 = qsgn(x[1]);
                    int inb = qlog(4 * (2 * (i1 + i2) + i3)), qe = qlog(m->err[0][cls][z] >> 2);
                    const uint32_t h[NMAG] = {
                        K(ef, cap(iabs(ev), 255), part, 40), cm_hash(K(ef, cap(iabs(ev), 255), id, 41), (uint32_t)ql),
                        cm_hash(sofar, (uint32_t)id + 4200), cm_hash(K(last1, last2, last3, 0), (uint32_t)id + 4300),
                        cm_hash(K(cap((iabs(there) + 16) >> 5, 255), ql_, ql, 62), (uint32_t)part), cm_hash(K(qt, ql_, qf, 63), (uint32_t)id),
                        K(id, rem, 0, 0), K(id, qf, 2, 0), K(id, ql, 3, 0),
                        K(id, cap(an, 15) | cap(ln, 15) << 4, 5, dn > 2 ? 2 : dn),
                        K(id, cap(i1, 15) | cap(i2, 15) << 4, cap(i3, 7), 6), K(qf, qn, ql, 8), K(id, rem, qf, 9),
                        cm_hash(K(e1, e2, z, 10), (uint32_t)cls), K(qlog(4 * sumabs), rem, left_, 13),
                        K(qlog(q), ql, cls, 16), K(cap(last1, 15), cap(last2, 15), rem, 18 + 32 * part),
                        K(ql, cls, part, 19), K(qf, ql, z, 20), K(rem, left_, ql, 21), K(qe, qf, ql / 2, 22),
                        K(inb, ql, rem, 23),
                    };
                    mctx_t mc = {
                        .sel = {id, cap(ql, 63) + 64 * cls, cap(rem, 31) * 16 + cap(left_ / 4, 15), cap(qn, 63) + 64 * cls,
                                cap(qf, 63) + 64 * part, cap(inb, 31) * 4 + cls + 128 * part, ql_ * 32 + cap(qt, 31),
                                cap(iabs(ev), 15) * 16 + cap(e.fits, 15) + 256 * cls},
                        .apmc = {id, cap(ql, 63) + 64 * part},
                        .fit = iabs(fit), .lev = lev, .err = m->err[0][cls][z] >> 3, .id = id,
                        .echo = (uint32_t)((ef ? iabs(ev) + 1 : 0) * 16 + ef),
                        .like = (uint32_t)(cap((iabs(there) + 16) >> 5, 2047) * 32 + ql_),
                        .last = (uint32_t)(cap(last1, 255) * 256 + z),
                    };
                    mag_lines(m, &mc, h);
                    CAT(m, 1 + part);
                    const int val = code_mag(m, &mc, iabs(real[z]), rem == left_);
                    if (val > 32767) return -1;
                    last3 = last2; last2 = last1; last1 = val;
                    if (val) {
                        rem--;
                        sumabs += val;
                        CAT(m, 4);
                        int s1 = sgn(x[0]), s2 = sgn(x[1]), sa = sgn(A[z]), sl = sgn(L[z]), so = sgn(x[9]), sm = sgn(x[8]);
                        int qfs = qsgn(fit), v1 = val > 3 ? 3 : val;
                        const uint32_t sc[NSIGN] = {
                            K(id, 0, 0, 0), K(qfs, v1, 1, 0), K(qfs, id, 2, 0), K(e1, id, v1, 3), K(e2, id, v1, 4),
                            K(e1, e2, v1, 5), K(s1 + 1, s2 + 1, (sa + 1) * 3 + sl + 1, id), K(qsgn(x[8]), id, 7, 0),
                            K(qsgn(x[9]), id, 8, 0), K(so + 1, sm + 1, qfs, 9), K(qsgn(x[2]), qsgn(x[3]), part, 10),
                            K(qfs, qe, v1, 11), K(qsgn(there), ql_, v1, 14), K(ef, sgn(ev) + 1, iabs(ev) == val, 12),
                            cm_hash(sofar, (uint32_t)id + 4200),
                        };
                        const int32_t odds[4] = {
                            clampi(-(int64_t)fit * val * 2048 / (m->err[0][cls][z] + 64) / 2, 2047), clampi(-(int64_t)fit * 16, 2047),
                            clampi(-(int64_t)slow * val * 2048 / (m->err[1][cls][z] + 64) / 2, 2047), clampi(-(int64_t)slow * 16, 2047),
                        };
                        const int sg = code_sign(m, real[z] < 0, sc, id, qf + 64 * v1, part * 9 + (s1 + 1) * 3 + s2 + 1, odds);
                        c[z] = (int16_t)(sg ? -val : val);
                        int d = jpg_deq(c[z], q);
                        for (int l = 0; l < 2; l++) {
                            top[l][u] += (d * ew[0][l][v]) >> 9;
                            left[l][v] += (d * ew[0][l][u]) >> 9;
                        }
                    }
                    sofar = stir(sofar, (uint16_t)c[z] + 0x10000u * (uint32_t)k);
                    if (e.was >= 0) { if (ev != c[z]) echo_lost(&e); else if (val) e.fits++; }
                    /* the estimate learns from what came */
                    int64_t pow = 1024;
                    for (int a = 0; a < NLEV; a++) pow += (int64_t)lx[a] * lx[a];
                    int64_t g = (int64_t)(val * 32 - lev) * (1 << 26) / pow;
                    for (int a = 0; a < NLEV; a++) {
                        int64_t nw = m->lev[cls][z][a] + ((g * lx[a]) >> 17);
                        m->lev[cls][z][a] = clampi(nw, 1 << 18);
                    }
                }
                /* learn the fits for the whole part, zeros beyond the last one included */
                for (int i = k - len; i < k; i++) {
                    int z = order[i], any = c[z];
                    if (idle[z]) continue;
                    /* nothing there and nothing expected: no lesson in that */
                    for (int a = 0; a < NFIT; a++) any |= iabs(f[z][a]) > 24;
                    if (!any) continue;
                    for (int s = 0; s < 2; s++) {
                        cm_ols_t *o = &m->fit[s][cls][z];
                        int pr = clampi(cm_ols_predict(o, f[z]) >> 4, 1 << 15), y = c[z] * 32;
                        m->err[s][cls][z] += (iabs(y - pr) * 8 - m->err[s][cls][z]) / 64;
                        cm_ols_add(o, f[z], y, s ? 11 : 9);
                        if (++o->tick >= 16) { o->tick = 0; cm_ols_solve(o, 10); }
                    }
                }
            }

            /* the average brightness last: by now everything else is known */
            CAT(m, 5);
            int q0 = p->q[0] ? p->q[0] : 1;
            {
                /* the two edges in coefficient form carry u = 0 as their first value */
                int32_t x[NFIT] = {0};
                int base = hl ? L[0] : ha ? A[0] : 0;
                int n = 0;
                for (int l = 0; l < 2; l++) {
                    x[n++] = ha ? clampi((int64_t)(ea[l * 8] - top[l][0]) * (32 * 512) / (ew[0][l][0] * q0) - base * 32, 1 << 16) : 0;
                    x[n++] = hl ? clampi((int64_t)(el[l * 8] - left[l][0]) * (32 * 512) / (ew[0][l][0] * q0) - base * 32, 1 << 16) : 0;
                }
                x[n++] = (A[0] - base) * 32; x[n++] = (R[0] - base) * 32; x[n++] = (D[0] - base) * 32;
                x[n++] = p->lum ? clampi((int64_t)(lum[0] - (hl ? lum[-64] : ha ? lum[-64 * bw] : 0)) * 32 / q0, 1 << 15) : 0;
                x[n++] = p->lum && ha ? clampi((int64_t)(lum[0] - lum[-64 * bw]) * 32 / q0, 1 << 15) + (A[0] - base) * 32 : 0;
                x[n++] = p->other ? clampi((int64_t)(oth[0] - (hl ? oth[-64] : ha ? oth[-64 * bw] : 0)) * p->oq[0] * 32 / q0, 1 << 15) : 0;
                x[n++] = (LL[0] - base) * 32;
                x[n++] = hl || ha ? alike[0] * 2 / q0 - base * 32 : 0;
                for (int a = 0; a < n; a++) x[a] = clampi(x[a], 1 << 16);
                cm_ols_t *o = &m->fit[0][cls][0];
                int32_t *err = &m->err[0][cls][0];
                int fit = clampi(cm_ols_predict(o, x) >> 4, 1 << 20);
                int guess = base + ((fit + 16) >> 5), frac = (fit & 31) >> 3;
                guess = clampi(guess, 32767);
                int spread = 0;
                for (int a = 0; a < 4; a++) spread += iabs(x[a] - fit);
                int el_ = hl ? p->dce[at - 1] : 0, ea_ = ha ? p->dce[at - bw] : 0, ed_ = hl && ha ? p->dce[at - bw - 1] : 0;
                int er_ = hr ? p->dce[at - bw + 1] : 0;
                int near = 2 * (iabs(el_) + iabs(ea_)) + iabs(ed_) + iabs(er_);
                int qs = qlog(spread / 4), qn = qlog(near * 2), qe = qlog(*err >> 2), tot = count[0] + count[1] + count[2];
                int d1 = qsgn((x[0] - fit) / 4), d2 = qsgn((x[1] - fit) / 4), oe = p->other ? qlog(iabs(x[9] - fit) / 4) : 0;
                int dt = qsgn((x[11] - fit) / 4), ef = e.was >= 0 ? 1 + cap(e.fits, 14) : 0, de = qsgn(e.was >= 0 ? p->c[(size_t)e.was * 64] - guess : 0);
                const uint32_t h[NMAG] = {
                    K(ef, de, cls, 140), K(ef, de, qs, 141), K(cls, ql_, dt, 150), K(qs, ql_, dt, 151),
                    K(cls, d2, qn, 124), K(cls, qs, qn, 126),
                    K(cls, 0, 0, 100), K(cls, qs, frac, 101), K(cls, qn, frac, 102), K(cls, qe, qs, 104),
                    K(cls, tot, qs, 105), K(cls, qlog(sumabs * 4), qn, 106), K(cls, d1, d2, 107),
                    K(qsgn(el_), qsgn(ea_), cls, 108), K(cls, oe, qs, 109), K(cls, oe, qn, 110),
                    K(cls, qlog(iabs(x[2] - x[3]) / 4), qn, 111), K(cls, qe, qn, 113), K(count[1], count[2], qs, 115),
                    K(cls, d1, qn, 117), K(cls, qlog(iabs(x[7] - fit) / 4), qs, 120), K(qs, qn, qe, 123),
                };
                mctx_t mc = {
                    .sel = {64 * cls, cap(qs, 63) + 64 * cls + 256, 512 + cap(qn, 63), cap(qn, 63) + 64 * cls + 256,
                            cap(qe, 63) + 256, 512 + cap(tot, 63), ql_ * 32 + 31, 768 + cap(e.fits, 15) + 16 * (e.was >= 0)},
                    .apmc = {256 + cap(qn, 63), 256 + cap(qs, 63)},
                    .lev = near * 4, .err = *err >> 3, .id = 192 + cls,
                };
                mag_lines(m, &mc, h);
                int d = dec ? 0 : real[0] - guess;
                int a = code_mag(m, &mc, iabs(d), 0), sg = 0;
                if (a) {
                    int fr = (fit & 31) - 16, a3 = a > 3 ? 3 : a;
                    const uint32_t sc[NSIGN] = {
                        K(cls, a3, 0, 100), K(fr, a3, cls, 101), K(d1, cls, 0, 102), K(d2, cls, 0, 103), K(d1, d2, 0, 104),
                        K(qsgn(el_), qsgn(ea_), 0, 105), K(oe, fr, 0, 106), K(qsgn((x[4] - fit) / 4), cls, 0, 107), K(qsgn((x[7] - fit) / 4), cls, 0, 108),
                        K(qsgn((x[9] - fit) / 4), cls, 0, 109), K(qsgn((x[2] - fit) / 4), qsgn((x[3] - fit) / 4), 0, 110), K(qsgn(el_ + ea_), fr, cls, 111),
                        K(dt, ql_, 0, 115), K(ef, de, 0, 112), K(d2, fr, cls, 113),
                    };
                    static const int32_t even[4] = {0};
                    sg = code_sign(m, d < 0, sc, 256 + cls, 512 + (fr + 16), 512 + a3 * 4 + cls, even);
                }
                const int v = guess + (sg ? -a : a), off = (v - base) * 32 - fit;
                if (v < -32767 || v > 32767) return -1;
                c[0] = (int16_t)v;
                p->dce[at] = (int16_t)clampi(off >= 0 ? (off + 4) >> 3 : -((4 - off) >> 3), 32767);
                *err += (clampi(iabs(off), 1 << 16) * 8 - *err) / 64;
                cm_ols_add(o, x, clampi((v - base) * 32, 1 << 16), 9);
                if (++o->tick >= 4) { o->tick = 0; cm_ols_solve(o, 12); }
            }
            if (dec) memcpy(real, c, sizeof c);
            echo_end(&e);

            /* leave the samples and the edges behind for the blocks to come */
            int32_t dq[64], s[64];
            for (int i = 0; i < 64; i++) dq[i] = jpg_deq(c[i], p->q[i]);
            jpg_idct(dq, s);
            for (int i = 0; i < 64; i++) {
                const size_t to = ((size_t)by * 8 + (size_t)(i >> 3)) * (size_t)bw * 8 + (size_t)bx * 8 + (size_t)(i & 7);
                p->px[to] = (int16_t)clampi(s[i], 32767);
                p->px8[to] = (uint8_t)cap(((s[i] + 8) >> 4) + 128, 255);
            }
            int16_t *me = p->ed + 32 * at;
            for (int l = 0; l < 2; l++)
                for (int i = 0; i < 8; i++) {
                    int32_t b = 0, r = 0;
                    for (int j = 0; j < 8; j++) {
                        b += dq[j * 8 + i] * ew[1][l][j];
                        r += dq[i * 8 + j] * ew[1][l][j];
                    }
                    me[l * 8 + i] = (int16_t)clampi(b >> 9, 32767);
                    me[16 + l * 8 + i] = (int16_t)clampi(r >> 9, 32767);
                }
            if (m->ac->overflow) return -1;
        }
    return 0;
}

int jpg2_code(jpg2_model_t *m, cm_ac_t *ac, jpg_t *j) {
    m->ac = ac;
    for (int i = 0; i < j->nc; i++) {
        jpg_comp_t *c = &j->c[i];
        size_t nb = (size_t)c->bw * (size_t)c->bh;
        plane_t p;
        memset(&p, 0, sizeof p);
        int16_t *lum = NULL;
        p.bw = c->bw; p.bh = c->bh; p.q = c->q; p.c = c->coef;
        p.cls = i == 0 || i == 3 ? 0 : i;
        p.nz = calloc(nb, 3);
        p.ed = calloc(nb, 32 * sizeof *p.ed);
        p.dce = calloc(nb, sizeof *p.dce);
        p.px = calloc(nb, 64 * sizeof *p.px);
        p.px8 = calloc(nb, 64);
        const int short_of = i && jpg_luma_like(&j->c[0], c, &lum);
        p.lum = lum;
        if (i == 2 && j->c[1].bw == c->bw && j->c[1].bh == c->bh) { p.other = j->c[1].coef; p.oq = j->c[1].q; }
        int rc = !short_of && p.nz && p.ed && p.dce && p.px && p.px8 ? code_plane(m, &p) : -1;
        free(p.nz); free(p.ed); free(p.dce); free(p.px); free(p.px8); free(lum);
        if (rc) return -1;
    }
    return 0;
}
