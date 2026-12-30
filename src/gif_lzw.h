/* gif_lzw.h — the data of an image in a GIF, taken apart into pixels and put back
 * together byte for byte.
 *
 * LZW leaves an encoder little to choose: when to throw its table away, and
 * whether a code stands for as many pixels as it could. Both are noted in `side`,
 * with the size of the blocks that the data is cut into.
 *
 * As in jpg_parse.h, nothing here trusts its input. */
#ifndef DREA_GIF_LZW_H
#define DREA_GIF_LZW_H

#include "jpg_parse.h"

/* The size of the blocks that start at p, with the empty one that ends them; 0 if
 * they do not end. */
size_t gif_blocks(const uint8_t *p, size_t n);

/* Reads the data of an image of `count` pixels, from the byte with the size of a
 * pixel on. Returns how many bytes gif_write is proven to reproduce from the pixels
 * and what it appends to `side`, or 0. */
size_t gif_read(const uint8_t *p, size_t n, uint8_t *px, size_t count, jpg_buf_t *side);

/* Puts it back, and moves *side. Returns the number of bytes, at most cap, or 0. */
size_t gif_write(const uint8_t **side, const uint8_t *end, const uint8_t *px, size_t count, uint8_t *out, size_t cap);

#endif /* DREA_GIF_LZW_H */
