/* codec_bf16.h — the weights of a model, as bfloat16, in a safetensors file.
 *
 * A bfloat16 is the upper half of a float: sign, eight bits of exponent, seven
 * of fraction. In a trained matrix the exponent is nearly known once the row and
 * the column are, the two top fraction bits lean a little with it, and the sign
 * and the last five bits are noise. So the first is predicted and coded, the
 * second coded given the first, and the third copied.
 *
 * That is the model, and it takes its time. The fast way counts instead of
 * learning: the row and the column choose one of four tables, see bf16_table.h.
 * It is what a file gets unless -x is asked for, and a tenth of a percent larger.
 *
 * A file is cut into blocks without regard to its tensors, so a block says of
 * itself what it holds: stretches of plain bytes, and stretches of weights with
 * the width of their rows and the column they begin in. The decoder needs
 * nothing else. The header of the file, which says where the tensors lie, is
 * read when compressing only; read wrongly, it costs size and never the data. */
#ifndef DREA_CODEC_BF16_H
#define DREA_CODEC_BF16_H

#include <stdint.h>
#include <stddef.h>

/* A longer header is not read, and the file goes the ordinary way. */
#define BF16_HEAD_LIMIT (100u * 1024u * 1024u)

/* Bytes at..end of the file are weights, in rows of `cols`. `columns`: the rows
 * are those of a matrix, so that a column means something. `key`: the same for two
 * tensors of one name and one shape but for the number of rows, and for others
 * hardly ever. */
typedef struct { uint64_t at, end, key; uint32_t cols; int columns; } bf16_tensor_t;
typedef struct { bf16_tensor_t *t; size_t n; uint64_t bytes; } bf16_map_t;

void bf16_init(void);                         /* idempotent; call before threads */

/* How long the header of a file of `size` bytes is, its first eight included, or
 * 0 if those eight cannot be the start of a safetensors file. */
uint64_t bf16_head_len(const uint8_t *first, size_t have, uint64_t size);

/* `head` is all of the header. 0 and the bfloat16 tensors in the order they lie
 * in, none of them over another, or -1: not such a header, or out of memory. */
int  bf16_map_read(const uint8_t *head, size_t len, uint64_t size, bf16_map_t *m);
void bf16_map_free(bf16_map_t *m);

/* The n bytes that begin at byte `at` of the file, by the model. Returns the bytes
 * written; 0 if there is nothing to gain here, or it does not fit in cap;
 * BF16_NO_MEMORY. *plain: how many of the n bytes it took for no weights. */
#define BF16_NO_MEMORY ((size_t)-1)
size_t bf16_encode(const bf16_map_t *m, uint64_t at, const uint8_t *in, size_t n, uint8_t *out, size_t cap, size_t *plain);

/* The same the fast way. 0 also where that does not serve: a block without
 * weights, or with more than a few that are zero or no number. */
size_t bf16_encode_fast(const bf16_map_t *m, uint64_t at, const uint8_t *in, size_t n, uint8_t *out, size_t cap);

/* n bytes at `from`, which are no weights, to `out`: bytes * 2 + how, and then so
 * many, as they are or with how = 1 as codec_lz.h writes them, whichever is less.
 * What that took; 0 if it does not fit in cap; BF16_NO_MEMORY. */
size_t bf16_plain_put(const uint8_t *from, size_t n, uint8_t *out, size_t cap);

/* Decode exactly n bytes of what the one and the other wrote. 0 on success, -1
 * on malformed input. */
int bf16_decode(const uint8_t *in, size_t inlen, uint8_t *out, size_t n);
int bf16_decode_fast(const uint8_t *in, size_t inlen, uint8_t *out, size_t n);
/* And of the fast way as it was until 31/12/2026, which is no longer written. */
int bf16_decode_one(const uint8_t *in, size_t inlen, uint8_t *out, size_t n);

#endif /* DREA_CODEC_BF16_H */
