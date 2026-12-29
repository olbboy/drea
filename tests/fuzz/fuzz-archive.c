/* fuzz-archive.c — libFuzzer entry for whole .drea files: header, geometry, size
 * table, payloads, tail. Runs the reader of the command line tool itself. */
#include <stdio.h>
#define fprintf(...) ((void)0)      /* drea explains every refusal at length */
#define main drea_main
#include "../../src/drea_main.c"
#undef main
#include <unistd.h>

static char path[64];

int LLVMFuzzerInitialize(int *argc, char ***argv) {
    (void)argc; (void)argv;
    lz_init(); vid_init(); bm_init();
    snprintf(path, sizeof path, "/dev/shm/drea-fuzz-%ld", (long)getpid());
    return 0;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    /* large blocks are legal and slow; the other limits are the reader's job */
    if (size >= HDR_SIZE && (get_u64(data + 8) > 1 << 17 || get_u32(data + 20) > 1 << 20)) return 0;
    FILE *f = fopen(path, "wb");
    if (!f) abort();
    fwrite(data, 1, size, f);
    fclose(f);
    read_archive(path, NULL, NULL, 1, 1, "t", NULL);
    /* the same as cut meets it: with an index that fits, whatever the head says */
    arc_t a;
    if (arc_open(&a, path) == 0) {
        index_t x = {a.size, a.head_crc, 1, a.nblocks, calloc((size_t)a.nblocks + 1, 4), 0, 0};
        char *name = index_name(path), out[80], last[64];
        snprintf(out, sizeof out, "%s.out", path);
        snprintf(last, sizeof last, "%llu:", a.orig >= 8 ? (unsigned long long)a.orig / 8 - 1 : 0ull);
        opts_t o = {0};
        o.nthreads = 1; o.quiet = 1;
        if (!x.crc || !name || index_write(name, &x) != 0) abort();
        o.rows = ":";  cmd_cut(path, out, &o);
        o.rows = last; cmd_cut(path, out, &o);
        remove(name); remove(out);
        free(name); free(x.crc);
    }
    arc_close(&a);
    remove(path);
    return 0;
}
