#ifndef XBOT_IMAGE_BRIDGE_H
#define XBOT_IMAGE_BRIDGE_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Inputs and result storage are borrowed only for the duration of each call.
   Search returns 1 for a hit, 0 for none, or an XBOT_IMAGE_* error. */
int xbot_bridge_color(void *data, size_t size, int width, int height, int stride, int x, int y);
/* Opaque rule records: query size and initialize via setter; callers must not
   assume C field offsets or alignment. Buffers are borrowed for each call. */
size_t xbot_bridge_rule_size(void);
int xbot_bridge_rule_set(void *records, size_t bytes, int index, int kind,
    int rgb, int tolerance, double h, double s, double v,
    double tolerance_h, double tolerance_s, double tolerance_v);
int xbot_bridge_binary_mask(void *data, size_t size, int width, int height, int stride,
    void *records, size_t bytes, int count, void *out, size_t out_size, int out_stride);
int xbot_bridge_binary_template(void *data, size_t size, int width, int height, int stride,
    int threshold, void *out, size_t out_size, int out_stride);
size_t xbot_bridge_stats_size(void);
int xbot_bridge_stats(void *data, size_t size, int width, int height, int stride,
    int x, int y, int rw, int rh, void *result, size_t result_size);
double xbot_bridge_stats_double(void *result, size_t size, int field);
int xbot_bridge_stats_hue_defined(void *result, size_t size);
size_t xbot_bridge_hist_size(void);
int xbot_bridge_hist(void *data, size_t size, int width, int height, int stride,
    int x, int y, int rw, int rh, void *result, size_t result_size);
uint64_t xbot_bridge_hist_bin(void *result, size_t size, int channel, int bin);
double xbot_bridge_hist_compare(void *a, void *b, size_t size, int rgb);
int xbot_bridge_search(void *data, size_t size, int width, int height, int stride,
    void *templ, size_t templ_size, int tw, int th, int ts,
    int rx, int ry, int rw, int rh, int mode, int threshold, double score,
    double min_scale, double max_scale, int scale_count, int max_samples,
    double reference_x, double reference_y, void *result, size_t result_size);
int xbot_bridge_result_int(void *result, size_t size, int field);
double xbot_bridge_result_double(void *result, size_t size, int field);
size_t xbot_bridge_result_size(void);
/* Descriptor and result buffers are opaque byte buffers; templates remain alive
   for the entire search. Search returns retained count or a negative error. */
size_t xbot_bridge_template_size(void);
size_t xbot_bridge_indexed_size(void);
int xbot_bridge_template_set(void *list, size_t bytes, int index, void *data,
                             size_t size, int width, int height, int stride);
int xbot_bridge_search_many(void *data, size_t size, int width, int height, int stride,
    void *templates, size_t template_bytes, int template_count,
    int rx, int ry, int rw, int rh, int mode, int threshold, double score,
    double min_scale, double max_scale, int scale_count, int max_samples,
    double reference_x, double reference_y, int tolerance, int rule,
    int low, int high, int invert, void *results, size_t result_bytes, int capacity);
/* Explicit NMS variant; see xbot_image_search_many_nms for budget and IoU semantics. */
int xbot_bridge_search_many_nms(void *data, size_t size, int width, int height, int stride,
    void *templates, size_t template_bytes, int template_count,
    int rx, int ry, int rw, int rh, int mode, int threshold, double score,
    double min_scale, double max_scale, int scale_count, int max_samples,
    double reference_x, double reference_y, int tolerance, int rule,
    int low, int high, int invert, void *results, size_t result_bytes, int capacity, double nms);
int xbot_bridge_indexed_int(void *results, size_t bytes, int index, int field);
double xbot_bridge_indexed_double(void *results, size_t bytes, int index, int field);
#ifdef __cplusplus
}
#endif
#endif
