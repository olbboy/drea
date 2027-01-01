/* drea_main.c — drea CLI: container format + middle-out block-parallel
 * streaming pipeline.
 *
 * "Middle-out", honestly defined: every block is compressed with zero context
 * from its neighbours, so compression AND decompression can start at any block
 * boundary — in the middle, at both ends, everywhere at once. This buys
 * multi-core throughput and random-access decode; it costs a little ratio
 * (no cross-block matches). That trade-off is the product.
 *
 * Streaming: data moves in waves of `nthreads` blocks. Peak memory is
 * O(nthreads * block_bytes), independent of file size — a 100 GB file uses the
 * same RAM as a 100 MB one. The block-size table is written as a placeholder
 * and patched by seeking back once the sizes are known.
 *
 * Container PPMO v2 (little-endian):
 *   u32 magic 'PPMO' | u8 version | u8 codec | u16 flags
 *   u64 orig_size | u32 crc32(original) | u32 block_bytes | u32 nblocks | u32 tail_len
 *   u32 meta_len | meta bytes            (meta_len is 0 for the ts and lz codecs)
 *   u32 comp_size[nblocks] | payloads... | tail raw bytes
 *
 * The vid codec stores only pixel payloads in its blocks; the text header and
 * the per-frame "FRAME\n" markers of a Y4M file live in the meta section and
 * are regenerated on decode, so they cost nothing per frame.
 *
 * Version 3 is the same layout with one difference: every payload starts with a
 * byte naming its method (block_max.h). It is written only when -x or one of
 * the codecs mp3, jpg and zip asks for methods that version 2 readers do not know, so files made
 * without them are byte for byte what they always were.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include <pthread.h>

#include "os.h"
#include "bytes.h"
#include "crc32.h"
#include "codec_ts.h"
#include "ts_table.h"
#include "codec_lz.h"
#include "codec_vid.h"
#include "y4m.h"
#include "block_max.h"
#include "codec_mp3.h"
#include "codec_pack.h"
#include "index.h"
#include "when.h"

/* "PPMO", from when this was called pied-piper. It stays, so that archives made
 * under that name still open, and come out the same byte for byte. */
#define DREA_MAGIC   0x4F4D5050u
#define DREA_VERSION 2
#define DREA_VERSION_MAX 3 /* per-block methods: -x, mp3, jpg, zip, bf16 */
#define DREA_VERSION_BASE 4 /* the same, and blocks that need another file: --base */
#define CODEC_AUTO 0       /* never stored */
#define CODEC_BF16 7       /* nor is this: a file of weights is lz, with a method to each block */
#define HDR_SIZE   32
#define MAX_THREADS 64

#define TS_BLOCK_BYTES  (512u * 1024u)  /* 64Ki f64 samples */
#define TS_TABLE_BYTES  (32u * 1024u * 1024u)   /* with columns: that much of each, up to this */
#define LZ_BLOCK_BYTES  (1024u * 1024u)
/* A model starts every block knowing nothing, and a mixing model has more to
 * learn, so its blocks are larger. -b trades the other way. */
#define MAX_BLOCK_BYTES (4u * 1024u * 1024u)
#define BLOCK_BYTES_LIMIT (64u * 1024u * 1024u)
/* A vid block is a group of frames. More frames per block means more of them
 * can use temporal prediction (only the first must be spatial), which on real
 * 1080p footage moved the ratio from 6.8x at one frame per block to 11.6x at
 * ten. It also scales the working set, so the wave holds fewer blocks at once
 * rather than shrinking the group: throughput is the cheaper thing to give up. */
#define VID_GOP_FRAMES   10
#define VID_WAVE_BUDGET  (768u * 1024u * 1024u)
/* Ten frames of 8K 4:4:4 fit. The limit binds both directions: the reader once
 * had a smaller one than the writer, and turned down every 4K archive. */
#define VID_BLOCK_LIMIT  (1024u * 1024u * 1024u)
#define VID_BYTES_PER_BLOCK 4   /* plain + coded + residual + staging */

/* ---------------- wave: one batch of up to nthreads independent blocks ------ */

typedef struct {
    int      codec;
    int      max;                 /* version 3 payloads */
    int      nthreads;
    int      share;               /* ts: threads to share out among the blocks of a wave */
    int      inner;               /* so many within each, where a codec can use them */
    int      cols;                /* ts: columns the numbers are rows of */
    const bf16_map_t *weights;    /* where they lie in the file, if it is one of them */
    uint64_t at;                  /* then: the byte of the file this wave begins at */
    int      deep;                /* and whether -x was asked for */
    const delta_base_t *base;     /* what they came from, or NULL */
    const delta_map_t  *from;     /* and which from where; compressing only */
    int      why[MAX_THREADS];    /* decoding: what became of each slot */
    int      nslots;              /* slots actually filled this wave */
    uint32_t block_bytes;
    uint32_t slot_cap;            /* capacity of each compressed slot */

    uint8_t *plain;               /* nthreads * block_bytes */
    uint8_t *coded;               /* nthreads * slot_cap    */
    uint64_t plain_len[MAX_THREADS];
    uint32_t coded_len[MAX_THREADS];
    uint32_t crc[MAX_THREADS];    /* CRC over the ORIGINAL bytes of this block */

    /* vid only: geometry and the marker bytes elided from the payload */
    vid_geom_t geom;
    uint32_t   frame_bytes;
    uint32_t   marker_len;

    lz_scratch_t  lz[MAX_THREADS];
    vid_scratch_t vid[MAX_THREADS];
    int      has_scratch;
    int      error;               /* sticky, set by any worker */
} wave_t;

static uint8_t *slot_plain(wave_t *w, int s) { return w->plain + (size_t)s * w->block_bytes; }
static uint8_t *slot_coded(wave_t *w, int s) { return w->coded + (size_t)s * w->slot_cap; }

/* Length in the ORIGINAL file of the bytes a block covers. For vid the stored
 * payload omits the per-frame markers, so the two differ. */
static uint64_t slot_orig_len(const wave_t *w, int s) {
    if (w->codec != CODEC_VID) return w->plain_len[s];
    return w->plain_len[s] / w->frame_bytes * (w->frame_bytes + w->marker_len);
}

/* CRC of those original bytes: each frame is a marker followed by its payload,
 * so fold the two per frame. */
static uint32_t vid_block_crc(const wave_t *w, const uint8_t *payload, uint64_t len) {
    uint32_t crc = 0;
    uint32_t mcrc = w->marker_len ? drea_crc32(0, Y4M_MARKER, w->marker_len) : 0;
    for (uint64_t off = 0; off < len; off += w->frame_bytes) {
        if (w->marker_len) crc = drea_crc32_combine(crc, mcrc, w->marker_len);
        crc = drea_crc32_combine(crc, drea_crc32(0, payload + off, w->frame_bytes),
                               w->frame_bytes);
    }
    return crc;
}

/* Dimensions are stored in 16 bits, and one frame has to fit in a block. */
static int vid_storable(const vid_geom_t *g) {
    uint64_t fb = g->w > 65535 || g->h > 65535 ? 0 : vid_frame_bytes(g);
    return fb > 0 && fb <= VID_BLOCK_LIMIT;
}

/* As many blocks at once as the memory budget allows, at least one. */
static int vid_threads(int nthreads, uint32_t block_bytes) {
    int fit = (int)(VID_WAVE_BUDGET / ((uint64_t)block_bytes * VID_BYTES_PER_BLOCK));
    return fit < 1 ? 1 : nthreads > fit ? fit : nthreads;
}

/* Whole archives in one block unfold to several times their size. */
#define IS_PACK(c) ((c) == CODEC_JPG || (c) == CODEC_ZIP)
#define IS_SLOW(c) ((c) == CODEC_MP3 || IS_PACK(c))      /* version 3 without -x */
static int pack_threads(int codec, int nthreads, uint32_t block_bytes) {
    int fit = (int)((1024u * 1024u * 1024u) / 8 / block_bytes);
    return !IS_PACK(codec) || nthreads <= fit ? nthreads : fit < 1 ? 1 : fit;
}

/* A table is one large block, and its columns are what can be shared out. So few
 * blocks at a time, and what threads are left over go inside them, see wave_run. */
static int ts_threads(int nthreads, uint32_t block_bytes, int max, uint64_t nblocks) {
    int n = nthreads, fit = (int)(2 * TS_TABLE_BYTES / block_bytes);
    if (block_bytes > (max ? MAX_BLOCK_BYTES : TS_BLOCK_BYTES)) {
        if (n > fit) n = fit < 1 ? 1 : fit;
        if ((uint64_t)n > nblocks) n = nblocks ? (int)nblocks : 1;
    }
    return n;
}

typedef struct { wave_t *w; int tid; } warg_t;

static void *wave_compress(void *p) {
    warg_t *a = p; wave_t *w = a->w;
    for (int s = a->tid; s < w->nslots; s += w->nthreads) {
        uint8_t *src = slot_plain(w, s);
        uint64_t len = w->plain_len[s];
        size_t r;
        if (w->max) {
            w->crc[s] = w->codec == CODEC_VID ? vid_block_crc(w, src, len)
                                              : drea_crc32(0, src, len);
            r = w->base    ? bm_encode_given(w->from, w->base, w->weights, w->at + (uint64_t)s * w->block_bytes, src, len,
                                             slot_coded(w, s), w->slot_cap, w->deep)
              : w->weights ? bm_encode_bf16(w->weights, w->at + (uint64_t)s * w->block_bytes, src, len,
                                            slot_coded(w, s), w->slot_cap, w->deep)
                           : bm_encode(w->codec, src, len, &w->geom, &w->vid[a->tid],
                                       w->cols, slot_coded(w, s), w->slot_cap, w->inner);
        } else if (w->codec == CODEC_TS) {
            w->crc[s] = drea_crc32(0, src, len);
            le_doubles(src, len / 8);
            r = ts_encode_rows((const double *)src, len / 8, w->cols, slot_coded(w, s), w->slot_cap, w->inner);
        } else if (w->codec == CODEC_LZ) {
            w->crc[s] = drea_crc32(0, src, len);
            r = lz_encode(&w->lz[a->tid], src, len, slot_coded(w, s), w->slot_cap);
        } else {
            w->crc[s] = vid_block_crc(w, src, len);
            r = vid_encode(&w->vid[a->tid], src, len, &w->geom,
                           slot_coded(w, s), w->slot_cap);
        }
        if (r == 0 && len > 0) { w->error = 1; return NULL; }
        w->coded_len[s] = (uint32_t)r;
    }
    return NULL;
}

static void *wave_decompress(void *p) {
    warg_t *a = p; wave_t *w = a->w;
    for (int s = a->tid; s < w->nslots; s += w->nthreads) {
        uint8_t *dst = slot_plain(w, s);
        uint64_t len = w->plain_len[s];
        int rc;
        if (w->base)
            rc = bm_decode_given(w->base, slot_coded(w, s), w->coded_len[s], dst, len);
        else if (w->max)
            rc = bm_decode(w->codec, slot_coded(w, s), w->coded_len[s], dst, len, &w->geom, w->inner);
        else if (w->codec == CODEC_TS) {
            rc = ts_decode_rows(slot_coded(w, s), w->coded_len[s], (double *)dst, len / 8, w->inner);
            le_doubles(dst, len / 8);
        } else if (w->codec == CODEC_LZ)
            rc = lz_decode(slot_coded(w, s), w->coded_len[s], dst, len);
        else
            rc = vid_decode(slot_coded(w, s), w->coded_len[s], dst, len, &w->geom);
        w->why[s] = rc;
        if (rc != 0) { w->error = 1; return NULL; }
        w->crc[s] = (w->codec == CODEC_VID) ? vid_block_crc(w, dst, len)
                                            : drea_crc32(0, dst, len);
    }
    return NULL;
}

static int wave_run(wave_t *w, void *(*fn)(void *)) {
    pthread_t th[MAX_THREADS];
    warg_t args[MAX_THREADS];
    int n = w->nthreads < w->nslots ? w->nthreads : w->nslots;
    w->inner = n && w->share > n ? (w->share + n - 1) / n : 1;
    if (n == 1) {                       /* nothing to run beside */
        args[0].w = w; args[0].tid = 0;
        fn(&args[0]);
        return w->error ? -1 : 0;
    }
    for (int t = 0; t < n; t++) {
        args[t].w = w; args[t].tid = t;
        if (pthread_create(&th[t], NULL, fn, &args[t]) != 0) { n = t; break; }
    }
    if (n == 0) {                     /* no thread could start: run inline */
        args[0].w = w; args[0].tid = 0;
        w->nthreads = 1;
        fn(&args[0]);
    }
    for (int t = 0; t < n; t++) pthread_join(th[t], NULL);
    return w->error ? -1 : 0;
}

static int wave_alloc(wave_t *w, int codec, int max, int nthreads, uint32_t block_bytes) {
    memset(w, 0, sizeof *w);
    w->codec = codec;
    w->max = max;
    w->nthreads = nthreads;
    w->inner = w->cols = 1;
    w->weights = NULL; w->at = 0; w->deep = 0;
    w->base = NULL; w->from = NULL;
    w->block_bytes = block_bytes;
    w->slot_cap = (uint32_t)(max ? bm_max_size(block_bytes)
                           : codec == CODEC_TS  ? ts_max_comp_size(block_bytes / 8)
                           : codec == CODEC_VID ? vid_max_comp_size(block_bytes)
                                                : lz_max_comp_size(block_bytes));
    w->plain = malloc((size_t)nthreads * block_bytes);
    w->coded = malloc((size_t)nthreads * w->slot_cap);
    if (!w->plain || !w->coded) { free(w->plain); free(w->coded); return -1; }
    return 0;
}

/* Only the compress path needs per-worker working buffers. */
static int wave_alloc_scratch(wave_t *w) {
    if (w->codec == CODEC_TS || (w->max && w->codec != CODEC_VID)) return 0;
    for (int t = 0; t < w->nthreads; t++) {
        int rc = (w->codec == CODEC_LZ)
               ? lz_scratch_init(&w->lz[t], w->block_bytes)
               : vid_scratch_init(&w->vid[t], w->block_bytes, w->frame_bytes,
                                  w->block_bytes == w->frame_bytes);
        if (rc != 0) {
            for (int u = 0; u < t; u++) {
                if (w->codec == CODEC_LZ) lz_scratch_free(&w->lz[u]);
                else                      vid_scratch_free(&w->vid[u]);
            }
            return -1;
        }
    }
    w->has_scratch = 1;
    return 0;
}

static void wave_free(wave_t *w) {
    if (w->has_scratch) {
        for (int t = 0; t < w->nthreads; t++) {
            if (w->codec == CODEC_LZ)       lz_scratch_free(&w->lz[t]);
            else if (w->codec == CODEC_VID) vid_scratch_free(&w->vid[t]);
        }
    }
    free(w->plain); free(w->coded);
}

/* ---------------- small helpers ---------------- */

static void report(const char *what, const char *inp, const char *outp,
                   uint64_t in_bytes, uint64_t out_bytes, double ms,
                   const char *extra) {
    double secs = ms / 1000.0;
    fprintf(stderr, "drea: %s %s -> %s | %llu -> %llu bytes  ratio=%.3fx  %.1f MB/s  %.1f ms%s\n",
            what, inp, outp,
            (unsigned long long)in_bytes, (unsigned long long)out_bytes,
            out_bytes ? (double)in_bytes / (double)out_bytes : 0.0,
            secs > 0 ? in_bytes / 1e6 / secs : 0.0, ms, extra ? extra : "");
}

/* ---------------- vid meta section ---------------- */

#define VID_META_FIXED 12   /* w, h, cw, ch, marker_len, hdr_len */

static uint32_t vid_meta_write(const y4m_info_t *y, uint8_t *buf) {
    put_u16(buf + 0, (uint16_t)y->geom.w);
    put_u16(buf + 2, (uint16_t)y->geom.h);
    put_u16(buf + 4, (uint16_t)y->geom.cw);
    put_u16(buf + 6, (uint16_t)y->geom.ch);
    put_u16(buf + 8, (uint16_t)y->marker_len);
    put_u16(buf + 10, (uint16_t)y->hdr_len);
    memcpy(buf + VID_META_FIXED, y->hdr, y->hdr_len);
    return VID_META_FIXED + y->hdr_len;
}

static int vid_meta_read(const uint8_t *buf, uint32_t len, y4m_info_t *y) {
    if (len < VID_META_FIXED) return -1;
    memset(y, 0, sizeof *y);
    y->geom.w  = get_u16(buf + 0);
    y->geom.h  = get_u16(buf + 2);
    y->geom.cw = get_u16(buf + 4);
    y->geom.ch = get_u16(buf + 6);
    y->marker_len = get_u16(buf + 8);
    y->hdr_len    = get_u16(buf + 10);
    if (y->geom.w <= 0 || y->geom.h <= 0) return -1;
    if (y->marker_len > Y4M_MARKER_LEN) return -1;
    if (y->hdr_len > Y4M_MAX_HDR || VID_META_FIXED + y->hdr_len != len) return -1;
    memcpy(y->hdr, buf + VID_META_FIXED, y->hdr_len);
    return 0;
}

/* ---------------- the base: the file that weights came from ----------------
 * An archive says which it needs, for people and to tell the wrong one before a
 * block does: its size, the CRC-32 of its header, and its name. The name is only
 * ever shown, never opened. */

#define BASE_META_FIXED 13   /* size, CRC, length of the name */
#define BASE_NAME_MAX   255
#define META_MAX (VID_META_FIXED + Y4M_MAX_HDR > BASE_META_FIXED + BASE_NAME_MAX ? VID_META_FIXED + Y4M_MAX_HDR \
                                                                                 : BASE_META_FIXED + BASE_NAME_MAX)

typedef struct { uint64_t size; uint32_t head_crc; char name[BASE_NAME_MAX + 1]; } base_id_t;

typedef struct {
    FILE        *f;
    base_id_t    id;
    bf16_map_t   map;
    delta_base_t base;
} base_file_t;

/* Where the bfloat16 weights of a safetensors file lie, read from its header.
 * Nothing in *m if it is no such file, or the header cannot be believed. Returns
 * the CRC of the header, 0 if there is none. */
static uint32_t read_weights(FILE *f, uint64_t size, bf16_map_t *m) {
    uint8_t first[9];
    const size_t have = fread(first, 1, sizeof first, f);
    const uint64_t len = bf16_head_len(first, have, size);
    uint8_t *head = len ? malloc((size_t)len) : NULL;
    uint32_t crc = 0;
    rewind(f);
    m->t = NULL; m->n = 0; m->bytes = 0;
    if (head && fread(head, 1, (size_t)len, f) == len) {
        crc = drea_crc32(0, head, (size_t)len);
        bf16_map_read(head, (size_t)len, size, m);
    }
    free(head);
    rewind(f);
    return crc;
}

static int read_base(void *from, uint64_t at, uint8_t *to, size_t n) { return os_read_at(from, at, to, n); }

static void base_close(base_file_t *b) {
    if (b->f) fclose(b->f);
    bf16_map_free(&b->map);
    b->f = NULL;
}

/* 0, or it has said why not. base_close() either way. */
static int base_open(base_file_t *b, const char *path) {
    memset(b, 0, sizeof *b);
    b->f = os_open(path, "rb");
    if (!b->f || os_size(path, &b->id.size) != 0) { fprintf(stderr, "drea: cannot open %s\n", path); return -1; }
    b->id.head_crc = read_weights(b->f, b->id.size, &b->map);
    const char *name = path;
    for (const char *p = path; *p; p++)
        if (*p == '/' || *p == '\\') name = p + 1;
    size_t len = strlen(name);
    if (len > BASE_NAME_MAX)                       /* not in the middle of a character */
        for (len = BASE_NAME_MAX; len && ((uint8_t)name[len] & 0xC0) == 0x80;) len--;
    memcpy(b->id.name, name, len);
    b->base = (delta_base_t){read_base, b->f, b->id.size};
    return 0;
}

static uint32_t base_meta_write(const base_id_t *id, uint8_t *buf) {
    const size_t len = strlen(id->name);
    put_u64(buf, id->size);
    put_u32(buf + 8, id->head_crc);
    buf[12] = (uint8_t)len;
    memcpy(buf + BASE_META_FIXED, id->name, len);
    return (uint32_t)(BASE_META_FIXED + len);
}

/* The name comes out fit to be shown: without what a terminal would act on. */
static int base_meta_read(const uint8_t *buf, uint32_t len, base_id_t *id) {
    if (len < BASE_META_FIXED || len != BASE_META_FIXED + (uint32_t)buf[12]) return -1;
    id->size = get_u64(buf);
    id->head_crc = get_u32(buf + 8);
    const uint8_t *p = buf + BASE_META_FIXED;
    for (uint32_t i = 0, k; i < buf[12]; i += k) {      /* a character of k bytes; what is none, or a control, a byte at a time */
        const uint32_t more = p[i] < 0xC2 ? 0 : p[i] < 0xE0 ? 1 : p[i] < 0xF0 ? 2 : p[i] < 0xF5 ? 3 : 0;
        for (k = 1; k <= more && i + k < buf[12] && (p[i + k] & 0xC0) == 0x80;) k++;
        const int shown = k == more + 1 && (more || (p[i] >= 32 && p[i] < 127)) && !(p[i] == 0xC2 && p[i + 1] < 0xA0);
        if (!shown) k = 1;
        id->name[i] = '?';
        if (shown) memcpy(id->name + i, p + i, k);
    }
    id->name[buf[12]] = 0;
    return 0;
}

/* ---------------- compress ---------------- */

/* Columns in the first `bytes` of a file of doubles, from its start, middle and
 * end. 1 also when it cannot be read; whoever reads it next will notice. */
static int count_columns(FILE *f, uint64_t bytes, int max, int threads) {
    enum { PART = 327680, TRIAL = 65536 };     /* numbers; 320 rows of the widest table */
    uint64_t n = bytes / 8;
    int parts = n <= 65536 ? 1 : 3, cols = 1;
    size_t len = (size_t)(parts == 1 ? n : n / 3 < PART ? n / 3 : PART);
    double *b = malloc((size_t)parts * len * 8 + 24);            /* all n where that is few */
    tst_part_t part[3];
    int ok = b != NULL;
    for (int i = 0; ok && i < parts; i++) {
        uint64_t at = parts == 1 ? 0 : (n - len) / 2 * (uint64_t)i;
        part[i].s = b + (size_t)i * len; part[i].n = len;
        ok = os_seek(f, at * 8) == 0 && fread(b + (size_t)i * len, 8, len, f) == len;
        if (ok) le_doubles(b + (size_t)i * len, len);
    }
    int close = 0;
    if (ok) cols = tst_columns(part, parts, &close);
    if (max && close) {                        /* in doubt, -x tries both on some of it, or all if it is little */
        const uint64_t row = (uint64_t)cols, rows = n / row, some = n <= 2 * TRIAL ? rows : TRIAL / row + 1;
        const size_t k = (size_t)((rows < some ? rows : some) * row), room = k * 8 + 1;     /* b has room */
        uint8_t *to = malloc(room), *in = (uint8_t *)b;
        if (to && os_seek(f, (rows - k / row) / 2 * row * 8) == 0 && fread(in, 8, k, f) == k) {
            const size_t apart = bm_encode(CODEC_TS, in, k * 8, NULL, NULL, cols, to, room, threads);
            const size_t whole = bm_encode(CODEC_TS, in, k * 8, NULL, NULL, 1, to, room, 1);
            /* Columns take longer to learn: 5% for that, less the more of the file this was. */
            if ((double)apart > (double)whole * (1 + 0.05 * (1 - (double)k / (double)n))) cols = 1;
        }
        free(to);
    }
    free(b);
    rewind(f);
    return cols;
}

static const char *codec_name(int codec) {
    return codec == CODEC_TS ? "ts" : codec == CODEC_LZ ? "lz"
         : codec == CODEC_VID ? "vid" : codec == CODEC_MP3 ? "mp3"
         : codec == CODEC_JPG ? "jpg" : "zip";
}

/* No -k given: look at the file. Content decides where content can tell, and a
 * bare array of doubles, which looks like nothing, goes by its name. */
/* A JPEG or a zip takes ten seconds or more per MB of what is in it. Beyond this
 * size that is for the user to ask for. */
#define PACK_AUTO_LIMIT (8u * 1024u * 1024u)

static int detect_codec(FILE *f, const char *path, int quiet) {
    uint8_t *b = malloc(1 << 20);
    size_t n = b ? fread(b, 1, 1 << 20, f) : 0;
    int codec = CODEC_LZ;
    y4m_info_t y;
    rewind(f);
    if (n >= 9 && !memcmp(b, "YUV4MPEG2", 9)) {
        uint64_t size = 0;
        if (y4m_parse(f, &y) == 0 && vid_storable(&y.geom) && os_size(path, &size) == 0) {
            uint64_t stride = vid_frame_bytes(&y.geom) + y.marker_len;
            uint64_t body = size - y.hdr_len;
            /* anything the vid codec would refuse stays with lz */
            if (body && body % stride == 0 && n >= y.hdr_len + Y4M_MARKER_LEN &&
                !memcmp(b + y.hdr_len, Y4M_MARKER, Y4M_MARKER_LEN)) codec = CODEC_VID;
        }
        rewind(f);
    } else if (mp3c_probe(b, n) >= 8) {
        codec = CODEC_MP3;
    } else if (pack_probe(b, n)) {
        uint64_t size = 0;
        int k = pack_probe(b, n) == PACK_JPG ? CODEC_JPG : CODEC_ZIP;
        if (os_size(path, &size) == 0 && size <= PACK_AUTO_LIMIT) codec = k;
        else if (!quiet) fprintf(stderr, "drea: -k %s would make this smaller, but take long; using lz\n", codec_name(k));
    } else {
        const char *dot = strrchr(path, '.');
        if (dot && !strcmp(dot, ".f64")) codec = CODEC_TS;
    }
    free(b);
    return codec;
}

typedef struct {
    int codec;                  /* CODEC_*, or CODEC_AUTO */
    int max;                    /* -x: smallest output, slowly */
    int verify;                 /* read the result back; -1 = the codec's default */
    uint32_t block_bytes;       /* -b, or 0 */
    const char *geom_spec;
    const char *rows;           /* cut: "FROM:TO" */
    const char *from, *to;      /* cut: dates, or numbers */
    const char *time;           /* index: "COLUMN[:UNIT]" */
    uint32_t cols;              /* index, cut: -c, or 0 */
    const char *base;           /* c, d, t, v: the file that the weights came from */
    int nthreads, quiet;
} opts_t;

static int read_archive(const char *inp, const char *outp, const char *refp, const char *basep,
                        int nthreads, int quiet, const char *what, index_t *x);

static int compress(const char *inp, const char *outp, const opts_t *o, const char *basep, base_file_t *b, const delta_map_t *from, int *of_use);

static int cmd_compress(const char *inp, const char *outp, const opts_t *o) {
    if (!o->base) return compress(inp, outp, o, NULL, NULL, NULL, NULL);
    opts_t alone = *o;                      /* and without the base, if that is of no use */
    alone.base = NULL; alone.codec = CODEC_BF16;
    base_file_t b;
    bf16_map_t weights = {NULL, 0, 0};
    delta_map_t from = {NULL, 0};
    uint64_t size = 0;
    int rc = 1, of_use = 0;
    if (base_open(&b, o->base) != 0) goto done;
    if (!b.map.n) {
        fprintf(stderr, "drea: %s is not a safetensors file with bfloat16 weights\n", o->base);
        goto done;
    }
    if (os_same(o->base, outp)) { fprintf(stderr, "drea: %s is the base, and will not be written over\n", outp); goto done; }
    FILE *fi = os_size(inp, &size) == 0 ? os_open(inp, "rb") : NULL;
    if (!fi) { fprintf(stderr, "drea: cannot open %s\n", inp); goto done; }
    read_weights(fi, size, &weights);
    fclose(fi);
    if (delta_map_make(&weights, &b.map, &from) != 0) { fprintf(stderr, "drea: out of memory\n"); goto done; }
    of_use = !weights.n || from.n;          /* without weights, let it say so */
    rc = of_use ? compress(inp, outp, &alone, o->base, &b, &from, &of_use) : 0;
    if (!rc && !of_use) {
        if (!o->quiet) fprintf(stderr, "drea: the base is of no use here, and the archive will not need it\n");
        rc = compress(inp, outp, &alone, NULL, NULL, NULL, NULL);
        if (rc) os_remove(outp);
    } else if (!rc && !o->quiet)
        fprintf(stderr, "drea: keep %s: %s cannot be restored without it\n", o->base, outp);
done:
    base_close(&b); bf16_map_free(&weights); delta_map_free(&from);
    return rc;
}

/* `b`, if not NULL, is the base, and `from` says which weights came from where in it.
 * *of_use: whether a block took it; if none did, what is at outp is to be written anew. */
static int compress(const char *inp, const char *outp, const opts_t *o, const char *basep, base_file_t *b, const delta_map_t *from, int *of_use) {
    int codec = o->codec, max = o->max, nthreads = o->nthreads;
    const char *geom_spec = o->geom_spec;
    uint64_t orig = 0;
    if (os_size(inp, &orig) != 0) { fprintf(stderr, "drea: cannot stat %s\n", inp); return 1; }

    FILE *fi = os_open(inp, "rb");
    if (!fi) { fprintf(stderr, "drea: cannot open %s\n", inp); return 1; }

    if (codec == CODEC_AUTO) codec = detect_codec(fi, inp, o->quiet);
    /* Weights: asked for, or most of a file that was taken for nothing else. With
     * -x they cost nothing to try, however few. */
    bf16_map_t weights = {NULL, 0, 0};
    if (o->codec == CODEC_BF16 || (o->codec == CODEC_AUTO && codec == CODEC_LZ)) {
        read_weights(fi, orig, &weights);
        if (o->codec == CODEC_BF16 && !weights.n) {
            fprintf(stderr, "drea: %s is not a safetensors file with bfloat16 weights\n", inp);
            fclose(fi); return 1;
        }
        if (o->codec == CODEC_AUTO && !max && weights.bytes < orig - weights.bytes) bf16_map_free(&weights);
        codec = CODEC_LZ;
    }
    if (IS_SLOW(codec) || weights.n) max = 1;
    if (o->block_bytes && (!max || codec == CODEC_VID)) {
        fprintf(stderr, "drea: -b applies to -x and to -k mp3, jpg, zip or bf16, and not to video\n");
        bf16_map_free(&weights); fclose(fi); return 2;
    }

    y4m_info_t y4m;
    uint8_t meta[META_MAX];
    uint32_t meta_len = b ? base_meta_write(&b->id, meta) : 0;
    uint32_t block_bytes, tail = 0;
    int cols = 1;
    uint64_t usable, nframes = 0;

    memset(&y4m, 0, sizeof y4m);
    if (codec == CODEC_VID) {
        if (geom_spec) {
            if (y4m_parse_geometry(geom_spec, &y4m) != 0) {
                fprintf(stderr, "drea: bad geometry '%s', expected WxH or WxH:420|422|444|mono\n",
                        geom_spec);
                fclose(fi); return 1;
            }
        } else if (y4m_parse(fi, &y4m) != 0) {
            fprintf(stderr, "drea: %s is not a Y4M stream. Pass -g WxH for headerless raw "
                            "planar video, or use -k lz.\n", inp);
            fclose(fi); return 1;
        }
        if (!vid_storable(&y4m.geom)) {
            fprintf(stderr, "drea: %dx%d frames are too large for the video codec. Use -k lz.\n",
                    y4m.geom.w, y4m.geom.h);
            fclose(fi); return 1;
        }
        uint64_t fb = vid_frame_bytes(&y4m.geom);
        uint64_t stride = fb + y4m.marker_len;
        uint64_t body = orig - y4m.hdr_len;
        if (fb == 0 || body == 0 || body % stride != 0) {
            fprintf(stderr, "drea: %s is not a whole number of %dx%d frames. Use -k lz.\n",
                    inp, y4m.geom.w, y4m.geom.h);
            fclose(fi); return 1;
        }
        nframes = body / stride;
        uint64_t per_block = VID_GOP_FRAMES;
        if (per_block > nframes) per_block = nframes;
        if (per_block > VID_MAX_FRAMES) per_block = VID_MAX_FRAMES;
        if (per_block * fb > VID_BLOCK_LIMIT) per_block = VID_BLOCK_LIMIT / fb;
        if (per_block < 1) per_block = 1;
        block_bytes = (uint32_t)(per_block * fb);
        /* keep the wave inside its memory budget by running fewer blocks at
         * once, rather than by shortening the group and losing temporal frames */
        nthreads = vid_threads(nthreads, block_bytes);
        usable = nframes * fb;                     /* payload only, markers elided */
        meta_len = vid_meta_write(&y4m, meta);
    } else {
        block_bytes = o->block_bytes ? o->block_bytes : IS_PACK(codec) ? BLOCK_BYTES_LIMIT
                    : max ? MAX_BLOCK_BYTES
                    : codec == CODEC_TS ? TS_BLOCK_BYTES : LZ_BLOCK_BYTES;
        if (codec == CODEC_TS && (cols = count_columns(fi, orig, max, o->nthreads)) > 1) {
            uint32_t row = (uint32_t)cols * 8, most = max ? 2 * TS_TABLE_BYTES : TS_TABLE_BYTES;
            if (!o->block_bytes) block_bytes = block_bytes < most / (uint32_t)cols ? block_bytes * (uint32_t)cols : most;
            block_bytes = block_bytes < row ? row : block_bytes / row * row;
        }
        /* one short block instead of a buffer nobody fills */
        if (max && orig < block_bytes) block_bytes = orig < 8 ? 8 : (uint32_t)((orig + 7) / 8 * 8);
        nthreads = pack_threads(codec, nthreads, block_bytes);
        tail = codec == CODEC_TS ? (uint32_t)(orig % 8) : 0;
        usable = orig - tail;
        if (codec == CODEC_TS)
            nthreads = ts_threads(nthreads, block_bytes, max, (usable + block_bytes - 1) / block_bytes);
    }

    uint64_t nblocks64 = (usable + block_bytes - 1) / block_bytes;
    if (nblocks64 > 0xFFFFFFFFull) {
        fprintf(stderr, "drea: file too large for this block size\n");
        bf16_map_free(&weights); fclose(fi); return 1;
    }
    uint32_t nblocks = (uint32_t)nblocks64;

    uint64_t probe;
    if (os_size(outp, &probe) == 0 && os_same(inp, outp)) {
        fprintf(stderr, "drea: input and output are the same file\n");
        bf16_map_free(&weights); fclose(fi); return 1;
    }
    FILE *fo = os_open(outp, "wb+");
    if (!fo) { fprintf(stderr, "drea: cannot write %s\n", outp); bf16_map_free(&weights); fclose(fi); return 1; }

    wave_t w;
    if (wave_alloc(&w, codec, max, nthreads, block_bytes) != 0) {
        fprintf(stderr, "drea: out of memory for wave buffers\n");
        bf16_map_free(&weights); fclose(fi); fclose(fo); os_remove(outp); return 1;
    }
    w.cols = cols; w.share = codec == CODEC_TS ? o->nthreads : 1;
    if (weights.n) { w.weights = &weights; w.deep = o->max; }
    if (b) { w.base = &b->base; w.from = from; *of_use = 0; }
    if (codec == CODEC_VID) {
        w.geom = y4m.geom;
        w.frame_bytes = (uint32_t)vid_frame_bytes(&y4m.geom);
        w.marker_len = y4m.marker_len;
    }
    if (wave_alloc_scratch(&w) != 0) {
        fprintf(stderr, "drea: out of memory for codec buffers\n");
        bf16_map_free(&weights); wave_free(&w); fclose(fi); fclose(fo); os_remove(outp); return 1;
    }

    uint8_t hdr[HDR_SIZE] = {0};
    put_u32(hdr + 0, DREA_MAGIC);
    hdr[4] = b ? DREA_VERSION_BASE : max ? DREA_VERSION_MAX : DREA_VERSION; hdr[5] = (uint8_t)codec;
    put_u64(hdr + 8, orig);
    put_u32(hdr + 20, block_bytes);
    put_u32(hdr + 24, nblocks);
    put_u32(hdr + 28, tail);
    fwrite(hdr, 1, HDR_SIZE, fo);
    uint8_t mlen[4]; put_u32(mlen, meta_len);
    fwrite(mlen, 1, 4, fo);
    if (meta_len) fwrite(meta, 1, meta_len, fo);

    uint32_t *table = calloc(nblocks ? nblocks : 1, sizeof(uint32_t));
    if (!table) { fprintf(stderr, "drea: out of memory\n"); goto fail; }
    if (nblocks) fwrite(table, sizeof(uint32_t), nblocks, fo);

    double t0 = os_ms();
    uint32_t crc = (codec == CODEC_VID && y4m.hdr_len)
                 ? drea_crc32(0, y4m.hdr, y4m.hdr_len) : 0;
    uint64_t written = HDR_SIZE + 4 + meta_len + 4ull * nblocks;
    uint32_t bi = 0;

    while (bi < nblocks) {
        int slots = 0;
        while (slots < nthreads && bi + (uint32_t)slots < nblocks) {
            uint64_t start = (uint64_t)(bi + slots) * block_bytes;
            uint64_t want = usable - start;
            if (want > block_bytes) want = block_bytes;
            uint8_t *dst = slot_plain(&w, slots);
            if (codec == CODEC_VID) {
                /* strip the per-frame marker as we read, checking each one */
                for (uint64_t off = 0; off < want; off += w.frame_bytes) {
                    if (w.marker_len) {
                        uint8_t m[Y4M_MARKER_LEN];
                        if (fread(m, 1, w.marker_len, fi) != w.marker_len ||
                            memcmp(m, Y4M_MARKER, w.marker_len) != 0) {
                            fprintf(stderr, "drea: unexpected frame marker in %s "
                                            "(parameterised FRAME lines are not "
                                            "supported). Use -k lz.\n", inp);
                            goto fail_table;
                        }
                    }
                    if (fread(dst + off, 1, w.frame_bytes, fi) != w.frame_bytes) {
                        fprintf(stderr, "drea: short read on %s\n", inp); goto fail_table;
                    }
                }
            } else if (fread(dst, 1, (size_t)want, fi) != want) {
                fprintf(stderr, "drea: short read on %s\n", inp); goto fail_table;
            }
            w.plain_len[slots] = want;
            slots++;
        }
        w.nslots = slots;
        w.at = (uint64_t)bi * block_bytes;
        if (wave_run(&w, wave_compress) != 0) {
            fprintf(stderr, b ? "drea: compression failed: out of memory, or the base cannot be read\n"
                              : "drea: compression failed\n");
            goto fail_table;
        }

        for (int s = 0; s < slots; s++) {
            table[bi + s] = w.coded_len[s];
            crc = drea_crc32_combine(crc, w.crc[s], slot_orig_len(&w, s));
            if (fwrite(slot_coded(&w, s), 1, w.coded_len[s], fo) != w.coded_len[s]) {
                fprintf(stderr, "drea: write failed on %s\n", outp); goto fail_table;
            }
            written += w.coded_len[s];
            if (b) *of_use |= bm_needs_base(slot_coded(&w, s), w.coded_len[s]);
        }
        bi += (uint32_t)slots;
    }

    if (tail) {
        uint8_t tbuf[8];
        if (fread(tbuf, 1, tail, fi) != tail) {
            fprintf(stderr, "drea: short read on tail\n"); goto fail_table;
        }
        crc = drea_crc32(crc, tbuf, tail);
        fwrite(tbuf, 1, tail, fo);
        written += tail;
    }

    /* patch the CRC and the placeholder size table now that both are known */
    put_u32(hdr + 16, crc);
    if (os_seek(fo, 0) != 0) {
        fprintf(stderr, "drea: output not seekable\n"); goto fail_table;
    }
    fwrite(hdr, 1, HDR_SIZE, fo);
    if (os_seek(fo, HDR_SIZE + 4 + (uint64_t)meta_len) != 0) {
        fprintf(stderr, "drea: output not seekable\n"); goto fail_table;
    }
    le_words(table, nblocks);
    if (nblocks && fwrite(table, sizeof(uint32_t), nblocks, fo) != nblocks) {
        fprintf(stderr, "drea: write failed on %s\n", outp); goto fail_table;
    }
    double t1 = os_ms();

    const int as_weights = weights.n != 0;
    bf16_map_free(&weights);
    if (fclose(fo) != 0) {
        fprintf(stderr, "drea: write error on %s\n", outp);
        free(table); fclose(fi); wave_free(&w); return 1;
    }
    fclose(fi);
    free(table);
    wave_free(&w);

    if (b && !*of_use) return 0;
    int verify = o->verify < 0 ? max || codec == CODEC_TS : o->verify;
    if (verify && read_archive(outp, NULL, inp, basep, o->nthreads, 1, "v", NULL) != 0) {
        fprintf(stderr, "drea: %s did not read back as %s, removed. Please report this.\n",
                outp, inp);
        os_remove(outp);
        return 1;
    }

    t1 = os_ms();                     /* reading back is part of the cost */
    if (!o->quiet) {
        char extra[200];
        if (codec == CODEC_VID)
            snprintf(extra, sizeof extra, " | codec=vid%s %dx%d %llu frames blocks=%u threads=%d%s",
                     max ? "+max" : "",
                     y4m.geom.w, y4m.geom.h, (unsigned long long)nframes, nblocks, nthreads,
                     verify ? " verified" : "");
        else {
            char table[24] = "";
            if (cols > 1) snprintf(table, sizeof table, " columns=%d", cols);
            snprintf(extra, sizeof extra, " | codec=%s%s%s blocks=%u threads=%d%s",
                     b ? "bf16+base" : as_weights ? "bf16" : codec_name(codec),
                     (as_weights ? o->max : max && !IS_SLOW(codec)) ? "+max" : "", table,
                     nblocks, cols > 1 ? o->nthreads : nthreads, verify ? " verified" : "");
        }
        report("c", inp, outp, orig, written, t1 - t0, extra);
    }
    return 0;

fail_table:
    free(table);
fail:
    bf16_map_free(&weights);
    wave_free(&w);
    fclose(fi); fclose(fo);
    os_remove(outp);
    return 1;
}

/* ---------------- decompress, test, verify ----------------
 * One reader, three things to do with what comes out: write it to `outp`, throw
 * it away after the CRC, or compare it with the file `refp`. */

typedef struct { FILE *out, *ref; const char *name; } sink_t;

static int sink_put(const sink_t *k, const uint8_t *p, size_t n) {
    if (k->out && fwrite(p, 1, n, k->out) != n) {
        fprintf(stderr, "drea: write failed on %s\n", k->name);
        return -1;
    }
    while (k->ref && n) {
        uint8_t buf[65536];
        size_t c = n < sizeof buf ? n : sizeof buf;
        if (fread(buf, 1, c, k->ref) != c || memcmp(buf, p, c) != 0) {
            fprintf(stderr, "drea: contents differ from %s\n", k->name);
            return -1;
        }
        p += c; n -= c;
    }
    return 0;
}

typedef struct {
    FILE    *f;                     /* at the first payload once it is open */
    const char *name;
    int      codec, max;
    int      needs_base;            /* and which: */
    base_id_t base;
    uint64_t size, orig, usable;    /* of the archive; of the original; of that, in blocks */
    uint32_t crc, block_bytes, nblocks, tail;
    uint32_t head_crc;              /* over all that comes before the first payload */
    uint64_t frame_bytes;           /* vid only, as is y4m */
    y4m_info_t y4m;
    uint32_t *table;                /* compressed size of each block */
} arc_t;

static void arc_close(arc_t *a) {
    if (a->f) fclose(a->f);
    free(a->table);
}

/* 0 if fine; otherwise it has said what is wrong. arc_close() either way. */
static int arc_open(arc_t *a, const char *inp) {
    memset(a, 0, sizeof *a);
    a->name = inp;
    a->f = os_open(inp, "rb");
    if (!a->f) { fprintf(stderr, "drea: cannot open %s\n", inp); return -1; }

    uint8_t hdr[HDR_SIZE];
    if (fread(hdr, 1, HDR_SIZE, a->f) != HDR_SIZE || get_u32(hdr) != DREA_MAGIC ||
        hdr[4] < DREA_VERSION || hdr[4] > DREA_VERSION_BASE) {
        fprintf(stderr, "drea: %s is not a PPMO v%d to v%d file\n",
                inp, DREA_VERSION, DREA_VERSION_BASE);
        return -1;
    }
    const int codec = a->codec = hdr[5];
    a->max = hdr[4] >= DREA_VERSION_MAX;
    a->needs_base = hdr[4] == DREA_VERSION_BASE;
    a->orig = get_u64(hdr + 8);
    a->crc = get_u32(hdr + 16);
    a->block_bytes = get_u32(hdr + 20);
    a->nblocks = get_u32(hdr + 24);
    a->tail = get_u32(hdr + 28);
    a->head_crc = drea_crc32(0, hdr, HDR_SIZE);

    if ((codec != CODEC_TS && codec != CODEC_LZ && codec != CODEC_VID &&
         !(a->max && IS_SLOW(codec))) || (a->needs_base && codec != CODEC_LZ) ||
        a->block_bytes == 0 ||
        a->block_bytes > (codec == CODEC_VID ? VID_BLOCK_LIMIT : BLOCK_BYTES_LIMIT) || a->tail > 8 || a->tail > a->orig) {
        fprintf(stderr, "drea: corrupt header in %s\n", inp);
        return -1;
    }

    uint8_t mbuf[4];
    if (fread(mbuf, 1, 4, a->f) != 4) {
        fprintf(stderr, "drea: truncated meta in %s\n", inp); return -1;
    }
    a->head_crc = drea_crc32(a->head_crc, mbuf, 4);
    uint32_t meta_len = get_u32(mbuf);
    if (meta_len) {
        if (meta_len > META_MAX) {
            fprintf(stderr, "drea: corrupt meta in %s\n", inp); return -1;
        }
        uint8_t meta[META_MAX];
        if (fread(meta, 1, meta_len, a->f) != meta_len ||
            (a->needs_base ? base_meta_read(meta, meta_len, &a->base) : vid_meta_read(meta, meta_len, &a->y4m)) != 0) {
            fprintf(stderr, "drea: corrupt meta in %s\n", inp); return -1;
        }
        a->head_crc = drea_crc32(a->head_crc, meta, meta_len);
    }
    if ((codec == CODEC_VID || a->needs_base) != (meta_len != 0)) {
        fprintf(stderr, "drea: meta section does not match codec in %s\n", inp);
        return -1;
    }

    if (codec == CODEC_VID) {
        a->frame_bytes = vid_frame_bytes(&a->y4m.geom);
        uint64_t stride = a->frame_bytes + a->y4m.marker_len;
        if (a->frame_bytes == 0 || a->block_bytes % a->frame_bytes != 0 || a->orig < a->y4m.hdr_len) {
            fprintf(stderr, "drea: corrupt geometry in %s\n", inp); return -1;
        }
        uint64_t body = a->orig - a->y4m.hdr_len;
        if (body == 0 || body % stride != 0) {
            fprintf(stderr, "drea: corrupt frame count in %s\n", inp); return -1;
        }
        a->usable = body / stride * a->frame_bytes;
    } else {
        a->usable = a->orig - a->tail;
    }
    if ((uint64_t)a->nblocks * a->block_bytes < a->usable ||
        (a->nblocks && (uint64_t)(a->nblocks - 1) * a->block_bytes >= a->usable)) {
        fprintf(stderr, "drea: header block count inconsistent with size\n");
        return -1;
    }
    /* before reserving a table for four billion */
    if (os_size(inp, &a->size) != 0 || (uint64_t)a->nblocks * 4 > a->size) {
        fprintf(stderr, "drea: truncated size table in %s\n", inp);
        return -1;
    }

    a->table = calloc(a->nblocks ? a->nblocks : 1, sizeof(uint32_t));
    if (!a->table) { fprintf(stderr, "drea: out of memory\n"); return -1; }
    if (a->nblocks && fread(a->table, sizeof(uint32_t), a->nblocks, a->f) != a->nblocks) {
        fprintf(stderr, "drea: truncated size table in %s\n", inp);
        return -1;
    }
    a->head_crc = drea_crc32(a->head_crc, a->table, (size_t)a->nblocks * 4);
    le_words(a->table, a->nblocks);
    return 0;
}

/* Buffers for up to `blocks` blocks of it at once. 0 if fine, or it has said why not. */
static int arc_wave(const arc_t *a, wave_t *w, int nthreads, uint64_t blocks) {
    int n = a->codec == CODEC_VID ? vid_threads(nthreads, a->block_bytes)
          : a->codec == CODEC_TS  ? ts_threads(nthreads, a->block_bytes, a->max, blocks)
                                  : pack_threads(a->codec, nthreads, a->block_bytes);
    if (wave_alloc(w, a->codec, a->max, n, a->block_bytes) != 0) {
        fprintf(stderr, "drea: out of memory for wave buffers\n");
        return -1;
    }
    w->share = a->codec == CODEC_TS ? nthreads : 1;
    if (a->codec == CODEC_VID) {
        w->geom = a->y4m.geom;
        w->frame_bytes = (uint32_t)a->frame_bytes;
        w->marker_len = a->y4m.marker_len;
    }
    for (uint32_t i = 0; i < a->nblocks; i++) {
        if (a->table[i] > w->slot_cap) {
            fprintf(stderr, "drea: corrupt size table in %s\n", a->name);
            wave_free(w);
            return -1;
        }
    }
    return 0;
}

/* Reads and decodes blocks from `bi` on, as many as go at once and none from `end`
 * on; the file is where the first of them starts. How many, or -1. */
static int arc_next(const arc_t *a, wave_t *w, uint32_t bi, uint32_t end) {
    int slots = 0;
    for (; slots < w->nthreads && (uint32_t)slots < end - bi; slots++) {
        uint32_t clen = a->table[bi + slots];
        if (fread(slot_coded(w, slots), 1, clen, a->f) != clen) {
            fprintf(stderr, "drea: truncated payload in %s\n", a->name);
            return -1;
        }
        uint64_t plen = a->usable - (uint64_t)(bi + slots) * a->block_bytes;
        w->coded_len[slots] = clen;
        w->plain_len[slots] = plen > a->block_bytes ? a->block_bytes : plen;
    }
    w->nslots = slots;
    memset(w->why, 0, sizeof w->why);
    if (wave_run(w, wave_decompress) != 0) {
        int why = 0;
        for (int s = 0; s < slots && !why; s++) why = w->why[s];
        fprintf(stderr, why == DELTA_OTHER  ? "drea: the base has changed since %s was made, or the archive is damaged\n"
                      : why == DELTA_UNREAD ? "drea: the base of %s cannot be read\n"
                                            : "drea: decompression failed (corrupt stream) in %s\n", a->name);
        return -1;
    }
    return slots;
}

/* The base at `path` for this archive, or that there is none and none is needed. 0,
 * or it has said what is wrong. base_close() either way. */
static int arc_base(const arc_t *a, base_file_t *b, const char *path) {
    memset(b, 0, sizeof *b);
    if (!a->needs_base) {
        if (path) fprintf(stderr, "drea: %s needs no base\n", a->name);
        return path ? -1 : 0;
    }
    const unsigned long long size = a->base.size;
    if (!path) {
        fprintf(stderr, "drea: %s needs the model it was made from: --base %s, %llu bytes\n", a->name, a->base.name, size);
        return -1;
    }
    if (base_open(b, path) != 0) return -1;
    if (b->id.size == a->base.size && b->id.head_crc == a->base.head_crc) return 0;
    fprintf(stderr, "drea: %s is not the base of %s, which is %s, %llu bytes\n", path, a->name, a->base.name, size);
    return -1;
}

/* Is it an archive of numbers? If not, it has said so. The tail is what does not
 * make a whole number; a longer one would be numbers that are in no block. */
static int has_rows(const arc_t *a) {
    if (a->codec == CODEC_TS && a->tail == a->orig % 8 && a->block_bytes % 8 == 0) return 1;
    fprintf(stderr, a->codec == CODEC_TS ? "drea: corrupt header in %s\n"
                                         : "drea: %s has no rows: only -k ts archives do\n", a->name);
    return 0;
}

/* The index of an archive has its name, and this after it. To be freed. */
static char *index_name(const char *inp) {
    size_t n = strlen(inp);
    char *p = malloc(n + 5);
    if (!p) { fprintf(stderr, "drea: out of memory\n"); return NULL; }
    memcpy(p, inp, n);
    memcpy(p + n, ".idx", 5);
    return p;
}

/* The earliest and latest of the times that start in these bytes of the original,
 * which begin at number `first` of it. */
static void time_span(const uint8_t *p, uint64_t len, uint64_t first, const index_t *x, double span[2]) {
    const uint64_t col = x->time - 1, skip = (col + x->cols - first % x->cols) % x->cols;
    span[0] = INFINITY; span[1] = -INFINITY;
    for (uint64_t i = skip; i < len / 8; i += x->cols) {
        double v;
        memcpy(&v, p + i * 8, 8);
        le_doubles(&v, 1);
        if (!isfinite(v)) continue;
        if (v < span[0]) span[0] = v;
        if (v > span[1]) span[1] = v;
    }
}

/* `x`, if not NULL, says in cols, time and unit what an index is to have, and is given
 * the rest of it; index_free() also after a failure. */
static int read_archive(const char *inp, const char *outp, const char *refp, const char *basep,
                        int nthreads, int quiet, const char *what, index_t *x) {
    arc_t a;
    wave_t w;
    base_file_t b;
    if (arc_open(&a, inp) != 0) { arc_close(&a); return 1; }
    if (x && !has_rows(&a)) { arc_close(&a); return 1; }
    if (arc_base(&a, &b, basep) != 0) { base_close(&b); arc_close(&a); return 1; }
    if (x) {
        x->archive_size = a.size; x->head_crc = a.head_crc; x->nblocks = a.nblocks; x->orig = a.orig;
        if (index_alloc(x) != 0) { fprintf(stderr, "drea: out of memory\n"); base_close(&b); arc_close(&a); return 1; }
    }
    if (arc_wave(&a, &w, nthreads, a.nblocks) != 0) { base_close(&b); arc_close(&a); return 1; }
    if (a.needs_base) w.base = &b.base;
    const int codec = a.codec;
    const uint32_t nblocks = a.nblocks, tail = a.tail;
    const uint64_t orig = a.orig;
    FILE *fi = a.f;

    sink_t sink = {NULL, NULL, outp ? outp : refp};
    if (outp && os_same(inp, outp)) {
        fprintf(stderr, "drea: input and output are the same file\n");
        wave_free(&w); base_close(&b); arc_close(&a); return 1;
    }
    if (outp && basep && os_same(basep, outp)) {
        fprintf(stderr, "drea: %s is the base, and will not be written over\n", outp);
        wave_free(&w); base_close(&b); arc_close(&a); return 1;
    }
    if (outp) sink.out = os_open(outp, "wb");
    if (refp) sink.ref = os_open(refp, "rb");
    if ((outp && !sink.out) || (refp && !sink.ref)) {
        fprintf(stderr, "drea: cannot open %s\n", sink.name);
        wave_free(&w); base_close(&b); arc_close(&a); return 1;
    }

    double t0 = os_ms();
    uint32_t crc = 0;
    uint32_t bi = 0;
    int failed = 0;

    if (codec == CODEC_VID && a.y4m.hdr_len) {
        if (sink_put(&sink, a.y4m.hdr, a.y4m.hdr_len)) failed = 1;
        crc = drea_crc32(0, a.y4m.hdr, a.y4m.hdr_len);
    }

    while (bi < nblocks && !failed) {
        int slots = arc_next(&a, &w, bi, nblocks);
        if (slots < 0) { failed = 1; break; }
        for (int s = 0; s < slots; s++) {
            crc = drea_crc32_combine(crc, w.crc[s], slot_orig_len(&w, s));
            if (x) {
                const uint32_t b = bi + (uint32_t)s;
                x->crc[b] = w.crc[s];
                if (x->time) time_span(slot_plain(&w, s), w.plain_len[s], (uint64_t)b * a.block_bytes / 8, x, x->span + 2 * (size_t)b);
                if (!x->coded) x->coded = (uint32_t)(a.max ? bm_block_cols : ts_block_cols)(slot_coded(&w, s), w.coded_len[s]);
            }
            const uint8_t *src = slot_plain(&w, s);
            if (codec == CODEC_VID) {
                for (uint64_t off = 0; off < w.plain_len[s]; off += w.frame_bytes) {
                    if ((w.marker_len && sink_put(&sink, (const uint8_t *)Y4M_MARKER,
                                                  w.marker_len)) ||
                        sink_put(&sink, src + off, w.frame_bytes)) { failed = 1; break; }
                }
                if (failed) break;
            } else if (sink_put(&sink, src, w.plain_len[s])) { failed = 1; break; }
        }
        bi += (uint32_t)slots;
    }

    if (!failed && tail) {
        uint8_t tbuf[8];
        if (fread(tbuf, 1, tail, fi) != tail) {
            fprintf(stderr, "drea: truncated tail in %s\n", inp);
            failed = 1;
        } else {
            crc = drea_crc32(crc, tbuf, tail);
            if (sink_put(&sink, tbuf, tail)) failed = 1;
        }
    }
    double t1 = os_ms();

    if (!failed && crc != a.crc) {
        fprintf(stderr, outp ? "drea: CRC mismatch, output discarded\n" : "drea: CRC mismatch\n");
        failed = 1;
    }
    /* the original may go on where the archive stops, and so may the archive */
    if (!failed && sink.ref && fgetc(sink.ref) != EOF) {
        fprintf(stderr, "drea: %s is longer than the archived file\n", refp);
        failed = 1;
    }
    if (!failed && !outp && fgetc(fi) != EOF) {
        fprintf(stderr, "drea: unexpected data after the end of %s\n", inp);
        failed = 1;
    }
    if (sink.ref) fclose(sink.ref);
    if (sink.out && fclose(sink.out) != 0) {
        fprintf(stderr, "drea: write error on %s\n", outp); failed = 1;
    }
    wave_free(&w);
    base_close(&b); arc_close(&a);

    if (failed) { if (outp) os_remove(outp); return 1; }

    if (!quiet) {
        char extra[64];
        snprintf(extra, sizeof extra, " | %s threads=%d",
                 refp ? "IDENTICAL, CRC OK" : "CRC OK", w.nthreads);
        report(what, inp, outp ? outp : refp ? refp : "(nothing)", orig, orig, t1 - t0, extra);
    }
    return 0;
}

/* ---------------- index, cut ----------------
 * Some rows out of an archive of numbers, reading and decoding no other blocks than
 * those they are in. Whether these are right is for the index to say, see index.h. */

/* Rows of `cols` numbers in the original; what follows the last whole one is none. */
static uint64_t rows_in(uint64_t orig, uint32_t cols) { return orig / 8 / cols; }

/* "COLUMN" or "COLUMN:UNIT" */
static int time_column(const char *s, index_t *x) {
    uint32_t v = 0;
    const char *p = s;
    for (; *p >= '0' && *p <= '9' && v < x->cols; p++) v = v * 10 + (uint32_t)(*p - '0');
    int unit = *p == ':' ? when_unit(p + 1) : *p ? -1 : WHEN_COUNT;
    if (p == s || v >= x->cols || unit < 0) return -1;
    x->time = v + 1;
    x->unit = (uint32_t)unit;
    return 0;
}

/* From the first time in the blocks to the last, for people. */
static void print_span(const index_t *x) {
    double lo = INFINITY, hi = -INFINITY;
    char a[WHEN_ROOM], b[WHEN_ROOM];
    for (uint32_t i = 0; i < x->nblocks; i++) {
        lo = fmin(lo, x->span[2 * (size_t)i]);
        hi = fmax(hi, x->span[2 * (size_t)i + 1]);
    }
    if (lo > hi) fprintf(stderr, "no times in column %u", x->time - 1);
    else fprintf(stderr, "times from %s to %s", when_print(lo, (int)x->unit, a), when_print(hi, (int)x->unit, b));
}

static int cmd_index(const char *inp, const opts_t *o) {
    index_t x = {0};
    x.cols = o->cols;
    if (o->time && (!o->cols || time_column(o->time, &x) != 0)) {
        fprintf(stderr, "drea: --time takes COLUMN:UNIT, a column counting from 0 and s, ms, us or ns; and it needs -c\n");
        return 2;
    }
    char *name = index_name(inp);
    double t0 = os_ms();
    if (name && os_same(inp, name)) {
        fprintf(stderr, "drea: %s is the archive itself\n", name);
        free(name);
        return 1;
    }
    int rc = !name || read_archive(inp, NULL, NULL, NULL, o->nthreads, 1, "index", &x);
    if (!rc && index_write(name, &x) != 0) {
        fprintf(stderr, "drea: cannot write %s\n", name);
        rc = 1;
    }
    if (!rc && !o->quiet) {
        fprintf(stderr, "drea: index %s -> %s | blocks=%u ", inp, name, x.nblocks);
        if (x.cols) fprintf(stderr, "columns=%u rows=%llu", x.cols, (unsigned long long)rows_in(x.orig, x.cols));
        else        fprintf(stderr, "coded in columns of %u, but that is a guess: cut will need -c", x.coded ? x.coded : 1);
        if (x.time) { fprintf(stderr, " | "); print_span(&x); }
        fprintf(stderr, "  %.1f ms\n", os_ms() - t0);
    }
    index_free(&x); free(name);
    return rc;
}

/* "A:B", from row A up to B but without it, counting from 0. Without A from the
 * start, without B to the end. */
static int row_range(const char *s, uint64_t rows, uint64_t *from, uint64_t *to) {
    uint64_t v[2] = {0, rows};
    for (int i = 0; i < 2; i++) {
        if (*s >= '0' && *s <= '9') {
            for (v[i] = 0; *s >= '0' && *s <= '9'; s++) {
                if (v[i] > (UINT64_MAX - 9) / 10) return -1;
                v[i] = v[i] * 10 + (uint64_t)(*s - '0');
            }
        }
        if (*s != (i ? '\0' : ':')) return -1;
        s++;
    }
    *from = v[0]; *to = v[1];
    return v[0] < v[1] && v[1] <= rows ? 0 : -1;
}

/* The rows wanted: those numbered from..to-1, or with a time from lo up to but
 * without hi. Every row whose time says so is one, wherever it is: clocks are set
 * back, and loggers write late. */
typedef struct {
    uint64_t rows, row;             /* in the original; bytes in one */
    uint64_t from, to;
    int      by_time;
    size_t   at;                    /* where in a row its time is */
    double   lo, hi;
} want_t;

static int wanted(const want_t *k, uint64_t r, const uint8_t *row) {
    if (!k->by_time) return r >= k->from && r < k->to;
    double t;
    memcpy(&t, row + k->at, 8);
    le_doubles(&t, 1);
    return isfinite(t) && t >= k->lo && t < k->hi;
}

/* Marks the blocks that rows from..to-1 are in, whole. */
static void need_rows(const arc_t *a, const want_t *k, uint64_t from, uint64_t to, uint8_t *need) {
    if (to > k->rows) to = k->rows;
    if (from >= to) return;
    const uint64_t last = (to * k->row - 1) / a->block_bytes;
    for (uint64_t b = from * k->row / a->block_bytes; b <= last; b++) need[b] = 1;
}

/* What of it wants k->lo to k->hi, by the earliest and latest time in each. */
static void need_times(const arc_t *a, const want_t *k, const index_t *x, uint8_t *need) {
    uint64_t done = 0;              /* rows before it are marked, if rows are longer than blocks */
    for (uint32_t b = 0; b < a->nblocks; b++) {
        const double *span = x->span + 2 * (size_t)b;
        if (!(span[1] >= k->lo && span[0] < k->hi)) continue;
        /* rows whose time starts in this block */
        const uint64_t start = (uint64_t)b * a->block_bytes, end = start + a->block_bytes;
        uint64_t first = start > k->at ? (start - k->at + k->row - 1) / k->row : 0;
        uint64_t past = end > k->at ? (end - k->at + k->row - 1) / k->row : 0;
        need_rows(a, k, first > done ? first : done, past, need);
        if (past > done) done = past;
    }
}

/* Rows out of bytes that come in pieces. One that lies across two is put together
 * in `part`; those before the first whole one belong to blocks that are not read. */
typedef struct {
    const want_t *k;
    const char *name;
    FILE    *out;                   /* opened with the first row: without any, nothing is touched */
    uint8_t *part;
    uint64_t at;                    /* the byte of the original that comes next */
    uint64_t rows;                  /* written */
    int      whole;                 /* has the start of the row it is in been seen? */
} rows_t;

static int put_rows(rows_t *q, const uint8_t *p, uint64_t n) {
    if (!q->out) q->out = os_open(q->name, "wb");
    q->rows += n;
    n *= q->k->row;
    return q->out && fwrite(p, 1, (size_t)n, q->out) == n ? 0 : -1;
}

static int put_piece(rows_t *q, const uint8_t *p, uint64_t len) {
    const uint64_t row = q->k->row;
    while (len) {
        const uint64_t in = q->at % row, r = q->at / row;
        if (!in) q->whole = 1;
        if (in || len < row) {      /* a part of a row */
            uint64_t n = row - in < len ? row - in : len;
            if (q->whole) memcpy(q->part + in, p, (size_t)n);
            if (q->whole && in + n == row && wanted(q->k, r, q->part) && put_rows(q, q->part, 1) != 0) return -1;
            p += n; len -= n; q->at += n;
            continue;
        }
        /* as many together as are alike */
        const uint64_t most = len / row;
        const int yes = wanted(q->k, r, p);
        uint64_t n = 1;
        while (n < most && wanted(q->k, r + n, p + n * row) == yes) n++;
        if (yes && put_rows(q, p, n) != 0) return -1;
        p += n * row; len -= n * row; q->at += n * row;
    }
    return 0;
}

/* What --rows, or --from and --to, ask for. 0 if fine, or it has said why not. */
static int want_what(want_t *k, const index_t *x, const opts_t *o, uint32_t cols) {
    if (o->rows) {
        if (row_range(o->rows, k->rows, &k->from, &k->to) == 0) return 0;
        fprintf(stderr, "drea: --rows takes FROM:TO, counting from 0 and without TO itself; "
                        "there are %llu rows of %u columns\n", (unsigned long long)k->rows, cols);
        return -1;
    }
    if (!x->time) {
        fprintf(stderr, "drea: the index knows no times: give drea index the column they are in, with --time\n");
        return -1;
    }
    if (cols != x->cols) {
        fprintf(stderr, "drea: the times were indexed in rows of %u columns, not %u\n", x->cols, cols);
        return -1;
    }
    k->by_time = 1;
    k->at = (size_t)(x->time - 1) * 8;
    k->lo = -INFINITY; k->hi = INFINITY;
    if ((o->from && when_parse(o->from, (int)x->unit, &k->lo) != 0) || (o->to && when_parse(o->to, (int)x->unit, &k->hi) != 0)) {
        fprintf(stderr, x->unit ? "drea: --from and --to take YYYY-MM-DD[THH:MM[:SS]], and Z or +HH:MM; without either it is UTC\n"
                                : "drea: --from and --to take numbers here: drea index was not given the unit of the times\n");
        return -1;
    }
    if (!(k->lo < k->hi)) { fprintf(stderr, "drea: --from has to be before --to\n"); return -1; }
    return 0;
}

static int cmd_cut(const char *inp, const char *outp, const opts_t *o) {
    arc_t a;
    wave_t w;
    index_t x = {0};
    want_t k = {0};
    rows_t q = {0};
    uint8_t *need = NULL;
    char *name = index_name(inp);
    int have_wave = 0, failed = 1;
    double t0 = os_ms();
    if (arc_open(&a, inp) != 0 || !name) goto done;
    if (!has_rows(&a)) goto done;
    if (index_read(name, a.nblocks, &x) != 0 || x.archive_size != a.size || x.head_crc != a.head_crc) {
        fprintf(stderr, "drea: %s is missing, damaged, older or of another archive; make it with: drea index %s\n", name, inp);
        goto done;
    }
    const uint32_t cols = o->cols ? o->cols : x.cols;
    if (!cols) {
        fprintf(stderr, "drea: give the numbers in a row with -c, here or once to drea index\n");
        goto done;
    }
    k.rows = rows_in(a.orig, cols); k.row = (uint64_t)cols * 8;
    if (want_what(&k, &x, o, cols) != 0) goto done;
    need = calloc((size_t)a.nblocks + 1, 1);
    q.part = malloc((size_t)k.row);
    if (!need || !q.part) { fprintf(stderr, "drea: out of memory\n"); goto done; }
    if (k.by_time) need_times(&a, &k, &x, need);
    else           need_rows(&a, &k, k.from, k.to, need);
    uint32_t blocks = 0;
    uint64_t coded = 0;
    for (uint32_t i = 0; i < a.nblocks; i++) if (need[i]) { blocks++; coded += a.table[i]; }

    if (os_same(inp, outp) || os_same(name, outp)) {
        fprintf(stderr, "drea: input and output are the same file\n");
        goto done;
    }
    if (arc_wave(&a, &w, o->nthreads, blocks) != 0) goto done;
    have_wave = 1;
    q.k = &k; q.name = outp;

    failed = 0;
    uint64_t at = HDR_SIZE + 4 + (uint64_t)a.nblocks * 4;       /* where block bi starts */
    for (uint32_t bi = 0; bi < a.nblocks && !failed; ) {
        if (!need[bi]) { at += a.table[bi++]; continue; }
        uint32_t end = bi;                                      /* those next to each other at one go */
        while (end < a.nblocks && need[end]) end++;
        q.at = (uint64_t)bi * a.block_bytes; q.whole = 0;
        if (os_seek(a.f, at) != 0) { fprintf(stderr, "drea: cannot seek in %s\n", inp); failed = 1; }
        while (bi < end && !failed) {
            int slots = arc_next(&a, &w, bi, end);
            if (slots < 0) failed = 1;
            for (int s = 0; s < slots && !failed; s++) {
                at += a.table[bi];
                if (w.crc[s] != x.crc[bi++]) {
                    fprintf(stderr, "drea: CRC mismatch, output discarded\n");
                    failed = 1;
                } else if (put_piece(&q, slot_plain(&w, s), w.plain_len[s]) != 0) {
                    fprintf(stderr, "drea: cannot write %s\n", outp);
                    failed = 1;
                }
            }
        }
    }
    if (q.out && fclose(q.out) != 0 && !failed) { fprintf(stderr, "drea: write error on %s\n", outp); failed = 1; }
    if (!failed && !q.rows) {
        fprintf(stderr, "drea: no rows in that time; there are ");
        print_span(&x);
        fprintf(stderr, "\n");
        failed = 1;
    }
    if (failed) { if (q.out) os_remove(outp); }
    else if (!o->quiet)
        fprintf(stderr, "drea: cut %s -> %s | rows=%llu of %llu, columns=%u, %llu bytes | read %u of %u blocks, "
                        "%llu bytes | CRC OK  %.1f ms\n", inp, outp, (unsigned long long)q.rows,
                (unsigned long long)k.rows, cols, (unsigned long long)(q.rows * k.row), blocks, a.nblocks,
                (unsigned long long)coded, os_ms() - t0);
done:
    if (have_wave) wave_free(&w);
    arc_close(&a);
    index_free(&x);
    free(need); free(q.part); free(name);
    return failed;
}

/* ---------------- main ---------------- */

static void usage(void) {
    fprintf(stderr,
        "drea — lossless middle-out block-parallel compressor\n"
        "usage: drea c [-k ts|lz|vid|mp3|jpg|zip|bf16] [-x] [-b MB] [-g WxH[:fmt]] [-t threads]\n"
        "              [--base FILE] [--verify|--no-verify] [-q] <in> <out>\n"
        "       drea d [--base FILE] [-t threads] [-q] <in> <out>      restore\n"
        "       drea t [--base FILE] [-t threads] [-q] <in>            check an archive, write nothing\n"
        "       drea v [--base FILE] [-t threads] [-q] <in> <original> compare it with the original\n"
        "       drea index [-c columns [--time COLUMN:UNIT]] [-t threads] [-q] <in>\n"
        "              write <in>.idx, for cut\n"
        "       drea cut --rows FROM:TO [-c columns] [-t threads] [-q] <in> <out>\n"
        "       drea cut [--from TIME] [--to TIME] [-t threads] [-q] <in> <out>\n"
        "              some rows of a ts archive, reading only the blocks they are in\n"
        "  -k   ts  = float64 time-series, one column or rows of several\n"
        "       lz  = general bytes (LZSS + entropy-coded length and distance)\n"
        "       vid = raw planar video (MED spatial, temporal or motion prediction)\n"
        "       mp3 = MP3, rebuilt bit for bit on restore (slow, like -x)\n"
        "       jpg = JPEG, likewise\n"
        "       zip = zip, docx, xlsx, jar, gzip, PNG, GIF: opened, and rebuilt bit for bit\n"
        "       bf16 = the bfloat16 weights of a model in a safetensors file (fast; -x\n"
        "              tries a model of them as well: a fifth as fast, 0.1%% smaller)\n"
        "       omitted: Y4M, MP3, JPEG and zip are recognised by content (the last two\n"
        "       up to 8 MB), safetensors that is half bfloat16 or more likewise,\n"
        "       .f64 by name, everything else is lz\n"
        "  --base       the model that this one was trained on from, both safetensors with\n"
        "               bfloat16: only what differs is written, a seventh to a half of the size\n"
        "               on four models. The same file is needed to restore: keep it\n"
        "  -x   smallest output: context mixing, some 0.2 to 1 MB/s a thread, both ways\n"
        "       (tables as text, such as CSV, go column by column)\n"
        "  -b   block size in MB for -x, mp3 and bf16 (1 to 64, default 4; jpg and zip take\n"
        "       the whole file if they can). Larger is\n"
        "       smaller output, fewer blocks to run in parallel, and more memory\n"
        "  -g   geometry for headerless raw video, e.g. 1920x1080 or 640x480:422\n"
        "       (fmt = 420 | 422 | 444 | mono; omit for Y4M, which self-describes)\n"
        "  -t   worker threads (default: online CPU count, max %d)\n"
        "  --rows       counted from 0, TO itself not included; either may be left out\n"
        "  --from, --to   2026-07-20, or 2026-07-20T06:30:00+07:00; UTC if no zone is given.\n"
        "               TO itself is not included\n"
        "  --time       which column the times are in, counted from 0, and what they count\n"
        "               since 1970: s, ms, us or ns. Without :UNIT, --from and --to are numbers\n"
        "  -c   numbers in a row; what index is given, cut goes by unless given another\n"
        "  --verify     read the archive back and compare before reporting success\n"
        "               (always on for ts, -x, mp3, jpg, zip and bf16 unless --no-verify)\n"
        "  -q   quiet\n"
        "\n"
        "streaming: peak RAM is O(threads x block size), independent of file size.\n"
        "honesty notes:\n"
        "  no universal ratio is claimed or possible (pigeonhole principle).\n"
        "  already-compressed input stays at ~1.0x unless drea can take it apart, as it\n"
        "  can MP3, JPEG, GIF and deflate (zip, docx, gzip, PNG). -k vid is for RAW video.\n",
        MAX_THREADS);
}

int main(int argc, char **argv) {
    os_start(&argc, &argv);
    drea_crc32_init_table(); /* before worker threads (avoid racy lazy init) */
    lz_init();
    vid_init();
    bm_init();
    if (argc < 2) { usage(); return 2; }
    const char *mode = argv[1];
    opts_t o = {0};
    o.verify = -1;
    o.nthreads = os_cpus();
    if (o.nthreads < 1) o.nthreads = 1;
    if (o.nthreads > MAX_THREADS) o.nthreads = MAX_THREADS;

    int ai = 2;
    while (ai < argc && argv[ai][0] == '-') {
        const char *a = argv[ai], *v = ai + 1 < argc ? argv[ai + 1] : NULL;
        if (strcmp(a, "-k") == 0 && v) {
            o.codec = strcmp(v, "ts") == 0  ? CODEC_TS
                    : strcmp(v, "lz") == 0  ? CODEC_LZ
                    : strcmp(v, "vid") == 0 ? CODEC_VID
                    : strcmp(v, "mp3") == 0 ? CODEC_MP3
                    : strcmp(v, "jpg") == 0 ? CODEC_JPG
                    : strcmp(v, "zip") == 0 ? CODEC_ZIP
                    : strcmp(v, "bf16") == 0 ? CODEC_BF16 : -1;
            if (o.codec < 0) { fprintf(stderr, "drea: unknown codec '%s'\n", v); return 2; }
            ai += 2;
        } else if (strcmp(a, "-g") == 0 && v) {
            o.geom_spec = v;
            o.codec = CODEC_VID;
            ai += 2;
        } else if (strcmp(a, "-t") == 0 && v) {
            o.nthreads = atoi(v);
            if (o.nthreads < 1) o.nthreads = 1;
            if (o.nthreads > MAX_THREADS) o.nthreads = MAX_THREADS;
            ai += 2;
        } else if (strcmp(a, "-b") == 0 && v) {
            int mb = atoi(v);
            if (mb < 1 || mb > 64) { fprintf(stderr, "drea: -b takes 1 to 64\n"); return 2; }
            o.block_bytes = (uint32_t)mb * 1024u * 1024u;
            ai += 2;
        } else if (strcmp(a, "-c") == 0 && v) {
            char *rest;
            long n = strtol(v, &rest, 10);
            if (n < 1 || n > 1000000 || *rest) { fprintf(stderr, "drea: -c takes 1 to 1000000\n"); return 2; }
            o.cols = (uint32_t)n;
            ai += 2;
        } else if (strcmp(a, "--rows") == 0 && v) {
            o.rows = v;
            ai += 2;
        } else if (strcmp(a, "--from") == 0 && v) { o.from = v; ai += 2;
        } else if (strcmp(a, "--to") == 0 && v) { o.to = v; ai += 2;
        } else if (strcmp(a, "--time") == 0 && v) { o.time = v; ai += 2;
        } else if (strcmp(a, "--base") == 0 && v) { o.base = v; ai += 2;
        } else if (strcmp(a, "-x") == 0) { o.max = 1; ai++;
        } else if (strcmp(a, "--verify") == 0) { o.verify = 1; ai++;
        } else if (strcmp(a, "--no-verify") == 0) { o.verify = 0; ai++;
        } else if (strcmp(a, "-q") == 0) { o.quiet = 1; ai++;
        } else { usage(); return 2; }
    }
    int left = argc - ai;
    char **f = argv + ai;

    if (o.base && (o.rows || o.cols || o.from || o.to || o.time || !strcmp(mode, "index") || !strcmp(mode, "cut"))) { usage(); return 2; }
    if (o.base && o.codec != CODEC_AUTO && o.codec != CODEC_BF16) {
        fprintf(stderr, "drea: --base goes with -k bf16, which need not be given\n");
        return 2;
    }
    if (strcmp(mode, "index") == 0 && left == 1 && !o.rows && !o.from && !o.to) return cmd_index(f[0], &o);
    if (strcmp(mode, "cut") == 0 && left == 2 && !o.time && !o.rows == (o.from || o.to)) return cmd_cut(f[0], f[1], &o);
    if (o.rows || o.cols || o.from || o.to || o.time) { usage(); return 2; }
    if (strcmp(mode, "c") == 0 && left == 2) return cmd_compress(f[0], f[1], &o);
    if (strcmp(mode, "d") == 0 && left == 2)
        return read_archive(f[0], f[1], NULL, o.base, o.nthreads, o.quiet, "d", NULL);
    if (strcmp(mode, "t") == 0 && left == 1)
        return read_archive(f[0], NULL, NULL, o.base, o.nthreads, o.quiet, "t", NULL);
    if (strcmp(mode, "v") == 0 && left == 2)
        return read_archive(f[0], NULL, f[1], o.base, o.nthreads, o.quiet, "v", NULL);
    usage();
    return 2;
}
