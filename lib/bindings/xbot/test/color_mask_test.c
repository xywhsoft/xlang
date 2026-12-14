#include "../include/xbot_color_mask.h"

#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static void expect_pixel(const uint8_t *p, unsigned value, unsigned alpha)
{
    assert(p[0] == value && p[1] == value && p[2] == value && p[3] == alpha);
}

static void check_rules(void)
{
    /* Red on both sides of the hue ring; low-saturation, dark and transparent
       pixels must not acquire a meaningful hue. Two rows have padding. */
    const uint8_t src[] = {
        255,0,4,255, 255,4,0,128, 0,255,0,255, 100,100,100,255,
        250,245,245,255, 255,0,0,0, 90,91,92,255, 0,0,0,255, 19,19,19,19,
        12,0,0,255, 13,0,0,255, 255,0,0,1, 0,0,255,255,
        50,60,70,255, 51,62,73,255, 52,60,70,255, 255,255,255,255
    };
    uint8_t out[sizeof(src)];
    XbotImage image = {src, sizeof(src), 36, 8, 2};
    XbotColorRule rules[] = {
        {XBOT_COLOR_MASK_HSV, 0, 0, 0, 1, 1, 2, 1, 1},
        {XBOT_COLOR_MASK_RGB, 0x323c46, 0x010203, 0, 0, 0, 0, 0, 0}
    };
    memset(out, 0x5a, sizeof(out));
    assert(xbot_color_mask_rules(&image, rules, 2, out, sizeof(out), 36) == XBOT_IMAGE_OK);
    expect_pixel(out, 255, 255); expect_pixel(out+4, 255, 128);
    expect_pixel(out+8, 0, 255); expect_pixel(out+12, 0, 255);
    expect_pixel(out+16, 0, 255); expect_pixel(out+20, 0, 0);
    expect_pixel(out+24, 0, 255); expect_pixel(out+28, 0, 255);
    assert(out[32] == 0x5a && out[35] == 0x5a);
    expect_pixel(out+36, 0, 255); expect_pixel(out+40, 255, 255);
    expect_pixel(out+44, 255, 1); expect_pixel(out+48, 0, 255);
    expect_pixel(out+52, 255, 255); expect_pixel(out+56, 255, 255);
    expect_pixel(out+60, 0, 255); expect_pixel(out+64, 0, 255);
    assert(xbot_color_mask_rules(&image, NULL, 0, out, sizeof(out), 36) == XBOT_IMAGE_OK);
    expect_pixel(out, 0, 255); expect_pixel(out+20, 0, 0);
}

static void check_template(void)
{
    const uint8_t src[] = {255,0,0,255, 0,255,0,200, 128,128,128,1,
                           255,255,255,0, 0,0,0,255};
    uint8_t out[sizeof(src)];
    XbotImage image = {src, sizeof(src), sizeof(src), 5, 1};
    assert(xbot_color_mask_template(&image, 128, out, sizeof(out), sizeof(out)) == XBOT_IMAGE_OK);
    expect_pixel(out, 0, 255); expect_pixel(out+4, 255, 200);
    expect_pixel(out+8, 255, 1); expect_pixel(out+12, 0, 0);
    expect_pixel(out+16, 0, 255);
    assert(xbot_color_mask_template(&image, 0, out, sizeof(out), sizeof(out)) == XBOT_IMAGE_OK);
    expect_pixel(out+12, 0, 0); expect_pixel(out+16, 255, 255);
}

static void check_errors(void)
{
    uint8_t src[16] = {0}, out[16], saved[16];
    XbotImage im = {src, sizeof(src), 8, 2, 2};
    XbotColorRule rules[2] = {{XBOT_COLOR_MASK_RGB, 0, 0, 0, 0, 0, 0, 0, 0},
                              {XBOT_COLOR_MASK_HSV, 0, 0, 0, 1, 1, 180, 1, 1}};
    memset(out, 0xa5, sizeof(out)); memcpy(saved, out, sizeof(out));
#define ERROR(expr, code) do { assert((expr) == (code)); assert(memcmp(out, saved, sizeof(out)) == 0); } while (0)
    ERROR(xbot_color_mask_rules(&im, rules, 2, out, 15, 8), XBOT_IMAGE_INVALID);
    ERROR(xbot_color_mask_rules(&im, rules, 2, out, 16, 7), XBOT_IMAGE_INVALID);
    ERROR(xbot_color_mask_rules(&im, NULL, 1, out, 16, 8), XBOT_IMAGE_INVALID);
    ERROR(xbot_color_mask_rules(&im, rules, 65, out, 16, 8), XBOT_IMAGE_LIMIT);
    rules[1].h = NAN;
    ERROR(xbot_color_mask_rules(&im, rules, 2, out, 16, 8), XBOT_IMAGE_INVALID);
    rules[1].h = 360;
    ERROR(xbot_color_mask_rules(&im, rules, 2, out, 16, 8), XBOT_IMAGE_INVALID);
    rules[1].h = 0; rules[1].tolerance_h = 181;
    ERROR(xbot_color_mask_rules(&im, rules, 2, out, 16, 8), XBOT_IMAGE_INVALID);
    rules[1].tolerance_h = 180; rules[1].s = INFINITY;
    ERROR(xbot_color_mask_rules(&im, rules, 2, out, 16, 8), XBOT_IMAGE_INVALID);
    rules[1].s = 1; rules[0].rgb = 0x1000000;
    ERROR(xbot_color_mask_rules(&im, rules, 2, out, 16, 8), XBOT_IMAGE_INVALID);
    rules[0].rgb = 0; rules[0].kind = 42;
    ERROR(xbot_color_mask_rules(&im, rules, 2, out, 16, 8), XBOT_IMAGE_INVALID);
    im.size = 15;
    ERROR(xbot_color_mask_template(&im, 128, out, 16, 8), XBOT_IMAGE_INVALID);
    im.size = SIZE_MAX; im.stride = SIZE_MAX;
    ERROR(xbot_color_mask_template(&im, 128, out, 16, 8), XBOT_IMAGE_INVALID);
    im.stride = 8; im.width = 100000001; im.height = 1;
    ERROR(xbot_color_mask_template(&im, 128, out, 16, 8), XBOT_IMAGE_LIMIT);
    im.width = 50000001;
    ERROR(xbot_color_mask_rules(&im, rules, 2, out, 16, 8), XBOT_IMAGE_LIMIT);
    im.width = 2; im.height = 2; im.size = sizeof(src);
    assert(xbot_color_mask_template(&im, 128, src, sizeof(src), 8) == XBOT_IMAGE_INVALID);
    { const uint8_t zero[16] = {0}; assert(memcmp(src, zero, sizeof(src)) == 0); }
    /* Output may not alias the descriptor or a rule even if no image bytes overlap. */
    assert(xbot_color_mask_template(&im, 128, (uint8_t *)&im, sizeof(im), 8) == XBOT_IMAGE_INVALID);
    rules[0].kind = XBOT_COLOR_MASK_RGB;
    assert(xbot_color_mask_rules(&im, rules, 2, (uint8_t *)rules, sizeof(rules), 8) == XBOT_IMAGE_INVALID);
#undef ERROR
}

int main(void)
{
    check_rules(); check_template(); check_errors();
    puts("color mask tests passed");
    return 0;
}
