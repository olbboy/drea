/* block_max.h — blocks of a version 3 container.
 *
 * Version 2 ties a file to one codec. In version 3 every block starts with a
 * byte naming the method that produced it, and the encoder keeps whichever of
 * the suitable ones came out smallest. The slow context-mixing methods live
 * here, and so does the promise that asking for them can never do worse than
 * storing the block. */
#ifndef DREA_BLOCK_MAX_H
#define DREA_BLOCK_MAX_H

#include <stdint.h>
#include <stddef.h>
#include "codec_lz.h"
#include "codec_vid.h"
#include "codec_bf16.h"
#include "codec_delta.h"

#define CODEC_TS   1
#define CODEC_LZ   2
#define CODEC_VID  3
#define CODEC_MP3  4
#define CODEC_JPG  5           /* these two differ in name only: codec_pack.h */
#define CODEC_ZIP  6

void bm_init(void);                           /* idempotent; call before threads */
static inline size_t bm_max_size(size_t n) { return n + 1; }

/* `vs` is the vid scratch, needed for CODEC_VID only. `cols` is for CODEC_TS:
 * the columns the numbers are rows of, or 1. `threads` may work on one block.
 * Returns bytes written, at most n + 1, or 0 if memory ran out. */
size_t bm_encode(int codec, const uint8_t *in, size_t n, const vid_geom_t *g,
                 vid_scratch_t *vs, int cols, uint8_t *out, size_t cap, int threads);

/* The same for a block of a file of weights, which begins at byte `at` of it; the
 * archive calls such a file CODEC_LZ. The fast way, and the model where that
 * does not serve. `deep`: both, and where more than a sixteenth of the block is
 * something else, or a quarter of it comes again, the methods of CODEC_LZ as well,
 * which take long; the smallest is kept. */
size_t bm_encode_bf16(const bf16_map_t *m, uint64_t at, const uint8_t *in, size_t n,
                      uint8_t *out, size_t cap, int deep);

/* The same for one whose weights came from those of a base: as what they differ by,
 * see codec_delta.h, or as above if that is smaller. 0 also if the base could not be
 * read. Whether it took the former: bm_needs_base of what it wrote. */
size_t bm_encode_given(const delta_map_t *from, const delta_base_t *base, const bf16_map_t *m, uint64_t at,
                       const uint8_t *in, size_t n, uint8_t *out, size_t cap, int deep);
int bm_needs_base(const uint8_t *in, size_t inlen);

/* Columns a block of numbers was coded in, 0 if it does not say. */
int bm_block_cols(const uint8_t *in, size_t inlen);

/* Decodes exactly n bytes. 0 on success, -1 on malformed input. */
int bm_decode(int codec, const uint8_t *in, size_t inlen, uint8_t *out, size_t n,
              const vid_geom_t *g, int threads);
/* The same for a block of a file that has a base; what delta_decode returns. Without
 * one, blocks that need it are malformed. */
int bm_decode_given(const delta_base_t *base, const uint8_t *in, size_t inlen, uint8_t *out, size_t n);

#endif /* DREA_BLOCK_MAX_H */
