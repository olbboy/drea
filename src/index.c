/* index.c — see index.h */
#include "index.h"
#include "os.h"
#include "bytes.h"
#include "crc32.h"
#include "when.h"
#include <stdlib.h>

#define INDEX_MAGIC   0x58495244u       /* "DRIX" */
#define INDEX_VERSION 2
#define INDEX_HEAD    36

static size_t body_of(uint32_t nblocks, uint32_t time) {
    return INDEX_HEAD + (size_t)nblocks * (time ? 20 : 4);
}

int index_alloc(index_t *x) {
    x->crc = malloc((size_t)x->nblocks * 4 + 1);
    x->span = x->time ? malloc((size_t)x->nblocks * 16 + 1) : NULL;
    return x->crc && (x->span || !x->time) ? 0 : -1;
}

void index_free(index_t *x) {
    free(x->crc); free(x->span);
    x->crc = NULL; x->span = NULL;
}

int index_write(const char *path, const index_t *x) {
    const size_t body = body_of(x->nblocks, x->time);
    uint8_t *b = malloc(body + 4), *p = b + INDEX_HEAD;
    if (!b) return -1;
    put_u32(b, INDEX_MAGIC);
    put_u32(b + 4, INDEX_VERSION);
    put_u64(b + 8, x->archive_size);
    put_u32(b + 16, x->head_crc);
    put_u32(b + 20, x->cols);
    put_u32(b + 24, x->nblocks);
    put_u32(b + 28, x->time);
    put_u32(b + 32, x->unit);
    for (uint32_t i = 0; i < x->nblocks; i++, p += 4) put_u32(p, x->crc[i]);
    if (x->time) {
        memcpy(p, x->span, (size_t)x->nblocks * 16);
        le_doubles(p, (size_t)x->nblocks * 2);
    }
    put_u32(b + body, drea_crc32(0, b, body));
    FILE *f = os_open(path, "wb");
    int ok = f && fwrite(b, 1, body + 4, f) == body + 4;
    if (f && fclose(f) != 0) ok = 0;
    if (f && !ok) os_remove(path);
    free(b);
    return ok ? 0 : -1;
}

int index_read(const char *path, uint32_t nblocks, index_t *x) {
    const size_t most = body_of(nblocks, 1) + 5;    /* one more, to see that it ends there */
    memset(x, 0, sizeof *x);
    FILE *f = os_open(path, "rb");
    uint8_t *b = f ? malloc(most) : NULL;
    size_t n = b ? fread(b, 1, most, f) : 0;
    int ok = n >= INDEX_HEAD + 4 && get_u32(b) == INDEX_MAGIC && get_u32(b + 4) == INDEX_VERSION &&
             get_u32(b + 24) == nblocks;
    const size_t body = ok ? body_of(nblocks, get_u32(b + 28)) : 0;
    ok = ok && n == body + 4 && get_u32(b + body) == drea_crc32(0, b, body);
    if (ok) {
        x->archive_size = get_u64(b + 8);
        x->head_crc = get_u32(b + 16);
        x->cols = get_u32(b + 20);
        x->nblocks = nblocks;
        x->time = get_u32(b + 28);
        x->unit = get_u32(b + 32);
        ok = x->time <= x->cols && x->unit <= WHEN_NS && index_alloc(x) == 0;
    }
    if (ok) {
        const uint8_t *p = b + INDEX_HEAD;
        for (uint32_t i = 0; i < nblocks; i++, p += 4) x->crc[i] = get_u32(p);
        if (x->time) {
            memcpy(x->span, p, (size_t)nblocks * 16);
            le_doubles(x->span, (size_t)nblocks * 2);
        }
    }
    free(b);
    if (f) fclose(f);
    return ok ? 0 : -1;
}
