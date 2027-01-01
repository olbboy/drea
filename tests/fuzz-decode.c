/* fuzz-decode.c — hands damaged version 3 blocks to the decoder.
 *
 * usage: fuzz-decode <rounds> <ts|ts1|mixed|lz|mp3|zip|bf16|bf16x|delta|WxH> <file> [<codec> <file> ...]
 *
 * ts1 is ts without -x, behind the same method byte; mixed is ts with -x, told
 * that the numbers are one column; bf16 is a safetensors file, as one block, and
 * delta is NAME.tuned as what it differs by from NAME.base, next to it. For each file: the block must round-trip, and
 * then `rounds` damaged copies of it (flipped bits, cut ends, random stretches, a
 * wrong method byte) must each come back as an error or as some output of the
 * right length. Which of the two
 * is the CRC's business; what this looks for is a crash, a hang, or a read or
 * write outside a buffer, so build it with -fsanitize=address,undefined. Every
 * buffer is allocated at its exact size for the same reason. */
#include "../src/block_max.h"
#include "../src/codec_ts.h"
#include "../src/ts_table.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t rng = 2463534242u;
static uint32_t rnd(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }

static uint8_t *base;
static delta_base_t from_base;
static int read_base(void *from, uint64_t at, uint8_t *to, size_t n) {
    if (at > from_base.size || n > from_base.size - at) abort();       /* the decoder has to look first */
    memcpy(to, (const uint8_t *)from + at, n);
    return 0;
}
static int decode(int delta, int codec, const uint8_t *in, size_t len, uint8_t *out, size_t n, const vid_geom_t *g) {
    return delta ? bm_decode_given(&from_base, in, len, out, n) : bm_decode(codec, in, len, out, n, g, 1);
}

int main(int argc, char **argv) {
    if (argc < 4) return 2;
    int rounds = atoi(argv[1]), refused = 0, total = 0;
    lz_init(); vid_init(); bm_init();
    for (int a = 2; a + 1 < argc; a += 2) {
        const char *k = argv[a];
        const int delta = !strcmp(k, "delta");
        vid_geom_t g = {0, 0, 0, 0};
        int codec = !strcmp(k, "ts") || !strcmp(k, "ts1") || !strcmp(k, "mixed") ? CODEC_TS : !strcmp(k, "lz") || !strncmp(k, "bf16", 4) || !strcmp(k, "delta") ? CODEC_LZ
                  : !strcmp(k, "mp3") ? CODEC_MP3 : !strcmp(k, "zip") ? CODEC_ZIP : CODEC_VID;
        FILE *f = fopen(argv[a + 1], "rb");
        if (!f) { perror(argv[a + 1]); return 2; }
        fseek(f, 0, SEEK_END);
        size_t n = (size_t)ftell(f);
        rewind(f);
        size_t fb = 0;
        if (codec == CODEC_VID) {                 /* headerless 4:2:0 */
            if (sscanf(k, "%dx%d", &g.w, &g.h) != 2) return 2;
            g.cw = (g.w + 1) / 2; g.ch = (g.h + 1) / 2;
            fb = vid_frame_bytes(&g);
            n -= n % fb;
        }
        if (codec == CODEC_TS) n -= n % 8;
        uint8_t *in = malloc(n), *enc = malloc(n * 2 + 300), *out = malloc(n);
        if (!in || !enc || !out || fread(in, 1, n, f) != n) return 2;
        fclose(f);
        vid_scratch_t vs;
        if (codec == CODEC_VID && vid_scratch_init(&vs, n, fb, 0)) return 2;
        size_t c;
        tst_part_t all = {(const double *)(void *)in, n / 8};
        int cols = codec == CODEC_TS && strcmp(k, "mixed") ? tst_columns(&all, 1, NULL) : 1;
        if (!strcmp(k, "ts1")) {
            enc[0] = 1;
            c = 1 + ts_encode_rows((const double *)(void *)in, n / 8, cols, enc + 1, n * 2 + 299, 1);
        } else if (!strncmp(k, "bf16", 4)) {      /* bf16x: as with -x */
            bf16_map_t m;
            if (bf16_map_read(in, (size_t)bf16_head_len(in, n, n), n, &m) || !m.n) return 2;
            c = bm_encode_bf16(&m, 0, in, n, enc, n + 1, k[4] == 'x');
            bf16_map_free(&m);
            if (c && enc[0] != 13 && enc[0] != 15) { fprintf(stderr, "FAIL: %s was not coded as weights\n", argv[a + 1]); return 1; }
        } else if (delta) {
            char *name = argv[a + 1];
            strcpy(strrchr(name, '.'), ".base");
            FILE *b = fopen(name, "rb");
            if (!b) { perror(name); return 2; }
            fseek(b, 0, SEEK_END);
            const size_t size = (size_t)ftell(b);
            rewind(b);
            base = malloc(size);
            if (!base || fread(base, 1, size, b) != size) return 2;
            fclose(b);
            from_base = (delta_base_t){read_base, base, size};
            bf16_map_t m, mb;
            delta_map_t from;
            if (bf16_map_read(in, (size_t)bf16_head_len(in, n, n), n, &m) ||
                bf16_map_read(base, (size_t)bf16_head_len(base, size, size), size, &mb) || delta_map_make(&m, &mb, &from)) return 2;
            c = bm_encode_given(&from, &from_base, &m, 0, in, n, enc, n + 1, 0);
            bf16_map_free(&m); bf16_map_free(&mb); delta_map_free(&from);
            if (!c || !bm_needs_base(enc, c)) { fprintf(stderr, "FAIL: %s was not coded by its base\n", name); return 1; }
        } else c = bm_encode(codec, in, n, &g, &vs, cols, enc, n + 1, 1);
        if (codec == CODEC_VID) vid_scratch_free(&vs);
        if (!c || decode(delta, codec, enc, c, out, n, &g) || memcmp(in, out, n)) {
            fprintf(stderr, "FAIL: %s does not round-trip\n", argv[a + 1]);
            return 1;
        }
        printf("  %s: method %d, %d column%s, %zu -> %zu\n", argv[a + 1], enc[0], cols, cols > 1 ? "s" : "", n, c);
        for (int r = 0; r < rounds; r++) {
            size_t len = c;
            if (r % 4 == 1) len = rnd() % c;
            uint8_t *bad = malloc(len ? len : 1);
            if (!bad) return 2;
            memcpy(bad, enc, len);
            if (r % 4 == 0 && c > 1) bad[1 + rnd() % (c - 1)] ^= (uint8_t)(1u << (rnd() & 7));
            if (r % 4 == 2 && c > 1) {
                size_t at = 1 + rnd() % (c - 1), m = 1 + rnd() % 64;
                for (size_t i = at; i < len && i < at + m; i++) bad[i] = (uint8_t)rnd();
            }
            /* early bytes steer the most, so aim there too */
            if (r % 4 == 3) bad[rnd() % (len < 24 ? len : 24)] = r % 8 == 3 ? (uint8_t)(rnd() % 9) : (uint8_t)rnd();
            refused += decode(delta, codec, bad, len, out, n, &g) != 0;
            total++;
            free(bad);
        }
        free(in); free(enc); free(out); free(base);
        base = NULL;
    }
    printf("fuzz: %d damaged blocks, %d refused outright, no crash\n", total, refused);
    return 0;
}
