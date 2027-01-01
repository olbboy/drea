/* fuzz-archive.c — libFuzzer entry for whole .drea files: header, geometry, size
 * table, payloads, tail. Runs the reader of the command line tool itself. */
#include <stdio.h>
#define fprintf(...) ((void)0)      /* drea explains every refusal at length */
#define main drea_main
#include "../../src/drea_main.c"
#undef main
#include <unistd.h>

static char path[64], base[80];

int LLVMFuzzerInitialize(int *argc, char ***argv) {
    (void)argc; (void)argv;
    lz_init(); vid_init(); bm_init();
    snprintf(path, sizeof path, "/dev/shm/drea-fuzz-%ld", (long)getpid());
    /* the smallest file that is somebody's base, and that of the seeds of version 4 */
    snprintf(base, sizeof base, "%s.base", path);
    FILE *f = fopen(base, "wb");
    if (!f) abort();
    const char *of = getenv("DREA_FUZZ_BASE");
    FILE *g = of ? fopen(of, "rb") : NULL;
    for (int c; g && (c = fgetc(g)) != EOF;) fputc(c, f);
    if (g) fclose(g);
    fclose(f);
    return 0;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    /* large blocks are legal and slow; the other limits are the reader's job */
    if (size >= HDR_SIZE && (get_u64(data + 8) > 1 << 17 || get_u32(data + 20) > 1 << 20)) return 0;
    FILE *f = fopen(path, "wb");
    if (!f) abort();
    fwrite(data, 1, size, f);
    fclose(f);
    read_archive(path, NULL, NULL, NULL, 1, 1, "t", NULL);
    read_archive(path, NULL, NULL, base, 1, 1, "t", NULL);
    /* the same as cut meets it: with an index that fits, whatever the head says */
    arc_t a;
    if (arc_open(&a, path) == 0) {
        index_t x = {.archive_size = a.size, .head_crc = a.head_crc, .cols = 1 + size % 5, .nblocks = a.nblocks, .time = 1};
        if (index_alloc(&x) != 0) abort();
        for (uint32_t i = 0; i < a.nblocks; i++) { x.span[2 * i] = i % 3; x.span[2 * i + 1] = 2; }
        /* CRCs of what the blocks decode to, as far as they do: past them, cut writes rows */
        memset(x.crc, 0, (size_t)a.nblocks * 4);
        wave_t w;
        if (arc_wave(&a, &w, 1, a.nblocks) == 0) {
            for (uint32_t i = 0; i < a.nblocks && arc_next(&a, &w, i, i + 1) == 1; i++) x.crc[i] = w.crc[0];
            wave_free(&w);
        }
        char *name = index_name(path), out[80], last[64];
        snprintf(out, sizeof out, "%s.out", path);
        snprintf(last, sizeof last, "%llu:", a.orig >= 8 ? (unsigned long long)a.orig / 8 - 1 : 0ull);
        opts_t o = {0};
        o.nthreads = 1; o.quiet = 1;
        if (!name || index_write(name, &x) != 0) abort();
        o.rows = ":";  cmd_cut(path, out, &o);
        o.rows = last; cmd_cut(path, out, &o);
        o.rows = NULL; o.from = "1"; cmd_cut(path, out, &o);
        remove(name); remove(out);
        free(name); index_free(&x);
    }
    arc_close(&a);
    /* and the bytes as an index, whose CRC is made to fit */
    if (size >= 40) {
        uint8_t *b = malloc(size);
        if (!b || !(f = fopen(path, "wb"))) abort();
        memcpy(b, data, size);
        put_u32(b, 0x58495244u); put_u32(b + 4, 2);
        put_u32(b + size - 4, drea_crc32(0, b, size - 4));
        fwrite(b, 1, size, f);
        fclose(f);
        index_t x;
        index_read(path, get_u32(b + 24) & 0xFFFF, &x);
        index_free(&x);
        free(b);
    }
    remove(path);
    return 0;
}
