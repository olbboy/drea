/* bf16_table.h — bfloat16 weights by tables: the fast way of codec_bf16.h.
 *
 * The exponent and the two top fraction bits of a weight are one symbol of ten
 * bits. A block counts how often each occurs, and a table built from the counts
 * turns a symbol into a few bits and back with one lookup (tANS: the states of
 * the coder are shared out among the symbols by how often they occur, so that a
 * frequent one costs less than a bit if it must). The sign and the five low
 * fraction bits are copied, six bits a weight.
 *
 * Which of a few tables a weight goes by, and how far its symbol is moved first,
 * is for the caller to say: codec_bf16.c has it from the scales of the row and
 * the column. Those scales are written by a table too.
 *
 * What is written for a stream of symbols (numbers of 7 bits a byte, the low ones
 * first):
 *   for each table, the symbols that occur: how many, then for each, in rising
 *     order, how far it lies past the one before and how many of the 4096 states
 *     are its own; nothing more for a table without symbols
 *   the two states the encoder ended in, two bytes each; a byte that says how
 *     many bits at the start of the stream are padding; the bytes of the stream
 *     as such a number; the stream
 * After that of the weights come six bits a weight, one after the other from the
 * low end of each byte.
 *
 * Until 31/12/2026 a block had one table, of 16384 states, and nothing was moved.
 * That is still read. */
#ifndef DREA_BF16_TABLE_H
#define DREA_BF16_TABLE_H

#include <stdint.h>
#include <stddef.h>

#define BFT_NO_MEMORY ((size_t)-1)
enum { BFT_SYMBOLS = 1024, BFT_TABLES = 4 };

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

/* The ten bits of a weight that are coded; w is its two bytes. */
static inline uint32_t bft_symbol(const uint8_t *w) { return (uint32_t)(w[1] & 127) << 3 | w[0] >> 5; }

/* n symbols, each with BFT_SYMBOLS times its table added, of so many tables.
 * Returns the bytes written; 0 if there are none, or they do not fit in cap;
 * BFT_NO_MEMORY. */
size_t bft_encode(const uint16_t *sym, size_t n, int tables, uint8_t *out, size_t cap);
/* The six other bits of so many weights: (words * 6 + 7) / 8 bytes. */
void bft_rest_put(const uint8_t *w, size_t words, uint8_t *out);

/* n symbols of one table, from *p, which moves past them. 0, or -1 on malformed
 * input or if memory ran out. */
int bft_decode_symbols(const uint8_t **p, const uint8_t *end, uint16_t *sym, size_t n);

/* For the n weights that come next: the table of each, below BFT_TABLES, and what
 * to add to its symbol, modulo BFT_SYMBOLS, to have the ten bits of the weight. */
typedef void bft_next_t(void *from, uint8_t *table, uint16_t *lift, size_t n);

/* Writes exactly `words` weights from exactly inlen bytes: their symbols and the
 * six bits. 0, or -1 on malformed input or if memory ran out. */
int bft_decode(const uint8_t *in, size_t inlen, uint8_t *w, size_t words, bft_next_t *next, void *from);
/* The same for a block of one table, as they were written until 31/12/2026. */
int bft_decode_one(const uint8_t *in, size_t inlen, uint8_t *w, size_t words);

#endif /* DREA_BF16_TABLE_H */
