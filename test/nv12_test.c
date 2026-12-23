/* Host unit test for the sticktime mod's RGB565 -> NV12 converters (vendor/tgkit/ui.c):
 * mono 1920x1080 and the stereo eye 1280x720 path (nearest-neighbour LUT scaling).
 * Built -DTG_HOST; includes ui.c directly to reach its static converters. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ui.c"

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

static int y_of(uint16_t c) {
    int r5 = (c >> 11) & 31, g6 = (c >> 5) & 63, b5 = c & 31;
    int r = (r5 << 3) | (r5 >> 2), g = (g6 << 2) | (g6 >> 4), b = (b5 << 3) | (b5 >> 2);
    return 16 + ((47 * r + 157 * g + 16 * b + 128) >> 8);
}

#define GREEN 0x07E0
#define RED   0xF800
#define BLUE  0x001F
#define WHITE 0xFFFF

int main(void) {
    /* 640x360 mono frame: green | red split at x = 320 */
    uint16_t *mono = malloc(640 * 360 * sizeof *mono);
    for (int y = 0; y < 360; y++)
        for (int x = 0; x < 640; x++) mono[y * 640 + x] = x < 320 ? GREEN : RED;

    static uint8_t a[FRAME_BYTES];
    int yg = y_of(GREEN), yr = y_of(RED);
    CHECK(yg != yr, "test colours must differ in luma");

    rgb565_to_nv12(mono, 640, 360, a);
    CHECK(a[10] == yg, "mono: green luma %d != %d", a[10], yg);
    CHECK(a[1910] == yr, "mono: red luma %d != %d", a[1910], yr);
    /* 3x3 nearest: the whole 3-pixel block of source column 319 is green, 320 is red */
    for (int x = 957; x < 960; x++) CHECK(a[100 * STRIDE + x] == yg, "mono x=%d", x);
    for (int x = 960; x < 963; x++) CHECK(a[100 * STRIDE + x] == yr, "mono x=%d", x);
    /* source row 100 becomes output rows 300..302 */
    for (int y = 300; y < 303; y++) CHECK(a[y * STRIDE + 10] == yg, "mono row %d", y);
    CHECK(a[303 * STRIDE + 10] == yg, "mono row 303");
    /* green has a much lower U than red, in the chroma plane at LUMA */
    CHECK(a[LUMA] != a[LUMA + 1918], "mono chroma flat across the edge");

    /* stereo: SBS 1280x360, left eye green|red, right eye blue|white (640 wide, stride 1280) */
    uint16_t *sbs = malloc(1280 * 360 * sizeof *sbs);
    for (int y = 0; y < 360; y++)
        for (int x = 0; x < 640; x++) {
            sbs[y * 1280 + x] = x < 320 ? GREEN : RED;
            sbs[y * 1280 + 640 + x] = x < 320 ? BLUE : WHITE;
        }
    static uint8_t e0[S_FRAME_BYTES], e1[S_FRAME_BYTES];
    rgb565_to_nv12_eye(sbs, 1280, 640, 360, e0);
    rgb565_to_nv12_eye(sbs + 640, 1280, 640, 360, e1);
    int yb = y_of(BLUE), yw = y_of(WHITE);
    CHECK(e0[0] == yg && e0[1279] == yr, "stereo left eye: %d,%d expected %d,%d", e0[0], e0[1279], yg, yr);
    CHECK(e1[0] == yb && e1[1279] == yw, "stereo right eye: %d,%d expected %d,%d", e1[0], e1[1279], yb, yw);
    CHECK(e0[100 * S_STRIDE + 10] == yg && e1[100 * S_STRIDE + 10] == yb, "stereo eyes mixed up");
    for (int x = 634; x < 640; x++) CHECK(e0[100 * S_STRIDE + x] == yg, "stereo 2x left block x=%d", x);
    for (int x = 640; x < 646; x++) CHECK(e0[100 * S_STRIDE + x] == yr, "stereo 2x right block x=%d", x);
    /* 2x2 scale: source row 100 becomes output rows 200 and 201 */
    CHECK(e0[200 * S_STRIDE + 10] == yg && e0[201 * S_STRIDE + 10] == yg, "stereo 2x vertical rows");
    CHECK(e0[202 * S_STRIDE + 10] == yg, "stereo row 202");

    /* fps overlay: dark box + bright glyphs at the bottom centre of one NV12 plane, rest untouched */
    static uint8_t fbuf[S_FRAME_BYTES];
    memset(fbuf, 0, sizeof fbuf);
    fps_draw_nv12(fbuf, S_W, S_H, S_STRIDE, S_LUMA, 59);
    CHECK(fbuf[0] == 0 && fbuf[S_LUMA + 0] == 0, "fps overlay touched the top-left");
    int bright = 0, dark = 0, uv128 = 0;
    for (int y = S_H - 60; y < S_H - 10; y++) {
        for (int x = S_W / 2 - 70; x < S_W / 2 + 70; x++) {
            if (fbuf[y * S_STRIDE + x] == 235) bright++;
            if (fbuf[y * S_STRIDE + x] == 16) dark++;
        }
    }
    /* chroma: neutral U/V bytes over the box's luma x span (interleaved UV bytes = luma x),
     * and nowhere else on the row band (regression: a grey patch left of centre) */
    int ux0 = S_W / 2 - 60, ux1 = S_W / 2 + 60, stray = 0;
    for (int y = (S_H - 60) / 2; y < (S_H - 10) / 2; y++) {
        for (int x = 0; x < S_W; x++) {
            int v = fbuf[S_LUMA + y * S_STRIDE + x];
            if (v == 128 && x >= ux0 && x < ux1) uv128++;
            else if (v == 128) stray++;
        }
    }
    CHECK(bright > 100 && dark > 500, "fps overlay box/glyphs missing (bright=%d dark=%d)", bright, dark);
    CHECK(uv128 > 800, "fps overlay chroma not neutral (%d)", uv128);
    CHECK(stray == 0, "fps overlay chroma leaked outside the box (%d bytes)", stray);
    /* the dark luma box has a 2 px margin around the chroma box (chroma-upsampling edge) */
    CHECK(fbuf[668 * S_STRIDE + 584] == 16 && fbuf[707 * S_STRIDE + 695] == 16, "fps box margin missing");
    CHECK(fbuf[667 * S_STRIDE + 584] == 0 && fbuf[668 * S_STRIDE + 583] == 0, "fps box margin too big");

    free(mono);
    free(sbs);
    if (fails) {
        fprintf(stderr, "nv12_test: %d failure(s)\n", fails);
        return 1;
    }
    printf("nv12_test: mono (1920x1080) and stereo eye (1280x720) converters ok\n");
    return 0;
}
