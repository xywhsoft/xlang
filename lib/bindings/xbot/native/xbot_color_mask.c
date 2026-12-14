#include "../include/xbot_color_mask.h"

#include <math.h>
#include <stdint.h>

#define MASK_LIMIT UINT64_C(100000000)
#define MASK_RULE_LIMIT 64u

/* Validate integer spans before pointer arithmetic. The caller still owns the
   obligation to supply real objects of at least the stated accessible size. */
static int span_ok(const void *ptr, size_t length)
{
    uintptr_t start = (uintptr_t)ptr;
    return ptr != NULL && length <= UINTPTR_MAX - start;
}

static int overlaps(const void *a, size_t na, const void *b, size_t nb)
{
    uintptr_t aa = (uintptr_t)a, bb = (uintptr_t)b;
    return na && nb && aa < bb + nb && bb < aa + na;
}

static int validate(const XbotImage *im, const XbotColorRule *rules,
                    size_t count, uint8_t *out, size_t out_size,
                    size_t out_stride, size_t *in_span, size_t *out_span)
{
    size_t row, rows, rule_bytes;
    uint64_t pixels;
    if (!im || !out || (count && !rules)) return XBOT_IMAGE_INVALID;
    if (count > MASK_RULE_LIMIT) return XBOT_IMAGE_LIMIT;
    if (!im->data || !im->width || !im->height) return XBOT_IMAGE_INVALID;
    pixels = (uint64_t)im->width * im->height;
    if (pixels > MASK_LIMIT || pixels > MASK_LIMIT / (count ? count : 1))
        return XBOT_IMAGE_LIMIT;
    if ((uint64_t)im->width * 4 > SIZE_MAX) return XBOT_IMAGE_INVALID;
    row = (size_t)im->width * 4;
    rows = (size_t)im->height - 1;
    if (im->stride < row || out_stride < row ||
        rows > (SIZE_MAX - row) / im->stride ||
        rows > (SIZE_MAX - row) / out_stride) return XBOT_IMAGE_INVALID;
    *in_span = rows * im->stride + row;
    *out_span = rows * out_stride + row;
    rule_bytes = count * sizeof(*rules);
    if (*in_span > im->size || *out_span > out_size ||
        !span_ok(im, sizeof(*im)) || !span_ok(im->data, *in_span) ||
        !span_ok(out, *out_span) || (count && !span_ok(rules, rule_bytes)))
        return XBOT_IMAGE_INVALID;
    if (overlaps(out, *out_span, im->data, *in_span) ||
        overlaps(out, *out_span, im, sizeof(*im)) ||
        (count && overlaps(out, *out_span, rules, rule_bytes)))
        return XBOT_IMAGE_INVALID;
    return XBOT_IMAGE_OK;
}

static int valid_rule(const XbotColorRule *r)
{
    if (r->kind == XBOT_COLOR_MASK_RGB)
        return !(r->rgb & UINT32_C(0xff000000)) &&
               !(r->rgb_tolerance & UINT32_C(0xff000000));
    if (r->kind != XBOT_COLOR_MASK_HSV) return 0;
    return isfinite(r->h) && r->h >= 0 && r->h < 360 &&
           isfinite(r->s) && r->s >= 0 && r->s <= 1 &&
           isfinite(r->v) && r->v >= 0 && r->v <= 1 &&
           isfinite(r->tolerance_h) && r->tolerance_h >= 0 && r->tolerance_h <= 180 &&
           isfinite(r->tolerance_s) && r->tolerance_s >= 0 && r->tolerance_s <= 1 &&
           isfinite(r->tolerance_v) && r->tolerance_v >= 0 && r->tolerance_v <= 1;
}

static int rgb_match(const uint8_t *p, const XbotColorRule *r)
{
    unsigned i;
    for (i = 0; i < 3; ++i) {
        unsigned shift = 16u - 8u * i;
        int center = (int)((r->rgb >> shift) & 255u);
        int diff = (int)p[i] - center;
        int tolerance = (int)((r->rgb_tolerance >> shift) & 255u);
        if (diff < -tolerance || diff > tolerance) return 0;
    }
    return 1;
}

static int hsv_match(const uint8_t *p, const XbotColorRule *r)
{
    unsigned max = p[0], min = p[0], delta;
    double h, s, v, distance;
    if (p[1] > max) max = p[1];
    if (p[2] > max) max = p[2];
    if (p[1] < min) min = p[1];
    if (p[2] < min) min = p[2];
    delta = max - min;
    v = max / 255.0;
    s = max ? (double)delta / max : 0.0;
    if (s < 0.05 || v < 0.05) return 0;
    if (max == p[0]) h = 60.0 * ((double)((int)p[1] - (int)p[2]) / delta);
    else if (max == p[1]) h = 60.0 * ((double)((int)p[2] - (int)p[0]) / delta + 2.0);
    else h = 60.0 * ((double)((int)p[0] - (int)p[1]) / delta + 4.0);
    if (h < 0) h += 360.0;
    distance = fabs(h - r->h);
    if (distance > 180.0) distance = 360.0 - distance;
    return distance <= r->tolerance_h && fabs(s - r->s) <= r->tolerance_s &&
           fabs(v - r->v) <= r->tolerance_v;
}

int xbot_color_mask_rules(const XbotImage *im, const XbotColorRule *rules,
                          size_t count, uint8_t *out, size_t out_size,
                          size_t out_stride)
{
    size_t in_span, out_span, i;
    uint32_t x, y;
    int status = validate(im, rules, count, out, out_size, out_stride, &in_span, &out_span);
    if (status != XBOT_IMAGE_OK) return status;
    for (i = 0; i < count; ++i) if (!valid_rule(&rules[i])) return XBOT_IMAGE_INVALID;
    for (y = 0; y < im->height; ++y) {
        const uint8_t *src = im->data + (size_t)y * im->stride;
        uint8_t *dst = out + (size_t)y * out_stride;
        for (x = 0; x < im->width; ++x) {
            const uint8_t *p = src + (size_t)x * 4;
            uint8_t *q = dst + (size_t)x * 4;
            uint8_t value = 0;
            if (p[3]) for (i = 0; i < count; ++i) {
                if (rules[i].kind == XBOT_COLOR_MASK_RGB ? rgb_match(p, &rules[i]) : hsv_match(p, &rules[i])) {
                    value = 255; break;
                }
            }
            q[0] = q[1] = q[2] = value; q[3] = p[3];
        }
    }
    return XBOT_IMAGE_OK;
}

int xbot_color_mask_template(const XbotImage *im, uint8_t threshold,
                             uint8_t *out, size_t out_size, size_t out_stride)
{
    size_t in_span, out_span;
    uint32_t x, y;
    int status = validate(im, NULL, 0, out, out_size, out_stride, &in_span, &out_span);
    if (status != XBOT_IMAGE_OK) return status;
    for (y = 0; y < im->height; ++y) {
        const uint8_t *src = im->data + (size_t)y * im->stride;
        uint8_t *dst = out + (size_t)y * out_stride;
        for (x = 0; x < im->width; ++x) {
            const uint8_t *p = src + (size_t)x * 4;
            uint8_t *q = dst + (size_t)x * 4;
            unsigned gray = (2126u*p[0] + 7152u*p[1] + 722u*p[2] + 5000u) / 10000u;
            uint8_t value = p[3] && gray >= threshold ? 255 : 0;
            q[0] = q[1] = q[2] = value; q[3] = p[3];
        }
    }
    return XBOT_IMAGE_OK;
}
