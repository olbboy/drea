/* codec_pack.c — see codec_pack.h.
 *
 * Block payload, all sizes seven bits a byte:
 *   for the newer model of text: a zero, and which dictionaries it starts from
 *   size and coded size of the plan, the plan
 *   size and coded size of the text, the text
 *   size of the noise, the noise: bytes that no model would make smaller
 *   the rest: one arithmetic-coded stream of coefficients and deflate choices
 *
 * The plan lists the parts of text and noise in turn, then describes the block as a node: how
 * many plain bytes, then a piece, and so on to the end. A piece holds a node of
 * its own (a JPEG's markers, a stream's data), which is built before the piece. A table
 * of a colour profile says how large it is; its numbers are in the stream. */
#include "codec_pack.h"
#include "codec_cm.h"
#include "codec_dfl.h"
#include "codec_icc.h"
#include "codec_jpg.h"
#include "codec_jpg2.h"
#include "codec_pix.h"
#include "crc32.h"
#include "gif_lzw.h"
#include "meta_dict.h"
#include "office_dict.h"
#include "pack_dict.h"
#include "png_dict.h"
#include <stdlib.h>
#include <string.h>

enum {
    P_END,
    P_JPEG,                    /* read, but not written any more */
    /* A deflate stream: on its own; with its Adler-32 behind it; with its CRC-32
     * and size behind it; as a zip entry, whose header in front holds the CRC-32
     * and both sizes; as one that has them behind it. */
    P_DEFLATE, P_ZLIB, P_GZIP, P_ZIP, P_ZIPLATE,
    P_IDAT,
    P_INDEX,                   /* lines of a zip's directory, which repeat its headers */
    P_PNG,                     /* a PNG file from end to end */
    P_GIF,                     /* a GIF file, but for what may be missing at its end */
    P_TABLE,                   /* a table of a colour profile */
    P_ICC,                     /* the segments of a JPEG that hold a profile between them */
    P_JPEG2,                   /* a JPEG, its coefficients by the newer model */
    P_KINDS
};

#define MAX_DEPTH  6
#define MAX_CHUNKS 65536
#define MIN_JPEG   128         /* smaller finds are not worth describing */
#define MIN_STREAM 40

/* How much of what a block of n bytes unfolds into may take time, and with
 * repeats followed in one go, how much there may be in all. Both sides hold to it. */
#define MOST ((size_t)256 << 20)
static size_t text_limit(size_t n) { return n > MOST / 24 ? MOST : n * 24 + ((size_t)4 << 20); }
static size_t wide_limit(size_t n) { return n > MOST / 160 ? MOST : n * 128 + ((size_t)16 << 20); }

typedef struct { int stride, unit; } shape_t;
static const shape_t plain = {4, 1};
#define DATA_MIN 4096
#define NOISE 1                /* a stride no text has */

typedef struct {
    jpg_buf_t plan, text, noise;
    cmc_seg_t *seg;
    size_t     nseg, segcap;
    size_t     budget;         /* bytes that may still be unfolded */
    size_t     total;          /* size of the block, for sizing models */
    size_t     wasted;         /* bytes read in vain, looking for streams */
    /* what a small archive could otherwise ask for without end; see within() */
    size_t     blocks, walked, numbers;
    cm_ac_t    ac;
    jpgc_model_t *old_jm;
    jpg2_model_t *jm;
    dflc_model_t *dm;
    pixc_t    *xm;
    iccc_t    *tm;
    int        pieces, pngs, bad;
    int        office;         /* XML is not searched for rows of a fixed length */
    /* reading */
    const uint8_t *pp, *pend, *tp, *tend;
} pk_t;

#define HOWS 28                /* kinds of zlib header; as many again for photographs */

/* The office formats, told by a name in their directory. */
#define FAMILIES 3
#define WIDE (1 << FAMILIES)   /* in the same byte: unfolded to the wider limit */
#define PNGS (WIDE * 2)        /* and: with PNG files, taken apart as such */
#define GRID (PNGS * 2)        /* and: tables in XML are read as such */
#define META (GRID * 2)        /* and: with JPEG files or colour profiles, and what comes along with those */
static const struct { const char *sign, *p; size_t n; } family[FAMILIES] = {
    {"word/document", dict_docx, sizeof dict_docx - 1}, {"xl/workbook", dict_xlsx, sizeof dict_xlsx - 1},
    {"ppt/presentation", dict_pptx, sizeof dict_pptx - 1},
};

static int holds(const uint8_t *p, size_t n, const char *s) {
    size_t l = strlen(s);
    for (const uint8_t *e = p + n, *q = p; (size_t)(e - q) >= l && (q = memchr(q, s[0], (size_t)(e - q) - l + 1)); q++)
        if (!memcmp(q, s, l)) return 1;
    return 0;
}

/* How coarse a JPEG is at the qualities most often asked for, as the library everyone uses has it. */
#define STEPS (sizeof dict_quality * 2 * 69)
static uint8_t *write_steps(uint8_t *d) {
    for (size_t q = 0; q < sizeof dict_quality; q++) for (int c = 0; c < 2; c++) {
        const uint8_t head[5] = {0xFF, 0xDB, 0, 0x43, (uint8_t)c};
        memcpy(d, head, 5); d += 5;
        for (int k = 0; k < 64; k++) {
            const int v = (dict_steps[c][jpg_zigzag[k]] * (200 - 2 * dict_quality[q]) + 50) / 100;
            *d++ = (uint8_t)(v < 1 ? 1 : v > 255 ? 255 : v);
        }
    }
    return d;
}

/* Those of `which`, a bit each, and what serves everything. */
static size_t dictionary(int which, uint8_t **out) {
    static const struct { const void *p; size_t n; } part[] = {
        {dict_office, sizeof dict_office - 1}, {dict_jpeg_a, sizeof dict_jpeg_a}, {dict_dc0, sizeof dict_dc0},
        {dict_ac0, sizeof dict_ac0}, {dict_dc1, sizeof dict_dc1}, {dict_ac1, sizeof dict_ac1}, {dict_jpeg_b, sizeof dict_jpeg_b},
    };
    size_t n = 0, k = sizeof part / sizeof *part;
    for (size_t i = 0; i < k; i++) n += part[i].n;
    for (int i = 0; i < FAMILIES; i++) if (which >> i & 1) n += family[i].n;
    if (which & PNGS) n += sizeof dict_png - 1;
    if (which & META) n += sizeof dict_meta - 1 + sizeof dict_codes_a + sizeof dict_codes_b + STEPS;
    uint8_t *d = *out = malloc(n);
    if (!d) return 0;
    for (int i = 0; i < FAMILIES; i++) if (which >> i & 1) { memcpy(d, family[i].p, family[i].n); d += family[i].n; }
    if (which & META) {
        memcpy(d, dict_meta, sizeof dict_meta - 1); d += sizeof dict_meta - 1;
        memcpy(d, dict_codes_a, sizeof dict_codes_a); d += sizeof dict_codes_a;
        memcpy(d, dict_codes_b, sizeof dict_codes_b); d += sizeof dict_codes_b;
        d = write_steps(d);
    }
    for (size_t i = 0; i < k; i++) { memcpy(d, part[i].p, part[i].n); d += part[i].n; }
    if (which & PNGS) memcpy(d, dict_png, sizeof dict_png - 1);
    return n;
}

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static uint32_t adler32(const uint8_t *p, size_t n) {
    uint32_t a = 1, b = 0;
    while (n) {
        size_t m = n < 5552 ? n : 5552;              /* no overflow this far */
        n -= m;
        while (m--) { a += *p++; b += a; }
        a %= 65521; b %= 65521;
    }
    return b << 16 | a;
}
static uint32_t le32(const uint8_t *p) { return (uint32_t)p[3] << 24 | (uint32_t)p[2] << 16 | (uint32_t)p[1] << 8 | p[0]; }
static uint32_t le16(const uint8_t *p) { return (uint32_t)p[1] << 8 | p[0]; }
static void put_le32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
static void put_be32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }

/* Adds to a running total unless it gets out of proportion to the block. */
static int within(const pk_t *k, size_t *sum, size_t more) {
    size_t max = k->total * 2 + ((size_t)4 << 20);
    if (more > max || *sum > max - more) return 0;
    *sum += more;
    return 1;
}

/* ---------------- what containers say about their contents ---------------- */

/* The bytes behind a stream of `used` bytes that holds these n. */
static size_t trailer(int kind, const uint8_t *p, size_t n, size_t used, uint8_t t[16]) {
    if (kind == P_ZLIB) { put_be32(t, adler32(p, n)); return 4; }
    if (kind == P_GZIP) { put_le32(t, drea_crc32(0, p, n)); put_le32(t + 4, (uint32_t)n); return 8; }
    if (kind != P_ZIPLATE) return 0;
    memcpy(t, "PK\7\10", 4);
    put_le32(t + 4, drea_crc32(0, p, n)); put_le32(t + 8, (uint32_t)used); put_le32(t + 12, (uint32_t)n);
    return 16;
}

#define ZIP_SUMS 14            /* where a header keeps them, 12 bytes in all */
static void zip_sums(uint8_t f[12], const uint8_t *p, size_t n, size_t used) {
    put_le32(f, drea_crc32(0, p, n)); put_le32(f + 4, (uint32_t)used); put_le32(f + 8, (uint32_t)n);
}

/* The header of the entry whose data starts at `at`: the nearest that says so. */
#define NOWHERE (~(size_t)0)
static size_t zip_header(const uint8_t *p, size_t at) {
    for (size_t d = 30; d <= at && d < 1024; d++) {
        const uint8_t *h = p + at - d;
        if (h[0] == 'P' && h[1] == 'K' && h[2] == 3 && h[3] == 4 && 30 + le16(h + 26) + le16(h + 28) == d) return at - d;
    }
    return NOWHERE;
}

/* Reads the sums of the entry at *at, moves *at behind it. -1 if there is none. */
static int zip_entry(const uint8_t *p, size_t end, size_t *at, uint8_t f[12]) {
    if (*at > end || end - *at < 30 || memcmp(p + *at, "PK\3\4", 4)) return -1;
    const uint8_t *h = p + *at;
    size_t head = 30 + (size_t)le16(h + 26) + le16(h + 28), size = le32(h + 18);
    if (head > end - *at) return -1;
    size_t from = *at + head;
    if (!(h[6] & 8)) {
        if (size > end - from) return -1;
        memcpy(f, h + ZIP_SUMS, 12);
        *at = from + size;
        return 0;
    }
    for (size_t q = from; end - q >= 16; q++)
        if (p[q] == 'P' && p[q + 1] == 'K' && p[q + 2] == 7 && p[q + 3] == 8 && le32(p + q + 8) == (uint32_t)(q - from)) {
            memcpy(f, p + q + 4, 12);
            *at = q + 16;
            return 0;
        }
    return -1;
}

static size_t zip_line(const uint8_t *p, size_t n) {   /* length of a line of the directory */
    if (n < 46 || memcmp(p, "PK\1\2", 4)) return 0;
    size_t l = 46 + (size_t)le16(p + 28) + le16(p + 30) + le16(p + 32);
    return l <= n ? l : 0;
}

/* What the header of a PNG promises, its length and name in front. */
static pix_shape_t png_shape(const uint8_t *h) { return (pix_shape_t){be32(h + 8), be32(h + 12), h[17], h[16], 0}; }
static size_t png_size(const pix_shape_t *s) { return pix_row(s) * s->h; }

static pixc_t *pixels(pk_t *k) {
    if (!k->xm && (k->xm = pixc_new(k->total))) pixc_limit(k->xm, text_limit(k->total));
    return k->xm;
}

/* Whether c more numbers of colour profiles may be coded, and the model for them is
 * there. They take two millionths of a second each. */
static int tables(pk_t *k, size_t c) {
    const size_t some = k->total * 2 + ((size_t)1 << 20), most = some < (size_t)32 << 20 ? some : (size_t)32 << 20;
    if (!c || c > most || k->numbers > most - c || (!k->tm && !(k->tm = iccc_new()))) return 0;
    k->numbers += c;
    return 1;
}

static int coefficients(pk_t *k, jpg_t *j) {
    return (k->jm || (k->jm = jpg2_new(k->total))) ? jpg2_code(k->jm, &k->ac, j) : -1;
}
static int old_coefficients(pk_t *k, jpg_t *j) {
    return (k->old_jm || (k->old_jm = jpgc_new(k->total))) ? jpgc_code(k->old_jm, &k->ac, j) : -1;
}

static void free_pk(pk_t *k) {
    free(k->plan.p); free(k->text.p); free(k->noise.p); free(k->seg);
    jpgc_free(k->old_jm); jpg2_free(k->jm); dflc_free(k->dm); pixc_free(k->xm); iccc_free(k->tm);
}

/* ---------------- taking apart ---------------- */

/* Metafiles, bitmaps, settings of printers: XML has no control characters. */
static int is_data(const uint8_t *p, size_t n) {
    size_t c = 0, m = n < 65536 ? n : 65536;
    for (size_t i = 0; i < m; i++) c += p[i] < 9 || (p[i] > 13 && p[i] < 32);
    return c > m / 32;
}

/* XML from its start, perhaps with a byte order mark in front. */
static int is_xml(const uint8_t *p, size_t n) {
    const size_t mark = n > 3 && !memcmp(p, "\xEF\xBB\xBF", 3) ? 3 : 0;
    return n > mark && p[mark] == '<';
}

static void add_part(pk_t *k, const uint8_t *p, size_t n, shape_t s) {
    if (!n) return;
    int loud = s.stride == NOISE;
    jpg_put(loud ? &k->noise : &k->text, p, n);
    if (s.stride == plain.stride && s.unit == plain.unit) {
        if (n >= 16384 && !(k->office && is_xml(p, n))) s.stride = cmc_stride(p, n);
        if (k->office && s.stride < 3) s.stride = plain.stride;      /* words, which are not rows */
        if (s.stride == plain.stride && n >= DATA_MIN && is_data(p, n)) s.unit = CMC_DATA;
    }
    if (k->nseg) {
        cmc_seg_t *l = &k->seg[k->nseg - 1];
        /* short stretches go along with what came before */
        if ((l->stride == s.stride && l->unit == s.unit) || (n < 256 && !loud && l->stride == plain.stride)) { l->len += n; return; }
    }
    if (k->nseg == k->segcap) {
        cmc_seg_t *q = realloc(k->seg, (k->segcap = k->segcap * 2 + 16) * sizeof *q);
        if (!q) { k->bad = 1; return; }
        k->seg = q;
    }
    k->seg[k->nseg++] = (cmc_seg_t){n, s.stride, s.unit};
}

/* Video, encrypted data, archives in formats unknown here: as many of one byte
 * as of any other. Trying hard on those takes minutes and gains nothing. */
#define NOISE_RUN 32768
static int is_noise(const uint8_t *p) {
    uint32_t c[256] = {0};
    for (int i = 0; i < NOISE_RUN; i++) c[p[i]]++;
    int64_t x = 0;                                   /* chi-squared; 255 +- 23 when random */
    for (int i = 0; i < 256; i++) { int64_t d = (int64_t)c[i] - NOISE_RUN / 256; x += d * d; }
    return x / (NOISE_RUN / 256) < 800;
}

static void add_text(pk_t *k, const uint8_t *p, size_t n, shape_t s) {
    size_t from = 0;
    if (s.stride == plain.stride)
        for (size_t i = 0; n - i >= NOISE_RUN; ) {
            if (!is_noise(p + i)) { i += NOISE_RUN; continue; }
            add_part(k, p + from, i - from, s);
            from = i;
            while (n - i >= NOISE_RUN && is_noise(p + i)) i += NOISE_RUN;
            add_part(k, p + from, i - from, (shape_t){NOISE, 1});
            from = i;
        }
    add_part(k, p + from, n - from, s);
}

static void take_apart(pk_t *k, const uint8_t *p, size_t n, int depth, shape_t shape);

#define ICC_MARK "\xff\xe2"
#define ICC_NAME "ICC_PROFILE"                       /* and the zero behind it */
#define ICC_HEAD 18            /* mark, length, name, which one this is, of how many */

/* Writes how many plain bytes lead up to a piece, and those bytes. */
static void lead_in(pk_t *k, const uint8_t *p, size_t from, size_t to, shape_t shape, int piece) {
    jpg_put_num(&k->plan, to - from);
    add_text(k, p + from, to - from, shape);
    jpg_put_num(&k->plan, (uint64_t)piece);
    k->pieces++;
}

static size_t try_jpeg(pk_t *k, const uint8_t *p, size_t from, size_t at, size_t n, int depth, shape_t shape) {
    jpg_t j;
    jpg_buf_t head = {0}, side = {0};
    size_t used = jpg_read(&j, p + at, n - at, &head, &side);
    if (used) {
        if (used < MIN_JPEG + head.n || head.n > k->budget || !within(k, &k->blocks, jpg_blocks(&j))) used = 0;
        else {
            k->budget -= head.n;
            lead_in(k, p, from, at, shape, P_JPEG2);
            jpg_put_num(&k->plan, used); jpg_put_num(&k->plan, head.n); jpg_put_num(&k->plan, side.n);
            jpg_put(&k->plan, side.p, side.n);
            take_apart(k, head.p, head.n, depth + 1, plain);
            if (coefficients(k, &j)) k->bad = 1;
        }
        jpg_free(&j);
    }
    free(head.p); free(side.p);
    return used;
}

/* `kind` is the most to be hoped for. If it does not come true, the stream is
 * taken for what it is, or with `sure` not at all: a zlib header proves little,
 * and data of any sort can pass for a stream with the fixed codes, so there the
 * checksum is what tells. */
static size_t try_deflate(pk_t *k, const uint8_t *p, size_t from, size_t at, size_t n, int wbits,
                          int depth, shape_t shape, shape_t inner, int kind, int sure) {
    dfl_t d;
    if (k->wasted > k->total * 8 + (1 << 24)) return 0;
    size_t used = dfl_read(&d, p + at, n - at, k->budget), work = d.work, nt = 0;
    uint8_t t[16], *lead = NULL;
    if (used < MIN_STREAM || d.n < MIN_STREAM) used = 0;
    /* a distance beyond the window the header promised */
    for (size_t i = 0; i < d.ntok && used; i++) if (DFL_DST(d.tok[i]) > 1 << wbits) used = 0;
    if (used) {
        nt = trailer(kind, d.plain, d.n, used, t);
        if (nt > n - at - used || memcmp(t, p + at + used, nt)) { nt = 0; kind = P_DEFLATE; }
        if (sure && !nt) used = 0;
        if (kind == P_ZIP) {
            size_t h = zip_header(p, at);
            zip_sums(t, d.plain, d.n, used);
            kind = P_DEFLATE;
            if (h != NOWHERE && h >= from && !memcmp(t, p + h + ZIP_SUMS, 12) && (lead = malloc(at - from))) {
                memcpy(lead, p + from, at - from);
                memset(lead + (h - from) + ZIP_SUMS, 0, 12);
                if (zip_header(lead, at - from) == h - from) kind = P_ZIP;
            }
        }
    }
    if (used) {
        k->budget -= d.n;
        if (kind == P_ZIP) lead_in(k, lead, 0, at - from, shape, kind);
        else lead_in(k, p, from, at, shape, kind);
        jpg_put_num(&k->plan, used); jpg_put_num(&k->plan, d.n); jpg_put_num(&k->plan, (uint64_t)wbits);
        if (inner.stride > 4 && d.n % (size_t)inner.stride) inner = plain;
        take_apart(k, d.plain, d.n, depth + 1, inner);
        if (!k->dm && (k->dm = dflc_new())) dflc_limit(k->dm, text_limit(k->total));
        if (!k->dm || dflc_encode(k->dm, &k->ac, &d, wbits)) k->bad = 1;
    } else k->wasted += work;
    free(lead);
    dfl_free(&d);
    return used ? used + nt : 0;
}

/* The directory at the end of a zip whose first entry is at `first`. */
static size_t try_index(pk_t *k, const uint8_t *p, size_t from, size_t at, size_t n, size_t first, shape_t shape) {
    size_t q = at, e = first, count = 0, l, before = k->walked;
    if (n - at < 46 || first >= at || !within(k, &k->walked, at - first)) return 0;
    uint32_t start = le32(p + at + 42);
    uint8_t *t = malloc(n - at), f[12];
    if (!t) return 0;
    while ((l = zip_line(p + q, n - q)) != 0) {
        size_t here = e;
        if (zip_entry(p, at, &e, f) || memcmp(f, p + q + 16, 12) || le32(p + q + 42) != start + (uint32_t)(here - first)) break;
        memcpy(t + (q - at), p + q, l);
        memset(t + (q - at) + 16, 0, 12);
        memset(t + (q - at) + 42, 0, 4);
        q += l; count++;
    }
    if (count) {
        lead_in(k, p, from, at, shape, P_INDEX);
        jpg_put_num(&k->plan, at - first); jpg_put_num(&k->plan, start); jpg_put_num(&k->plan, count);
        add_text(k, t, q - at, shape);
    } else { k->walked = before; k->wasted += at - first; }
    free(t);
    return q - at;
}

static int zlib_header(const uint8_t *p) {
    return (p[0] & 15) == 8 && p[0] >> 4 <= 7 && p[0] >> 4 >= 1 && !(p[1] & 32) && (p[0] << 8 | p[1]) % 31 == 0;
}

/* A PNG as a whole. Its chunks become a text without checksums, without the colours
 * of a palette and without the data of the IDAT chunks, of which only a header is
 * left. Those hold one zlib stream between them, which should have the pixels. */
#define PNG_START "\x89PNG\r\n\x1a\n\0\0\0\rIHDR"
#define PNG_END   "\0\0\0\0IEND\xae" "B`\x82"
static int is_palette(const uint8_t *h, size_t l) { return !memcmp(h + 4, "PLTE", 4) && l && l <= 768 && l % 3 == 0; }

static size_t try_png(pk_t *k, const uint8_t *p, size_t from, size_t at, size_t n, int depth, shape_t shape) {
    size_t q = at + 8, idat = 0, count = 0, sum = 0, end = 0, other = 0;
    const uint8_t *colours = NULL, *clear = NULL;
    if (depth + 2 >= MAX_DEPTH || k->wasted > k->total * 8 + (1 << 24)) return 0;
    for (size_t l; n - q >= 12; q += l + 12, other++) {
        l = be32(p + q);
        k->wasted += 16;
        if (l > n - q - 12 || other > MAX_CHUNKS * 2) return 0;
        if (!memcmp(p + q + 4, "IEND", 4)) { if (!memcmp(p + q, PNG_END, 12)) end = q + 12; break; }
        if (memcmp(p + q + 4, "IDAT", 4)) continue;
        if (count && other != count) return 0;           /* one run of them */
        if (!count) { idat = q; other = 0; }
        count++; sum += l;
    }
    if (!end || !count || count > MAX_CHUNKS || sum < 8) return 0;
    k->wasted += end - at;
    for (q = at + 8; q < end; q += be32(p + q) + 12) if (drea_crc32(0, p + q + 4, be32(p + q) + 4) != be32(p + q + 8 + be32(p + q))) return 0;
    const size_t rest = end - at - 20;                   /* more than the text will take */
    if (rest > k->budget) return 0;
    uint8_t *t = malloc(rest + 8), *z = malloc(sum);
    size_t nt = 0, nz = 0;
    dfl_t d;
    size_t used = 0;
    if (!t || !z) { free(t); free(z); return 0; }
    for (q = at + 8; q < end - 12; ) {
        const size_t l = be32(p + q);
        memcpy(t + nt, p + q, 8);
        if (!memcmp(p + q + 4, "IDAT", 4)) {
            if (q == idat) { memset(t + nt, 0, 4); nt += 8; }
            memcpy(z + nz, p + q + 8, l); nz += l;
        } else if (!colours && q < idat && is_palette(p + q, l)) { colours = p + q; nt += 8; }
        else {
            if (colours && q < idat && !memcmp(p + q + 4, "tRNS", 4)) clear = p + q;
            memcpy(t + nt + 8, p + q + 8, l); nt += l + 8;
        }
        q += l + 12;
    }
    pix_shape_t pic = png_shape(p + at + 8);
    size_t size = p[at + 28] ? 0 : png_size(&pic);
    memset(&d, 0, sizeof d);
    if (size && size <= k->budget && zlib_header(z)) {
        used = dfl_read(&d, z + 2, sum - 2, k->budget);
        const int wbits = (z[0] >> 4) + 8;
        if (used + 6 != sum || d.n != size || be32(z + sum - 4) != adler32(d.plain, d.n) || !pix_ok(&pic, d.plain)) used = 0;
        for (size_t i = 0; i < d.ntok && used; i++) if (DFL_DST(d.tok[i]) > 1 << wbits) used = 0;
    }
    if (!used) size = 0; else pic.photo = pix_photo(&pic, d.plain);
    if (nt + sum + size > k->budget || !pixels(k)) { free(t); free(z); dfl_free(&d); return 0; }
    k->budget -= nt + sum + size;
    lead_in(k, p, from, at, shape, P_PNG);
    k->pngs++;
    jpg_put_num(&k->plan, nt);
    take_apart(k, t, nt, depth + 1, plain);
    if (colours && pixc_palette(k->xm, &k->ac, (uint8_t *)colours + 8, be32(colours) / 3)) k->bad = 1;  /* reads only, here */
    if (clear) pixc_alpha(k->xm, clear + 8, be32(clear));
    jpg_put_num(&k->plan, used ? 1 + (uint64_t)((z[0] >> 4) - 1) * 4 + (z[1] >> 6) + (pic.photo ? HOWS : 0) : 0);
    jpg_put_num(&k->plan, count);
    size_t prev = 0;
    for (size_t c = 0; c < count; c++, idat += prev + 12) {      /* they tend to be of one size */
        size_t l = be32(p + idat);
        jpg_put_num(&k->plan, l == prev ? 0 : l + 1);
        prev = l;
    }
    if (!used) {
        const size_t row = p[at + 28] ? 0 : pix_row(&pic), unit = pic.w ? (row - 1) / pic.w : 0;
        take_apart(k, z, sum, depth + 1, row > 9 && row < CMC_MAX_STRIDE ? (shape_t){(int)row, unit ? (int)unit : 1} : plain);
    } else {
        if (pixc_code(k->xm, &k->ac, &pic, d.plain)) k->bad = 1;
        if (!k->dm && (k->dm = dflc_new())) dflc_limit(k->dm, text_limit(k->total));
        if (!k->dm || dflc_encode(k->dm, &k->ac, &d, (z[0] >> 4) + 8)) k->bad = 1;
    }
    free(t); free(z); dfl_free(&d);
    return end - at;
}

/* A GIF. Its text is all but the first three letters, the colours that images share
 * and, of each image that can be put back together, its own colours and its data. */
#define GIF_TABLE(f) ((f) & 0x80 ? (size_t)6 << ((f) & 7) : 0)

/* Shape of the image whose description starts at d; its rows have a byte in front, as in a PNG. */
static pix_shape_t gif_shape(const uint8_t *d) { return (pix_shape_t){le16(d + 5), le16(d + 7), 3, 8, 0}; }

/* Between the order of the pixels in the data and rows from top to bottom. */
static void gif_rows(uint8_t *data, uint8_t *rows, const pix_shape_t *s, int laced, int back) {
    static const uint8_t first[4] = {0, 4, 2, 1}, step[4] = {8, 8, 4, 2};
    for (int pass = 0; pass < (laced ? 4 : 1); pass++)
        for (size_t y = laced ? first[pass] : 0; y < s->h; y += laced ? step[pass] : 1, data += s->w) {
            uint8_t *row = rows + y * ((size_t)s->w + 1);
            if (back) memcpy(data, row + 1, s->w); else { row[0] = 0; memcpy(row + 1, data, s->w); }
        }
}

typedef struct { size_t at, used; uint8_t *rows; jpg_buf_t side; } gif_image_t;

static size_t try_gif(pk_t *k, const uint8_t *p, size_t from, size_t at, size_t n, int depth, shape_t shape) {
    if (n - at < 32 || (p[at + 4] != '7' && p[at + 4] != '9') || p[at + 3] != '8' || p[at + 5] != 'a' || depth + 1 >= MAX_DEPTH ||
        k->wasted > k->total * 8 + (1 << 24)) return 0;
    const size_t shared = GIF_TABLE(p[at + 10]);
    size_t q = at + 13 + shared, count = 0, cap = 0, open = 0, left = k->budget, r = 0, nt = 0;
    gif_image_t *im = NULL;
    uint8_t *t = NULL;
    if (q >= n) return 0;
    while (q < n) {
        if (p[q] == 0x3B) { q++; break; }
        size_t l = 0;
        if (p[q] == 0x21 && n - q > 2) { if ((l = gif_blocks(p + q + 2, n - q - 2)) != 0) l += 2; }
        else if (p[q] == 0x2C && n - q > 11) {
            const size_t own = GIF_TABLE(p[q + 9]), head = 10 + own;
            const pix_shape_t s = gif_shape(p + q);
            const size_t size = (size_t)s.w * s.h;
            if (n - q > head + 1 && (l = gif_blocks(p + q + head + 1, n - q - head - 1)) != 0) {
                if (count == cap) {
                    gif_image_t *m = realloc(im, (cap = cap * 2 + 4) * sizeof *m);
                    if (!m) goto done;
                    im = m;
                }
                gif_image_t *i = &im[count++];
                memset(i, 0, sizeof *i);
                i->at = q;
                l += head + 1;
                if (size && size + s.h <= left && k->wasted <= k->total * 8 + (1 << 24)) {
                    uint8_t *px = malloc(size);
                    if (px && (i->rows = malloc(size + s.h)) && (i->used = gif_read(p + q + head, l - head, px, size, &i->side)) != 0) {
                        gif_rows(px, i->rows, &s, p[q + 9] & 0x40, 0);
                        left -= size + s.h; open++;
                    } else { free(i->rows); i->rows = NULL; k->wasted += l + size / 8; }
                    free(px);
                }
            }
        }
        if (!l) break;
        q += l;
    }
    if (!open || q - at > left || !(t = malloc(q - at)) || !pixels(k)) goto done;
    size_t copied = at + 3;
#define COPY(to) (memcpy(t + nt, p + copied, (to) - copied), nt += (to) - copied, copied = (to))
    COPY(at + 13); copied += shared;
    for (size_t i = 0; i < count; i++) if (im[i].rows) {
        COPY(im[i].at + 10);
        copied += GIF_TABLE(p[im[i].at + 9]) + im[i].used;
    }
    COPY(q);
#undef COPY
    k->budget = left - nt;
    lead_in(k, p, from, at, shape, P_GIF);
    jpg_put_num(&k->plan, nt);
    take_apart(k, t, nt, depth + 1, plain);
    const uint8_t *all = p + at + 13;
    if (shared && pixc_palette(k->xm, &k->ac, (uint8_t *)all, shared / 3)) k->bad = 1;                 /* reads only, here */
    for (size_t i = 0; i < count && !k->bad; i++) {
        const uint8_t *d = p + im[i].at;
        const size_t own = GIF_TABLE(d[9]);
        const pix_shape_t s = gif_shape(d);
        jpg_put_num(&k->plan, im[i].rows != NULL);
        if (im[i].rows) {
            jpg_put(&k->plan, im[i].side.p, im[i].side.n);
            k->bad |= im[i].side.bad;
            if (!own) pixc_colours(k->xm, all, shared / 3);
            else if (pixc_palette(k->xm, &k->ac, (uint8_t *)d + 10, own / 3)) k->bad = 1;
            if (pixc_code(k->xm, &k->ac, &s, im[i].rows)) k->bad = 1;
        }
    }
    r = q - at;
done:
    if (!r) k->wasted += q - at;
    for (size_t i = 0; i < count; i++) { free(im[i].rows); free(im[i].side.p); }
    free(im); free(t);
    return r;
}

/* A colour profile, of which the tables are pieces; what is between them is text. */
static size_t try_profile(pk_t *k, const uint8_t *p, size_t from, size_t at, size_t n, shape_t shape) {
    icc_table_t t[ICC_TABLES];
    const int count = icc_tables(p + at, n - at, t);
    size_t end = from;
    for (int i = 0; i < count && !k->bad; i++) {
        const size_t c = icc_count(&t[i], n - at - t[i].at), start = at + t[i].at;
        if (!tables(k, c)) break;
        lead_in(k, p, end, start, shape, P_TABLE);
        jpg_put_num(&k->plan, t[i].wide); jpg_put_num(&k->plan, t[i].dims); jpg_put_num(&k->plan, t[i].side); jpg_put_num(&k->plan, t[i].outs);
        if (iccc_code(k->tm, &k->ac, &t[i], (uint8_t *)p + start)) k->bad = 1;       /* reads only, here */
        end = start + c * t[i].wide;
    }
    return end > at ? end - at : 0;
}

/* A profile that is too long for one segment of a JPEG: joined, if that lays tables open. */
static size_t try_segments(pk_t *k, const uint8_t *p, size_t from, size_t at, size_t n, int depth, shape_t shape) {
    size_t q = at, sum = 0, count = 0, all = p[at + 17];
    while (count < all && n - q >= ICC_HEAD && !memcmp(p + q, ICC_MARK, 2) && !memcmp(p + q + 4, ICC_NAME, 12) &&
           p[q + 16] == count + 1 && p[q + 17] == all) {
        const size_t l = (size_t)p[q + 2] << 8 | p[q + 3];
        if (l < ICC_HEAD - 2 || l + 2 > n - q) break;
        sum += l + 2 - ICC_HEAD; q += l + 2; count++;
    }
    if (count < 2 || count < all || sum > k->budget) return 0;
    uint8_t *z = malloc(sum + 1);
    icc_table_t t[ICC_TABLES];
    size_t o = 0;
    if (!z) return 0;
#define SEGMENT(c) ((size_t)p[(c) + 2] << 8 | p[(c) + 3])
    for (size_t c = at; c < q; c += SEGMENT(c) + 2) { memcpy(z + o, p + c + ICC_HEAD, SEGMENT(c) + 2 - ICC_HEAD); o += SEGMENT(c) + 2 - ICC_HEAD; }
    const int found = icc_tables(z, sum, t) > 0;
    if (found) {
        k->budget -= sum;
        lead_in(k, p, from, at, shape, P_ICC);
        jpg_put_num(&k->plan, count);
        size_t prev = 0;
        for (size_t c = at; c < q; c += SEGMENT(c) + 2) {
            const size_t l = SEGMENT(c) + 2 - ICC_HEAD;
            jpg_put_num(&k->plan, l == prev ? 0 : l + 1);
            prev = l;
        }
        take_apart(k, z, sum, depth + 1, plain);
    }
#undef SEGMENT
    free(z);
    return found ? q - at : 0;
}

/* The IDAT chunks of a PNG hold one zlib stream between them. */
static size_t try_idat(pk_t *k, const uint8_t *p, size_t from, size_t at, size_t n, int depth, shape_t shape, shape_t rows) {
    size_t q = at, sum = 0, count = 0;
    while (n - q >= 12 && !memcmp(p + q + 4, "IDAT", 4) && count < MAX_CHUNKS) {
        size_t l = be32(p + q);
        if (l > n - q - 12 || drea_crc32(0, p + q + 4, l + 4) != be32(p + q + 8 + l)) break;
        sum += l; q += l + 12; count++;
    }
    if (!count || sum < MIN_STREAM || sum > k->budget) return 0;
    uint8_t *z = malloc(sum);
    if (!z) return 0;
    size_t o = 0;
    for (size_t c = at; c < q; ) { size_t l = be32(p + c); memcpy(z + o, p + c + 8, l); o += l; c += l + 12; }
    dfl_t d;
    size_t used = 0;
    if (zlib_header(z)) { used = dfl_read(&d, z + 2, sum - 2, k->budget); if (used) dfl_free(&d); }
    if (used) {
        k->budget -= sum;
        lead_in(k, p, from, at, shape, P_IDAT);
        jpg_put_num(&k->plan, count);
        size_t prev = 0;
        for (size_t c = at; c < q; ) {               /* they tend to be of one size */
            size_t l = be32(p + c);
            jpg_put_num(&k->plan, l == prev ? 0 : l + 1);
            prev = l; c += l + 12;
        }
        take_apart(k, z, sum, depth + 1, rows);
    }
    free(z);
    return used ? q - at : 0;
}

static void take_apart(pk_t *k, const uint8_t *p, size_t n, int depth, shape_t shape) {
    size_t from = 0, i = 0, first = NOWHERE;         /* first entry of the zip we are in */
    shape_t rows = plain;                            /* of the PNG we are in */
    shape_t inside = shape;                          /* what the zlib stream of IDAT holds */
    if (depth > 0 && n > 3 && p[0] == 0xFF && p[1] == 0xD8) i = 2;     /* markers: not again */
    int idat = shape.stride > 4 && n > 2 && zlib_header(p);
    if (idat) shape = plain;
    while (i + 16 < n && depth < MAX_DEPTH && !k->bad) {
        const uint8_t *s = p + i;
        size_t skip = 0, used = 0;
        switch (s[0]) {
        case 0xFF:
            if (s[1] == 0xD8 && s[2] == 0xFF) used = try_jpeg(k, p, from, i, n, depth, shape);
            else if (s[1] == 0xE2 && n - i > ICC_HEAD && !memcmp(s + 4, ICC_NAME, 12)) used = try_segments(k, p, from, i, n, depth, shape);
            break;
        case 'P':
            if (s[1] != 'K' || n - i < 46) break;
            if (s[2] == 3 && s[3] == 4) {            /* zip: header of an entry */
                if (first == NOWHERE) first = i;
                skip = 30 + (size_t)le16(s + 26) + le16(s + 28);
                if (s[8] == 8 && s[9] == 0 && skip < n - i)
                    used = try_deflate(k, p, from, i + skip, n, 15, depth, shape, plain, s[6] & 8 ? P_ZIPLATE : P_ZIP, 0);
            } else if (s[2] == 1 && s[3] == 2 && first != NOWHERE) {
                skip = 0;
                if (k->wasted <= k->total * 8 + (1 << 24)) used = try_index(k, p, from, i, n, first, shape);
                first = NOWHERE;
            }
            break;
        case 0x1F:                                   /* gzip */
            if (s[1] == 0x8B && s[2] == 8 && !(s[3] & 0xE0)) {
                size_t q = i + 10;
                if (s[3] & 4) q = q + 2 < n ? q + 2 + (size_t)(p[q] | p[q + 1] << 8) : n;
                for (int f = 8; f <= 16; f += 8)
                    if (s[3] & f) { while (q < n && p[q]) q++; q++; }
                if (s[3] & 2) q += 2;
                skip = q - i;
                if (q < n) used = try_deflate(k, p, from, q, n, 15, depth, shape, plain, P_GZIP, 0);
            }
            break;
        case 'G':
            if (s[1] == 'I' && s[2] == 'F') used = try_gif(k, p, from, i, n, depth, shape);
            break;
        case 0x89:
            if (n - i > 33 && !memcmp(s, PNG_START, 16)) {
                if ((used = try_png(k, p, from, i, n, depth, shape)) != 0) break;
                static const uint8_t chan[7] = {1, 0, 3, 1, 2, 0, 4};
                uint32_t w = be32(s + 16);
                int bits = s[24], type = s[25];
                rows = plain;
                if (w && w < 1 << 16 && type < 7 && chan[type] && bits <= 16 && !s[28]) {
                    size_t bytes = ((size_t)w * (size_t)(chan[type] * bits) + 7) / 8;
                    int u = chan[type] * bits / 8;
                    if (bytes > 8) rows = (shape_t){(int)bytes + 1, u ? u : 1};
                }
            }
            break;
        case 0:
            if (!memcmp(s + 4, "IDAT", 4)) used = try_idat(k, p, from, i, n, depth, shape, rows);
            else if (n - i > 40 && !memcmp(s + 36, "acsp", 4)) used = try_profile(k, p, from, i, n, shape);
            break;
        default:
            if ((s[0] & 15) == 8 && zlib_header(s)) {
                skip = 2;
                used = try_deflate(k, p, from, i + 2, n, (s[0] >> 4) + 8, depth, shape,
                                   idat && !i ? inside : plain, P_ZLIB, !(idat && !i));
            }
        }
        if (used) { i += skip + used; from = i; }
        else i++;
    }
    jpg_put_num(&k->plan, n - from);
    add_text(k, p + from, n - from, shape);
    if (from < n) return;
    jpg_put_num(&k->plan, P_END);                    /* a node that ends in a piece */
}

/* The older model of text makes no difference between text and data. */
static void one_kind(pk_t *k) {
    size_t n = 0;
    for (size_t i = 0; i < k->nseg; i++) {
        cmc_seg_t s = k->seg[i];
        if (s.stride == plain.stride && s.unit == CMC_DATA) s.unit = plain.unit;
        if (n && k->seg[n - 1].stride == s.stride && k->seg[n - 1].unit == s.unit) k->seg[n - 1].len += s.len;
        else k->seg[n++] = s;
    }
    k->nseg = n;
}

/* Leaves the parts that are text, as codec_cm wants them. */
static size_t quiet(pk_t *k) {
    size_t n = 0;
    for (size_t i = 0; i < k->nseg; i++) if (k->seg[i].stride != NOISE) k->seg[n++] = k->seg[i];
    return n;
}

/* How much of the text lies in repeats behind their first LONG bytes, which is
 * what codec_cm goes over in one go: the layers that a drawing program keeps in
 * a PNG file, mostly empty, or one file twice in an archive. Every byte is
 * compared once. The bytes are put together by hand, for the answer goes into
 * the archive and must not depend on the machine. */
static size_t repeated(const uint8_t *p, size_t n) {
    enum { LONG = 1600, BITS = 16 };
    uint32_t *seen = calloc((size_t)1 << BITS, sizeof *seen);    /* one more than the place */
    size_t sum = 0, end = 0;
    for (size_t i = 0; seen && i + 8 <= n; i++) {
        const uint32_t a = p[i] | (uint32_t)p[i + 1] << 8 | (uint32_t)p[i + 2] << 16 | (uint32_t)p[i + 3] << 24;
        const uint32_t b = p[i + 4] | (uint32_t)p[i + 5] << 8 | (uint32_t)p[i + 6] << 16 | (uint32_t)p[i + 7] << 24;
        uint32_t *at = &seen[(a * 0x9E3779B1u ^ b * 0x85EBCA77u) * 0x2F0B4C47u >> (32 - BITS)];
        if (*at && i >= end) {
            const uint8_t *q = p + *at - 1;
            size_t l = 0;
            while (i + l < n && q[l] == p[i + l]) l++;
            if (l > LONG) sum += l - LONG;
            end = i + l;
        }
        *at = (uint32_t)i + 1;
    }
    free(seen);
    return sum;
}

static size_t encode(const uint8_t *in, size_t n, uint8_t *out, size_t cap, int anyway, int wide) {
    pk_t k;
    memset(&k, 0, sizeof k);
    const size_t limit = wide ? wide_limit(n) : text_limit(n);
    k.budget = limit; k.total = n;
    uint8_t *a = malloc(n + 65536), *dict = NULL;
    size_t r = 0;
    if (!a) return 0;
    cm_enc_init(&k.ac, a, n + 65536);
    for (int i = 0; i < FAMILIES; i++) k.office |= holds(in, n, family[i].sign);
    take_apart(&k, in, n, 0, plain);
    if (!(k.pieces || anyway) || k.bad || k.plan.bad || k.text.bad || k.noise.bad) goto done;
    int which = 0;
    for (int i = 0; i < FAMILIES; i++) which |= holds(k.text.p, k.text.n, family[i].sign) << i;
    /* what gains nothing from the newer ways is written as ever */
    wide = wide && (which || limit - k.budget > text_limit(n) || repeated(k.text.p, k.text.n) > k.text.n / 8);
    const int text = which;                          /* the newer model of text is for these */
    if (k.pngs) which |= PNGS;
    if (k.jm || k.tm) which |= META;
    const int newer = which || wide, how = (text ? CMC_XML | CMC_GRID : 0) | (wide ? CMC_JUMP : 0);
    if (!text) one_kind(&k);
    size_t na = cm_enc_flush(&k.ac), nd = dictionary(which, &dict);
    if (k.ac.overflow || !nd) goto done;

    /* the parts of the text go in front of the plan */
    jpg_buf_t plan = {0}, all = {0};
    jpg_put_num(&plan, k.nseg);
    for (size_t i = 0; i < k.nseg; i++) {
        jpg_put_num(&plan, k.seg[i].len); jpg_put_num(&plan, (uint64_t)k.seg[i].stride); jpg_put_num(&plan, (uint64_t)k.seg[i].unit);
    }
    jpg_put(&plan, k.plan.p, k.plan.n);
    size_t ns = quiet(&k);
    uint8_t *c = malloc(n + 65536);
    if (c && !plan.bad) {
        const uint8_t mark[2] = {0, (uint8_t)(which | (wide ? WIDE : 0) | (text ? GRID : 0))};
        if (newer) jpg_put(&all, mark, 2);
        cmc_seg_t one = {plan.n, 4, 1};
        size_t nc = cmc_encode_segs(0, 0, NULL, 0, plan.p, plan.n, &one, 1, c, n + 65536);
        jpg_put_num(&all, plan.n); jpg_put_num(&all, nc); jpg_put(&all, c, nc);
        size_t nt = k.text.n ? cmc_encode_segs(how, n + text_limit(n), dict, nd, k.text.p, k.text.n, k.seg, ns, c, n + 65536) : 0;
        jpg_put_num(&all, k.text.n); jpg_put_num(&all, nt); jpg_put(&all, c, nt);
        jpg_put_num(&all, k.noise.n); jpg_put(&all, k.noise.p, k.noise.n);
        jpg_put(&all, a, na);
        if (nc && (nt || !k.text.n) && !all.bad && all.n <= cap) { memcpy(out, all.p, all.n); r = all.n; }
    }
    free(c); free(plan.p); free(all.p);
done:
    free_pk(&k); free(a); free(dict);
    return r;
}

size_t pack_encode(const uint8_t *in, size_t n, uint8_t *out, size_t cap, int anyway) {
    size_t r = encode(in, n, out, cap, anyway, 1);
    return r ? r : encode(in, n, out, cap, anyway, 0);
}

/* ---------------- putting back ---------------- */

static int num(pk_t *k, size_t *v, size_t max) {
    uint64_t x;
    if (jpg_get_num(&k->pp, k->pend, &x) || x > max) return -1;
    *v = (size_t)x;
    return 0;
}

static uint8_t *build(pk_t *k, size_t n, int depth);

/* The sizes of a run of chunks that each have `more` bytes around them, as many as
 * `most` bytes have room for. */
static uint32_t *chunk_sizes(pk_t *k, size_t most, size_t more, size_t *count, size_t *sum) {
    size_t l = 0, v;
    if (num(k, count, MAX_CHUNKS) || !*count || *count > most / more) return NULL;
    uint32_t *size = malloc(*count * sizeof *size);
    *sum = 0;
    for (size_t i = 0; size && i < *count; i++) {
        if (num(k, &v, most)) { free(size); return NULL; }
        l = v ? v - 1 : l;
        size[i] = (uint32_t)l; *sum += l;
        if (*sum > most) { free(size); return NULL; }
    }
    if (size && *sum + more * *count > most) { free(size); return NULL; }
    return size;
}

static size_t put_chunk(uint8_t *o, const uint8_t *data, size_t l) {
    put_be32(o, (uint32_t)l);
    if (l) memmove(o + 8, data, l);
    put_be32(o + 8 + l, drea_crc32(0, o + 4, l + 4));
    return l + 12;
}
static uint8_t *put_idat(uint8_t *o, const uint8_t *z, const uint32_t *size, size_t count) {
    for (size_t i = 0; i < count; i++) { memcpy(o + 4, "IDAT", 4); o += put_chunk(o, z, size[i]); z += size[i]; }
    return o;
}

static int put_segments(uint8_t *o, const uint8_t *z, const uint32_t *size, size_t count) {
    if (count > 255) return -1;
    for (size_t i = 0; i < count; i++) {
        const size_t l = size[i] + (size_t)ICC_HEAD - 2;
        if (l > 65535) return -1;
        memcpy(o, ICC_MARK, 2); o[2] = (uint8_t)(l >> 8); o[3] = (uint8_t)l;
        memcpy(o + 4, ICC_NAME, 12); o[16] = (uint8_t)(i + 1); o[17] = (uint8_t)count;
        memcpy(o + ICC_HEAD, z, size[i]);
        o += l + 2; z += size[i];
    }
    return 0;
}

/* Returns the size of the file, 0 if anything is wrong. */
static size_t put_png(pk_t *k, uint8_t *out, size_t n, int depth) {
    size_t nt, at = 8, how, count, sum, r = 0;
    if (num(k, &nt, k->budget) || nt < 29 || n < 8 + 12) return 0;
    uint8_t *t = build(k, nt, depth + 1), *z = NULL, *rows = NULL, *q = t;
    uint32_t *sizes = NULL;
    if (!t || !pixels(k) || memcmp(t, &PNG_START[8], 8)) goto done;
    pix_shape_t pic = png_shape(t);
    memcpy(out, PNG_START, 8);
    for (int colours = 0; (size_t)(q - t) < nt; ) {
        size_t left = nt - (size_t)(q - t), l;
        if (left < 8) goto done;
        l = be32(q);
        if (!memcmp(q + 4, "IDAT", 4)) {
            if (z || l || num(k, &how, 2 * HOWS) || !(sizes = chunk_sizes(k, n - at, 12, &count, &sum)) || sum < 8) goto done;
            if (!how) { if (!(z = build(k, sum, depth + 1))) goto done; }
            else {
                pic.photo = how > HOWS; how -= pic.photo ? HOWS : 0;
                const size_t size = png_size(&pic);
                const int wbits = (int)(how - 1) / 4 + 9;
                if (!size || sum > k->budget || size > k->budget - sum) goto done;
                k->budget -= sum + size;
                z = malloc(sum); rows = calloc(size, 1);
                if (!z || !rows || pixc_code(k->xm, &k->ac, &pic, rows)) goto done;
                if (!k->dm && (k->dm = dflc_new())) dflc_limit(k->dm, text_limit(k->total));
                if (!k->dm || dflc_decode(k->dm, &k->ac, rows, size, wbits, z + 2, sum - 6)) goto done;
                z[0] = (uint8_t)((wbits - 8) << 4 | 8); z[1] = (uint8_t)((how - 1) % 4 << 6);
                z[1] = (uint8_t)(z[1] + 31 - (z[0] << 8 | z[1]) % 31);
                put_be32(z + sum - 4, adler32(rows, size));
            }
            at = (size_t)(put_idat(out + at, z, sizes, count) - out);
            q += 8;
            continue;
        }
        if (l > n - at || n - at - l < 12) goto done;
        memcpy(out + at + 4, q + 4, 4);
        if (!colours && !z && is_palette(q, l)) {
            colours = 1;
            if (pixc_palette(k->xm, &k->ac, out + at + 8, l / 3)) goto done;
            at += put_chunk(out + at, out + at + 8, l);
            q += 8;
        } else {
            if (l > left - 8) goto done;
            if (colours && !z && !memcmp(q + 4, "tRNS", 4)) pixc_alpha(k->xm, q + 8, l);
            at += put_chunk(out + at, q + 8, l);
            q += l + 8;
        }
    }
    if (!z || n - at < 12) goto done;
    memcpy(out + at, PNG_END, 12);
    r = at + 12;
done:
    free(t); free(z); free(rows); free(sizes);
    return r;
}

/* The same for a GIF. */
static size_t put_gif(pk_t *k, uint8_t *out, size_t n, int depth) {
    size_t nt, at = 13, q = 10, r = 0;
    if (num(k, &nt, k->budget) || nt < 10 || n < 13) return 0;
    uint8_t *t = build(k, nt, depth + 1), *all = out + 13, *rows = NULL, *px = NULL;
    if (!t || !pixels(k)) goto done;
    memcpy(out, "GIF", 3); memcpy(out + 3, t, 10);
    const size_t shared = GIF_TABLE(out[10]);
    if (shared > n - at || (shared && pixc_palette(k->xm, &k->ac, all, shared / 3))) goto done;
    at += shared;
    while (q < nt) {
        const uint8_t *b = t + q;
        const size_t left = nt - q;
        size_t l, kept = 0;
        if (b[0] == 0x3B) l = left == 1;
        else if (b[0] == 0x21 && left > 2) {
            if ((l = gif_blocks(b + 2, left - 2)) != 0) l += 2;
        } else if (b[0] == 0x2C && left >= 10) {
            const size_t own = GIF_TABLE(b[9]);
            const pix_shape_t s = gif_shape(b);
            const size_t size = (size_t)s.w * s.h;
            if (num(k, &kept, 1)) goto done;
            l = 10;
            if (!kept) {
                if (left < 12 + own || !(l = gif_blocks(b + 11 + own, left - 11 - own))) goto done;
                l += 11 + own;
            } else {
                if (!size || size + s.h > k->budget || n - at < 10 + own) goto done;
                k->budget -= size + s.h;
                memcpy(out + at, b, 10);
                at += 10;
                if (!own) pixc_colours(k->xm, all, shared / 3);
                else if (pixc_palette(k->xm, &k->ac, out + at, own / 3)) goto done;
                at += own;
                rows = calloc(size + s.h, 1); px = malloc(size);
                if (!rows || !px || pixc_code(k->xm, &k->ac, &s, rows)) goto done;
                gif_rows(px, rows, &s, b[9] & 0x40, 1);
                const size_t used = gif_write(&k->pp, k->pend, px, size, out + at, n - at);
                if (!used) goto done;
                at += used;
                free(rows); free(px); rows = px = NULL;
            }
        } else goto done;
        if (!l || (!kept && l > n - at)) goto done;
        if (!kept) { memcpy(out + at, b, l); at += l; }
        q += l;
    }
    r = at;
done:
    free(t); free(rows); free(px);
    return r;
}

static int put_together(pk_t *k, uint8_t *out, size_t n, int depth) {
    size_t at = 0, raw, kind, used, inner;
    if (depth > MAX_DEPTH) return -1;
    for (;;) {
        if (num(k, &raw, n - at) || raw > (size_t)(k->tend - k->tp)) return -1;
        if (raw) memcpy(out + at, k->tp, raw);
        k->tp += raw; at += raw;
        if (at == n && raw) return 0;
        if (num(k, &kind, P_KINDS - 1)) return -1;
        if (kind == P_END) return at == n ? 0 : -1;
        uint8_t *t = NULL;
        int rc = -1;
        if (kind == P_JPEG || kind == P_JPEG2) {
            size_t ns;
            if (num(k, &used, n - at) || num(k, &inner, k->budget) || num(k, &ns, (size_t)(k->pend - k->pp)) ||
                used < MIN_JPEG) return -1;
            const uint8_t *side = k->pp;
            k->pp += ns;
            if (!(t = build(k, inner, depth + 1))) return -1;
            jpg_t j;
            if (!jpg_layout(&j, t, inner, jpg_block_limit(n - at)) && within(k, &k->blocks, jpg_blocks(&j)) &&
                !(kind == P_JPEG ? old_coefficients(k, &j) : coefficients(k, &j)))
                rc = jpg_write(&j, t, inner, side, ns, out + at, used) == used ? 0 : -1;
            jpg_free(&j);
        } else if (kind == P_INDEX) {
            size_t back, start, count, e;
            if (num(k, &back, at) || num(k, &start, 0xFFFFFFFFu) || num(k, &count, (n - at) / 46) || !count ||
                !within(k, &k->walked, back)) return -1;
            e = at - back;
            for (used = 0; count--; ) {
                size_t l = zip_line(k->tp, (size_t)(k->tend - k->tp)), here = e;
                uint8_t *o = out + at + used;
                if (!l || l > n - at - used) return -1;
                memcpy(o, k->tp, l);
                if (zip_entry(out, at, &e, o + 16)) return -1;
                put_le32(o + 42, (uint32_t)start + (uint32_t)(here - (at - back)));
                k->tp += l; used += l;
            }
            rc = 0;
        } else if (kind == P_PNG) {
            used = put_png(k, out + at, n - at, depth);
            rc = used ? 0 : -1;
        } else if (kind == P_GIF) {
            used = put_gif(k, out + at, n - at, depth);
            rc = used ? 0 : -1;
        } else if (kind == P_TABLE) {
            size_t v[4];
            for (int i = 0; i < 4; i++) if (num(k, &v[i], 65535)) return -1;
            const icc_table_t shape = {0, (uint32_t)v[0], (uint32_t)v[1], (uint32_t)v[2], (uint32_t)v[3]};
            const size_t c = icc_count(&shape, n - at);
            used = c * v[0];
            if (tables(k, c)) rc = iccc_code(k->tm, &k->ac, &shape, out + at);
        } else if (kind != P_IDAT && kind != P_ICC) {
            size_t wbits;
            if (num(k, &used, n - at) || num(k, &inner, k->budget) || num(k, &wbits, 15) || wbits < 9 ||
                used < MIN_STREAM) return -1;
            if (!(t = build(k, inner, depth + 1))) return -1;
            if (!k->dm && (k->dm = dflc_new())) dflc_limit(k->dm, text_limit(k->total));
            if (k->dm) rc = dflc_decode(k->dm, &k->ac, t, inner, (int)wbits, out + at, used);
            if (!rc && kind == P_ZIP) {
                size_t h = zip_header(out, at);
                if (h == NOWHERE) rc = -1; else zip_sums(out + h + ZIP_SUMS, t, inner, used);
            }
            if (!rc) {
                uint8_t f[16];
                size_t nt = trailer((int)kind, t, inner, used, f);
                if (nt > n - at - used) rc = -1; else memcpy(out + at + used, f, nt);
                used += nt;
            }
        } else {
            size_t count;
            const int icc = kind == P_ICC;
            const size_t more = icc ? ICC_HEAD : 12;
            uint32_t *size = chunk_sizes(k, n - at, more, &count, &inner);
            if (!size) return -1;
            used = inner + more * count;
            if (inner <= k->budget && (t = build(k, inner, depth + 1)))
                rc = icc ? put_segments(out + at, t, size, count) : (put_idat(out + at, t, size, count), 0);
            free(size);
        }
        free(t);
        if (rc) return -1;
        at += used;
    }
}

static uint8_t *build(pk_t *k, size_t n, int depth) {
    if (n > k->budget) return NULL;
    k->budget -= n;
    uint8_t *t = calloc(n ? n : 1, 1);
    if (t && put_together(k, t, n, depth)) { free(t); t = NULL; }
    return t;
}

int pack_decode(const uint8_t *in, size_t inlen, uint8_t *out, size_t n) {
    pk_t k;
    memset(&k, 0, sizeof k);
    k.total = n;
    const uint8_t *end = in + inlen;
    uint8_t *plan = NULL, *text = NULL, *both = NULL, *dict = NULL;
    cmc_seg_t *order = NULL;
    uint64_t np, nc, nt, ntc, nz;
    int rc = -1, which = 0, newer = inlen > 2 && !in[0];
    if (newer) {
        which = in[1]; in += 2;
        if (which >= META * 2) return -1;
    }
    const int how = (which & (WIDE - 1) ? CMC_XML : 0) | (which & WIDE ? CMC_JUMP : 0) | (which & GRID ? CMC_GRID : 0);
    const size_t limit = k.budget = which & WIDE ? wide_limit(n) : text_limit(n);
    if (jpg_get_num(&in, end, &np) || jpg_get_num(&in, end, &nc) || nc > (uint64_t)(end - in) ||
        !np || np > n * 4 + (1 << 20)) return -1;
    plan = malloc((size_t)np);
    if (!plan) return -1;
    cmc_seg_t one = {(size_t)np, 4, 1};
    if (cmc_decode_segs(0, 0, NULL, 0, in, (size_t)nc, &one, 1, plan, (size_t)np)) goto done;
    in += nc;
    if (jpg_get_num(&in, end, &nt) || jpg_get_num(&in, end, &ntc) || ntc > (uint64_t)(end - in) ||
        nt > n + limit) goto done;
    k.pp = plan; k.pend = plan + np;
    if (num(&k, &k.nseg, (size_t)np)) goto done;
    k.seg = malloc((k.nseg + 1) * sizeof *k.seg);
    text = malloc((size_t)nt + 1);
    size_t nd = dictionary(which, &dict);
    if (!k.seg || !text || !nd) goto done;
    for (size_t i = 0; i < k.nseg; i++) {
        size_t s, u;
        if (num(&k, &k.seg[i].len, n + limit) || num(&k, &s, CMC_MAX_STRIDE) || num(&k, &u, 64)) goto done;
        k.seg[i].stride = (int)s; k.seg[i].unit = (int)u;
    }
    order = malloc((k.nseg + 1) * sizeof *order);
    if (!order) goto done;
    memcpy(order, k.seg, k.nseg * sizeof *order);
    size_t no = k.nseg, ns = quiet(&k);
    if (nt && cmc_decode_segs(how, n + text_limit(n), dict, nd, in, (size_t)ntc, k.seg, ns, text, (size_t)nt)) goto done;
    in += ntc;
    if (jpg_get_num(&in, end, &nz) || nz > (uint64_t)(end - in)) goto done;
    if (nz) {                                        /* shuffle the two together again */
        const uint8_t *t = text, *z = in, *te = text + nt, *ze = in + nz;
        uint8_t *o = both = malloc((size_t)(nt + nz));
        if (!both) goto done;
        for (size_t i = 0; i < no; i++) {
            const uint8_t **s = order[i].stride == NOISE ? &z : &t;
            if (order[i].len > (size_t)((order[i].stride == NOISE ? ze : te) - *s)) goto done;
            memcpy(o, *s, order[i].len);
            o += order[i].len; *s += order[i].len;
        }
        if (t != te || z != ze) goto done;
        in += nz;
    }
    k.tp = both ? both : text; k.tend = k.tp + nt + nz;
    cm_dec_init(&k.ac, in, (size_t)(end - in));
    rc = put_together(&k, out, n, 0);
    if (k.tp != k.tend || k.pp != k.pend) rc = -1;
done:
    free_pk(&k); free(plan); free(text); free(both); free(order); free(dict);
    return rc;
}

int pack_probe(const uint8_t *in, size_t n) {
    if (n > 4 && in[0] == 0xFF && in[1] == 0xD8 && in[2] == 0xFF) return PACK_JPG;
    if (n > 30 && !memcmp(in, "PK\3\4", 4)) return PACK_ZIP;
    if (n > 18 && in[0] == 0x1F && in[1] == 0x8B && in[2] == 8) return PACK_ZIP;
    if (n > 33 && !memcmp(in, "\x89PNG\r\n\x1a\n", 8)) return PACK_ZIP;
    if (n > 32 && (!memcmp(in, "GIF89a", 6) || !memcmp(in, "GIF87a", 6))) return PACK_ZIP;
    return PACK_NONE;
}
