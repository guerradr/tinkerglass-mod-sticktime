/* Host unit test for the battery MCU temperature reader (src/mcu_temp.c): DUSS7F log lines
 * from /blackbox/system/system.log (same rules as flightdeck_metrics.c). */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "mcu_temp.h"

static int fails;
#define CHECK(cond, ...)                                                                 \
    do {                                                                                 \
        if (!(cond)) {                                                                   \
            fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__);                         \
            fprintf(stderr, __VA_ARGS__);                                                \
            fputc('\n', stderr);                                                         \
            fails++;                                                                     \
        }                                                                                \
    } while (0)

static void parse_case(const char *name, const char *text, size_t len, int want_ok, int want) {
    char buf[1024];
    CHECK(len < sizeof buf, "%s: buffer too small", name);
    memcpy(buf, text, len);
    int c10 = 4242, ok = st_mcu_temp_parse(buf, len, &c10);
    CHECK(ok == want_ok && (!want_ok || c10 == want), "%s: ok=%d c10=%d want ok=%d/%d", name, ok, c10, want_ok, want);
}

int main(void) {
    static const char lines[] =
        "12-08 05:51:03.000  1189  1189 I DUSS7F  : 1,10,real_soc:99,bat_on_charge:1,full_capacity:2,"
        "batery_circle_time:0,current:358,temperature:280,bat_in_pos:0,authen_state:1,len:43\r\n"
        "12-08 05:51:05.000  1189  1189 I DUSS7F  : 1,10,real_soc:98,bat_on_charge:0,full_capacity:2,"
        "batery_circle_time:0,current:100,temperature:315,bat_in_pos:1,authen_state:1,len:43\r\n";
    parse_case("newest complete line", lines, strlen(lines), 1, 315);

    /* a newer real_soc line still being written (no newline) is ignored */
    char partial[1024];
    int n = snprintf(partial, sizeof partial,
                     "%s12-08 05:51:07.000  1189  1189 I DUSS7F  : 1,10,real_soc:97,temperature:44", lines);
    parse_case("trailing partial line ignored", partial, (size_t)n, 1, 315);

    /* the newest complete real_soc line has no temperature: no stale earlier value */
    static const char no_tmp[] =
        "x real_soc:99,temperature:280\n"
        "x real_soc:99,bat_on_charge:1\n";
    parse_case("newest real_soc without temperature", no_tmp, strlen(no_tmp), 0, 0);

    char nul[1024];
    size_t nl = strlen(lines);
    memcpy(nul, lines, nl);
    nul[40] = '\0';                                    /* embedded NUL in the first line */
    parse_case("embedded NUL scrubbed", nul, nl, 1, 315);

    static const char bad_soc[] = "x real_soc:101,temperature:280\n";
    parse_case("real_soc out of range", bad_soc, strlen(bad_soc), 0, 0);
    static const char bad_hi[] = "x real_soc:50,temperature:1201\n";
    parse_case("temperature too high", bad_hi, strlen(bad_hi), 0, 0);
    static const char bad_lo[] = "x real_soc:50,temperature:-401\n";
    parse_case("temperature too low", bad_lo, strlen(bad_lo), 0, 0);
    static const char neg[] = "x real_soc:50,temperature:-50\n";
    parse_case("negative temperature", neg, strlen(neg), 1, -50);
    static const char nonum[] = "x real_soc:50,temperature:abc\n";
    parse_case("non-numeric temperature", nonum, strlen(nonum), 0, 0);
    static const char empty[] = "";
    parse_case("empty buffer", empty, 0, 0, 0);

    /* st_mcu_temp_read: only the last 256 KiB count, newest complete line wins */
    char path[] = "/tmp/tg_mcu_temp_XXXXXX";
    int fd = mkstemp(path);
    CHECK(fd >= 0, "mkstemp failed");
    if (fd >= 0) {
        static const char old_line[] =
            "x real_soc:99,temperature:111,bat_on_charge:0,full_capacity:2,current:1,len:43\n";
        char chunk[2048];
        size_t cl = 0;
        while (cl + sizeof old_line < sizeof chunk) {
            memcpy(chunk + cl, old_line, sizeof old_line - 1);
            cl += sizeof old_line - 1;
        }
        for (int i = 0; i < 200; i++) (void)!write(fd, chunk, cl);   /* ~300 KiB of old lines */
        static const char new_line[] =
            "x real_soc:90,temperature:452,bat_on_charge:0,full_capacity:2,current:1,len:43\n";
        (void)!write(fd, new_line, sizeof new_line - 1);
        close(fd);
        int c10 = 0, ok = st_mcu_temp_read(path, &c10);
        CHECK(ok == 1 && c10 == 452, "tail read: ok=%d c10=%d", ok, c10);
        unlink(path);

        strcpy(path, "/tmp/tg_mcu_temp_XXXXXX");
        fd = mkstemp(path);
        CHECK(fd >= 0, "mkstemp 2 failed");
        if (fd >= 0) {
            static const char l[] = "x real_soc:55,temperature:333,other:1\n";
            (void)!write(fd, l, sizeof l - 1);
            close(fd);
            c10 = 0;
            ok = st_mcu_temp_read(path, &c10);
            CHECK(ok == 1 && c10 == 333, "small file read: ok=%d c10=%d", ok, c10);
            unlink(path);
        }
        c10 = 0;
        CHECK(st_mcu_temp_read(path, &c10) == 0, "missing file should return 0");
    }

    if (fails) {
        fprintf(stderr, "mcu_temp_test: %d failure(s)\n", fails);
        return 1;
    }
    printf("mcu_temp_test: DUSS7F temperature parsing and tail read ok\n");
    return 0;
}
