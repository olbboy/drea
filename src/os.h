/* os.h — what drea asks of the operating system, apart from threads. Names of files
 * are UTF-8 everywhere, and places in a file have 64 bits: on Windows, stdio and
 * stat offer neither of their own accord. */
#ifndef DREA_OS_H
#define DREA_OS_H

#include <stdio.h>
#include <stdint.h>

void   os_start(int *argc, char ***argv);           /* first thing in main */
FILE  *os_open(const char *path, const char *mode);
int    os_remove(const char *path);
int    os_seek(FILE *f, uint64_t at);               /* from the start; 0 if fine */
/* n bytes from byte `at` on, wherever the file is; threads may do so at the same
 * time, as long as nothing else reads it. 0, or -1: not so many, or an error. */
int    os_read_at(FILE *f, uint64_t at, void *to, size_t n);
int    os_size(const char *path, uint64_t *out);    /* 0 if fine */
int    os_same(const char *a, const char *b);       /* one file by two names? */
int    os_cpus(void);
double os_ms(void);

#endif /* DREA_OS_H */
