/* jpg_dct.h — the transform of JPEG in whole numbers, and the small sums the models of
 * its coefficients share. Both models depend on every bit of these. */
#ifndef DREA_JPG_DCT_H
#define DREA_JPG_DCT_H

#include "cm.h"
#include "jpg_parse.h"

CM_INLINE int cap(int v, int hi) { return v < 0 ? 0 : v > hi ? hi : v; }
CM_INLINE int iabs(int v) { return v < 0 ? -v : v; }
CM_INLINE int clampi(int64_t v, int m) { return v > m ? m : v < -m ? -m : (int)v; }

/* Steps of a quarter octave. */
CM_INLINE int qlog(int v) {
    if (v < 4) return v < 0 ? 0 : v;
    int l = 31 - __builtin_clz((unsigned)v);
    return 4 * (l - 1) + ((v >> (l - 2)) & 3);
}
CM_INLINE int qsgn(int v) { return v < 0 ? 64 - qlog(-v) : 64 + qlog(v); }
CM_INLINE int jpg_deq(int v, int q) { return clampi((int64_t)v * q, 4095); }

void jpg_idct(const int32_t in[64], int32_t out[64]);      /* coefficients -> samples in Q4, around 0 */
void jpg_fdct(const int32_t in[64], int32_t out[64]);      /* and back; whatever Q goes in comes out */

/* Weights that turn a column of coefficients into the value at its end: plainly the
 * last sample, and the straight line through the last two. */
int jpg_edge_w(int v, int far, int line);

/* The brightness plane as one of the colour planes would have stored it: shrunk
 * to its grid and transformed, so that equal positions mean equal detail. To be
 * freed; NULL if the grids do not fit. -1 if out of memory, which is not the same:
 * with more of it, the other side would see a plane here. */
int jpg_luma_like(const jpg_comp_t *y, const jpg_comp_t *c, int16_t **like);

#endif /* DREA_JPG_DCT_H */
