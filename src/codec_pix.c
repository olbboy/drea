/* codec_pix.c — see codec_pix.h.
 *
 * Every value is coded bit by bit, the highest first. What is mixed for a bit: what
 * twenty contexts saw before, in three views each as in codec_cm; how likely it is
 * if the value lies around each of eight predictions, with an error as large as is
 * usual there; and what a repeat of an earlier part of the image says. A pixel
 * whose neighbours are all the same, or in the middle of a long repeat, is one
 * decision instead: it is like them, or not.
 *
 * The colours of a palette are put in order of brightness first. Then neighbours
 * have numbers that are near each other, and a palette is a kind of grey. */
#include "codec_pix.h"
#include "cm_avx2.h"
#include "cm_lines.h"
#include "cm_ols.h"
#include <stdlib.h>

#define MAXCH  8               /* bytes a pixel */
#define PAD    4               /* pixels around each image, so neighbours need no edge tests */
#define NCTX   20              /* hashed contexts */
#define NCTX8  ((NCTX + 7) / 8 * 8)
#define WHOLE  11              /* the first of five that know whole pixels */
#define NPR    8               /* predictions of the value */
#define NLOG   (NPR + 2)       /* distributions: around each, and two around all of them together */
#define NLOG4  ((NLOG + 3) / 4 * 4)
#define NCOL   3               /* what the colours of a palette suggest */
#define AT_LOG (3 * NCTX)      /* where these start among the inputs */
#define AT_COL (AT_LOG + NLOG)
#define AT_REP (AT_COL + NCOL) /* two for repeats, and a constant */
#define NIN    (AT_REP + 3)
#define NIN8   ((NIN + 7) / 8 * 8)
#define NSETS  6
#define SEL    2048
#define NERR   40              /* sizes of error, two steps an octave */
#define F_ONE  24              /* bits after the point in the table of the logistic function */

/* Weights to start from, of palettes and of values: what they came to on average,
 * over 74 images that are not among those the reports measure. */
static const int16_t first_weights[2][NIN] = {
    {
      1103, 15800, 3378, 3235, 4345, 7116, 5008, 6438, 2158, 8421, 5404, 5957, 7322, 5395, 1811, 3844, 2273, 6108,
      4111, 5491, -4829, 7398, -373, -839, -65, 2410, 992, 1760, -1612, 2042, 817, 1129, 937, 869, -2061, -295, -1279,
      1091, 238, -989, -854, 3347, 898, 564, 401, 6079, 896, 2980, 755, 5983, 1356, 2882, 3202, 2015, 1053, 788, 360,
      3878, 4566, 1724, 7796, 2953, 1056, -1251, 2953, 5027, 3309, 1826, 7710, 3957, 3247, 2872, -129, 5737, -783,
      -1733,
    }, {
      2044, 8531, 3645, 4243, 4040, 3694, 4383, 4300, 5278, 5154, 4755, 6104, 5573, 4044, 5310, 6143, 6283, 4060,
      3999, 3895, -2615, 1341, -291, 66, -469, -119, -670, -547, 247, 188, 54, 1273, 665, -159, 445, 916, 900, -173,
      -792, -444, 1398, 5478, 1124, 2210, 1520, 1562, 205, 486, 3273, 2642, 2047, 4160, 3937, 2002, 3304, 3567, 4920,
      1359, 398, 1393, 15296, 1629, 2993, 2682, 2872, 2309, 2248, 3510, 6075, 6829, 3000, 3000, 3000, 4618, 598, -999,
    },
};

struct pixc {
    cm_ac_t   *ac;
    cm_slot_t *room, *slot;
    uint32_t   lines;
    int32_t    trust[256];
    int32_t  (*w[2])[SEL][NIN8];         /* of palettes and of values; made when needed */
    int32_t    wf[2][1024][NSETS];
    cm_slot_t  run[NCTX][256];           /* how often a context's last value comes again */
    uint16_t   apm[2][4096 * CM_APM_N];
    uint32_t   done;                     /* values coded, for the speed of learning */
    /* predictions */
    uint32_t   cdf[2 * CM_ST_MAX + 1];
    int32_t    size[MAXCH][NLOG][NERR];  /* mean error in sixteenths, times 256 */
    uint8_t    seen[MAXCH][NLOG][NERR];
    cm_ols_t   ols[MAXCH];
    int32_t    bias[MAXCH][1024], bcnt[MAXCH][1024];
    uint16_t  *err;                      /* of each prediction, two rows */
    /* a pixel like those around it, or like where this was seen before */
    cm_slot_t  same[4][4096], rep[2][64];
    int32_t    ws[64][4];
    cm_slot_t  filt[3][64 * 8];
    /* all images so far, with room around them */
    uint8_t   *hist;
    size_t     nhist, cap, left;
    uint32_t  *mtab;
    int        mbits;
    /* the last palette: what colour each number is, once they are in order */
    uint8_t    rgb[256][4], place[256], name[256];
    int        colours;
    uint32_t   often[256];               /* how often each was coded in this image */
    struct photo *photo;                 /* what photographs need, made for the first */
    size_t     total;
};

/* Lines are to start where those of the cache do, or each takes two of them. */
static cm_slot_t *line_up(cm_slot_t *s) { return s ? s + (64 - ((uintptr_t)s & 63)) % 64 / sizeof *s : NULL; }

CM_INLINE int iabs(int v) { return v < 0 ? -v : v; }

static void photo_free(struct photo *p);

static int channels(int type) {
    static const uint8_t n[7] = {1, 0, 3, 1, 2, 0, 4};
    return type >= 0 && type < 7 ? n[type] : 0;
}

size_t pix_row(const pix_shape_t *s) {
    const int ch = channels(s->type), b = s->bits;
    if (!ch || !s->w || !s->h || s->w > 65535 || s->h > 1 << 24) return 0;
    if (b != 8 && !(b == 16 && s->type != 3) && !(ch == 1 && (b == 1 || b == 2 || b == 4))) return 0;
    return ((size_t)s->w * (size_t)(ch * b) + 7) / 8 + 1;
}

CM_INLINE int paeth(int a, int b, int c) {
    const int p = a + b - c, pa = iabs(p - a), pb = iabs(p - b), pc = iabs(p - c);
    return pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
}

/* The filter a row has: `x` leads to its first byte, `up` to that of the row above. */
CM_INLINE int filtered(int kind, const uint8_t *x, const uint8_t *up, size_t i, size_t unit) {
    int a = i >= unit ? x[i - unit] : 0, b = up ? up[i] : 0, c = up && i >= unit ? up[i - unit] : 0;
    return kind == 0 ? 0 : kind == 1 ? a : kind == 2 ? b : kind == 3 ? (a + b) >> 1 : paeth(a, b, c);
}

int pix_ok(const pix_shape_t *s, const uint8_t *rows) {
    const size_t r = pix_row(s), n = r - 1;
    if (!r) return 0;
    for (uint32_t y = 0; y < s->h; y++) if (rows[y * r] > 4) return 0;
    const int used = (int)(s->w * (uint32_t)s->bits % 8);
    if (s->bits > 4 || !used) return 1;
    /* the last byte of a row has bits to spare, which are to be zero */
    uint8_t *raw = malloc(2 * n);
    int ok = raw != NULL;
    for (uint32_t y = 0; y < s->h && ok; y++) {
        const uint8_t *in = rows + y * r, *up = y ? raw + (~y & 1) * n : NULL;
        uint8_t *cur = raw + (y & 1) * n;
        for (size_t i = 0; i < n; i++) cur[i] = (uint8_t)(in[i + 1] + filtered(in[0], cur, up, i, 1));
        ok = !(cur[n - 1] & 0xFF >> used);
    }
    free(raw);
    return ok;
}

CM_INLINE uint32_t whole(const uint8_t *p, int ch) { /* a pixel as one number */
    uint32_t v = 0;
    for (int c = 0; c < ch; c++) v = v * 0x2F0B4C47u + p[c] + 1;
    return v;
}

#ifndef PHOTO_MIN
#define PHOTO_MIN 16384        /* pixels; smaller ones take no time anyway. The fuzzers have it lower */
#endif

/* The model for photographs forgets whole pixels, so it is for where those are new:
 * how often did the pair of the pixel before and that above come before, lately? */
int pix_photo(const pix_shape_t *s, const uint8_t *rows) {
    const size_t r = pix_row(s), n = r - 1, unit = (size_t)(channels(s->type) * s->bits / 8);
    if (!r || s->bits < 8 || s->type == 3 || (uint64_t)s->w * s->h < PHOTO_MIN) return 0;
    uint8_t *raw = calloc(2, n);
    uint32_t *was = calloc(1 << 16, sizeof *was);
    uint64_t known = 0, all = 0;
    for (uint32_t y = 0; y < s->h && raw && was; y++) {
        const uint8_t *in = rows + y * r, *up = raw + (~y & 1) * n;
        uint8_t *cur = raw + (y & 1) * n;
        for (size_t i = 0; i < n; i++) cur[i] = (uint8_t)(in[i + 1] + filtered(in[0], cur, up, i, unit));
        for (size_t i = unit; i < n && y; i += unit) {
            uint32_t h = cm_hash(whole(cur + i - unit, (int)unit), whole(up + i, (int)unit));
            if (unit < 3)                                /* grey has few pairs, so two more pixels */
                h = cm_hash(h, whole(up + i - unit, (int)unit) << 16 ^ whole(i + unit < n ? up + i + unit : up + i, (int)unit));
            h |= 1;
            known += was[h >> 16] == h; all++;
            was[h >> 16] = h;
        }
    }
    const int ok = raw && was && all;
    free(raw); free(was);
    return ok && known * 2 < all;
}

void pixc_free(pixc_t *m) {
    if (!m) return;
    free(m->w[0]); free(m->w[1]); free(m->room); free(m->hist); free(m->mtab); free(m->err); photo_free(m->photo); free(m);
}
void pixc_limit(pixc_t *m, size_t most) { m->left = most; }

pixc_t *pixc_new(size_t total) {
    cm_init();
    pixc_t *m = calloc(1, sizeof *m);
    if (!m) return NULL;
    m->total = total;
    m->lines = 1u << 14;
    while (m->lines < 1u << 21 && m->lines < total * 16) m->lines *= 2;
    m->mbits = 14;
    while (m->mbits < 20 && (size_t)1 << m->mbits < total * 4) m->mbits++;
    m->mtab = calloc((size_t)1 << m->mbits, sizeof *m->mtab);
    if (!m->mtab) { pixc_free(m); return NULL; }
    for (int k = 0; k < 256; k++) m->trust[k] = (2 * k + 1) * 4096 / (2 * k + 4);
    for (int i = 0; i < 1024; i++)
        for (int s = 0; s < NSETS; s++) m->wf[0][i][s] = m->wf[1][i][s] = CM_W_ONE / NSETS;
    cm_apm_init(m->apm[0], 4096); cm_apm_init(m->apm[1], 4096);
    const uint64_t step = 4278222805u;               /* as in cm.c, with more bits kept */
    uint64_t e = (uint64_t)1 << 32;
    for (int i = 0; i <= CM_ST_MAX; i++) {
        const uint32_t p = (uint32_t)(((uint64_t)1 << (32 + F_ONE)) / (((uint64_t)1 << 32) + e));
        m->cdf[CM_ST_MAX + i] = p;
        m->cdf[CM_ST_MAX - i] = (1u << F_ONE) - p;
        e = (e * step) >> 32;
    }
    for (int c = 0; c < MAXCH; c++)
        for (int k = 0; k < NLOG; k++)
            for (int i = 0; i < NERR; i++) m->size[c][k][i] = (i < 4 ? 8 : 4 << i / 2) * 128;
    cm_slots_init(&m->same[0][0], 4 * 4096); cm_slots_init(&m->rep[0][0], 2 * 64);
    cm_slots_init(&m->run[0][0], NCTX * 256); cm_slots_init(&m->filt[0][0], 3 * 64 * 8);
    for (int i = 0; i < 64; i++) for (int k = 0; k < 4; k++) m->ws[i][k] = CM_W_ONE / 3;
    m->nhist = 1;                                    /* zero is nowhere */
    m->left = ~(size_t)0;
    return m;
}

static int weights(pixc_t *m, int num) {
    if (m->w[num]) return 0;
    if (!(m->w[num] = malloc(NSETS * sizeof *m->w[num]))) return -1;
    for (int s = 0; s < NSETS; s++)
        for (int i = 0; i < SEL; i++)
            for (int k = 0; k < NIN8; k++) m->w[num][s][i][k] = k < NIN ? first_weights[num][k] : 0;
    return 0;
}

CM_INLINE int clip(int v, int top) { return v < 0 ? 0 : v > top ? top : v; }
CM_INLINE int med3(int a, int b, int c) {            /* c is the corner */
    const int mx = a > b ? a : b, mn = a < b ? a : b;
    return c >= mx ? mn : c <= mn ? mx : a + b - c;
}
CM_INLINE int qmag(uint32_t a) {                     /* two steps an octave */
    if (a < 4) return (int)a;
    const int l = 31 - __builtin_clz(a);
    return 2 * l + (int)(a >> (l - 1) & 1);
}

/* One decision from a few contexts. */
static int ask(pixc_t *m, cm_slot_t *const *s, int n, int32_t *w, int bit, int limit) {
    int32_t x[4];
    for (int k = 0; k < n; k++) x[k] = cm_slot_st(*s[k]) * m->trust[*s[k] & 255] / 4096;
    const int p = cm_squash(cm_dot(x, w, n));
    bit = cm_ac_code(m->ac, bit, (uint32_t)p);
    cm_train(w, x, n, ((bit ? 65535 : 0) - p) >> 3);
    for (int k = 0; k < n; k++) cm_slot_update(s[k], bit, limit);
    return bit;
}

/* ---------------- one value ---------------- */

typedef struct {
    int ch, bits, top;
    int indexed, palette;      /* numbers that stand for something; for colours, which are known */
    int deep;                  /* values of 16 bits, high byte first */
    uint32_t w;
    size_t   st;               /* from a value to the one above it */
    int      photo;            /* for code_photo */
    int      flat;             /* the pixel was thought to be like others, and is not */
    int      len;              /* how good the repeat was so far; 0: there is none */
    const uint8_t *from;       /* the pixel that followed there */
} img_t;

/* The values around, and what they make one expect. */
typedef struct {
    int W, N, NW, NE, WW, NN, NNE, NEE, NWW;
    int p1, p2, p3;            /* those of this pixel that are known, and the same nearby */
    int Wp, Np, NWp, NEp, Wq;
    uint32_t wW, wN, wNW, wNE, wNN;                      /* whole pixels */
    int pr[NPR], qk[NPR];      /* predictions in sixteenths, how wrong they were nearby */
    int pred, ip, qe;          /* all together */
    int bc, mu;
    int32_t f[OLS_MAX];
} near_t;

CM_INLINE void foretell(pixc_t *m, const img_t *g, near_t *v, const uint8_t *x, int c, const uint16_t *e, int d1, int d2, int d3) {
    const int ch = g->ch, top = g->top, W = v->W, N = v->N, NW = v->NW, NE = v->NE, p1 = v->p1, Wp = v->Wp, Np = v->Np;
    const size_t st = g->st;
    const ptrdiff_t left = ch * NPR, up = (ptrdiff_t)(st * NPR);
    cm_ols_t *ols = &m->ols[c];
    int32_t *f = v->f;
    const int mu = v->mu = (W + N + 1) >> 1;
    int n = 0, *pr = v->pr;
    f[n++] = W - mu; f[n++] = N - mu; f[n++] = NW - mu; f[n++] = NE - mu; f[n++] = v->WW - mu; f[n++] = v->NN - mu;
    f[n++] = v->NNE - mu; f[n++] = v->NEE - mu; f[n++] = v->NWW - mu;
    for (int k = d1; k <= c && k <= d2; k += d2 - d1) {
        const uint8_t *y = x - k;
        const int u = (y[-ch] + *(y - st) + 1) >> 1;
        f[n++] = y[0] - u; f[n++] = y[-ch] - u; f[n++] = *(y - st) - u; f[n++] = *(y - st - ch) - u; f[n++] = *(y - st + ch) - u;
    }
    if (c >= d3) { const uint8_t *y = x - d3; const int u = (y[-ch] + *(y - st) + 1) >> 1; f[n++] = y[0] - u; f[n++] = y[-ch] - u; }
    ols->n = n;
    int64_t q = cm_ols_predict(ols, f);
    q = mu * 16 + (q > 65535 ? 65535 : q < -65535 ? -65535 : q);
    pr[0] = clip((int)q, top * 16);
    pr[1] = med3(W, N, NW) * 16;
    pr[2] = clip(W + p1 - Wp, top) * 16;
    pr[3] = clip(N + p1 - Np, top) * 16;
    pr[4] = clip(med3(W - Wp, N - Np, NW - v->NWp) + p1, top) * 16;
    pr[5] = clip(W + ((NE - NW) >> 1), top) * 16;
    pr[6] = clip(N + NE - v->NNE, top) * 16;
    pr[7] = clip((W + NE + 1) / 2 + p1 - (Wp + v->NEp + 1) / 2, top) * 16;
    /* together, by how wrong each was nearby, squared */
    uint64_t sw = 0, sp = 0;
    uint32_t least = ~0u;
    for (int k = 0; k < NPR; k++) {
        const uint16_t *a = e + k;
        const uint32_t s = 2u * a[-left] + 2u * a[-up] + a[-up - left] + a[-up + left] + a[-2 * left] + 2;
        const uint64_t w = ((uint64_t)1 << 36) / ((uint64_t)s * s);
        sw += w; sp += w * (uint64_t)pr[k];
        v->qk[k] = qmag(s);
        if (s < least) least = s;
    }
    int pred = (int)((sp + sw / 2) / sw);
    const int qe = v->qe = qmag(least);
    /* a steady lean in a familiar situation gets taken out */
    const int bc = v->bc = (int)(cm_hash((uint32_t)((W > N) | (NW > N) << 1 | (NE > N) << 2 | (NW > W) << 3 | (p1 > Wp) << 4 | (p1 > Np) << 5),
                                         (uint32_t)(qe > 24 ? 24 : qe)) >> 22);
    if (m->bcnt[c][bc]) pred += m->bias[c][bc] / m->bcnt[c][bc];
    v->pred = clip(pred, top * 16);
    v->ip = (v->pred + 8) >> 4;
}

#define K(a, b, c, d) ((uint32_t)(a) | (uint32_t)(b) << 8 | (uint32_t)(c) << 16 | (uint32_t)(d) << 24)
#define DIFF(a, b) ((a) - (b) + 256)

CM_INLINE void contexts_of_value(uint32_t *cx, const near_t *v, int c, int top) {
    const int W = v->W, N = v->N, p1 = v->p1, *pr = v->pr;
    const uint32_t past = K(p1, v->p2, v->p3, c), wWN = cm_hash(v->wW, v->wN);
    const uint32_t t[NCTX] = {
        0, past, K(W, N, 0, 0), K(W, p1, 0, 0), K(clip(W + N - v->NW, top), p1, 0, 0), K(pr[2] >> 4, pr[3] >> 4, 0, 0),
        K(v->ip, pr[0] >> 4, 0, 0), K(pr[0] >> 4, v->qk[0], 0, 0), K(clip(2 * N - v->NN, top), 0, 0, 0) | (uint32_t)DIFF(p1, v->Np) << 8,
        K(clip(2 * W - v->WW, top), 0, 0, 0) | (uint32_t)DIFF(p1, v->Wp) << 8, K(pr[6] >> 4, pr[5] >> 4, 0, 0),
        cm_hash(v->wW, past), cm_hash(v->wN, past), cm_hash(wWN, past), cm_hash(wWN + v->wNE, past),
        cm_hash(wWN, cm_hash(v->wNW, v->wNE)) + past * 3, cm_hash(cm_hash(v->wN, v->wNN), past), cm_hash(cm_hash(v->wW, v->wNW), past),
        (uint32_t)v->ip | (uint32_t)DIFF(p1, v->Wp) << 8 | (uint32_t)DIFF(v->p2, v->Wq) << 17, cm_hash(K(pr[1] >> 4, pr[4] >> 4, 0, 0), (uint32_t)v->qe),
    };
    memcpy(cx, t, sizeof t);
}

CM_INLINE void contexts_of_index(uint32_t *cx, const near_t *v, const uint8_t *x, uint32_t col, int guess) {
    const int W = v->W, N = v->N, NW = v->NW, NE = v->NE, WW = v->WW, NN = v->NN, WWW = x[-3];
    const uint32_t four = K(W, N, NW, NE);
    const uint32_t t[NCTX] = {
        0, K(W, 0, 0, 0), K(W, N, 0, 0), K(W, N, NW, 0), four, K(N, NN, 0, 0), K(N, NE, 0, 0), K(N, NE, v->NEE, 0), K(W, NW, 0, 0), K(W, NE, 0, 0),
        cm_hash(four, K(WW, NN, 0, 0)), cm_hash(four, K(WW, NN, v->NEE, v->NWW)), guess ? K(v->ip, v->qe, 0, 0) : cm_hash(four, K(WW, 0, 0, 0)),
        cm_hash(four, K(NN, v->NNE, 0, 1)), K(NW, N, NE, 0), K(W, WW, N, NW), K(N, NN, NE, W), cm_hash(col, (uint32_t)W),
        cm_hash(K(W, WW, WWW, x[-4]), 0), K(W, N, W == WW, N == NN),
    };
    memcpy(cx, t, sizeof t);
}

/* How much of a palette lies below each number, by three measures: near the colour
 * to be expected, the same if it was common, and common. Returns how lively it is. */
CM_INLINE int colour_sums(const pixc_t *m, const near_t *v, int top, uint32_t sum[NCOL][257]) {
    const uint8_t *cw = m->rgb[v->W], *cn = m->rgb[v->N], *cq = m->rgb[v->NW], *ce = m->rgb[v->NE];
    int32_t want[4], far[256], act = 0;
    for (int j = 0; j < 4; j++) {
        want[j] = med3(cw[j], cn[j], cq[j]);
        act += iabs(cw[j] - cq[j]) + iabs(cn[j] - cq[j]) + iabs(cn[j] - ce[j]);
    }
    const int32_t wide = act / 8 + 2;
    for (int j = 0; j <= top; j++) {
        const uint8_t *q = m->rgb[j];
        far[j] = iabs(q[0] - want[0]) + iabs(q[1] - want[1]) + iabs(q[2] - want[2]) + iabs(q[3] - want[3]);
    }
    sum[0][0] = sum[1][0] = sum[2][0] = 0;
    for (int j = 0; j <= top; j++) {
        const uint32_t q = (uint32_t)(4096 / (far[j] + wide)), s = q * q / 16 + 1, o = m->often[j];
        sum[0][j + 1] = sum[0][j] + s;
        sum[1][j + 1] = sum[1][j] + s / 4 * (o > 255 ? 255 : o) / 16 + 1;
        sum[2][j + 1] = sum[2][j] + o * 16 + 1;
    }
    act = qmag((uint32_t)act);
    return act > 23 ? 23 : act;
}

/* Where the contexts look for four bits: the line of each; what value it saw last,
 * with a one in front, or 0; `seen` leads to how often that comes again. */
typedef struct {
    cm_slot_t *line[NCTX8], *head[NCTX8];
    int32_t   last[NCTX8], seen[NCTX8];
    uint32_t  h[NCTX];         /* what they are found by: memory is slow, so it is told early */
    cm_slot_t now[NCTX8], run[NCTX8];    /* for the bit under way: the slot in each line, how often it comes again */
} say_t;

CM_INLINE void call_lines(const pixc_t *m, const say_t *y) {
    for (int k = 0; k < NCTX; k++) __builtin_prefetch(m->slot + (size_t)((y->h[k] * 0x9E3779B1u >> 7) & (m->lines - 1)) * 16);
}
CM_INLINE void find_lines(pixc_t *m, say_t *y, int first, int bits) {
    for (int k = 0; k < NCTX; k++) y->line[k] = cm_line(m->slot, m->lines, y->h[k] * 0x9E3779B1u >> 7, y->h[k]);
    if (!first) return;
    for (int k = 0; k < NCTX; k++) {
        y->head[k] = y->line[k];
        const uint32_t hd = y->head[k][0];
        const int n = (int)(hd >> 8 & 255);
        y->last[k] = n ? (int)(hd & 255) | 1 << bits : 0;    /* 0 never fits */
        y->seen[k] = (n > 31 ? 31 : n) * 8;
    }
}

/* The three views of all contexts, for the bit with b below it; the plain C and the
 * other do the same. Two contexts may share a line: then what the later one learns
 * stays, which is why all are read before any is written. */
CM_INLINE int views_c(const pixc_t *m, say_t *y, int node, int b, int c0, int32_t *x) {
    int sure = 0;
    for (int k = 0; k < NCTX; k++) {
        const cm_slot_t s = y->now[k] = y->line[k][node];
        const int t = m->trust[s & 255], v = cm_slot_st(y->run[k] = m->run[k][y->seen[k] + b]);
        x[k] = cm_slot_st(s) * t / 4096;
        x[NCTX + k] = (((int32_t)(s >> 16) - 32768) / 64) * t / 4096;
        x[2 * NCTX + k] = y->last[k] >> (b + 1) != c0 ? 0 : y->last[k] >> b & 1 ? v : -v;
        sure += (s & 255) != 0 && k >= WHOLE && k < WHOLE + 5;
    }
    return sure;
}
CM_INLINE void learn_c(pixc_t *m, const say_t *y, int node, int b, int c0, int bit, int32_t *const *w, const int32_t *x, const int32_t *err) {
    for (int i = 0; i < NSETS; i++) if (!cm_idle(err[i])) cm_train(w[i], x, NIN8, err[i]);
    for (int k = 0; k < NCTX; k++) { cm_slot_t s = y->now[k]; cm_slot_update(&s, bit, 250); y->line[k][node] = s; }
    for (int k = 0; k < NCTX; k++)
        if (y->last[k] >> (b + 1) == c0) cm_slot_update(&m->run[k][y->seen[k] + b], bit == (y->last[k] >> b & 1), 1000);
}
/* The distributions as inputs. All a bit chooses between is the interval from lo to
 * hi: how much of it lies above `mid`? F0 and F1 are the functions at its ends, Fm
 * gets that in the middle. A little is spread evenly. */
typedef struct { int32_t at[NLOG4]; double byd[NLOG4]; int64_t by[NLOG4]; uint32_t F0[NLOG4], F1[NLOG4], Fm[NLOG4]; } lies_t;
CM_INLINE void lies_c(const pixc_t *m, lies_t *g, int lo, int mid, int hi, int32_t *x) {
    for (int k = 0; k < NLOG; k++) {
        int64_t z = ((int64_t)(mid * 16 - 8 - g->at[k]) * g->by[k]) >> 16;
        z = z > CM_ST_MAX ? CM_ST_MAX : z < -CM_ST_MAX ? -CM_ST_MAX : z;
        const uint32_t f = g->Fm[k] = m->cdf[z + CM_ST_MAX];
        const uint32_t a = (f > g->F0[k] ? f - g->F0[k] : 0) + (uint32_t)(mid - lo) * 64;
        const uint32_t d = (g->F1[k] > f ? g->F1[k] - f : 0) + (uint32_t)(hi - mid) * 64;
        x[k] = cm_stretch_tab[((uint64_t)d << 15) / (a + d)];
    }
}
#ifdef CM_AVX2
/* The same in doubles, which hold all of it: the products stay below 2^53, and a
 * quotient that is not whole is farther from the next whole number than rounding
 * could move it. */
CM_V void lies_v(const pixc_t *m, lies_t *g, int lo, int mid, int hi, int32_t *x) {
    const __m128i below = _mm_set1_epi32((mid - lo) * 64), above = _mm_set1_epi32((hi - mid) * 64);
    const __m128i place = _mm_set1_epi32(mid * 16 - 8), zero = _mm_setzero_si128();
    const __m256d top = _mm256_set1_pd(CM_ST_MAX), low = _mm256_set1_pd(-CM_ST_MAX);
    for (int k = 0; k < NLOG4; k += 4) {
        const __m256d from = _mm256_cvtepi32_pd(_mm_sub_epi32(place, _mm_loadu_si128((const __m128i *)(g->at + k))));
        __m256d z = _mm256_floor_pd(_mm256_mul_pd(_mm256_mul_pd(from, _mm256_loadu_pd(g->byd + k)), _mm256_set1_pd(1.0 / 65536)));
        int32_t i[4];
        _mm_storeu_si128((__m128i *)i, _mm256_cvttpd_epi32(_mm256_max_pd(_mm256_min_pd(z, top), low)));
        const uint32_t *cdf = m->cdf + CM_ST_MAX;
        const __m128i f = _mm_setr_epi32((int)cdf[i[0]], (int)cdf[i[1]], (int)cdf[i[2]], (int)cdf[i[3]]);
        const __m128i f0 = _mm_loadu_si128((const __m128i *)(g->F0 + k)), f1 = _mm_loadu_si128((const __m128i *)(g->F1 + k));
        _mm_storeu_si128((__m128i *)(g->Fm + k), f);
        const __m128i a = _mm_add_epi32(_mm_max_epi32(_mm_sub_epi32(f, f0), zero), below);
        const __m128i d = _mm_add_epi32(_mm_max_epi32(_mm_sub_epi32(f1, f), zero), above);
        const __m256d q = _mm256_div_pd(_mm256_mul_pd(_mm256_cvtepi32_pd(d), _mm256_set1_pd(32768)), _mm256_cvtepi32_pd(_mm_add_epi32(a, d)));
        _mm_storeu_si128((__m128i *)i, _mm256_cvttpd_epi32(q));
        for (int j = 0; j < 4 && k + j < NLOG; j++) x[k + j] = cm_stretch_tab[i[j]];
    }
}
CM_V int views_v(const pixc_t *m, say_t *y, int node, int b, int c0, int32_t *x) {
    int32_t st[NCTX8] = {0}, tr[NCTX8] = {0}, rs[NCTX8] = {0};
    cm_slot_t *s = y->now;
    int sure = 0;
    for (int k = 0; k < NCTX; k++) {
        const cm_slot_t v = y->line[k][node];
        s[k] = v; st[k] = cm_slot_st(v); tr[k] = m->trust[v & 255];
        rs[k] = cm_slot_st(y->run[k] = m->run[k][y->seen[k] + b]);
    }
    for (int k = WHOLE; k < WHOLE + 5; k++) sure += (s[k] & 255) != 0;
    const __m256i zero = _mm256_setzero_si256();
    const __m128i by = _mm_cvtsi32_si128(b + 1), one = _mm_cvtsi32_si128(b);
    __m256i v1[NCTX8 / 8], v2[NCTX8 / 8];
    for (int j = 0; j < NCTX8 / 8; j++) {
        const __m256i t = v_load(tr + 8 * j), p = _mm256_sub_epi32(_mm256_srli_epi32(v_load(s + 8 * j), 16), _mm256_set1_epi32(32768));
        v_store(x + 8 * j, v_div(_mm256_mullo_epi32(v_load(st + 8 * j), t), 12));
        v1[j] = v_div(_mm256_mullo_epi32(v_div(p, 6), t), 12);
        const __m256i rb = v_load(y->last + 8 * j), r = v_load(rs + 8 * j);
        const __m256i fit = _mm256_cmpeq_epi32(_mm256_srl_epi32(rb, by), _mm256_set1_epi32(c0));
        const __m256i no = _mm256_cmpeq_epi32(_mm256_and_si256(_mm256_srl_epi32(rb, one), _mm256_set1_epi32(1)), zero);
        v2[j] = _mm256_and_si256(fit, _mm256_sub_epi32(_mm256_xor_si256(r, no), no));
    }
    for (int j = 0; j < NCTX8 / 8; j++) v_store(x + NCTX + 8 * j, v1[j]);
    for (int j = 0; j < NCTX8 / 8; j++) v_store(x + 2 * NCTX + 8 * j, v2[j]);
    return sure;
}
/* Whether two of the vectors that say what comes again are all zero, as they mostly
 * are where little does. Then nothing is summed and nothing learned there. */
#define REP8 (2 * NCTX)
CM_VI int again_v(const int32_t *x) {
    const __m256i v = _mm256_or_si256(v_load(x + REP8), v_load(x + REP8 + 8));
    return !_mm256_testz_si256(v, v);
}
CM_V void sums_v(const int32_t *x, int32_t *const *w, int32_t *o) {
    const int again = again_v(x);
    for (int s = 0; s < NSETS; s++) {
        __m256i a = _mm256_setzero_si256();
        for (int i = 0; i < REP8; i += 8) a = _mm256_add_epi32(a, v_part(x + i, w[s] + i));
        if (again) a = _mm256_add_epi32(a, _mm256_add_epi32(v_part(x + REP8, w[s] + REP8), v_part(x + REP8 + 8, w[s] + REP8 + 8)));
        for (int i = REP8 + 16; i < NIN8; i += 8) a = _mm256_add_epi32(a, v_part(x + i, w[s] + i));
        o[s] = v_st(v_sum(a));
    }
}
/* v_train for |err| < 2^14, where x * 2 err fits in what multiplies sixteen at a
 * time: (x * 2 err + 2^14) >> 15 is the same number. x2 holds two inputs a lane. */
CM_VI void train_two(int32_t *w, const __m256i *x2, int i, __m256i e2) {
    const __m256i top = _mm256_set1_epi32(CM_W_MAX), low = _mm256_set1_epi32(-CM_W_MAX);
    const __m256i d = _mm256_mulhrs_epi16(x2[i / 16], e2);
    const __m256i a = _mm256_add_epi32(v_load(w + i), _mm256_madd_epi16(d, _mm256_set1_epi32(1)));
    const __m256i b = _mm256_add_epi32(v_load(w + i + 8), _mm256_srai_epi32(d, 16));
    v_store(w + i, _mm256_max_epi32(_mm256_min_epi32(a, top), low));
    v_store(w + i + 8, _mm256_max_epi32(_mm256_min_epi32(b, top), low));
}
CM_V void learn_v(pixc_t *m, const say_t *y, int node, int b, int c0, int bit, int32_t *const *w, const int32_t *x, const int32_t *err) {
    const int again = again_v(x);
    __m256i x2[NIN8 / 16];
    for (int i = 0; i < NIN8; i += 16) x2[i / 16] = _mm256_blend_epi16(v_load(x + i), _mm256_slli_epi32(v_load(x + i + 8), 16), 0xAA);
    for (int s = 0; s < NSETS; s++) {
        const int32_t e = err[s];
        if (cm_idle(e)) continue;
        if (e >= 1 << 14 || e <= -(1 << 14)) { v_train(w[s], x, NIN8, e); continue; }
        const __m256i e2 = _mm256_set1_epi16((int16_t)(2 * e));
        train_two(w[s], x2, 0, e2); train_two(w[s], x2, 16, e2); train_two(w[s], x2, 64, e2);
        if (again) { train_two(w[s], x2, 32, e2); train_two(w[s], x2, 48, e2); }
        else { v_train(w[s] + 32, x + 32, 8, e); v_train(w[s] + 56, x + 56, 8, e); }
    }
    const __m256i none = _mm256_setzero_si256(), one = _mm256_set1_epi32(1), n = _mm256_set1_epi32(1023);
    const __m128i by = _mm_cvtsi32_si128(b + 1), here = _mm_cvtsi32_si128(b);
    cm_slot_t s[NCTX8], r[NCTX8];
    for (int j = 0; j < NCTX8; j += 8) {
        const __m256i was = v_load(y->now + j), rep = v_load(y->run + j), last = v_load(y->last + j);
        v_store(s + j, v_update(was, v_rate(_mm256_and_si256(was, n)), bit, _mm256_set1_epi32(250)));
        /* where the last value fits so far: did it come again? */
        const __m256i fit = _mm256_cmpeq_epi32(_mm256_srl_epi32(last, by), _mm256_set1_epi32(c0));
        const __m256i yes = _mm256_cmpeq_epi32(_mm256_and_si256(_mm256_srl_epi32(last, here), one), bit ? one : none);
        const __m256i rate = v_rate(_mm256_and_si256(rep, n)), most = _mm256_set1_epi32(1000);
        /* up is down for the distance to the top, which is what all but the count turns into */
        const __m256i turn = _mm256_and_si256(yes, _mm256_set1_epi32(-1024));
        const __m256i to = _mm256_xor_si256(v_update(_mm256_xor_si256(rep, turn), rate, 0, most), turn);
        v_store(r + j, _mm256_blendv_epi8(rep, to, fit));
    }
    for (int k = 0; k < NCTX; k++) { y->line[k][node] = s[k]; m->run[k][y->seen[k] + b] = r[k]; }
}
#endif

/* What a value tells about the predictions of it. */
CM_INLINE void settle(pixc_t *m, const lies_t *li, const near_t *v, int c, const int *qs, uint16_t *e, int got) {
    for (int k = 0; k < NPR; k++) e[k] = (uint16_t)iabs(got * 16 - v->pr[k]);
    for (int k = 0; k < NLOG; k++) {
        uint8_t *n = &m->seen[c][k][qs[k]];
        int32_t *s = &m->size[c][k][qs[k]];
        *s += (iabs(got * 16 - li->at[k]) * 256 - *s) * 2 / (2 * *n + 3);
        *n += *n < 64;
    }
    cm_ols_t *ols = &m->ols[c];
    cm_ols_add(ols, v->f, got - v->mu, 8);
    if (++ols->tick >= 8) { ols->tick = 0; cm_ols_solve(ols, 11); }
    m->bias[c][v->bc] += got * 16 - v->pred;
    if (++m->bcnt[c][v->bc] == 64) { m->bcnt[c][v->bc] = 32; m->bias[c][v->bc] /= 2; }
}

/* Codes value c of pixel `col`, which goes to *x, or decodes and returns it. */
CM_HOT
static int code_value(pixc_t *m, const img_t *g, const uint8_t *x, uint32_t col, int c, int value) {
    const int ch = g->ch, top = g->top, bits = g->bits;
    const size_t st = g->st;
    const uint8_t *px = x - c;                           /* the first value of the pixel */
    const int num = !g->indexed, guess = num || (g->palette && top > 15);
    /* those of this pixel that are known; of 16 bits, the high bytes tell more */
    const int low = g->deep & c, d1 = !g->deep || low ? 1 : 2, d2 = !g->deep || low ? 2 : 4, d3 = !g->deep ? 3 : low ? 4 : 1;
    const int cs = g->deep ? (c > 1) + 2 * low : c;      /* four sorts of value */
    near_t v;
    memset(&v, 0, sizeof v);
    v.W = x[-ch]; v.N = *(x - st); v.NW = *(x - st - ch); v.NE = *(x - st + ch); v.WW = x[-2 * ch]; v.NN = *(x - 2 * st);
    v.NNE = *(x - 2 * st + ch); v.NEE = *(x - st + 2 * ch); v.NWW = *(x - st - 2 * ch);
    if (c >= d1) { v.p1 = x[-d1]; v.Wp = x[-d1 - ch]; v.Np = *(x - st - d1); v.NWp = *(x - st - ch - d1); v.NEp = *(x - st + ch - d1); }
    if (c >= d2) { v.p2 = x[-d2]; v.Wq = x[-d2 - ch]; }
    if (c >= d3) v.p3 = x[-d3];
    v.wW = whole(px - ch, ch); v.wN = whole(px - st, ch); v.wNW = whole(px - st - ch, ch); v.wNE = whole(px - st + ch, ch);
    v.wNN = whole(px - 2 * st, ch);
    uint16_t *e = m->err + (st + (size_t)(col + PAD) * (size_t)ch + (size_t)c) * NPR;

    if (guess) foretell(m, g, &v, x, c, e, d1, d2, d3);
    uint32_t cx[NCTX], sum[NCOL][257];
    say_t y;
    memset(&y, 0, sizeof y);
    if (num) contexts_of_value(cx, &v, c, top); else contexts_of_index(cx, &v, x, col, guess);
    for (int k = 0; k < NCTX; k++) cx[k] = y.h[k] = cm_hash(cx[k], (uint32_t)(k * 16 + c + num * 8) * 0x3D4D51CBu + 1);
    call_lines(m, &y);
    const int lively = g->palette ? colour_sums(m, &v, top, sum) : 0;

    /* where the distributions lie, and how wide they are */
    int qs[NLOG];
    lies_t li;
    memset(&li, 0, sizeof li);
    for (int k = 0; k < NLOG && guess; k++) {
        li.at[k] = k < NPR ? v.pr[k] : v.pred;
        qs[k] = k < NPR ? v.qk[k] : k == NPR ? v.qe : qmag((uint32_t)(iabs(v.W - v.NW) + iabs(v.N - v.NW) + iabs(v.N - v.NE) + iabs(v.W - v.WW)) * 4);
        if (qs[k] >= NERR) qs[k] = NERR - 1;
        li.byd[k] = (double)(li.by[k] = ((int64_t)1 << 32) / (m->size[c][k][qs[k]] * 3 / 4 + 128));      /* the mean error is 2 ln 2 times the scale */
    }
    const int ml = g->len > 31 ? 31 : g->len, want = g->len ? g->from[c] : 0;
    int good = g->len > 0;                               /* so far in this pixel */
    for (int k = 0; k < c; k++) good &= g->from[k] == px[k];
    const int same = (v.W == v.N) + 2 * (v.N == v.NE) + 4 * (v.W == v.NW) + 8 * (v.wW == v.wN) + 16 * (v.wN == v.wNE);
    const int rate = 3 + (int)((uint64_t)13 * 32768 / (32768 + (uint64_t)m->done));     /* learns faster at first */
    m->done += m->done < 1u << 30;

    int c0 = 1, lo = 0, hi = top + 1;
    for (int k = 0; k < NLOG4; k++) li.F1[k] = 1u << F_ONE;
    for (int b = bits - 1, i = 0; b >= 0; b--, i++) {
        if (i == 0 || i == 4) find_lines(m, &y, !i, bits);
        const int node = i < 4 ? c0 : (c0 & ((1 << (i - 4)) - 1)) | 1 << (i - 4), mid = (lo + hi) >> 1;
        int32_t in[NIN8 + 8];
        int sure;
#ifdef CM_AVX2
        if (cm_avx2) sure = views_v(m, &y, node, b, c0, in);
        else
#endif
        sure = views_c(m, &y, node, b, c0, in);
        if (!guess) memset(in + AT_LOG, 0, NLOG * sizeof *in);
#ifdef CM_AVX2
        else if (cm_avx2) lies_v(m, &li, lo, mid, hi, in + AT_LOG);
#endif
        else lies_c(m, &li, lo, mid, hi, in + AT_LOG);
        for (int k = 0; k < NCOL; k++) {
            const uint32_t *q = sum[k];
            in[AT_COL + k] = g->palette ? cm_stretch_tab[((uint64_t)(q[hi] - q[mid]) * 32767 + 16384) / (q[hi] - q[lo] + 1)] : 0;
        }
        const int eb = want >> b & 1, on = good && (want >> (b + 1) | 1 << i) == c0;
        cm_slot_t *rs = &m->rep[c > 0][ml];
        const int sv = on ? cm_slot_st(*rs) : 0;
        in[AT_REP] = eb ? sv : -sv;
        in[AT_REP + 1] = !on ? 0 : eb ? 256 : -256;
        in[AT_REP + 2] = 256;
        for (int k = NIN; k < NIN8; k++) in[k] = 0;

        const int cb = cs * 8 + i;                       /* 0..31 */
        const int sel[NSETS] = {
            cs * 256 + c0 % 256, cb * 40 + (v.qe > 39 ? 39 : v.qe), (on ? 1 + ml : 0) * 32 + cb, same * 32 + cb,
            sure * 64 + (g->flat ? 32 : 0) + cb, num ? cb * 32 + (v.qk[0] > 31 ? 31 : v.qk[0]) : g->palette ? lively * 8 + i : v.W,
        };
        int32_t o[NSETS], err[NSETS], *w[NSETS];
        for (int s = 0; s < NSETS; s++) w[s] = m->w[num][s][sel[s]];
#ifdef CM_AVX2
        if (cm_avx2) sums_v(in, w, o);
        else
#endif
        for (int s = 0; s < NSETS; s++) o[s] = cm_dot(in, w[s], NIN8);
        int32_t *wf = m->wf[num][sel[0]];
        const int mix = cm_dot(o, wf, NSETS), p = cm_squash(mix);
        cm_apm_t a0, a1;
        const int q0 = cm_apm_p(&a0, m->apm[0], mix, cs * 1024 + (c0 % 256) * 4 + (on ? 1 + eb : 0));
        const int q1 = cm_apm_p(&a1, m->apm[1], mix, (int)(cm_hash((uint32_t)(c0 | c << 8), num ? (uint32_t)(v.pred >> 4) : v.wW) >> 20));
        const int pf = (2 * p + q0 + q1 + 2) >> 2;
        const int bit = cm_ac_code(m->ac, value >> b & 1, (uint32_t)(pf < 1 ? 1 : pf > 65535 ? 65535 : pf)), t = bit ? 65535 : 0;

        if (i == 3 && b) {
            for (int k = 0; k < NCTX; k++) y.h[k] = cm_hash(cx[k], (uint32_t)(c0 * 2 + bit));
            call_lines(m, &y);
        }
        for (int s = 0; s < NSETS; s++) err[s] = (t - cm_squash(o[s])) * rate / 16;
        cm_train(wf, o, NSETS, (t - p) >> 4);
        cm_apm_update(&a0, bit, 6); cm_apm_update(&a1, bit, 6);
#ifdef CM_AVX2
        if (cm_avx2) learn_v(m, &y, node, b, c0, bit, w, in, err);
        else
#endif
        learn_c(m, &y, node, b, c0, bit, w, in, err);
        if (on) cm_slot_update(rs, bit == eb, 250);
        if (bit) { lo = mid; memcpy(li.F0, li.Fm, sizeof li.F0); } else { hi = mid; memcpy(li.F1, li.Fm, sizeof li.F1); }
        c0 = c0 * 2 + bit;
    }
    const int got = c0 & top;
    for (int k = 0; k < NCTX; k++) cm_line_seen(y.head[k], (uint32_t)got);
    if (g->palette && ++m->often[got] >> 15) for (int k = 0; k < 256; k++) m->often[k] /= 2;
    if (guess) settle(m, &li, &v, c, qs, e, got);
    return got;
}

#include "pix_photo.h"

/* ---------------- rows ---------------- */

/* What libpng picks: the least sum of the differences, taken as signed. */
static int likely_filter(const uint8_t *x, const uint8_t *up, size_t n, size_t unit) {
    uint64_t best = 0; int arg = 0;
    for (int k = 0; k < 5; k++) {
        uint64_t s = 0;
        for (size_t i = 0; i < n; i++) { int d = (uint8_t)(x[i] - filtered(k, x, up, i, unit)); s += (uint64_t)(d < 128 ? d : 256 - d); }
        if (!k || s < best) { best = s; arg = k; }
    }
    return arg;
}

static int code_filter(pixc_t *m, int v, int guess, int before, int right) {
    int node = 1;
    for (int b = 2; b >= 0; b--) {
        cm_slot_t *s[3] = {&m->filt[0][(guess * 2 + right) * 8 + node], &m->filt[1][(guess * 5 + before) * 8 + node], &m->filt[2][before * 8 + node]};
        node = node * 2 + ask(m, s, 3, m->ws[48 + node], v >> b & 1, 60);
    }
    return node & 7;
}

/* Room for an image behind the others; returns its first value. */
static uint8_t *begin(pixc_t *m, img_t *g, size_t h) {
    g->top = (1 << g->bits) - 1;
    g->st = ((size_t)g->w + 2 * PAD) * (size_t)g->ch;
    const size_t room = g->st * (h + 2) + 64;
    if (g->photo ? !m->photo && !(m->photo = photo_new(m->total)) : weights(m, !g->indexed)) return NULL;
    if (!g->photo && !m->slot) m->slot = line_up(m->room = cm_slots_new(((size_t)m->lines + 1) * 16));
    if (!g->photo && !m->slot) return NULL;
    if (!m->hist || m->cap - m->nhist < room) {
        size_t cap = m->nhist + room + m->nhist / 2;
        uint8_t *q = realloc(m->hist, cap);
        if (!q) return NULL;
        m->hist = q; m->cap = cap;
    }
    uint8_t *base = m->hist + m->nhist;
    memset(base, 0, room);
    m->nhist += room;
    free(m->err);
    m->err = calloc(g->st * NPR * 2, sizeof *m->err);
    return m->err ? base + 2 * g->st + (size_t)(PAD * g->ch) : NULL;
}

/* The values from x on, of row y. */
static int code_row(pixc_t *m, img_t *g, uint8_t *x, uint32_t y) {
    const size_t ch = (size_t)g->ch, w = g->w, st = g->st, es = st * NPR;
    size_t mat = 0;
    int mlen = 0;
    uint32_t since = 0;
    /* outside, the nearest pixel comes again */
    if (y) for (size_t k = 0; k < PAD; k++) memcpy(x - st + (w + k) * ch, x - st + (w - 1) * ch, ch);
    for (size_t k = 1; k <= PAD; k++) memcpy(x - k * ch, x - st, ch);
    memcpy(m->err, m->err + es, es * sizeof *m->err);
    for (size_t z = 0; z < PAD; z++) {
        memcpy(m->err + es + z * ch * NPR, m->err + PAD * ch * NPR, ch * NPR * sizeof *m->err);
        memcpy(m->err + (w + PAD + z) * ch * NPR, m->err + (w + PAD - 1) * ch * NPR, ch * NPR * sizeof *m->err);
    }
    for (uint32_t i = 0; i < w; i++, x += ch) {
        const uint32_t wW = whole(x - ch, g->ch), wN = whole(x - st, g->ch), wNW = whole(x - st - ch, g->ch), wNE = whole(x - st + ch, g->ch);
        const uint32_t wWW = whole(x - 2 * ch, g->ch), wNN = whole(x - 2 * st, g->ch), wNEE = whole(x - st + 2 * ch, g->ch);
        const uint32_t h = cm_hash(cm_hash(cm_hash(wW, wN), cm_hash(wNW, wNE)), cm_hash(cm_hash(wWW, wNN), wNEE + (uint32_t)ch)) >> (32 - m->mbits);
        if (!mlen) mat = m->mtab[h];
        m->mtab[h] = (uint32_t)(x - m->hist);
        const uint8_t *from = m->hist + mat;
        g->from = from; g->len = mat ? mlen + 1 : 0; g->flat = 0;
        int done = 0;
        const int flat = wW == wN && wN == wNE && wW == wNW, rep = !flat && mat && mlen > 15;
        if (flat || rep) {
            /* one decision for the pixel as a whole */
            const uint8_t *like = flat ? x - ch : from;
            const int run = since > 255 ? 15 : since ? 32 - __builtin_clz(since) : 0;
            const int far = (wWW == wW) + 2 * (wNN == wN) + 4 * (wNEE == wN) + 8 * rep, agree = !mat ? 0 : 1 + !memcmp(from, like, ch);
            cm_slot_t *sl[4] = {
                &m->same[0][far * 16 + run],
                &m->same[1][(rep * 3 + agree) * 64 + (mlen > 255 ? 63 : mlen > 31 ? 32 + mlen / 8 : mlen)],
                &m->same[2][cm_hash(wW, (uint32_t)far) >> 20],
                &m->same[3][cm_hash(cm_hash(wW, (uint32_t)run), (uint32_t)(far + 16 * agree)) >> 20],
            };
            done = ask(m, sl, 4, m->ws[far * 2 + (agree == 2)], !memcmp(x, like, ch), 250);
            if (done) { memcpy(x, like, ch); since++; }
            else { g->flat = 1; since = 0; }
        }
        if (!done) {
            if (m->left < ch) return -1;
            m->left -= ch;
            for (int c = 0; c < g->ch; c++) x[c] = (uint8_t)(g->photo ? code_photo(m, g, x + c, i, c, x[c]) : code_value(m, g, x + c, i, c, x[c]));
        } else memset(m->err + es + (i + PAD) * ch * NPR, 0, ch * NPR * sizeof *m->err);
        if (mat) {
            if (!memcmp(x, from, ch)) { mlen += mlen < 65535; mat += ch; }
            else mlen = 0;
        }
    }
    return m->ac->overflow ? -1 : 0;
}

/* The values of a pixel that tell most about the others come first. */
static const uint8_t order[5][4] = {{0}, {0}, {1, 0}, {1, 0, 2}, {3, 1, 0, 2}};

void pixc_alpha(pixc_t *m, const uint8_t *a, size_t n) {
    for (size_t i = 0; i < 256; i++) m->rgb[i][3] = i < n ? a[i] : 255;
}

void pixc_colours(pixc_t *m, const uint8_t *rgb, size_t n) {
    memset(m->rgb, 0, sizeof m->rgb); m->colours = (int)(n > 256 ? 256 : n);
    for (size_t i = 0; i < 3 * (size_t)m->colours; i++) m->rgb[i / 3][i % 3] = rgb[i];
    pixc_alpha(m, NULL, 0);
}

int pixc_palette(pixc_t *m, cm_ac_t *ac, uint8_t *rgb, size_t n) {
    img_t g = {0};
    uint8_t *x;
    g.ch = 3; g.bits = 8; g.w = (uint32_t)n; m->ac = ac;
    if (!n || !(x = begin(m, &g, 1))) return -1;
    if (!ac->dec) for (size_t i = 0; i < 3 * n; i++) x[i] = rgb[i / 3 * 3 + order[3][i % 3]];
    if (code_row(m, &g, x, 0)) return -1;
    if (ac->dec) for (size_t i = 0; i < 3 * n; i++) rgb[i / 3 * 3 + order[3][i % 3]] = x[i];
    pixc_colours(m, rgb, n);
    return 0;
}

/* Puts the colours in order, for neighbours to be alike. */
static void arrange(pixc_t *m, int n) {
    int key[256];
    uint8_t was[256][4];
    memcpy(was, m->rgb, sizeof was);
    for (int i = 0; i < 256; i++) {
        const uint8_t *c = was[i];
        key[i] = i < m->colours ? (c[0] * 5 + c[1] * 2 + c[2]) * c[3] / 8 + c[3] * 255 : 1 << 30;      /* green, red, blue */
        int j = i < n ? i : n;
        if (i < n) {
            for (; j && key[m->name[j - 1]] > key[i]; j--) m->name[j] = m->name[j - 1];
            m->name[j] = (uint8_t)i;
        }
    }
    for (int i = 0; i < n; i++) { m->place[m->name[i]] = (uint8_t)i; memcpy(m->rgb[i], was[m->name[i]], 4); }
}

int pixc_code(pixc_t *m, cm_ac_t *ac, const pix_shape_t *s, uint8_t *rows) {
    const size_t row = pix_row(s), n = row - 1, w = s->w;
    if (!row) return -1;
    const int dec = ac->dec, chan = channels(s->type), wide = s->bits == 16 ? 2 : 1, bits = s->bits;
    img_t g = {0};
    g.ch = chan * wide; g.bits = bits < 8 ? bits : 8; g.deep = wide - 1; g.indexed = s->type == 3 || bits < 8; g.w = s->w;
    g.palette = s->type == 3 && m->colours > 2;
    g.photo = s->photo && !g.indexed;
    memset(m->often, 0, sizeof m->often);
    if (g.palette) arrange(m, 1 << g.bits);
    const size_t ch = (size_t)g.ch, unit = bits < 8 ? 1 : ch;
    size_t to[MAXCH] = {0};                              /* where each value has its place in the file */
    for (int c = 0; c < g.ch; c++) to[c] = (size_t)(order[chan][c / wide] * wide + c % wide);
    m->ac = ac;
    uint8_t *raw = malloc(n * 2), *x = begin(m, &g, s->h);
    int before = 0, right = 1, rc = -1;
    if (!raw || !x) goto out;
    for (uint32_t y = 0; y < s->h; y++, x += g.st) {
        uint8_t *in = rows + (size_t)y * row, *cur = raw + (y & 1) * n, *up = y ? raw + (~y & 1) * n : NULL;
        if (!dec) {
            for (size_t i = 0; i < n; i++) cur[i] = (uint8_t)(in[i + 1] + filtered(in[0], cur, up, i, unit));
            if (bits < 8) for (size_t i = 0; i < w; i++) x[i] = (uint8_t)(cur[i * (size_t)bits / 8] >> (8 - bits - (int)(i * (size_t)bits % 8)) & g.top);
            else for (size_t i = 0; i < n; i++) x[i] = cur[i / ch * ch + to[i % ch]];
            if (g.palette) for (size_t i = 0; i < w; i++) x[i] = m->place[x[i]];
        }
        if (code_row(m, &g, x, y)) goto out;
        if (dec && g.palette) {                          /* the filter of what comes next needs the row as it is in the file */
            memset(cur, 0, n);
            for (size_t i = 0; i < w; i++) cur[i * (size_t)bits / 8] |= (uint8_t)(m->name[x[i]] << (8 - bits - (int)(i * (size_t)bits % 8)));
        } else if (dec && bits < 8) {
            memset(cur, 0, n);
            for (size_t i = 0; i < w; i++) cur[i * (size_t)bits / 8] |= (uint8_t)(x[i] << (8 - bits - (int)(i * (size_t)bits % 8)));
        } else if (dec) for (size_t i = 0; i < n; i++) cur[i / ch * ch + to[i % ch]] = x[i];
        const int guess = likely_filter(cur, up, n, unit), k = code_filter(m, in[0], guess, before, right);
        if (k > 4) goto out;
        right = k == guess; before = k;
        if (dec) {
            in[0] = (uint8_t)k;
            for (size_t i = 0; i < n; i++) in[i + 1] = (uint8_t)(cur[i] - filtered(k, cur, up, i, unit));
        }
    }
    rc = 0;
out:
    free(raw);
    return rc;
}
