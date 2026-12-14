#ifndef XBOT_IMAGE_H
#define XBOT_IMAGE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* All functions return XBOT_IMAGE_OK or an error. No allocation is performed.
   Image data must remain readable for size bytes throughout the call. Output
   objects must not overlap inputs, image bytes, or one another. */
enum { XBOT_IMAGE_OK = 0, XBOT_IMAGE_INVALID = -1, XBOT_IMAGE_LIMIT = -2 };
typedef struct {
    const uint8_t *data;
    size_t size, stride;
    uint32_t width, height;
} XbotImage;
typedef struct { uint32_t x, y, width, height; } XbotRect;
typedef struct { double h, s, v; } XbotHSV; /* hue degrees [0,360), s/v [0,1] */
typedef struct {
    double r, g, b, brightness, saturation, value, hue;
    int hue_defined;
} XbotRegionStats; /* RGB and Rec.709 brightness [0,255], other values as HSV */

typedef struct { uint64_t r[256], g[256], b[256], gray[256], count; } XbotHistogram;
/* Alpha is ignored for pixel/statistics/histogram functions. Stats and
   histogram reject regions exceeding 100,000,000 pixels with LIMIT. Gray is
   rounded Rec.709 encoded-RGB luma: (2126*r+7152*g+722*b+5000)/10000. */
int xbot_image_rgb24(const XbotImage *image, uint32_t x, uint32_t y, uint32_t *rgb);
int xbot_image_hsv(const XbotImage *image, uint32_t x, uint32_t y, XbotHSV *hsv);
/* Hue is the S*V weighted circular mean of pixels with S>=0.05 and V>=0.05;
   hue_defined is false when no valid direction exists. Other means include all. */
int xbot_image_stats(const XbotImage *image, XbotRect roi, XbotRegionStats *out);
int xbot_image_histogram(const XbotImage *image, XbotRect roi, XbotHistogram *out);
/* Mean of per-channel histogram intersections, each normalized by its own
   total. rgb!=0 selects RGB; otherwise gray. Empty/inconsistent data invalid. */
int xbot_image_histogram_compare(const XbotHistogram *a, const XbotHistogram *b,
                                 int rgb, double *similarity);

enum { XBOT_MATCH_RGB = 0, XBOT_MATCH_GRAY = 1, XBOT_MATCH_BINARY = 2 };
typedef struct {
    int mode;
    uint8_t binary_threshold; /* foreground iff gray >= threshold */
    double min_score;       /* inclusive [0,1] */
    double min_scale, max_scale; /* finite, positive; uniformly spaced */
    uint32_t scale_count;   /* 1..64; one requires min_scale == max_scale */
    uint64_t max_samples;   /* 1..100000000, worst-case pixel comparisons */
    double reference_x, reference_y; /* each in [-UINT32_MAX, UINT32_MAX] */
} XbotSearchOptions;
typedef struct { XbotRect rect; double score, scale; } XbotMatch;
/* Search only placements wholly inside roi. Scaled dimensions round to nearest
   integer (half up), minimum 1; dimensions exceeding UINT32_MAX return LIMIT.
   Nearest-neighbor scaling maps output (x,y) to
   (floor(x*source_width/output_width), floor(y*source_height/output_height)). Template
   pixels with alpha==0 are masked; all other alpha values are fully included.
   RGB/gray score is 1 - mean absolute channel error / 255. Binary score is F1
   of thresholded Rec.709 gray; a scale with no template foreground or no
   unmasked samples is skipped. Results sorted by score descending, then
   squared distance of rectangle center to reference ascending, then y,x,w,h,
   then scale ascending. Equal rectangles across scales are deduplicated, keeping
   the better result. Capacity <= 256; no more than 1,000,000 placements.
   On error outputs are unchanged. On success count is the number retained,
   not the total number of hits; zero capacity is allowed (results may be NULL). */
int xbot_image_search(const XbotImage *image, XbotRect roi,
                      const XbotImage *templ, const XbotSearchOptions *options,
                      XbotMatch *results, size_t capacity, size_t *count);

/* Extended exhaustive search. Binary rule is an inclusive RGB box: a pixel is
   foreground when all three channels fall in [low,high], optionally inverted.
   The same predicate is applied to both source and template RGB; a separately
   pre-binarized template is not supported unless it satisfies that predicate.
   RGB tolerance mode scores the fraction of unmasked pixels whose channel
   differences are each <= the corresponding tolerance. min_score is the
   inclusive pass-rate/F1 threshold. Gray mode is the legacy mean-error mode.
   All templates use the same options. Up to 64 templates and 256 results;
   max_samples and the one-million-placement limit apply to the entire call.
   Results are globally ordered by the legacy ordering, then template index.
   Identical rectangles across templates/scales are deduplicated; the better
   result wins, with the lowest template index breaking a complete tie.
   Outputs are unchanged on error. No allocation is performed. Exhaustive scan
   has no coarse filter; retaining hits can cost O(placements*capacity) in
   addition to pixel comparisons. Overlap other than identical rectangles is
   not suppressed. A single RGB box is supported, not HSV or rule unions. */
enum { XBOT_RULE_GRAY = 0, XBOT_RULE_RGB_BOX = 1 };
typedef struct {
    XbotSearchOptions search;
    int rgb_tolerance_enabled;
    uint8_t tolerance_r, tolerance_g, tolerance_b;
    int binary_rule, invert_binary;
    uint32_t color_low, color_high; /* 0xRRGGBB */
} XbotSearchExOptions;
typedef struct { XbotMatch match; uint32_t template_index; } XbotIndexedMatch;
int xbot_image_search_many(const XbotImage *image, XbotRect roi,
                           const XbotImage *templates, size_t template_count,
                           const XbotSearchExOptions *options,
                           XbotIndexedMatch *results, size_t capacity, size_t *count);

/* Greedy global NMS: repeatedly select the best remaining hit in the same
   ordering as search_many, suppress identical rectangles and rectangles with
   IoU strictly greater than iou_threshold [0,1], across all templates/scales.
   Result capacity is applied AFTER suppression. No candidate truncation occurs.
   To avoid unbounded rescans, preflight charges capacity times worst-case
   samples and placements, plus placements*capacity*(capacity-1)/2 overlap
   comparisons (limit 100,000,000). Budget errors leave outputs unchanged.
   At capacity zero options and the ordinary single-pass budget are validated.
   No allocation. The legacy functions and their ABI remain unchanged. */
int xbot_image_search_many_nms(const XbotImage *image, XbotRect roi,
                               const XbotImage *templates, size_t template_count,
                               const XbotSearchExOptions *options, double iou_threshold,
                               XbotIndexedMatch *results, size_t capacity, size_t *count);

#ifdef __cplusplus
}
#endif
#endif
