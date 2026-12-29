/* fuzz-bf16.c — libFuzzer entry for files of weights: the header of a
 * safetensors file is read, whatever it says, and what it calls weights must
 * come back. Input: a byte, then the file; the low seven bits of the byte are the
 * size of the blocks to cut the file into, the top one is -x. */
#include "../../src/block_max.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int LLVMFuzzerInitialize(int *argc, char ***argv) {
    (void)argc; (void)argv;
    bm_init();
    return 0;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    if (size < 2) return 0;
    const size_t block = (size_t)(data[0] & 127) * 128 + 1;     /* odd ones too */
    const int deep = data[0] >> 7;
    data++; size--;
    uint8_t *file = malloc(size);
    memcpy(file, data, size);
    bf16_map_t m;
    const uint64_t head = bf16_head_len(file, size, size);
    if (head && !bf16_map_read(file, (size_t)head, size, &m)) {
        for (size_t at = 0; at < size; at += block) {
            const size_t n = size - at < block ? size - at : block;
            uint8_t *in = malloc(n), *enc = malloc(n + 1), *out = malloc(n);
            memcpy(in, file + at, n);
            const size_t c = bm_encode_bf16(&m, at, in, n, enc, n + 1, deep);
            uint8_t *tight = malloc(c ? c : 1);
            memcpy(tight, enc, c);
            if (!c || bm_decode(CODEC_LZ, tight, c, out, n, NULL, 1) || memcmp(in, out, n)) {
                fprintf(stderr, "%zu bytes at %zu do not round-trip\n", n, at);
                abort();
            }
            free(in); free(enc); free(out); free(tight);
        }
        bf16_map_free(&m);
    }
    free(file);
    return 0;
}
