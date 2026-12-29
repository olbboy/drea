/* bf16_table.h — bfloat16 weights by a table: the fast way of codec_bf16.h.
 *
 * The exponent and the two top fraction bits of a weight are one symbol of ten
 * bits. A block counts how often each occurs, and a table built from the counts
 * turns a symbol into a few bits and back with one lookup (tANS: the states of
 * the coder are shared out among the symbols by how often they occur, so that a
 * frequent one costs less than a bit if it must). The sign and the five low
 * fraction bits are copied, six bits a weight.
 *
 * Nothing is foreseen from the row or the column, as codec_bf16.c does: that is
 * what makes this about five times as fast, and half a percent larger.
 *
 * What is written:
 *   the symbols that occur: how many, then for each, in rising order, how far it
 *     lies past the one before and how many of the 16384 states are its own
 *     (numbers of 7 bits a byte, the low ones first)
 *   the two states the encoder ended in, two bytes each; a byte that says how
 *     many bits at the start of the stream are padding; the bytes of the stream
 *     as such a number; the stream
 *   six bits a weight, one after the other from the low end of each byte */
#ifndef DREA_BF16_TABLE_H
#define DREA_BF16_TABLE_H

#include <stdint.h>
#include <stddef.h>

#define BFT_NO_MEMORY ((size_t)-1)

/* A number as it stands in a block of weights: 7 bits a byte, the low ones first. */
static inline size_t bft_num_put(uint8_t *p, uint32_t v) {
    size_t n = 0;
    for (; v > 127; v >>= 7) p[n++] = (uint8_t)(v | 128);
    p[n++] = (uint8_t)v;
    return n;
}
/* 0 and the place moved on, or -1: cut short, or more than 32 bits. */
static inline int bft_num_get(const uint8_t **p, const uint8_t *end, uint32_t *v) {
    uint32_t u = 0;
    for (int s = 0; s < 35; s += 7) {
        if (*p >= end) return -1;
        const uint32_t b = *(*p)++;
        if (s == 28 && b > 15) return -1;
        u |= (b & 127) << s;
        if (b < 128) { *v = u; return 0; }
    }
    return -1;
}

/* `words` weights at w, two bytes each. Returns the bytes written; 0 if there
 * are none, or they do not fit in cap; BFT_NO_MEMORY. */
size_t bft_encode(const uint8_t *w, size_t words, uint8_t *out, size_t cap);

/* Writes exactly `words` weights from exactly inlen bytes. 0, or -1 on malformed
 * input or if memory ran out. */
int bft_decode(const uint8_t *in, size_t inlen, uint8_t *w, size_t words);

#endif /* DREA_BF16_TABLE_H */
