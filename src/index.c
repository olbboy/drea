/* index.c — see index.h */
#include "index.h"
#include "os.h"
#include "bytes.h"
#include "crc32.h"
#include <stdlib.h>

#define INDEX_MAGIC   0x58495244u       /* "DRIX" */
#define INDEX_VERSION 1
#define INDEX_HEAD    28

int index_write(const char *path, const index_t *x) {
    const size_t body = INDEX_HEAD + (size_t)x->nblocks * 4;
    uint8_t *b = malloc(body + 4);
    if (!b) return -1;
    put_u32(b, INDEX_MAGIC);
    put_u32(b + 4, INDEX_VERSION);
    put_u64(b + 8, x->archive_size);
    put_u32(b + 16, x->head_crc);
    put_u32(b + 20, x->cols);
    put_u32(b + 24, x->nblocks);
    for (uint32_t i = 0; i < x->nblocks; i++) put_u32(b + INDEX_HEAD + (size_t)i * 4, x->crc[i]);
    put_u32(b + body, drea_crc32(0, b, body));
    FILE *f = os_open(path, "wb");
    int ok = f && fwrite(b, 1, body + 4, f) == body + 4;
    if (f && fclose(f) != 0) ok = 0;
    if (f && !ok) os_remove(path);
    free(b);
    return ok ? 0 : -1;
}

int index_read(const char *path, uint32_t nblocks, index_t *x) {
    const size_t body = INDEX_HEAD + (size_t)nblocks * 4;
    FILE *f = os_open(path, "rb");
    uint8_t *b = f ? malloc(body + 5) : NULL;       /* one more, to see that it ends there */
    int ok = b && fread(b, 1, body + 5, f) == body + 4 &&
             get_u32(b + body) == drea_crc32(0, b, body) &&
             get_u32(b) == INDEX_MAGIC && get_u32(b + 4) == INDEX_VERSION && get_u32(b + 24) == nblocks;
    x->crc = ok ? malloc((size_t)nblocks * 4 + 1) : NULL;
    if (x->crc) {
        x->archive_size = get_u64(b + 8);
        x->head_crc = get_u32(b + 16);
        x->cols = get_u32(b + 20);
        x->nblocks = nblocks;
        for (uint32_t i = 0; i < nblocks; i++) x->crc[i] = get_u32(b + INDEX_HEAD + (size_t)i * 4);
    }
    free(b);
    if (f) fclose(f);
    return x->crc ? 0 : -1;
}
