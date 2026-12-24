/* Battery pack MCU temperature from /blackbox/system/system.log (DUSS7F).
 * Same source and parsing rules as flightdeck_metrics.c (AGPL-3.0-or-later mod by
 * kalabayevaltair): read the last 256 KiB, find the newest "real_soc:" line, take the
 * "temperature:<tenths C>" integer from that line (range -40.0 .. 120.0 C).
 * AGPL-3.0-or-later (part of sticktime_ui). */
#include "mcu_temp.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static int parse_int_bounded(const char *s, const char *end, int *out) {
    if (!s || s >= end || !out) return 0;
    int sign = 1;
    if (*s == '-') {
        sign = -1;
        s++;
    } else if (*s == '+') {
        s++;
    }
    if (s >= end || *s < '0' || *s > '9') return 0;
    int64_t acc = 0;
    while (s < end && *s >= '0' && *s <= '9') {
        if (acc < 100000000LL) acc = acc * 10 + (*s - '0');
        s++;
    }
    acc *= sign;
    if (acc < INT_MIN || acc > INT_MAX) return 0;
    *out = (int)acc;
    return 1;
}

static const char *find_in_span(const char *start, const char *end, const char *needle) {
    size_t nlen = strlen(needle);
    if (nlen == 0 || start >= end || (size_t)(end - start) < nlen) return NULL;
    const char *limit = end - nlen;
    for (const char *p = start; p <= limit; p++) {
        if (p[0] == needle[0] && memcmp(p, needle, nlen) == 0) return p;
    }
    return NULL;
}

int st_mcu_temp_parse(char *buf, size_t len, int *c10) {
    if (!buf || !len || !c10) return 0;
    for (size_t i = 0; i < len; i++)
        if (buf[i] == '\0') buf[i] = ' ';
    /* only complete lines: a value still being written is ignored */
    while (len > 0 && buf[len - 1] != '\n') len--;
    buf[len] = '\0';
    if (len == 0) return 0;

    const char *last = NULL;
    for (const char *q = strstr(buf, "real_soc:"); q; q = strstr(q + 1, "real_soc:")) last = q;
    if (!last) return 0;
    const char *line_end = last + strcspn(last, "\n");
    int soc = 0;
    if (!parse_int_bounded(last + 9, line_end, &soc) || soc < 0 || soc > 100) return 0;

    const char *tmp = find_in_span(last, line_end, "temperature:");
    if (!tmp) return 0;
    int t = 0;
    if (!parse_int_bounded(tmp + 12, line_end, &t) || t < -400 || t > 1200) return 0;
    *c10 = t;
    return 1;
}

int st_mcu_temp_read(const char *path, int *c10) {
    if (!path || !*path || !c10) return 0;
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return 0;
    off_t end = lseek(fd, 0, SEEK_END);
    if (end <= 0) {
        close(fd);
        return 0;
    }
    off_t take = end > (off_t)ST_MCU_TEMP_TAIL ? (off_t)ST_MCU_TEMP_TAIL : end;
    if (lseek(fd, end - take, SEEK_SET) < 0) {
        close(fd);
        return 0;
    }
    static char buf[ST_MCU_TEMP_TAIL + 1];
    size_t got = 0;
    while (got < (size_t)take) {
        ssize_t r = read(fd, buf + got, (size_t)take - got);
        if (r < 0) {
            if (errno == EINTR) continue;
            break;
        }
        if (r == 0) break;
        got += (size_t)r;
    }
    close(fd);
    if (got == 0) return 0;
    buf[got] = '\0';
    return st_mcu_temp_parse(buf, got, c10);
}
