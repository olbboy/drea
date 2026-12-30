/* cm_grid.h — what a table written as XML says about the cell that comes next.
 *
 * Follows xml_t from outside. Two things are kept: where the same field of the
 * same column went on the last time, and which numbers were seen in a field, for
 * they tend to count: rows, references, strings in the order of their first use.
 * As with xml_t, any bytes will do, and what is no table gives poor guesses. */
#ifndef DREA_CM_GRID_H
#define DREA_CM_GRID_H

#include "cm_xml.h"

#define GRID_NAME(c) (((uint32_t)(c) + 1) * XML_MULT)      /* a name of one letter */
#define GRID_END 1             /* told as the digit behind the last one */

typedef struct { uint32_t last, step, most; } count_t;
typedef struct { uint8_t s[12]; int n, fits; } guess_t;    /* digits, in order */

typedef struct {
    uint32_t col, name;            /* column of the cell we are in; that being read */
    uint32_t type;                 /* its attributes but the first, hashed */
    int      cell, was;            /* are we in one? the kind of field before this byte */
    uint32_t key, above;           /* field and column; where that went on the last time, or 0 */
    uint32_t shape, value;         /* the field so far, all numbers alike; the number being read */
    int      run;                  /* its digits so far */
    count_t *here, *all;           /* of this column; of all */
    guess_t  next, more;           /* a step on from the last; one more than the most */
    uint32_t at[4096];
    count_t  count[2][4096];
} grid_t;

CM_INLINE void grid_guess(guess_t *g, uint32_t v) {
    uint8_t t[12];
    int n = 0;
    do t[n++] = (uint8_t)('0' + v % 10); while (v /= 10);
    for (int i = 0; i < n; i++) g->s[i] = t[n - 1 - i];
    g->s[n] = GRID_END; g->n = n; g->fits = 1;
}
/* What the guess says about the next byte; 0 is nothing. */
CM_INLINE uint32_t grid_says(const grid_t *g, const guess_t *q) { return q->fits && g->run <= q->n ? q->s[g->run] : 0; }

/* Takes in byte `c` right after xml_step has. */
CM_INLINE void grid_step(grid_t *g, const xml_t *x, int c, uint32_t i) {
    const int digit = c >= '0' && c <= '9', begun = x->pos == 0;
    if (g->above) g->above++;
    if (g->run || g->here) {
        if (digit) {
            g->next.fits &= grid_says(g, &g->next) == (uint32_t)c;
            g->more.fits &= grid_says(g, &g->more) == (uint32_t)c;
            g->value = g->run < 9 ? g->value * 10 + (uint32_t)(c - '0') : 0;
            g->run++;
            return;
        }
        if (g->run && g->run < 10) {
            g->here->step = g->value - g->here->last; g->here->last = g->value;
            if (g->value > g->all->most) g->all->most = g->value;
        }
        g->here = NULL; g->run = 0; g->next.fits = g->more.fits = 0;
    }
    if (begun) {
        if (g->was == XML_VALUE && g->cell) {
            if (x->attr == GRID_NAME('r')) { g->col = g->name; g->type = 0; }
            else g->type = cm_hash(g->type + x->attr, x->last);
        }
        const uint32_t tag = XML_TAG(x), up = x->tag[(x->depth - 1) & 63];
        g->cell = tag == GRID_NAME('c') || up == GRID_NAME('c');
        g->name = 0; g->shape = 0;
        g->key = g->cell ? cm_hash(x->key, g->col) : x->key;
        uint32_t *l = &g->at[cm_hash(g->key, 78) >> 20];
        g->above = *l; *l = i;
    } else {
        if (!digit) g->shape = (g->shape + (uint32_t)c + 1) * XML_MULT;
        if (x->kind == XML_VALUE && c >= 'A' && c <= 'Z') g->name = (g->name + (uint32_t)c) * XML_MULT;
    }
    g->was = x->kind;
    if (!digit && (x->kind == XML_VALUE || (x->kind == XML_TEXT && begun))) {     /* a number may come */
        const uint32_t k = cm_hash(x->key, g->shape) + (g->cell ? g->type : 0);
        g->here = &g->count[0][cm_hash(k, g->cell && x->kind == XML_TEXT ? g->col : 0) >> 20];
        g->all = &g->count[1][cm_hash(k, 1) >> 20];
        g->value = 0;
        grid_guess(&g->next, g->here->last + (g->here->last ? g->here->step : 1));
        grid_guess(&g->more, g->all->most + 1);
    }
}

#endif /* DREA_CM_GRID_H */
