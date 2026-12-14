#include "../include/xbot_image_bridge.h"
#include "../include/xbot_image.h"
#include "../include/xbot_color_mask.h"
#include <stdint.h>
#include <string.h>

static int image(XbotImage *out, void *data, size_t size, int w, int h, int stride)
{
    if (!data || w <= 0 || h <= 0 || stride <= 0) return XBOT_IMAGE_INVALID;
    out->data = (const uint8_t *)data; out->size = size;
    out->width = (uint32_t)w; out->height = (uint32_t)h; out->stride = (size_t)stride;
    return XBOT_IMAGE_OK;
}
int xbot_bridge_color(void *data, size_t size, int w, int h, int stride, int x, int y)
{
    XbotImage im; uint32_t rgb; int rc;
    if (x < 0 || y < 0 || image(&im, data, size, w, h, stride)) return XBOT_IMAGE_INVALID;
    rc = xbot_image_rgb24(&im, (uint32_t)x, (uint32_t)y, &rgb);
    return rc ? rc : (int)rgb;
}
size_t xbot_bridge_rule_size(void) { return sizeof(XbotColorRule); }
int xbot_bridge_rule_set(void *records, size_t bytes, int index, int kind,
    int rgb, int tolerance, double h, double s, double v,
    double tolerance_h, double tolerance_s, double tolerance_v)
{
    XbotColorRule r;
    if (!records || index < 0 || index >= 64 || (size_t)(index + 1) > bytes / sizeof r ||
        (kind != XBOT_COLOR_MASK_RGB && kind != XBOT_COLOR_MASK_HSV) ||
        rgb < 0 || rgb > 0xffffff || tolerance < 0 || tolerance > 0xffffff)
        return XBOT_IMAGE_INVALID;
    memset(&r, 0, sizeof r);
    r.kind = kind; r.rgb = (uint32_t)rgb; r.rgb_tolerance = (uint32_t)tolerance;
    r.h = h; r.s = s; r.v = v; r.tolerance_h = tolerance_h;
    r.tolerance_s = tolerance_s; r.tolerance_v = tolerance_v;
    memcpy((uint8_t *)records + (size_t)index * sizeof r, &r, sizeof r);
    return XBOT_IMAGE_OK;
}
int xbot_bridge_binary_mask(void *data, size_t size, int w, int h, int stride,
    void *records, size_t bytes, int count, void *out, size_t out_size, int out_stride)
{
    XbotImage im; XbotColorRule rules[64];
    if (count < 0 || count > 64) return XBOT_IMAGE_LIMIT;
    if (image(&im, data, size, w, h, stride) || out_stride <= 0 ||
        (count && (!records || (size_t)count > bytes / sizeof rules[0])))
        return XBOT_IMAGE_INVALID;
    if (count) memcpy(rules, records, (size_t)count * sizeof rules[0]);
    return xbot_color_mask_rules(&im, count ? rules : NULL, (size_t)count,
                                 (uint8_t *)out, out_size, (size_t)out_stride);
}
int xbot_bridge_binary_template(void *data, size_t size, int w, int h, int stride,
    int threshold, void *out, size_t out_size, int out_stride)
{
    XbotImage im;
    if (image(&im, data, size, w, h, stride) || threshold < 0 || threshold > 255 || out_stride <= 0)
        return XBOT_IMAGE_INVALID;
    return xbot_color_mask_template(&im, (uint8_t)threshold, (uint8_t *)out,
                                    out_size, (size_t)out_stride);
}
size_t xbot_bridge_stats_size(void) { return sizeof(XbotRegionStats); }
int xbot_bridge_stats(void *data, size_t size, int w, int h, int stride,
    int x, int y, int rw, int rh, void *result, size_t result_size)
{
    XbotImage im; XbotRect roi; XbotRegionStats stats; int rc;
    if (image(&im, data, size, w, h, stride) || x < 0 || y < 0 || rw <= 0 || rh <= 0 ||
        !result || result_size < sizeof stats) return XBOT_IMAGE_INVALID;
    roi.x=(uint32_t)x; roi.y=(uint32_t)y; roi.width=(uint32_t)rw; roi.height=(uint32_t)rh;
    rc = xbot_image_stats(&im, roi, &stats);
    if (!rc) memcpy(result, &stats, sizeof stats);
    return rc;
}
double xbot_bridge_stats_double(void *p, size_t size, int field)
{
    XbotRegionStats s;
    if (!p || size < sizeof s) return -1.0;
    memcpy(&s, p, sizeof s);
    switch (field) {
        case 0: return s.hue;
        case 1: return s.saturation;
        case 2: return s.value;
        case 3: return s.brightness / 255.0;
        default: return -1.0;
    }
}
int xbot_bridge_stats_hue_defined(void *p, size_t size)
{
    XbotRegionStats s;
    if (!p || size < sizeof s) return 0;
    memcpy(&s, p, sizeof s); return s.hue_defined;
}
size_t xbot_bridge_hist_size(void) { return sizeof(XbotHistogram); }
int xbot_bridge_hist(void *data, size_t size, int w, int h, int stride,
    int x, int y, int rw, int rh, void *result, size_t result_size)
{
    XbotImage im; XbotRect roi; XbotHistogram hist; int rc;
    if (image(&im, data, size, w, h, stride) || x < 0 || y < 0 || rw <= 0 || rh <= 0 ||
        !result || result_size < sizeof hist) return XBOT_IMAGE_INVALID;
    roi.x=(uint32_t)x; roi.y=(uint32_t)y; roi.width=(uint32_t)rw; roi.height=(uint32_t)rh;
    rc = xbot_image_histogram(&im, roi, &hist);
    if (!rc) memcpy(result, &hist, sizeof hist);
    return rc;
}
uint64_t xbot_bridge_hist_bin(void *p, size_t size, int channel, int bin)
{
    XbotHistogram h;
    if (!p || size < sizeof h || bin < 0 || bin > 255 || channel < 0 || channel > 3) return 0;
    memcpy(&h, p, sizeof h);
    switch (channel) { case 0: return h.r[bin]; case 1: return h.g[bin];
        case 2: return h.b[bin]; default: return h.gray[bin]; }
}
double xbot_bridge_hist_compare(void *a, void *b, size_t size, int rgb)
{
    XbotHistogram first, second; double score;
    if (!a || !b || size < sizeof first) return -1.0;
    memcpy(&first, a, sizeof first); memcpy(&second, b, sizeof second);
    if (xbot_image_histogram_compare(&first, &second, rgb, &score)) return -1.0;
    return score;
}
size_t xbot_bridge_result_size(void) { return sizeof(XbotMatch); }
int xbot_bridge_search(void *data, size_t size, int w, int h, int stride,
    void *td, size_t tsize, int tw, int th, int ts,
    int rx, int ry, int rw, int rh, int mode, int threshold, double score,
    double min_scale, double max_scale, int scale_count, int max_samples,
    double reference_x, double reference_y, void *result, size_t result_size)
{
    XbotImage im, t; XbotRect roi; XbotSearchOptions o; XbotMatch m; size_t count = 0; int rc;
    if (image(&im, data, size, w, h, stride) || image(&t, td, tsize, tw, th, ts) ||
        rx < 0 || ry < 0 || rw <= 0 || rh <= 0 || threshold < 0 || threshold > 255 ||
        scale_count <= 0 || max_samples <= 0 || !result || result_size < sizeof m)
        return XBOT_IMAGE_INVALID;
    roi.x=(uint32_t)rx; roi.y=(uint32_t)ry; roi.width=(uint32_t)rw; roi.height=(uint32_t)rh;
    memset(&o, 0, sizeof o); o.mode=mode; o.binary_threshold=(uint8_t)threshold;
    o.min_score=score; o.min_scale=min_scale; o.max_scale=max_scale;
    o.scale_count=(uint32_t)scale_count; o.max_samples=(uint64_t)max_samples;
    o.reference_x=reference_x; o.reference_y=reference_y;
    rc=xbot_image_search(&im, roi, &t, &o, &m, 1, &count);
    if (rc) return rc;
    if (!count) return 0;
    memcpy(result, &m, sizeof m);
    return 1;
}
int xbot_bridge_result_int(void *p, size_t size, int field)
{
    XbotMatch m;
    if (!p || size < sizeof m || field < 0 || field > 3) return -1;
    memcpy(&m, p, sizeof m);
    /* Values originate from image dimensions bounded by INT_MAX. */
    switch (field) { case 0: return (int)m.rect.x; case 1: return (int)m.rect.y;
    case 2: return (int)m.rect.width; default: return (int)m.rect.height; }
}
double xbot_bridge_result_double(void *p, size_t size, int field)
{
    XbotMatch m;
    if (!p || size < sizeof m || field < 0 || field > 1) return -1;
    memcpy(&m, p, sizeof m); return field == 0 ? m.score : m.scale;
}

size_t xbot_bridge_template_size(void) { return sizeof(XbotImage); }
size_t xbot_bridge_indexed_size(void) { return sizeof(XbotIndexedMatch); }
int xbot_bridge_template_set(void *list, size_t bytes, int index, void *data,
                             size_t size, int w, int h, int stride)
{
    XbotImage t;
    if (!list || index<0 || index>=64 || (size_t)(index+1)>bytes/sizeof t ||
        image(&t,data,size,w,h,stride)) return XBOT_IMAGE_INVALID;
    memcpy((uint8_t *)list+(size_t)index*sizeof t,&t,sizeof t); return 0;
}
static int bridge_search_many(void *data, size_t size, int w, int h, int stride,
    void *templates, size_t template_bytes, int template_count,
    int rx, int ry, int rw, int rh, int mode, int threshold, double score,
    double min_scale, double max_scale, int scale_count, int max_samples,
    double reference_x, double reference_y, int tolerance, int rule,
    int low, int high, int invert, void *results, size_t result_bytes, int capacity,
    int use_nms, double nms)
{
    XbotImage im, ts[64]; XbotRect roi; XbotSearchExOptions o;
    XbotIndexedMatch matches[256]; size_t n; int rc;
    if (image(&im,data,size,w,h,stride) || !templates || template_count<=0 || template_count>64 ||
        (size_t)template_count>template_bytes/sizeof ts[0] || rx<0 || ry<0 || rw<=0 || rh<=0 ||
        threshold<0 || threshold>255 || scale_count<=0 || max_samples<=0 ||
        tolerance < -1 || tolerance > 0xffffff || low<0 || high<0 ||
        capacity<0 || capacity>256 || (capacity && (!results || (size_t)capacity>result_bytes/sizeof matches[0])))
        return XBOT_IMAGE_INVALID;
    memcpy(ts,templates,(size_t)template_count*sizeof ts[0]);
    roi.x=(uint32_t)rx; roi.y=(uint32_t)ry; roi.width=(uint32_t)rw; roi.height=(uint32_t)rh;
    memset(&o,0,sizeof o); o.search.mode=mode; o.search.binary_threshold=(uint8_t)threshold;
    o.search.min_score=score; o.search.min_scale=min_scale; o.search.max_scale=max_scale;
    o.search.scale_count=(uint32_t)scale_count; o.search.max_samples=(uint64_t)max_samples;
    o.search.reference_x=reference_x; o.search.reference_y=reference_y;
    if (tolerance>=0) { o.rgb_tolerance_enabled=1; o.tolerance_r=(uint8_t)(tolerance>>16);
        o.tolerance_g=(uint8_t)(tolerance>>8); o.tolerance_b=(uint8_t)tolerance; }
    o.binary_rule=rule; o.color_low=(uint32_t)low; o.color_high=(uint32_t)high; o.invert_binary=invert;
    rc=use_nms ? xbot_image_search_many_nms(&im,roi,ts,(size_t)template_count,&o,nms,matches,(size_t)capacity,&n) :
                 xbot_image_search_many(&im,roi,ts,(size_t)template_count,&o,matches,(size_t)capacity,&n);
    if (rc) return rc;
    if (n) memcpy(results,matches,n*sizeof matches[0]);
    return (int)n;
}
int xbot_bridge_search_many(void *data, size_t size, int w, int h, int stride,
    void *templates, size_t template_bytes, int template_count,
    int rx, int ry, int rw, int rh, int mode, int threshold, double score,
    double min_scale, double max_scale, int scale_count, int max_samples,
    double reference_x, double reference_y, int tolerance, int rule,
    int low, int high, int invert, void *results, size_t result_bytes, int capacity)
{
    return bridge_search_many(data,size,w,h,stride,templates,template_bytes,template_count,
        rx,ry,rw,rh,mode,threshold,score,min_scale,max_scale,scale_count,max_samples,
        reference_x,reference_y,tolerance,rule,low,high,invert,results,result_bytes,capacity,0,0);
}
int xbot_bridge_search_many_nms(void *data, size_t size, int w, int h, int stride,
    void *templates, size_t template_bytes, int template_count,
    int rx, int ry, int rw, int rh, int mode, int threshold, double score,
    double min_scale, double max_scale, int scale_count, int max_samples,
    double reference_x, double reference_y, int tolerance, int rule,
    int low, int high, int invert, void *results, size_t result_bytes, int capacity, double nms)
{
    return bridge_search_many(data,size,w,h,stride,templates,template_bytes,template_count,
        rx,ry,rw,rh,mode,threshold,score,min_scale,max_scale,scale_count,max_samples,
        reference_x,reference_y,tolerance,rule,low,high,invert,results,result_bytes,capacity,1,nms);
}
int xbot_bridge_indexed_int(void *results, size_t bytes, int index, int field)
{
    XbotIndexedMatch m;
    if (!results || index<0 || (size_t)index>=bytes/sizeof m || field<0 || field>4) return -1;
    memcpy(&m,(uint8_t *)results+(size_t)index*sizeof m,sizeof m);
    if (field==4) return (int)m.template_index;
    switch (field) { case 0: return (int)m.match.rect.x; case 1: return (int)m.match.rect.y;
        case 2: return (int)m.match.rect.width; default: return (int)m.match.rect.height; }
}
double xbot_bridge_indexed_double(void *results, size_t bytes, int index, int field)
{
    XbotIndexedMatch m;
    if (!results || index<0 || (size_t)index>=bytes/sizeof m || field<0 || field>1) return -1;
    memcpy(&m,(uint8_t *)results+(size_t)index*sizeof m,sizeof m);
    return field==0 ? m.match.score : m.match.scale;
}
