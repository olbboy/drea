/* deflate.h — takes a deflate stream (zip, docx, gzip, PNG) apart into its data
 * and the choices the encoder made, and puts it back together bit for bit.
 *
 * Also here: what zlib would have chosen. zlib wrote most of the deflate streams
 * in existence, and its choices follow from the data, so repeating them costs
 * next to nothing. Written from the published behaviour of the algorithm; no
 * code is shared with zlib. */
#ifndef DREA_DEFLATE_H
#define DREA_DEFLATE_H

#include <string.h>
#include <stdint.h>
#include <stddef.h>

#define DFL_LIT   286
#define DFL_DIST  30

/* A token: 0 for "the next byte as it is", else length | distance << 16. */
#define DFL_LEN(t)  ((int)((t) & 0xFFFF))
#define DFL_DST(t)  ((int)((t) >> 16))

typedef struct {
    uint8_t  type, last;       /* 0 stored, 1 fixed codes, 2 codes of its own */
    size_t   from, count;      /* tokens, or bytes if stored */
    int      nlit, ndist, nbl;
    uint8_t  len[DFL_LIT + 2 + DFL_DIST + 2];
    uint8_t  bl[19];           /* lengths of the code that codes the lengths */
    int      nrle;             /* the lengths, run-length coded: symbol | extra << 8 */
    uint16_t rle[DFL_LIT + 2 + DFL_DIST + 2];
} dfl_block_t;

typedef struct {
    uint8_t     *plain;
    size_t       n, cap;
    uint32_t    *tok;
    size_t       ntok, tcap;
    dfl_block_t *blk;
    size_t       nblk, bcap;
    int          pad;          /* bits between the last code and the byte boundary */
    size_t       work;         /* bytes gone through, also when it came to nothing */
} dfl_t;

/* Reads the stream at in[0]. Returns its length in bytes, or 0 if it is not
 * one, does not end within n, or holds more than `limit` bytes. */
size_t dfl_read(dfl_t *d, const uint8_t *in, size_t n, size_t limit);
void   dfl_free(dfl_t *d);

typedef struct { uint8_t *out; size_t n, pos; uint64_t acc; int cnt, bad; } dfl_wr_t;
/* Appends one block; `data` is where its first byte of data is, `tok` its first
 * token. Never writes past w->n; w->bad is set instead. */
void dfl_write(dfl_wr_t *w, const dfl_block_t *b, const uint32_t *tok, const uint8_t *data);
void dfl_finish(dfl_wr_t *w, int pad);

/* zlib's code lengths for these frequencies, at most `maxbits` long, and the
 * number of symbols up to the last one used. */
int  dfl_tree(const uint32_t *freq, int n, int maxbits, uint8_t *len);
/* zlib's run-length coding of two tables of lengths, or with `joined` that of
 * encoders which let runs cross from one into the other. Returns the count. */
int  dfl_runs(const uint8_t *len, int nlit, int ndist, int joined, uint16_t *rle);

int  dfl_len_code(int len);
int  dfl_dist_code(int dist);
int  dfl_len_extra(int code);            /* bits that follow the code */
int  dfl_dist_extra(int code);
void dfl_fixed(uint8_t lit[288], uint8_t dist[32]);    /* lengths of the fixed codes */
extern const uint8_t dfl_bl_order[19];

/* How far two places agree, of which the first `l` bytes are known to; at most `max`. */
static inline int dfl_agree(const uint8_t *a, const uint8_t *b, int l, int max) {
    for (uint64_t x, y; l + 8 <= max; l += 8) {
        memcpy(&x, a + l, 8); memcpy(&y, b + l, 8);
#if defined(__GNUC__) && defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
        if (x != y) return l + (__builtin_ctzll(x ^ y) >> 3);
#else
        if (x != y) break;
#endif
    }
    while (l < max && a[l] == b[l]) l++;
    return l;
}

#endif /* DREA_DEFLATE_H */
