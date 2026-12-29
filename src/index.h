/* index.h — what stands beside an archive of numbers, so that some of its rows can
 * be read without the rest.
 *
 * An archive has one CRC, over the whole of the original: whoever reads a part of
 * it could not tell whether that part is right. The index has one for each block.
 * It is a file of its own, so that archives stay what they are and those made
 * before it can have one as well; if it is lost, `drea index` makes it again.
 *
 *   u32 magic 'DRIX' | u32 version | u64 archive_size | u32 crc32(archive up to its
 *   first payload) | u32 columns, 0 if the user did not say | u32 nblocks
 *   u32 column of times, from 1 on, 0 if none | u32 what it counts (when.h)
 *   u32 crc32(original bytes)[nblocks]
 *   f64 earliest, f64 latest time in it [nblocks], if there is a column of times
 *   u32 crc32(all of the above)                                       little-endian
 *
 * Times that are not finite are left out; a block without any has inf and -inf.
 * Version 1 had none of this, and is refused.
 *
 * The size and the first CRC tell which archive it belongs to. */
#ifndef DREA_INDEX_H
#define DREA_INDEX_H

#include <stdint.h>

typedef struct {
    uint64_t archive_size;
    uint32_t head_crc;
    uint32_t cols;
    uint32_t nblocks;
    uint32_t time;                  /* column of times + 1, or 0 */
    uint32_t unit;                  /* WHEN_* */
    uint32_t *crc;                  /* nblocks of them */
    double   *span;                 /* two for each block, if there are times */
    /* not in the file, only to tell: */
    uint64_t orig;                  /* size of the original */
    uint32_t coded;                 /* columns drea took it to have, 0 or 1 if none */
} index_t;

int index_write(const char *path, const index_t *x);        /* 0 if fine */
/* 0 if there is an undamaged index of nblocks blocks. index_free() either way. */
int index_read(const char *path, uint32_t nblocks, index_t *x);
int index_alloc(index_t *x);                               /* crc and span, for nblocks and time */
void index_free(index_t *x);

#endif /* DREA_INDEX_H */
