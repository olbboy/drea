/* codec_icc.h — the tables of a colour profile.
 *
 * An ICC profile for print is half a megabyte of numbers: for every point of a
 * grid over the colours that go in, the colour that comes out. As bytes they look
 * like noise; on the grid, each is close to what its neighbours foretell. Smaller
 * profiles have curves, which are the same with a single dimension. */
#ifndef DREA_CODEC_ICC_H
#define DREA_CODEC_ICC_H

#include "cm.h"

#define ICC_TABLES 64          /* of one profile, at most */

typedef struct {
    size_t   at;               /* where it starts */
    uint32_t wide;             /* bytes a number, 1 or 2, the high one first */
    uint32_t dims;             /* 1: curves, one behind the other; 3 or 4: a grid */
    uint32_t side;             /* points along each dimension */
    uint32_t outs;             /* curves, or the numbers at a point of the grid */
} icc_table_t;

/* How many numbers it holds; 0 if there can be no such table in n bytes. */
size_t icc_count(const icc_table_t *t, size_t n);

/* Finds the tables of the profile at p, of which n bytes are there, in order. */
int icc_tables(const uint8_t *p, size_t n, icc_table_t out[ICC_TABLES]);

typedef struct iccc iccc_t;
iccc_t *iccc_new(void);
void    iccc_free(iccc_t *m);
/* Codes the numbers at p, or puts them there. Returns 0, or -1. */
int     iccc_code(iccc_t *m, cm_ac_t *ac, const icc_table_t *t, uint8_t *p);

#endif /* DREA_CODEC_ICC_H */
