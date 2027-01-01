/* os.c — see os.h */
#define _DEFAULT_SOURCE               /* pread and fileno, with -std=c99 */
#include "os.h"
#include <stdlib.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <io.h>
#include <shellapi.h>
#include <wchar.h>

static wchar_t *wide(const char *s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
    wchar_t *w = n > 0 ? malloc((size_t)n * sizeof *w) : NULL;
    if (w) MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n);
    return w;
}

static UINT old_page;
static void restore_page(void) { SetConsoleOutputCP(old_page); }

/* What main is given went through the code page of the system, which has no room
 * for most names. The arguments are taken from the source instead. */
void os_start(int *argc, char ***argv) {
    old_page = GetConsoleOutputCP();
    if (old_page && old_page != CP_UTF8 && SetConsoleOutputCP(CP_UTF8)) atexit(restore_page);
    int n = 0;
    wchar_t **w = CommandLineToArgvW(GetCommandLineW(), &n);
    char **a = w ? calloc((size_t)n + 1, sizeof *a) : NULL;
    for (int i = 0; a && i < n; i++) {
        int len = WideCharToMultiByte(CP_UTF8, 0, w[i], -1, NULL, 0, NULL, NULL);
        a[i] = len > 0 ? malloc((size_t)len) : NULL;
        if (!a[i]) { a = NULL; break; }
        WideCharToMultiByte(CP_UTF8, 0, w[i], -1, a[i], len, NULL, NULL);
    }
    if (w) LocalFree(w);
    if (a) { *argc = n; *argv = a; }
}

FILE *os_open(const char *path, const char *mode) {
    wchar_t *p = wide(path), *m = wide(mode);
    FILE *f = p && m ? _wfopen(p, m) : NULL;
    free(p); free(m);
    return f;
}
int os_remove(const char *path) {
    wchar_t *p = wide(path);
    int r = p ? _wremove(p) : -1;
    free(p);
    return r;
}
int os_seek(FILE *f, uint64_t at) { return _fseeki64(f, (__int64)at, SEEK_SET); }

int os_read_at(FILE *f, uint64_t at, void *to, size_t n) {
    HANDLE h = (HANDLE)_get_osfhandle(_fileno(f));
    uint8_t *p = to;
    while (n) {
        OVERLAPPED o = {0};
        DWORD got = 0;
        o.Offset = (DWORD)at; o.OffsetHigh = (DWORD)(at >> 32);
        if (!ReadFile(h, p, n < 1u << 30 ? (DWORD)n : 1u << 30, &got, &o) || !got) return -1;
        p += got; at += got; n -= got;
    }
    return 0;
}

/* stat gives every file the number 0; only an open one tells who it is. */
static int about(const char *path, BY_HANDLE_FILE_INFORMATION *b) {
    wchar_t *p = wide(path);
    HANDLE h = p ? CreateFileW(p, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
                               OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL) : INVALID_HANDLE_VALUE;
    free(p);
    if (h == INVALID_HANDLE_VALUE) return -1;
    int ok = GetFileInformationByHandle(h, b);
    CloseHandle(h);
    return ok ? 0 : -1;
}
int os_size(const char *path, uint64_t *out) {
    BY_HANDLE_FILE_INFORMATION b;
    if (about(path, &b) != 0) return -1;
    *out = (uint64_t)b.nFileSizeHigh << 32 | b.nFileSizeLow;
    return 0;
}
int os_same(const char *a, const char *b) {
    BY_HANDLE_FILE_INFORMATION x, y;
    return about(a, &x) == 0 && about(b, &y) == 0 && x.dwVolumeSerialNumber == y.dwVolumeSerialNumber &&
           x.nFileIndexHigh == y.nFileIndexHigh && x.nFileIndexLow == y.nFileIndexLow;
}
int os_cpus(void) {
    SYSTEM_INFO s;
    GetSystemInfo(&s);
    return (int)s.dwNumberOfProcessors;
}
double os_ms(void) {
    LARGE_INTEGER t, f;
    QueryPerformanceCounter(&t);
    QueryPerformanceFrequency(&f);
    return (double)t.QuadPart * 1000.0 / (double)f.QuadPart;
}

#else
#include <errno.h>
#include <unistd.h>
#include <sys/time.h>
#include <sys/stat.h>

void  os_start(int *argc, char ***argv) { (void)argc; (void)argv; }
FILE *os_open(const char *path, const char *mode) { return fopen(path, mode); }
int   os_remove(const char *path) { return remove(path); }
int   os_seek(FILE *f, uint64_t at) { return fseek(f, (long)at, SEEK_SET); }
int os_read_at(FILE *f, uint64_t at, void *to, size_t n) {
    uint8_t *p = to;
    while (n) {
        const ssize_t got = pread(fileno(f), p, n < 1u << 30 ? n : 1u << 30, (off_t)at);
        if (got < 0 && errno == EINTR) continue;
        if (got <= 0) return -1;
        p += got; at += (uint64_t)got; n -= (size_t)got;
    }
    return 0;
}
int os_size(const char *path, uint64_t *out) {
    struct stat st;
    if (stat(path, &st) != 0) return -1;
    *out = (uint64_t)st.st_size;
    return 0;
}
int os_same(const char *a, const char *b) {
    struct stat x, y;
    return stat(a, &x) == 0 && stat(b, &y) == 0 && x.st_dev == y.st_dev && x.st_ino == y.st_ino;
}
int os_cpus(void) { return (int)sysconf(_SC_NPROCESSORS_ONLN); }
double os_ms(void) {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return tv.tv_sec * 1000.0 + tv.tv_usec / 1000.0;
}
#endif
