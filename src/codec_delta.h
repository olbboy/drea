/* codec_delta.h — bfloat16 weights as what they differ by from those of another
 * file: the model that this one was trained on from, its base.
 *
 * On their own such weights are noise for the most part, see codec_bf16.h. Next to
 * those they began as they are not: training on moves each by a little, and by the
 * more steps between neighbouring bfloat16 the nearer to zero it was. So what is
 * written is how many steps a weight moved, and how large it was in the base
 * chooses the table that this goes by.
 *
 * A block says of itself which bytes are weights and where in the base those they
 * came from lie. The decoder needs that and the base, and reads the header of
 * neither file. Which tensor came from which is worked out when compressing only;
 * worked out wrongly, it costs size and never the data. */
#ifndef DREA_CODEC_DELTA_H
#define DREA_CODEC_DELTA_H

#include "codec_bf16.h"
#include <stdint.h>
#include <stddef.h>

void delta_init(void);                        /* idempotent; call before threads */

/* Bytes at..end of the file are weights that came from those at `base` on in the
 * base. In the order they lie in the file, none over another. */
typedef struct { uint64_t at, end, base; } delta_span_t;
typedef struct { delta_span_t *s; size_t n; } delta_map_t;

/* Tensors of one name, whose shapes differ in the number of rows at most: of those
 * the first ones, as many as both have. 0, or -1 if memory ran out. */
int  delta_map_make(const bf16_map_t *file, const bf16_map_t *base, delta_map_t *m);
void delta_map_free(delta_map_t *m);

/* The base: `size` bytes, of which read() gives n from byte `at` on and returns 0
 * if it could. Threads call it at the same time. */
typedef struct {
    int (*read)(void *from, uint64_t at, uint8_t *to, size_t n);
    void *from;
    uint64_t size;
} delta_base_t;

/* The n bytes that begin at byte `at` of the file. Returns the bytes written; 0 if
 * none of them came from the base, or it does not fit in cap, or, unless `deep`,
 * more than a quarter did not come from it;
 * DELTA_FAILED if memory ran out or the base could not be read. The quarter: weights
 * that did not are plain bytes here, which is slow and gains less than codec_bf16.h. */
#define DELTA_FAILED ((size_t)-1)
size_t delta_encode(const delta_map_t *m, const delta_base_t *base, uint64_t at,
                    const uint8_t *in, size_t n, uint8_t *out, size_t cap, int deep);

/* Decodes exactly n bytes. 0; -1 on malformed input or if memory ran out;
 * DELTA_UNREAD if the base could not be read; DELTA_OTHER if what it holds there
 * is not what the encoder saw. */
enum { DELTA_UNREAD = -2, DELTA_OTHER = -3 };
int delta_decode(const uint8_t *in, size_t inlen, const delta_base_t *base, uint8_t *out, size_t n);

#endif /* DREA_CODEC_DELTA_H */
