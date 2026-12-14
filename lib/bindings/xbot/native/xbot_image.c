#include "../include/xbot_image.h"

#include <math.h>
#include <string.h>

#define XBOT_PIXEL_LIMIT UINT64_C(100000000)
#define XBOT_PLACEMENT_LIMIT UINT64_C(1000000)
#define XBOT_PI 3.14159265358979323846

static int valid_image(const XbotImage *im)
{
    size_t row, last;
    if (!im || !im->data || !im->width || !im->height) return 0;
    if ((uint64_t)im->width * 4 > SIZE_MAX) return 0;
    row = (size_t)im->width * 4;
    if (im->stride < row || (size_t)(im->height - 1) > (SIZE_MAX - row) / im->stride) return 0;
    last = (size_t)(im->height - 1) * im->stride + row;
    return last <= im->size;
}
static int valid_rect(const XbotImage *im, XbotRect r)
{
    return r.width && r.height && r.x < im->width && r.y < im->height &&
        r.width <= im->width - r.x && r.height <= im->height - r.y;
}
static const uint8_t *pixel(const XbotImage *im, uint32_t x, uint32_t y)
{
    return im->data + (size_t)y * im->stride + (size_t)x * 4;
}
static unsigned gray(const uint8_t *p)
{
    return (2126u*p[0] + 7152u*p[1] + 722u*p[2] + 5000u) / 10000u;
}
static XbotHSV hsv_of(const uint8_t *p)
{
    double r = p[0] / 255.0, g = p[1] / 255.0, b = p[2] / 255.0;
    double max = fmax(r, fmax(g, b)), min = fmin(r, fmin(g, b)), d = max-min;
    XbotHSV h;
    h.v = max; h.s = max ? d / max : 0; h.h = 0;
    if (d) {
        if (max == r) h.h = 60 * fmod((g-b)/d, 6.0);
        else if (max == g) h.h = 60 * ((b-r)/d + 2);
        else h.h = 60 * ((r-g)/d + 4);
        if (h.h < 0) h.h += 360;
    }
    return h;
}
int xbot_image_rgb24(const XbotImage *im, uint32_t x, uint32_t y, uint32_t *rgb)
{
    const uint8_t *p;
    if (!rgb || !valid_image(im) || x >= im->width || y >= im->height) return XBOT_IMAGE_INVALID;
    p = pixel(im, x, y);
    *rgb = ((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | p[2];
    return XBOT_IMAGE_OK;
}
int xbot_image_hsv(const XbotImage *im, uint32_t x, uint32_t y, XbotHSV *out)
{
    if (!out || !valid_image(im) || x >= im->width || y >= im->height) return XBOT_IMAGE_INVALID;
    *out = hsv_of(pixel(im, x, y));
    return XBOT_IMAGE_OK;
}
int xbot_image_stats(const XbotImage *im, XbotRect roi, XbotRegionStats *out)
{
    XbotRegionStats s = {0};
    uint32_t x, y;
    uint64_t n;
    double cs = 0, sn = 0, hue_weight = 0;
    if (!out || !valid_image(im) || !valid_rect(im, roi)) return XBOT_IMAGE_INVALID;
    n = (uint64_t)roi.width * roi.height;
    if (n > XBOT_PIXEL_LIMIT) return XBOT_IMAGE_LIMIT;
    for (y = 0; y < roi.height; ++y) for (x = 0; x < roi.width; ++x) {
        const uint8_t *p = pixel(im, roi.x+x, roi.y+y);
        XbotHSV h = hsv_of(p);
        s.r += p[0]; s.g += p[1]; s.b += p[2];
        s.brightness += (2126.0*p[0] + 7152.0*p[1] + 722.0*p[2]) / 10000.0;
        s.saturation += h.s; s.value += h.v;
        if (h.s >= 0.05 && h.v >= 0.05) {
            double a = h.h * (XBOT_PI/180), weight = h.s * h.v;
            cs += weight * cos(a); sn += weight * sin(a); hue_weight += weight;
        }
    }
    s.r /= n; s.g /= n; s.b /= n; s.brightness /= n; s.saturation /= n; s.value /= n;
    if (hue_weight > 0 && hypot(cs, sn) > hue_weight * 1e-12) {
        s.hue_defined = 1; s.hue = atan2(sn, cs) * (180/XBOT_PI);
        if (s.hue < 0) s.hue += 360;
        if (s.hue >= 360) s.hue = 0;
    }
    *out = s;
    return XBOT_IMAGE_OK;
}
int xbot_image_histogram(const XbotImage *im, XbotRect roi, XbotHistogram *out)
{
    XbotHistogram h = {{0}, {0}, {0}, {0}, 0};
    uint32_t x, y;
    if (!out || !valid_image(im) || !valid_rect(im, roi)) return XBOT_IMAGE_INVALID;
    h.count = (uint64_t)roi.width * roi.height;
    if (h.count > XBOT_PIXEL_LIMIT) return XBOT_IMAGE_LIMIT;
    for (y=0; y<roi.height; ++y) for (x=0; x<roi.width; ++x) {
        const uint8_t *p = pixel(im, roi.x+x, roi.y+y);
        ++h.r[p[0]]; ++h.g[p[1]]; ++h.b[p[2]]; ++h.gray[gray(p)];
    }
    *out = h;
    return XBOT_IMAGE_OK;
}
static int hist_channel(const uint64_t *a, uint64_t ac, const uint64_t *b, uint64_t bc, double *score)
{
    uint64_t sa=0, sb=0;
    double sum=0;
    unsigned i;
    for (i=0; i<256; ++i) {
        if (a[i] > ac-sa || b[i] > bc-sb) return 0;
        sa += a[i]; sb += b[i];
        sum += fmin((double)a[i]/(double)ac, (double)b[i]/(double)bc);
    }
    if (sa != ac || sb != bc) return 0;
    *score = fmin(1.0, sum);
    return 1;
}
int xbot_image_histogram_compare(const XbotHistogram *a, const XbotHistogram *b, int rgb, double *out)
{
    double r, g, v;
    if (!a || !b || !out || !a->count || !b->count) return XBOT_IMAGE_INVALID;
    if (!rgb) {
        if (!hist_channel(a->gray,a->count,b->gray,b->count,&r)) return XBOT_IMAGE_INVALID;
        *out = r;
    } else {
        if (!hist_channel(a->r,a->count,b->r,b->count,&r) ||
            !hist_channel(a->g,a->count,b->g,b->count,&g) ||
            !hist_channel(a->b,a->count,b->b,b->count,&v)) return XBOT_IMAGE_INVALID;
        *out = (r+g+v)/3;
    }
    return XBOT_IMAGE_OK;
}
static double scale_at(const XbotSearchOptions *o, uint32_t i)
{
    return o->scale_count == 1 ? o->min_scale :
        o->min_scale + (o->max_scale-o->min_scale) * ((double)i/(o->scale_count-1));
}
static int dimensions(const XbotImage *t, double scale, uint32_t *w, uint32_t *h)
{
    double wd = floor((double)t->width*scale + 0.5), hd = floor((double)t->height*scale + 0.5);
    if (!isfinite(wd) || !isfinite(hd) || wd > UINT32_MAX || hd > UINT32_MAX) return 0;
    *w = wd < 1 ? 1 : (uint32_t)wd;
    *h = hd < 1 ? 1 : (uint32_t)hd;
    return 1;
}
static int better(const XbotMatch *a, const XbotMatch *b, const XbotSearchOptions *o)
{
    double da, db;
    if (a->score != b->score) return a->score > b->score;
    da = hypot((double)a->rect.x + a->rect.width/2.0 - o->reference_x,
               (double)a->rect.y + a->rect.height/2.0 - o->reference_y);
    db = hypot((double)b->rect.x + b->rect.width/2.0 - o->reference_x,
               (double)b->rect.y + b->rect.height/2.0 - o->reference_y);
    if (da != db) return da < db;
    if (a->rect.y != b->rect.y) return a->rect.y < b->rect.y;
    if (a->rect.x != b->rect.x) return a->rect.x < b->rect.x;
    if (a->rect.width != b->rect.width) return a->rect.width < b->rect.width;
    if (a->rect.height != b->rect.height) return a->rect.height < b->rect.height;
    return a->scale < b->scale;
}
static int same_rect(XbotRect a, XbotRect b)
{
    return a.x==b.x && a.y==b.y && a.width==b.width && a.height==b.height;
}
static int foreground(const uint8_t *p, const XbotSearchExOptions *ex)
{
    int v;
    if (ex->binary_rule==XBOT_RULE_GRAY) v=gray(p)>=ex->search.binary_threshold;
    else {
        uint32_t lo=ex->color_low,hi=ex->color_high;
        v=p[0]>=(lo>>16 & 255) && p[0]<=(hi>>16 & 255) &&
          p[1]>=(lo>>8 & 255) && p[1]<=(hi>>8 & 255) &&
          p[2]>=(lo & 255) && p[2]<=(hi & 255);
    }
    return ex->invert_binary ? !v : v;
}
static void retain_indexed(XbotIndexedMatch *out, size_t cap, size_t *n,
                           XbotIndexedMatch m, const XbotSearchOptions *o);
/* Suppress identical rectangles even at threshold 1, as in the legacy API. */
static int overlaps(XbotRect a, XbotRect b, double threshold)
{
    uint64_t ax=(uint64_t)a.x+a.width, ay=(uint64_t)a.y+a.height;
    uint64_t bx=(uint64_t)b.x+b.width, by=(uint64_t)b.y+b.height;
    uint64_t left=a.x>b.x?a.x:b.x, top=a.y>b.y?a.y:b.y;
    uint64_t right=ax<bx?ax:bx, bottom=ay<by?ay:by;
    double intersection, total;
    if (same_rect(a,b)) return 1;
    if (right<=left || bottom<=top) return 0;
    intersection=(double)(right-left)*(double)(bottom-top);
    total=(double)a.width*a.height+(double)b.width*b.height-intersection;
    return intersection/total > threshold;
}

static int search_one(const XbotImage *im, XbotRect roi, const XbotImage *t,
                      const XbotSearchExOptions *ex, XbotIndexedMatch *out, size_t cap, size_t *count, uint32_t template_index,
                      const XbotIndexedMatch *selected, size_t selected_count, double nms)
{
    const XbotSearchOptions *o=&ex->search;
    uint32_t i, w, h, x, y, tx, ty;
    uint64_t placements=0, samples=0;
    size_t n=*count;
    if (!count || !valid_image(im) || !valid_image(t) || !valid_rect(im,roi) || !o ||
        (cap && !out) || cap>256 || o->mode<0 || o->mode>2 ||
        !isfinite(o->min_score) || o->min_score<0 || o->min_score>1 ||
        !isfinite(o->min_scale) || !isfinite(o->max_scale) || o->min_scale<=0 ||
        o->max_scale<o->min_scale || o->scale_count<1 || o->scale_count>64 ||
        (o->scale_count==1 && o->min_scale!=o->max_scale) ||
        !o->max_samples || o->max_samples>XBOT_PIXEL_LIMIT ||
        !isfinite(o->reference_x) || !isfinite(o->reference_y) ||
        fabs(o->reference_x) > UINT32_MAX || fabs(o->reference_y) > UINT32_MAX) return XBOT_IMAGE_INVALID;
    /* Preflight worst-case work, including masked pixels, before modifying outputs. */
    for (i=0; i<o->scale_count; ++i) {
        uint64_t p, area;
        if (!dimensions(t,scale_at(o,i),&w,&h)) return XBOT_IMAGE_LIMIT;
        if (w>roi.width || h>roi.height) continue;
        p = ((uint64_t)roi.width-w+1) * ((uint64_t)roi.height-h+1);
        area = (uint64_t)w*h;
        if (p > XBOT_PLACEMENT_LIMIT-placements || area > (o->max_samples-samples)/p) return XBOT_IMAGE_LIMIT;
        placements += p; samples += p*area;
    }
    for (i=0; i<o->scale_count; ++i) {
        double scale=scale_at(o,i);
        (void)dimensions(t,scale,&w,&h);
        if (w>roi.width || h>roi.height) continue;
        for (y=0; y<=roi.height-h; ++y) for (x=0; x<=roi.width-w; ++x) {
            uint64_t used=0, error=0, tp=0, af=0, bf=0, passed=0;
            XbotIndexedMatch m;
            for (ty=0; ty<h; ++ty) for (tx=0; tx<w; ++tx) {
                const uint8_t *a=pixel(im,roi.x+x+tx,roi.y+y+ty);
                const uint8_t *b=pixel(t,(uint32_t)((uint64_t)tx*t->width/w),
                                         (uint32_t)((uint64_t)ty*t->height/h));
                int d;
                if (!b[3]) continue;
                ++used;
                if (o->mode==XBOT_MATCH_BINARY) {
                    int va=foreground(a,ex), vb=foreground(b,ex);
                    af+=(unsigned)va; bf+=(unsigned)vb; tp+=(unsigned)(va && vb);
                } else if (o->mode==XBOT_MATCH_GRAY) {
                    d=(int)gray(a)-(int)gray(b); error+=(unsigned)(d<0?-d:d);
                } else {
                    unsigned c; int ok=1;
                    const uint8_t tol[3]={ex->tolerance_r,ex->tolerance_g,ex->tolerance_b};
                    for (c=0;c<3;++c) { d=(int)a[c]-(int)b[c]; d=d<0?-d:d; error+=(unsigned)d; if (d>tol[c]) ok=0; }
                    passed+=(unsigned)ok;
                }
            }
            if (!used) continue;
            /* An empty template has no shape to match, even against empty background. */
            if (o->mode==XBOT_MATCH_BINARY && !bf) continue;
            if (o->mode==XBOT_MATCH_BINARY) m.match.score = 2.0*tp/(af+bf);
            else if (o->mode==XBOT_MATCH_RGB && ex->rgb_tolerance_enabled) m.match.score=(double)passed/used;
            else m.match.score=1.0-(double)error/(255.0*used*(o->mode==XBOT_MATCH_RGB?3:1));
            if (m.match.score < o->min_score) continue;
            m.match.rect.x=roi.x+x; m.match.rect.y=roi.y+y; m.match.rect.width=w; m.match.rect.height=h; m.match.scale=scale;
            m.template_index=template_index;
            if (nms>=0) {
                size_t j;
                for (j=0;j<selected_count;++j)
                    if (overlaps(m.match.rect,selected[j].match.rect,nms)) break;
                if (j<selected_count) continue;
            }
            retain_indexed(out,cap,&n,m,o);
        }
    }
    *count=n;
    return XBOT_IMAGE_OK;
}

static int better_indexed(const XbotIndexedMatch *a, const XbotIndexedMatch *b,
                          const XbotSearchOptions *o)
{
    if (better(&a->match,&b->match,o)) return 1;
    if (better(&b->match,&a->match,o)) return 0;
    return a->template_index<b->template_index;
}
static void retain_indexed(XbotIndexedMatch *out, size_t cap, size_t *n,
                           XbotIndexedMatch m, const XbotSearchOptions *o)
{
    size_t i,pos;
    for (i=0;i<*n;++i) if (same_rect(out[i].match.rect,m.match.rect)) {
        if (!better_indexed(&m,&out[i],o)) return;
        for (pos=i;pos+1<*n;++pos) out[pos]=out[pos+1];
        --*n; break;
    }
    for (pos=0;pos<*n && !better_indexed(&m,&out[pos],o);++pos) {}
    if (pos>=cap) return;
    if (*n<cap) ++*n;
    for (i=*n-1;i>pos;--i) out[i]=out[i-1];
    out[pos]=m;
}
static int search_many_impl(const XbotImage *im, XbotRect roi, const XbotImage *templates,
                           size_t template_count, const XbotSearchExOptions *ex,
                           XbotIndexedMatch *out, size_t cap, size_t *count, double nms)
{
    const XbotSearchOptions *o;
    XbotIndexedMatch result[256];
    uint64_t placements=0,samples=0;
    size_t ti,n=0; uint32_t i,w,h; int rc;
    if (!count || !valid_image(im) || !valid_rect(im,roi) || !templates ||
        !template_count || template_count>64 || !ex || (cap && !out) || cap>256 ||
        !isfinite(nms) || (nms!=-1 && (nms<0 || nms>1)))
        return XBOT_IMAGE_INVALID;
    o=&ex->search;
    if (o->mode<0 || o->mode>2 || !isfinite(o->min_score) || o->min_score<0 || o->min_score>1 ||
        !isfinite(o->min_scale) || !isfinite(o->max_scale) || o->min_scale<=0 ||
        o->max_scale<o->min_scale || o->scale_count<1 || o->scale_count>64 ||
        (o->scale_count==1 && o->min_scale!=o->max_scale) ||
        !o->max_samples || o->max_samples>XBOT_PIXEL_LIMIT ||
        !isfinite(o->reference_x) || !isfinite(o->reference_y) ||
        fabs(o->reference_x)>UINT32_MAX || fabs(o->reference_y)>UINT32_MAX ||
        (ex->rgb_tolerance_enabled!=0 && ex->rgb_tolerance_enabled!=1) ||
        (ex->binary_rule!=XBOT_RULE_GRAY && ex->binary_rule!=XBOT_RULE_RGB_BOX) ||
        (ex->invert_binary!=0 && ex->invert_binary!=1) ||
        ex->color_low>0xffffff || ex->color_high>0xffffff ||
        (ex->color_low>>16 & 255)>(ex->color_high>>16 & 255) ||
        (ex->color_low>>8 & 255)>(ex->color_high>>8 & 255) ||
        (ex->color_low & 255)>(ex->color_high & 255)) return XBOT_IMAGE_INVALID;
    /* Budget includes all templates, all placements, and masked pixels. */
    for (ti=0;ti<template_count;++ti) {
        if (!valid_image(&templates[ti])) return XBOT_IMAGE_INVALID;
        for (i=0;i<o->scale_count;++i) {
            uint64_t p,area;
            if (!dimensions(&templates[ti],scale_at(o,i),&w,&h)) return XBOT_IMAGE_LIMIT;
            if (w>roi.width || h>roi.height) continue;
            p=((uint64_t)roi.width-w+1)*((uint64_t)roi.height-h+1); area=(uint64_t)w*h;
            if (p>XBOT_PLACEMENT_LIMIT-placements || area>(o->max_samples-samples)/p)
                return XBOT_IMAGE_LIMIT;
            placements+=p; samples+=p*area;
        }
    }
    if (nms>=0 && cap) {
        /* Each selection rescans every placement; also bound IoU comparisons. */
        uint64_t pairs=(uint64_t)cap*(cap-1)/2;
        if (samples>o->max_samples/cap || placements>XBOT_PLACEMENT_LIMIT/cap ||
            (pairs && placements>XBOT_PIXEL_LIMIT/pairs)) return XBOT_IMAGE_LIMIT;
        while (n<cap) {
            XbotIndexedMatch best; size_t found=0;
            for (ti=0;ti<template_count;++ti) {
                rc=search_one(im,roi,&templates[ti],ex,&best,1,&found,(uint32_t)ti,result,n,nms);
                if (rc) return rc;
            }
            if (!found) break;
            result[n++]=best;
        }
    } else if (nms<0) {
        for (ti=0;ti<template_count;++ti) {
            rc=search_one(im,roi,&templates[ti],ex,result,cap,&n,(uint32_t)ti,NULL,0,nms);
            if (rc) return rc;
        }
    }
    if (n) memcpy(out,result,n*sizeof *out);
    *count=n; return XBOT_IMAGE_OK;
}
int xbot_image_search_many(const XbotImage *im, XbotRect roi, const XbotImage *templates,
                           size_t template_count, const XbotSearchExOptions *ex,
                           XbotIndexedMatch *out, size_t cap, size_t *count)
{
    return search_many_impl(im,roi,templates,template_count,ex,out,cap,count,-1);
}
int xbot_image_search_many_nms(const XbotImage *im, XbotRect roi, const XbotImage *templates,
                               size_t template_count, const XbotSearchExOptions *ex,
                               double iou_threshold, XbotIndexedMatch *out, size_t cap, size_t *count)
{
    if (!isfinite(iou_threshold) || iou_threshold<0 || iou_threshold>1) return XBOT_IMAGE_INVALID;
    return search_many_impl(im,roi,templates,template_count,ex,out,cap,count,iou_threshold);
}
int xbot_image_search(const XbotImage *im, XbotRect roi, const XbotImage *t,
                      const XbotSearchOptions *o, XbotMatch *out, size_t cap, size_t *count)
{
    XbotSearchExOptions ex;
    XbotIndexedMatch results[256]; size_t n,i; int rc;
    if (!o || !count || (cap && !out) || cap>256) return XBOT_IMAGE_INVALID;
    memset(&ex,0,sizeof ex); ex.search=*o;
    rc=xbot_image_search_many(im,roi,t,1,&ex,results,cap,&n);
    if (rc) return rc;
    for (i=0;i<n;++i) out[i]=results[i].match;
    *count=n; return XBOT_IMAGE_OK;
}
