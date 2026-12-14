#ifndef XBOT_COLOR_MASK_H
#define XBOT_COLOR_MASK_H

#include "xbot_image.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Foreground is the union of inclusive per-channel tolerance boxes. RGB and
   rgb_tolerance are 0xRRGGBB (upper byte must be zero); tolerance is the
   maximum absolute difference of each 8-bit channel. HSV center has hue in
   [0,360), S/V in [0,1]; tolerance has hue in [0,180] degrees and S/V in
   [0,1]. Hue distance is the shorter circular distance. HSV rules never match
   pixels whose S or V is below 0.05: those hues are unreliable. RGB rules can
   be used to match achromatic or dark pixels. Unused fields are ignored. */
enum { XBOT_COLOR_MASK_RGB = 0, XBOT_COLOR_MASK_HSV = 1 };
typedef struct {
    int kind;
    uint32_t rgb, rgb_tolerance;
    double h, s, v, tolerance_h, tolerance_s, tolerance_v;
} XbotColorRule;

/* RGBA8 source and caller-owned RGBA8 destination have identical dimensions;
   destination capacity and stride are in bytes. Each nontransparent foreground
   pixel becomes (255,255,255,alpha), all other pixels (0,0,0,alpha); alpha is
   preserved exactly, and alpha==0 is always background. Padding is untouched.
   All buffers/descriptors must remain valid for the call; destination's used
   span must not overlap source's used span, image descriptor, or rule array.
   Only accessed bytes through the last row must fit in the supplied lengths.
   Zero rules is valid and selects no pixels. At most 64 rules; at most
   100,000,000 pixels and 100,000,000 pixel-rule evaluations (empty rule list
   counts as one per pixel). No allocation. INVALID or LIMIT leaves every
   destination byte unchanged. Return codes are XBOT_IMAGE_* from xbot_image.h. */
int xbot_color_mask_rules(const XbotImage *image, const XbotColorRule *rules,
                          size_t rule_count, uint8_t *out, size_t out_size,
                          size_t out_stride);

/* Independent pre-binarized-template operation: rounded Rec.709 encoded-RGB
   gray >= threshold is foreground. Same alpha, buffer, limit, and error rules;
   no color predicate is applied to the template. */
int xbot_color_mask_template(const XbotImage *image, uint8_t threshold,
                             uint8_t *out, size_t out_size, size_t out_stride);

#ifdef __cplusplus
}
#endif
#endif
