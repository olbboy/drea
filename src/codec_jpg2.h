/* codec_jpg2.h — codes the coefficients of a JPEG taken apart by jpg_parse.h: the model
 * in use. codec_jpg.h is the one before it, kept for the archives it wrote.
 *
 * Over the older one, every context also keeps what came lately, and not only how
 * often; blocks that came before are remembered whole; the picture so far is searched
 * for a place with the same surroundings; and the lower bits of large values are
 * modelled too. */
#ifndef DREA_CODEC_JPG2_H
#define DREA_CODEC_JPG2_H

#include "cm.h"
#include "jpg_parse.h"

typedef struct jpg2_model jpg2_model_t;

/* `bytes`: size of the file or files, to size the tables. One model may serve
 * several images in turn and carries what it learned along. */
jpg2_model_t *jpg2_new(size_t bytes);
void jpg2_free(jpg2_model_t *m);

/* Writes all coefficients to `ac`, or reads them into j. 0 on success. */
int jpg2_code(jpg2_model_t *m, cm_ac_t *ac, jpg_t *j);

#endif /* DREA_CODEC_JPG2_H */
