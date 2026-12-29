/* when.h — dates as people write them, and as the numbers of a column. */
#ifndef DREA_WHEN_H
#define DREA_WHEN_H

/* What a column of times counts, from 1970-01-01T00:00Z on; WHEN_COUNT is any other
 * count, which has no dates. The numbers are in index files. */
enum { WHEN_COUNT, WHEN_S, WHEN_MS, WHEN_US, WHEN_NS };

int when_unit(const char *s);                   /* "s", "ms", "us" or "ns"; -1 otherwise */

/* YYYY-MM-DD, then maybe T or a space and HH:MM[:SS[.fraction]], then maybe Z or
 * +HH:MM or -HH:MM; without either it is UTC. Years 1700 to 2199. For WHEN_COUNT, a
 * decimal number. *out is the nearest double to it; 0 if fine. */
int when_parse(const char *s, int unit, double *out);

#define WHEN_ROOM 64
const char *when_print(double v, int unit, char out[WHEN_ROOM]);    /* to the second, in UTC */

#endif /* DREA_WHEN_H */
