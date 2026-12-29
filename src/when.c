/* when.c — see when.h */
#include "when.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int when_unit(const char *s) {
    static const char *const name[] = {"s", "ms", "us", "ns"};
    for (int i = 0; i < 4; i++) if (strcmp(s, name[i]) == 0) return WHEN_S + i;
    return -1;
}

/* Days since 1970-01-01 in the Gregorian calendar, years beginning in March. */
static int64_t days_of(int y, int m, int d) {
    y -= m <= 2;
    int era = y / 400, yoe = y - era * 400;
    int doy = (153 * (m > 2 ? m - 3 : m + 9) + 2) / 5 + d - 1;
    return (int64_t)era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
}

/* n digits and nothing else, -1 if they are not there */
static int digits(const char **s, int n) {
    int v = 0;
    for (; n; n--, (*s)++) {
        if (**s < '0' || **s > '9') return -1;
        v = v * 10 + (**s - '0');
    }
    return v;
}

static int next(const char **s, char c) { return **s == c ? ((*s)++, 1) : 0; }

int when_parse(const char *s, int unit, double *out) {
    if (unit == WHEN_COUNT) {
        char *end;
        if (!*s || s[strspn(s, "0123456789.+-eE")]) return -1;
        *out = strtod(s, &end);
        return *end == '\0' && end != s && isfinite(*out) ? 0 : -1;
    }
    static const int length[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    int y = digits(&s, 4);
    if (y < 1700 || y > 2199 || !next(&s, '-')) return -1;
    int m = digits(&s, 2);
    if (m < 1 || m > 12 || !next(&s, '-')) return -1;
    int d = digits(&s, 2), leap = m == 2 && (y % 4 == 0 && (y % 100 != 0 || y % 400 == 0));
    if (d < 1 || d > length[m - 1] + leap) return -1;
    int64_t sec = days_of(y, m, d) * 86400, ns = 0;
    if (next(&s, 'T') || next(&s, ' ')) {
        int h = digits(&s, 2);
        if (h < 0 || h > 23 || !next(&s, ':')) return -1;
        int min = digits(&s, 2), at = 0;
        if (min < 0 || min > 59) return -1;
        if (next(&s, ':')) {
            at = digits(&s, 2);
            if (at < 0 || at > 59) return -1;
            if (next(&s, '.')) {
                int64_t unit_ns = 100000000;
                if (*s < '0' || *s > '9') return -1;
                for (; *s >= '0' && *s <= '9'; s++, unit_ns /= 10) {
                    if (!unit_ns) return -1;
                    ns += (*s - '0') * unit_ns;
                }
            }
        }
        sec += h * 3600 + min * 60 + at;
    }
    if (*s == '+' || *s == '-') {
        int sign = *s++ == '+' ? 1 : -1, h = digits(&s, 2);
        if (h < 0 || h > 14 || !next(&s, ':')) return -1;
        int min = digits(&s, 2);
        if (min < 0 || min > 59) return -1;
        sec -= sign * (h * 3600 + min * 60);
    } else {
        next(&s, 'Z');
    }
    if (*s) return -1;
    /* as decimals, which strtod() rounds once: 0.1 s is then what it is in the column */
    char text[40];
    snprintf(text, sizeof text, "%llde%d", (long long)(sec * 1000000000 + ns), (unit - WHEN_NS) * 3);
    *out = strtod(text, NULL);
    return 0;
}

const char *when_print(double v, int unit, char out[WHEN_ROOM]) {
    static const double per[] = {1, 1, 1e3, 1e6, 1e9};
    double sec = floor(v / per[unit]);
    if (unit == WHEN_COUNT || !(fabs(sec) < 7e9)) {         /* years 1748 to 2191 */
        snprintf(out, WHEN_ROOM, "%.17g", v);
        return out;
    }
    int64_t t = (int64_t)sec, day = t / 86400 - (t % 86400 < 0), rest = t - day * 86400;
    int y = 1970 + (int)(day / 366) - (day < 0), m = 12;    /* not after it, and little before */
    while (days_of(y + 1, 1, 1) <= day) y++;
    while (days_of(y, 1, 1) > day) y--;
    while (days_of(y, m, 1) > day) m--;
    snprintf(out, WHEN_ROOM, "%04d-%02d-%02dT%02d:%02d:%02dZ", y, m, (int)(day - days_of(y, m, 1)) + 1,
             (int)(rest / 3600), (int)(rest / 60 % 60), (int)(rest % 60));
    return out;
}
