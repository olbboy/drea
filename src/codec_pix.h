/* codec_pix.h — pixels, for the images inside PNG files.
 *
 * Takes the filters of PNG off again and codes the values themselves, bit by bit:
 * photographs by predicting numbers, drawings and screenshots by what the pixels
 * around looked like before. Which filter each row had is told afterwards, when
 * the row is known and so is what most encoders would have picked. */
#ifndef DREA_CODEC_PIX_H
#define DREA_CODEC_PIX_H

#include "cm.h"

typedef struct { uint32_t w, h; int type, bits; /* as in IHDR */ int photo; } pix_shape_t;

size_t pix_row(const pix_shape_t *s);                 /* bytes, the filter included; 0 if not for this codec */
int    pix_ok(const pix_shape_t *s, const uint8_t *rows);            /* h rows; can they be told? */
int    pix_photo(const pix_shape_t *s, const uint8_t *rows);         /* are they of a photograph? */

typedef struct pixc pixc_t;
pixc_t *pixc_new(size_t total);                       /* size of the block they are in */
void    pixc_free(pixc_t *m);
/* At most this many values may be coded one by one, in all images together. */
void    pixc_limit(pixc_t *m, size_t most);
/* Codes h rows, or decodes them into `rows`. 0 on success. */
int     pixc_code(pixc_t *m, cm_ac_t *ac, const pix_shape_t *s, uint8_t *rows);
/* The same for the colours of a palette, three bytes each. */
int     pixc_palette(pixc_t *m, cm_ac_t *ac, uint8_t *rgb, size_t n);
/* Colours that both sides know already. */
void    pixc_colours(pixc_t *m, const uint8_t *rgb, size_t n);
/* And how opaque they are; colours past n are entirely. */
void    pixc_alpha(pixc_t *m, const uint8_t *alpha, size_t n);

#endif /* DREA_CODEC_PIX_H */
