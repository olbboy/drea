/* fuzz-delta.c — libFuzzer entry for weights given those of a base: whatever the
 * two hold and wherever one says it came from the other, the block must come back;
 * and any bytes at all, taken for a block, must be refused or give some block.
 * Input: three bytes, then the base and the block, half of the rest each. The first
 * byte says where the weights begin in both, the second how many times the base is
 * mixed into the block, the third how the block is cut into spans. */
#include "../../src/block_max.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { const uint8_t *p; size_t n; } bytes_t;
static int read_base(void *from, uint64_t at, uint8_t *to, size_t n) {
    const bytes_t *b = from;
    if (at > b->n || n > b->n - at) abort();       /* it is for the codec to look first */
    memcpy(to, b->p + at, n);
    return 0;
}

static int read_nothing(void *from, uint64_t at, uint8_t *to, size_t n) { (void)from; (void)at; (void)to; (void)n; return -1; }

int LLVMFuzzerInitialize(int *argc, char ***argv) {
    (void)argc; (void)argv;
    bm_init();
    return 0;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    if (size < 3 + 2) return 0;
    const size_t half = (size - 3) / 2, lead = data[0] % 8;
    uint8_t *base = malloc(half), *in = malloc(half), *enc = malloc(half + 1), *out = malloc(half);
    memcpy(base, data + 3, half);
    memcpy(in, data + 3 + half, half);
    if (data[1] & 1) for (size_t i = 0; i < half; i++) in[i] = (uint8_t)(i % 2 ? base[i] : base[i] ^ (in[i] & data[1]));
    bytes_t b = {base, half};
    const delta_base_t from = {read_base, &b, half};
    delta_span_t s[8];
    delta_map_t m = {s, 0};
    const bf16_map_t none = {NULL, 0, 0};
    const size_t step = (size_t)(data[2] % 16 + 1) * 64;
    for (size_t at = lead; m.n < 8 && at + 32 <= half; at += step + data[2] / 16) {
        const size_t len = half - at < step ? half - at : step;
        s[m.n] = (delta_span_t){at, at + len / 2 * 2, m.n % 2 ? 0 : at};
        if (m.n % 2 && len > half) break;
        m.n++;
    }
    const size_t c = bm_encode_given(&m, &from, &none, 0, in, half, enc, half + 1, data[2] & 1);
    uint8_t *tight = malloc(c ? c : 1);
    memcpy(tight, enc, c);
    if (!c || bm_decode_given(&from, tight, c, out, half) || memcmp(in, out, half)) {
        fprintf(stderr, "%zu bytes do not round-trip\n", half);
        abort();
    }
    const delta_base_t gone = {read_nothing, NULL, half};
    if (bm_needs_base(tight, c) && bm_decode_given(&gone, tight, c, out, half) != DELTA_UNREAD) abort();
    free(tight);
    /* and what is left of the input as a block of its own */
    tight = malloc(half);
    memcpy(tight, in, half);
    delta_decode(tight, half, &from, out, (size_t)data[0] * 16 + 1 < half ? (size_t)data[0] * 16 + 1 : half);
    free(tight); free(base); free(in); free(enc); free(out);
    return 0;
}
