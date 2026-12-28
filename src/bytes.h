/* bytes.h — numbers in files are little-endian, on every machine.
 *
 * A buffer of uint8_t holds what is in the file, one of double or uint32_t what
 * the processor can count with. Whoever goes from one to the other calls
 * le_doubles or le_words; they do nothing where the two are the same. */
#ifndef DREA_BYTES_H
#define DREA_BYTES_H

#include <stdint.h>
#include <stddef.h>
#include <string.h>

#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
#define DREA_BIG_ENDIAN 1
#else
#define DREA_BIG_ENDIAN 0
#endif

static inline uint16_t get_u16(const uint8_t *p) {
    uint16_t v;
    memcpy(&v, p, 2);
    return DREA_BIG_ENDIAN ? (uint16_t)(v >> 8 | v << 8) : v;
}
static inline uint32_t get_u32(const uint8_t *p) {
    uint32_t v;
    memcpy(&v, p, 4);
    return DREA_BIG_ENDIAN ? __builtin_bswap32(v) : v;
}
static inline uint64_t get_u64(const uint8_t *p) {
    uint64_t v;
    memcpy(&v, p, 8);
    return DREA_BIG_ENDIAN ? __builtin_bswap64(v) : v;
}
static inline void put_u16(uint8_t *p, uint16_t v) { v = get_u16((const uint8_t *)&v); memcpy(p, &v, 2); }
static inline void put_u32(uint8_t *p, uint32_t v) { v = get_u32((const uint8_t *)&v); memcpy(p, &v, 4); }
static inline void put_u64(uint8_t *p, uint64_t v) { v = get_u64((const uint8_t *)&v); memcpy(p, &v, 8); }

/* n of them in place, from the file to the processor or back. */
static inline void le_words(void *p, size_t n) {
    uint8_t *b = (uint8_t *)p;
    for (size_t i = 0; DREA_BIG_ENDIAN && i < n; i++) { uint32_t v = get_u32(b + i * 4); memcpy(b + i * 4, &v, 4); }
}
static inline void le_doubles(void *p, size_t n) {
    uint8_t *b = (uint8_t *)p;
    for (size_t i = 0; DREA_BIG_ENDIAN && i < n; i++) { uint64_t v = get_u64(b + i * 8); memcpy(b + i * 8, &v, 8); }
}

#endif
