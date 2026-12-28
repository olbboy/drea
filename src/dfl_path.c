/* dfl_path.c — see dfl_path.h. */
#include "dfl_path.h"
#include "cm.h"
#include <stdlib.h>
#include <string.h>

#define FINE  64                            /* parts of a bit, for DPT_FINE */
#define DEPTH 512                           /* earlier places looked at */
#define MATCHES ((size_t)16 << 20)          /* kept for a block; what comes after goes without */
#define KEPT  ((size_t)4 << 20)             /* and of the blocks before it, more or less */
#define RING  65535                         /* places remembered, less one */

struct dpt {
    const uint8_t *p;                       /* the stream's data */
    size_t    n, pos;
    uint32_t  wsize;
    const uint8_t *s;                       /* the block */
    size_t    len, cap;
    int       keep;                         /* what was found for the blocks before is still there */
    size_t    found, nat, nmatch;           /* bytes searched; all that is kept in these two: */
    uint32_t *ats, *matches;
    size_t    acap;
    int       take;                         /* matches longer than this are not weighed */
    int       rule, unit;                   /* parts of a bit that costs are in */
    const uint32_t *at;                     /* in `ats`: where in `match` those of a place begin */
    const uint32_t *match;                  /* in `matches`: length | distance - 1 << 16, both growing */
    size_t    mcap;
    int32_t  *rest, *sofar;                 /* bits from a place to the end, from the start to it */
    int32_t  *came;                         /* the path from the front: last step to, */
    uint16_t *go;                           /* and next step from */
    int32_t   lit[256], ln[259], dst[DFL_DIST];
    int32_t   head[1 << 16], son[RING + 1][2];
};

dpt_t *dpt_new(void) { return calloc(1, sizeof(dpt_t)); }

void dpt_free(dpt_t *d) {
    if (!d) return;
    free(d->ats); free(d->matches); free(d->rest); free(d->sofar); free(d->came); free(d->go);
    free(d);
}

static int grow(void *pp, size_t n, size_t size) {
    void **p = pp, *q = realloc(*p, n * size);
    if (!q) return -1;
    *p = q;
    return 0;
}

void dpt_begin(dpt_t *d, const uint8_t *p, size_t n, uint32_t wsize, int keep) {
    d->p = p; d->n = n; d->pos = 0; d->wsize = wsize; d->keep = keep;
    d->found = d->nat = d->nmatch = 0;
    memset(d->head, 0xFF, sizeof d->head);
}

void dpt_again(dpt_t *d) {
    if (!d->keep) { dpt_begin(d, d->p, d->n, d->wsize, 0); return; }
    d->pos = d->nat = d->nmatch = 0;
}

static uint32_t hash3(const uint8_t *p) {
    return ((uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16) * 0x9E3779B1u >> 16;
}

/* All that came before with the same hash hangs in a tree, ordered by what
 * follows, younger above older. The way down to where place i belongs meets the
 * nearest match of every length; i then goes on top. */
static size_t search(dpt_t *d, size_t i, size_t end, uint32_t *out) {
    size_t left = d->n - i, max = left < 258 ? left : 258, best = 2, la = 0, lb = 0, n = 0;
    if (max < 3) return 0;
    const uint8_t *b = d->p + i;
    int32_t *top = &d->head[hash3(b)], *a_ = &d->son[i & RING][0], *b_ = &d->son[i & RING][1];
    int32_t k = *top;
    *top = (int32_t)i;
    for (int depth = 0; k >= 0 && i - (size_t)k <= d->wsize && depth < DEPTH; depth++) {
        const uint8_t *a = d->p + k;
        int32_t *son = d->son[k & RING];
        size_t l = la < lb ? la : lb;
        for (uint64_t x, y; l + 8 <= max; l += 8) {
            memcpy(&x, a + l, 8); memcpy(&y, b + l, 8);
            if (x != y) break;
        }
        while (l < max && a[l] == b[l]) l++;
        if (l > best) {
            /* a match cannot leave the block */
            if (best < end - i) out[n++] = (uint32_t)(l < end - i ? l : end - i) | (uint32_t)(i - (size_t)k - 1) << 16;
            best = l;
            if (l == max) { *a_ = son[0]; *b_ = son[1]; return n; }
        }
        if (a[l] < b[l]) { *a_ = k; a_ = &son[1]; k = *a_; la = l; }
        else { *b_ = k; b_ = &son[0]; k = *b_; lb = l; }
    }
    *a_ = *b_ = -1;
    return n;
}

int dpt_block(dpt_t *d, size_t len) {
    if (len > DPT_MAX_BLOCK || len > d->n - d->pos) return -1;
    if (d->nmatch > KEPT || d->nat > KEPT) d->keep = 0;
    if (!d->keep) d->nat = d->nmatch = 0;
    d->s = d->p + d->pos; d->len = len;
    if (len + 1 > d->cap) {
        size_t c = len + 1;
        if (grow(&d->rest, c, sizeof *d->rest) || grow(&d->sofar, c, sizeof *d->sofar) ||
            grow(&d->came, c, sizeof *d->came) || grow(&d->go, c, sizeof *d->go)) return -1;
        d->cap = c;
    }
    if (d->pos == d->found) {
        size_t nm = 0;
        if (d->nat + len + 1 > d->acap) {
            size_t c = d->nat + len + 1 + d->nat / 2;
            if (grow(&d->ats, c, sizeof *d->ats)) return -1;
            d->acap = c;
        }
        for (size_t i = 0; i < len; i++) {
            if (d->nmatch + nm + 256 > d->mcap) {
                size_t c = d->mcap * 2 + 65536;
                if (grow(&d->matches, c, sizeof *d->matches)) return -1;
                d->mcap = c;
            }
            d->ats[d->nat + i] = (uint32_t)nm;
            size_t k = search(d, d->pos + i, d->pos + len, d->matches + d->nmatch + nm);
            if (nm + k <= MATCHES) nm += k;
        }
        d->ats[d->nat + len] = (uint32_t)nm;
        d->found += len;
    }
    d->at = d->ats + d->nat; d->match = d->matches + d->nmatch;
    d->nat += len + 1; d->nmatch += d->at[len];
    d->pos += len;
    return 0;
}

static int32_t cap(int32_t v) { return v > DPT_FAR ? DPT_FAR : v; }

/* Goes through the matches at `i` as (length, bits), each length once, at the
 * smallest distance that offers it. */
#define EACH_MATCH(d, i, l, bits) \
    for (uint32_t m_ = (d)->at[i], l = 3; m_ < (d)->at[(i) + 1]; m_++) \
        for (int32_t far_ = dist_bits(d, (d)->match[m_]), bits; l <= ((d)->match[m_] & 0xFFFF) && (bits = far_ + (d)->ln[l], 1); l++)

CM_INLINE int32_t dist_bits(const dpt_t *d, uint32_t m) {
    m >>= 16;                               /* the code is dfl_dist_code(m + 1) */
    if (m < 4) return d->dst[m];
    const int l = 31 - __builtin_clz(m);
    return d->dst[2 * l + (int)(m >> (l - 1) & 1)];
}

/* log2(v) in parts of FINE, v > 0. */
static int32_t fine_log(uint32_t v) {
    int l = 31 - __builtin_clz(v);
    uint64_t m = ((uint64_t)v << 32 >> l) >> 1;      /* 1..2 with 31 bits behind the point */
    int32_t r = l;
    for (int f = FINE; f > 1; f /= 2) {
        m = m * m >> 31;
        r *= 2;
        if (m >> 32) { m >>= 1; r++; }
    }
    return r;
}

/* Costs by how often the path that was found uses each symbol. */
static void refine(dpt_t *d) {
    uint32_t fl[DFL_LIT], fd[DFL_DIST], nl = 0, nd = 0;
    dpt_count(d, fl, fd);
    for (int i = 0; i < DFL_LIT; i++) nl += fl[i];
    for (int i = 0; i < DFL_DIST; i++) nd += fd[i];
    int32_t ll = fine_log(nl), dl = nd ? fine_log(nd) : 0;
    d->unit = FINE;
    for (int i = 0; i < 256; i++) if (d->lit[i] < DPT_FAR) d->lit[i] = ll - (fl[i] ? fine_log(fl[i]) : 0);
    for (int l = 3; l < 259; l++) {
        int c = dfl_len_code(l);
        if (d->ln[l] < DPT_FAR) d->ln[l] = ll - (fl[257 + c] ? fine_log(fl[257 + c]) : 0) + dfl_len_extra(c) * FINE;
    }
    for (int i = 0; i < DFL_DIST; i++)
        if (d->dst[i] < DPT_FAR) d->dst[i] = dl - (fd[i] ? fine_log(fd[i]) : 0) + dfl_dist_extra(i) * FINE;
}

/* The least of far + ln[l] + rest[l] and `best` for the lengths from l to `to`. */
CM_INLINE int32_t least(const int32_t *ln, const int32_t *rest, uint32_t l, uint32_t to, int32_t far, int32_t best) {
    for (; l <= to; l++) { const int32_t v = far + ln[l] + rest[l]; best = v < best ? v : best; }
    return best;
}
/* Steps of those lengths, where they get there in less than sofar[l] + tie. */
CM_INLINE void step(const int32_t *restrict ln, int32_t *restrict sofar, int32_t *restrict came, uint32_t l, uint32_t to, int32_t far, int32_t tie) {
    for (; l <= to; l++) {
        const int32_t v = far + ln[l], old = sofar[l], was = came[l];
        const int take = v < old + tie;
        sofar[l] = take ? v : old;
        came[l] = take ? (int32_t)l : was;
    }
}

/* The fewest bits from every place to the end. */
CM_HOT
static void solve_back(dpt_t *d) {
    d->rest[d->len] = 0;
    for (size_t i = d->len; i-- > 0; ) {
        int32_t best = d->lit[d->s[i]] + d->rest[i + 1];
        for (uint32_t m = d->at[i], l = 3; m < d->at[i + 1]; m++) {
            const uint32_t to = d->match[m] & 0xFFFF;
            best = least(d->ln, d->rest + i, l, to, dist_bits(d, d->match[m]), best);
            l = to + 1;
        }
        d->rest[i] = cap(best);
    }
}

/* The path from the front, for the rules that have one. */
CM_HOT
static void solve_front(dpt_t *d) {
    const size_t n = d->len;
    const int rule = d->rule;
    memset(d->go, 0, (n + 1) * sizeof *d->go);
    if (rule == DPT_SHORT) return;
    for (size_t i = 0; i <= n; i++) { d->sofar[i] = DPT_FAR; d->came[i] = 0; }
    d->sofar[0] = 0;
    const int32_t tie = rule == DPT_LAST;
    size_t from = 0;
    for (size_t i = 0; i < n; i++) {
        int32_t b0 = d->sofar[i];
        if (b0 >= DPT_FAR) continue;
        int l1 = d->at[i] < d->at[i + 1] ? (int)(d->match[d->at[i + 1] - 1] & 0xFFFF) : 0;
        if (l1 > d->take) {                 /* the path so far ends here, and the next begins behind it */
            for (size_t k = i; k > from; k -= (size_t)d->came[k]) d->go[k - (size_t)d->came[k]] = (uint16_t)d->came[k];
            d->go[i] = (uint16_t)l1;
            for (from = i + (size_t)l1; ++i < from; ) d->sofar[i] = DPT_FAR;
            for (size_t k = from; k <= n && k < from + 258; k++) d->sofar[k] = DPT_FAR;
            d->sofar[from] = 0;
            i--;
            continue;
        }
        if (b0 + d->lit[d->s[i]] < d->sofar[i + 1] + tie) { d->sofar[i + 1] = b0 + d->lit[d->s[i]]; d->came[i + 1] = 1; }
        for (uint32_t m = d->at[i], l = 3; m < d->at[i + 1]; m++) {
            const uint32_t to = d->match[m] & 0xFFFF;
            step(d->ln, d->sofar + i, d->came + i, l, to, b0 + dist_bits(d, d->match[m]), tie);
            l = to + 1;
        }
    }
    for (size_t i = n; i > from && d->came[i]; i -= (size_t)d->came[i]) d->go[i - (size_t)d->came[i]] = (uint16_t)d->came[i];
}

void dpt_solve_as(dpt_t *d, int rule) {
    d->rule = rule >= DPT_FINE ? DPT_FIRST : rule;
    d->take = rule >= DPT_TAKE32 ? 32 << (rule - DPT_TAKE32) : 258;
    solve_front(d);
    if (rule == DPT_FINE) { refine(d); solve_back(d); solve_front(d); }
}

void dpt_solve(dpt_t *d, const uint8_t *lit, int nlit, const uint8_t *dist, int ndist, int unused, int rule) {
    d->unit = 1;
    for (int i = 0; i < 256; i++) d->lit[i] = i < nlit && lit[i] ? lit[i] : unused;
    for (int l = 3; l < 259; l++) {
        int c = dfl_len_code(l), s = 257 + c;
        d->ln[l] = (s < nlit && lit[s] ? lit[s] : unused) + dfl_len_extra(c);
    }
    for (int i = 0; i < DFL_DIST; i++) d->dst[i] = (i < ndist && dist[i] ? dist[i] : unused) + dfl_dist_extra(i);
    solve_back(d);
    dpt_solve_as(d, rule);
}

static uint32_t at_length(const dpt_t *d, size_t i, uint32_t l) {
    uint32_t m = d->at[i];
    while (m < d->at[i + 1] && (d->match[m] & 0xFFFF) < l) m++;
    return m < d->at[i + 1] ? l | ((d->match[m] >> 16) + 1) << 16 : 0;
}

uint32_t dpt_guess(const dpt_t *d, size_t i) {
    if (d->go[i]) return d->go[i] == 1 ? 0 : at_length(d, i, d->go[i]);
    /* off the path, or searching from the back */
    uint32_t tok = 0;
    int32_t best = d->lit[d->s[i]] + d->rest[i + 1];
    const int32_t tie = d->rule == DPT_FIRST;
    EACH_MATCH(d, i, l, b)
        if (b + d->rest[i + l] < best + tie) { best = b + d->rest[i + l]; tok = l | ((d->match[m_] >> 16) + 1) << 16; }
    return tok;
}

void dpt_count(const dpt_t *d, uint32_t *fl, uint32_t *fd) {
    memset(fl, 0, DFL_LIT * sizeof *fl); memset(fd, 0, DFL_DIST * sizeof *fd);
    fl[256] = 1;
    for (size_t i = 0; i < d->len; ) {
        uint32_t t = dpt_guess(d, i);
        if (!t) { fl[d->s[i++]]++; continue; }
        fl[257 + dfl_len_code(DFL_LEN(t))]++; fd[dfl_dist_code(DFL_DST(t))]++;
        i += (size_t)DFL_LEN(t);
    }
}

int dpt_options(const dpt_t *d, size_t i, dpt_opt_t o[DPT_OPTS]) {
    int n = 0;
    o[n++] = (dpt_opt_t){d->lit[d->s[i]] + d->rest[i + 1] - d->rest[i], 0};
    EACH_MATCH(d, i, l, b) o[n++] = (dpt_opt_t){b + d->rest[i + l] - d->rest[i], l | ((d->match[m_] >> 16) + 1) << 16};
    for (int a = 1; a < n; a++) {           /* stable, and nearly sorted already */
        dpt_opt_t v = o[a];
        int b = a;
        for (; b && o[b - 1].regret > v.regret; b--) o[b] = o[b - 1];
        o[b] = v;
    }
    for (int a = 0; a < n; a++) o[a].regret = (o[a].regret + d->unit - 1) / d->unit;
    return n;
}
