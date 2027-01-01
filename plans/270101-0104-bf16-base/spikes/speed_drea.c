/* dtime base tuned threads rounds: drea's own blocks with a base, 4 MB each with its CRC-32, memory to memory.
 * As a library: xor_spans, for ZipNN. */
#include "block_max.h"
#include "crc32.h"
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
enum { B = 4 << 20 };
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }
static uint8_t *load(const char *p, size_t *n) { FILE *f = fopen(p, "rb"); fseek(f, 0, SEEK_END); *n = (size_t)ftell(f); rewind(f); uint8_t *d = malloc(*n); if (fread(d, 1, *n, f) != *n) abort(); fclose(f); return d; }
static int rd(void *from, uint64_t at, uint8_t *to, size_t n) { memcpy(to, (uint8_t *)from + at, n); return 0; }
typedef struct { void (*f)(void *, size_t); void *a; size_t n; atomic_size_t i; } job_t;
static void *work(void *v) { job_t *j = v; for (size_t i; (i = atomic_fetch_add(&j->i, 1)) < j->n;) j->f(j->a, i); return 0; }
static void each(void (*f)(void *, size_t), void *a, size_t n, int th) { job_t j = {f, a, n, 0}; pthread_t t[64]; for (int i = 1; i < th; i++) pthread_create(t + i, 0, work, &j); work(&j); for (int i = 1; i < th; i++) pthread_join(t[i], 0); }
typedef struct { const uint8_t *t; size_t n; uint8_t **z, *o; size_t *l; uint32_t *c; bf16_map_t *m; delta_map_t *d; delta_base_t *b; } all_t;
static size_t len(all_t *a, size_t i) { return a->n - i * B < B ? a->n - i * B : B; }
static void enc(void *v, size_t i) { all_t *a = v; size_t n = len(a, i); a->z[i] = malloc(n + 1); a->c[i] = drea_crc32(0, a->t + i * B, n); a->l[i] = bm_encode_given(a->d, a->b, a->m, i * (uint64_t)B, a->t + i * B, n, a->z[i], n + 1, 0); if (!a->l[i]) abort(); }
static void dec(void *v, size_t i) { all_t *a = v; size_t n = len(a, i); if (bm_decode_given(a->b, a->z[i], a->l[i], a->o + i * B, n) || drea_crc32(0, a->o + i * B, n) != a->c[i]) abort(); }
typedef struct { uint8_t *o; const uint8_t *t, *b; size_t *cut; } xor_t;
static void xo(void *v, size_t i) { xor_t *x = v; size_t at = x->cut[3 * i], n = x->cut[3 * i + 1], f = x->cut[3 * i + 2]; if (f == (size_t)-1) memcpy(x->o + at, x->t + at, n); else for (size_t k = 0; k < n; k++) x->o[at + k] = x->t[at + k] ^ x->b[f + k]; }
void xor_spans(uint8_t *o, const uint8_t *t, const uint8_t *b, size_t *cut, size_t n, int th) { xor_t x = {o, t, b, cut}; each(xo, &x, n, th); }
int main(int c, char **v) {
    (void)c; size_t bn, tn; uint8_t *b = load(v[1], &bn), *t = load(v[2], &tn); int th = atoi(v[3]);
    bf16_map_t bm = {0}, tm = {0}; delta_map_t d; uint64_t h; bm_init(); delta_init();
    memcpy(&h, b, 8); bf16_map_read(b, h + 8, bn, &bm); memcpy(&h, t, 8); bf16_map_read(t, h + 8, tn, &tm);
    if (!bm.n || !tm.n || delta_map_make(&tm, &bm, &d)) abort();
    delta_base_t base = {rd, b, bn}; size_t k = (tn + B - 1) / B;
    for (int r = 0; r <= atoi(v[4]); r++) {
        all_t a = {t, tn, calloc(k, sizeof(void *)), 0, calloc(k, sizeof(size_t)), calloc(k, 4), &tm, &d, &base};
        double s = now(); each(enc, &a, k, th); double m = now(); a.o = malloc(tn); double m2 = now(); each(dec, &a, k, th); double e = now();
        if (memcmp(a.o, t, tn)) abort();
        size_t z = 0; for (size_t i = 0; i < k; i++) { z += a.l[i]; free(a.z[i]); } free(a.o); free(a.z); free(a.l); free(a.c);
        if (r) printf("T drea %d %zu %.4f %.4f\n", th, z, m - s, e - m2);
    }
}
