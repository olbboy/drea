/* pix_photo.h — the values of photographs; part of codec_pix.c.
 *
 * A photograph hardly ever shows the same thing twice, noise sees to that. Of the
 * sixty things the other model asks its tables for each bit, nine tell nearly all
 * there is to tell here, and tables are slow: most of them is not in the cache.
 * And of the upper half of a value, what the predictions leave no doubt about is
 * not asked for at all. The predictions are the same, and so is what is learned
 * about them. */
#ifndef DREA_PIX_PHOTO_H
#define DREA_PIX_PHOTO_H

#define PCTX   6               /* contexts */
#define PRUN   3               /* the first of them also say what came last */
#define SURE   1024            /* so much likelier leaves no doubt */
#define PAT_RUN PCTX
#define PAT_REP (PCTX + PRUN)
#define PAT_LOG (PAT_REP + 3)
#define PIN    24              /* with two to spare */

/* What the weights came to on average over photographs not in any report. */
static const int32_t photo_first[PIN] = {
    18485, 8832, 8073, 7504, 7763, 7670, 4299, 3569, 3100, 4024, 926, 370,
    16501, 3116, 3391, 3080, 3925, 4151, 4074, 2780, 7492, 7668, 0, 0,
};

struct photo {
    cm_slot_t *room, *slot;
    uint32_t   lines, done;
    int32_t    w[NSETS][SEL][PIN], wf[1024][NSETS];
    cm_slot_t  run[PRUN][256];
    cm_slot_t  plain[4][1024];            /* whether what seems certain is so */
    uint16_t   apm[2][4096 * CM_APM_N];
};

static struct photo *photo_new(size_t total) {
    struct photo *p = calloc(1, sizeof *p);
    if (!p) return NULL;
    p->lines = 1u << 14;
    while (p->lines < 1u << 20 && p->lines < total * 8) p->lines *= 2;
    if (!(p->room = cm_slots_new(((size_t)p->lines + 1) * 16))) { free(p); return NULL; }
    p->slot = line_up(p->room);
    for (int s = 0; s < NSETS; s++) for (int i = 0; i < SEL; i++) memcpy(p->w[s][i], photo_first, sizeof photo_first);
    for (int i = 0; i < 1024; i++) for (int s = 0; s < NSETS; s++) p->wf[i][s] = CM_W_ONE / NSETS;
    cm_slots_init(&p->run[0][0], PRUN * 256); cm_slots_init(&p->plain[0][0], 4 * 1024);
    cm_apm_init(p->apm[0], 4096); cm_apm_init(p->apm[1], 4096);
    return p;
}
static void photo_free(struct photo *p) { if (p) { free(p->room); free(p); } }

#ifdef CM_AVX2
CM_V void photo_sums_v(const int32_t *x, int32_t *const *w, int32_t *o) {
    const __m256i a = v_load(x), b = v_load(x + 8), c = v_load(x + 16);
    for (int s = 0; s < NSETS; s++) {
        const __m256i p = _mm256_srai_epi32(_mm256_mullo_epi32(a, v_load(w[s])), 6), q = _mm256_srai_epi32(_mm256_mullo_epi32(b, v_load(w[s] + 8)), 6);
        o[s] = v_st(v_sum(_mm256_add_epi32(_mm256_add_epi32(p, q), _mm256_srai_epi32(_mm256_mullo_epi32(c, v_load(w[s] + 16)), 6))));
    }
}
CM_V void photo_learn_v(int32_t *const *w, const int32_t *x, const int32_t *err, cm_slot_t *now, int bit) {
    for (int s = 0; s < NSETS; s++) if (!cm_idle(err[s])) v_train(w[s], x, PIN, err[s]);
    const __m256i was = v_load(now);
    v_store(now, v_update(was, v_rate(_mm256_and_si256(was, _mm256_set1_epi32(1023))), bit, _mm256_set1_epi32(250)));
}
#endif

CM_INLINE int log2_of(uint32_t v) { return 31 - __builtin_clz(v | 1); }

/* The distributions at one end of what is left. */
CM_INLINE void lies_at(const pixc_t *m, const lies_t *g, int at, uint32_t *f) {
    for (int k = 0; k < NLOG; k++) {
        const int64_t z = ((int64_t)(at * 16 - 8 - g->at[k]) * g->by[k]) >> 16;
        f[k] = at <= 0 ? 0 : at > 255 ? 1u << F_ONE : m->cdf[(z > CM_ST_MAX ? CM_ST_MAX : z < -CM_ST_MAX ? -CM_ST_MAX : z) + CM_ST_MAX];
    }
}

/* As code_value, for whole bytes that are numbers. */
CM_HOT
static int code_photo(pixc_t *m, const img_t *g, const uint8_t *x, uint32_t col, int c, int value) {
    struct photo *t = m->photo;
    const int ch = g->ch;
    const size_t st = g->st;
    const uint8_t *px = x - c;
    const int low = g->deep & c, d1 = !g->deep || low ? 1 : 2, d2 = !g->deep || low ? 2 : 4, d3 = !g->deep ? 3 : low ? 4 : 1;
    const int cs = g->deep ? (c > 1) + 2 * low : c;
    near_t v;
    v.W = x[-ch]; v.N = *(x - st); v.NW = *(x - st - ch); v.NE = *(x - st + ch); v.WW = x[-2 * ch]; v.NN = *(x - 2 * st);
    v.NNE = *(x - 2 * st + ch); v.NEE = *(x - st + 2 * ch); v.NWW = *(x - st - 2 * ch);
    v.p1 = v.Wp = v.Np = v.NWp = v.NEp = v.p2 = v.Wq = v.p3 = 0;
    if (c >= d1) { v.p1 = x[-d1]; v.Wp = x[-d1 - ch]; v.Np = *(x - st - d1); v.NWp = *(x - st - ch - d1); v.NEp = *(x - st + ch - d1); }
    if (c >= d2) { v.p2 = x[-d2]; v.Wq = x[-d2 - ch]; }
    if (c >= d3) v.p3 = x[-d3];
    v.wW = whole(px - ch, ch); v.wN = whole(px - st, ch);
    uint16_t *e = m->err + (st + (size_t)(col + PAD) * (size_t)ch + (size_t)c) * NPR;
    foretell(m, g, &v, x, c, e, d1, d2, d3);

    const uint32_t past = K(v.p1, v.p2, v.p3, c);
    uint32_t cx[PCTX] = {
        past, cm_hash(v.wW, past), K(v.pr[2] >> 4, v.pr[3] >> 4, 0, 0),
        K(clip(2 * v.N - v.NN, 255), 0, 0, 0) | (uint32_t)DIFF(v.p1, v.Np) << 8, K(clip(2 * v.W - v.WW, 255), 0, 0, 0) | (uint32_t)DIFF(v.p1, v.Wp) << 8,
        cm_hash(K(v.pr[1] >> 4, v.pr[4] >> 4, 0, 0), (uint32_t)v.qe),
    };
    uint32_t h[PCTX];
    cm_slot_t *line[PCTX], *head[PCTX] = {0}, now[8] = {0};
    int last[PRUN] = {0}, seen[PRUN] = {0};
    /* Memory is slow, so it is told early; the second half of the value is told by
     * what the first will probably be. */
    const uint32_t half = 16u | (uint32_t)v.ip >> 4;
#define CALL(h) __builtin_prefetch(t->slot + (size_t)(((h) * 0x9E3779B1u >> 7) & (t->lines - 1)) * 16)
    for (int k = 0; k < PCTX; k++) {
        cx[k] = h[k] = cm_hash(cx[k], (uint32_t)(k * 16 + c) * 0x3D4D51CBu + 1);
        CALL(h[k]); CALL(cm_hash(cx[k], half));
    }

    int qs[NLOG];
    lies_t li;
    for (int k = 0; k < NLOG4; k++) { li.at[k] = 0; li.by[k] = 0; li.byd[k] = 0; li.F0[k] = 0; li.F1[k] = 1u << F_ONE; }
    for (int k = 0; k < NLOG; k++) {
        li.at[k] = k < NPR ? v.pr[k] : v.pred;
        qs[k] = k < NPR ? v.qk[k] : k == NPR ? v.qe : qmag((uint32_t)(iabs(v.W - v.NW) + iabs(v.N - v.NW) + iabs(v.N - v.NE) + iabs(v.W - v.WW)) * 4);
        if (qs[k] >= NERR) qs[k] = NERR - 1;
        li.byd[k] = (double)(li.by[k] = ((int64_t)1 << 32) / (m->size[c][k][qs[k]] * 3 / 4 + 128));
    }
    const int ml = g->len > 31 ? 31 : g->len, want = g->len ? g->from[c] : 0;
    int good = g->len > 0;
    for (int k = 0; k < c; k++) good &= g->from[k] == px[k];
    const int same = (v.W == v.N) + 2 * (v.N == v.NE) + 4 * (v.W == v.NW) + 8 * (v.wW == v.wN);
    const int rate = 3 + (int)((uint64_t)13 * 32768 / (32768 + (uint64_t)t->done));
    t->done += t->done < 1u << 30;

    int c0 = 1, lo = 0, hi = 256, looked = 0, exact = 0;
    uint32_t f0 = 0, f1 = 1u << F_ONE;                   /* of the last distribution, at lo and hi */
    for (int b = 7, i = 0; b >= 0; b--, i++) {
        const int mid = (lo + hi) >> 1;
        if (i < 4) {
            int64_t z = ((int64_t)(mid * 16 - 8 - v.pred) * li.by[NPR]) >> 16;
            z = z > CM_ST_MAX ? CM_ST_MAX : z < -CM_ST_MAX ? -CM_ST_MAX : z;
            const uint32_t f = m->cdf[z + CM_ST_MAX];
            const uint32_t below = (f > f0 ? f - f0 : 0) + (uint32_t)(mid - lo) * 64, above = (f1 > f ? f1 - f : 0) + (uint32_t)(hi - mid) * 64;
            const int say = above > below;
            const uint32_t yes = say ? above : below, no = say ? below : above;
            if ((uint64_t)no * SURE < yes) {
                const int q = v.qe / 4 > 7 ? 7 : v.qe / 4, odds = log2_of(yes / (no + 1));
                cm_slot_t *s = &t->plain[cs][(i * 8 + q) * 16 + (odds > 15 ? 15 : odds)];
                const uint32_t p = *s >> 16;
                const int right = cm_ac_code(m->ac, (value >> b & 1) == say, p < 1 ? 1 : p), bit = right ? say : !say;
                cm_slot_update(s, right, 1000);
                if (bit) { lo = mid; f0 = f; } else { hi = mid; f1 = f; }
                c0 = c0 * 2 + bit; exact = 0;
                continue;
            }
        }
        if (!exact) {                                    /* the others were not followed so far */
            lies_at(m, &li, lo, li.F0); lies_at(m, &li, hi, li.F1);
            exact = 1;
        }
        if (looked < (i < 4 ? 1 : 2)) {
            looked = i < 4 ? 1 : 2;
            if (i >= 4) for (int k = 0; k < PCTX; k++) h[k] = cm_hash(cx[k], (uint32_t)(c0 >> (i - 4)));
            for (int k = 0; k < PCTX; k++) line[k] = cm_line(t->slot, t->lines, h[k] * 0x9E3779B1u >> 7, h[k]);
            if (i < 4) for (int k = 0; k < PCTX; k++) {
                head[k] = line[k];
                if (k >= PRUN) continue;
                const int n = (int)(line[k][0] >> 8 & 255);
                last[k] = n ? (int)(line[k][0] & 255) | 256 : 0;
                seen[k] = (n > 31 ? 31 : n) * 8;
            }
        }
        const int node = i < 4 ? c0 : (c0 & ((1 << (i - 4)) - 1)) | 1 << (i - 4);
        int32_t in[PIN];
        for (int k = PAT_LOG + NLOG; k < PIN; k++) in[k] = 0;
        int sure = 0;
        for (int k = 0; k < PCTX; k++) {
            const cm_slot_t s = now[k] = line[k][node];
            in[k] = cm_slot_st(s) * m->trust[s & 255] / 4096;
            sure += (s & 255) != 0;
        }
        for (int k = 0; k < PRUN; k++) {
            const int r = cm_slot_st(t->run[k][seen[k] + b]);
            in[PAT_RUN + k] = last[k] >> (b + 1) != c0 ? 0 : last[k] >> b & 1 ? r : -r;
        }
#ifdef CM_AVX2
        if (cm_avx2) lies_v(m, &li, lo, mid, hi, in + PAT_LOG);
        else
#endif
        lies_c(m, &li, lo, mid, hi, in + PAT_LOG);
        const int eb = want >> b & 1, on = good && (want >> (b + 1) | 1 << i) == c0;
        cm_slot_t *rs = &m->rep[c > 0][ml];
        const int sv = on ? cm_slot_st(*rs) : 0;
        in[PAT_REP] = eb ? sv : -sv;
        in[PAT_REP + 1] = !on ? 0 : eb ? 256 : -256;
        in[PAT_REP + 2] = 256;

        const int cb = cs * 8 + i;
        const int sel[NSETS] = {
            cs * 256 + c0, cb * 40 + (v.qe > 39 ? 39 : v.qe), (on ? 1 + ml : 0) * 32 + cb, same * 32 + cb,
            sure * 64 + (g->flat ? 32 : 0) + cb, cb * 32 + (v.qk[0] > 31 ? 31 : v.qk[0]),
        };
        int32_t o[NSETS], err[NSETS], *w[NSETS];
        for (int s = 0; s < NSETS; s++) w[s] = t->w[s][sel[s]];
#ifdef CM_AVX2
        if (cm_avx2) photo_sums_v(in, w, o);
        else
#endif
        for (int s = 0; s < NSETS; s++) o[s] = cm_dot(in, w[s], PIN);
        int32_t *wf = t->wf[sel[0]];
        const int mix = cm_dot(o, wf, NSETS), p = cm_squash(mix);
        cm_apm_t a0, a1;
        const int q0 = cm_apm_p(&a0, t->apm[0], mix, cs * 1024 + (c0 % 256) * 4 + (on ? 1 + eb : 0));
        const int q1 = cm_apm_p(&a1, t->apm[1], mix, (int)(cm_hash((uint32_t)(c0 | c << 8), (uint32_t)(v.pred >> 4)) >> 20));
        const int pf = (2 * p + q0 + q1 + 2) >> 2;
        const int bit = cm_ac_code(m->ac, value >> b & 1, (uint32_t)(pf < 1 ? 1 : pf > 65535 ? 65535 : pf)), to = bit ? 65535 : 0;

        if (i == 3 && (uint32_t)(c0 * 2 + bit) != half) for (int k = 0; k < PCTX; k++) CALL(cm_hash(cx[k], (uint32_t)(c0 * 2 + bit)));
        for (int s = 0; s < NSETS; s++) err[s] = (to - cm_squash(o[s])) * rate / 16;
        cm_train(wf, o, NSETS, (to - p) >> 4);
        cm_apm_update(&a0, bit, 6); cm_apm_update(&a1, bit, 6);
#ifdef CM_AVX2
        if (cm_avx2) photo_learn_v(w, in, err, now, bit);
        else
#endif
        {
            for (int s = 0; s < NSETS; s++) if (!cm_idle(err[s])) cm_train(w[s], in, PIN, err[s]);
            for (int k = 0; k < PCTX; k++) cm_slot_update(&now[k], bit, 250);
        }
        for (int k = 0; k < PCTX; k++) line[k][node] = now[k];
        for (int k = 0; k < PRUN; k++) if (last[k] >> (b + 1) == c0) cm_slot_update(&t->run[k][seen[k] + b], bit == (last[k] >> b & 1), 1000);
        if (on) cm_slot_update(rs, bit == eb, 250);
        if (bit) { lo = mid; memcpy(li.F0, li.Fm, sizeof li.F0); f0 = li.Fm[NPR]; } else { hi = mid; memcpy(li.F1, li.Fm, sizeof li.F1); f1 = li.Fm[NPR]; }
        c0 = c0 * 2 + bit;
    }
#undef CALL
    const int got = c0 & 255;
    if (head[0]) for (int k = 0; k < PCTX; k++) cm_line_seen(head[k], (uint32_t)got);
    settle(m, &li, &v, c, qs, e, got);
    return got;
}

#endif /* DREA_PIX_PHOTO_H */
