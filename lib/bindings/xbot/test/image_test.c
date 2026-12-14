#include "../include/xbot_image.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define NEAR(a,b,e) assert(fabs((a)-(b)) < (e))
static XbotRect rect(uint32_t x,uint32_t y,uint32_t w,uint32_t h)
{ XbotRect r={x,y,w,h}; return r; }
static XbotSearchOptions options(int mode)
{
    XbotSearchOptions o={0};
    o.mode=mode; o.binary_threshold=128; o.min_scale=o.max_scale=1;
    o.scale_count=1; o.max_samples=1000000;
    return o;
}
static void basics(void)
{
    /* Padded rows, alpha deliberately ignored. Red hues straddle 0. */
    const uint8_t data[]={255,0,4,0, 255,4,0,255, 9,9,9,9,
                          0,255,0,255, 0,0,255,255, 9,9,9,9};
    XbotImage im={data,sizeof data,12,2,2}, bad=im;
    XbotRegionStats s, old;
    XbotHSV hsv;
    uint32_t rgb=0;
    assert(xbot_image_rgb24(&im,0,0,&rgb)==0 && rgb==0xff0004);
    assert(xbot_image_hsv(&im,0,1,&hsv)==0); NEAR(hsv.h,120,1e-10); NEAR(hsv.s,1,1e-10);
    assert(xbot_image_stats(&im,rect(0,0,2,1),&s)==0 && s.hue_defined);
    assert(s.hue < 1 || s.hue > 359); NEAR(s.brightness, 55.7878, 1e-9);
    assert(xbot_image_stats(&im,rect(0,1,1,1),&s)==0); NEAR(s.brightness,182.376,1e-9);
    old=s;
    assert(xbot_image_stats(&im,rect(UINT32_MAX,0,2,1),&s)==XBOT_IMAGE_INVALID);
    assert(!memcmp(&s,&old,sizeof s));
    bad.size=19; assert(xbot_image_rgb24(&bad,0,0,&rgb)==XBOT_IMAGE_INVALID);
    bad=im; bad.stride=7; assert(xbot_image_rgb24(&bad,0,0,&rgb)==XBOT_IMAGE_INVALID);
    bad=im; bad.stride=SIZE_MAX; assert(xbot_image_rgb24(&bad,0,0,&rgb)==XBOT_IMAGE_INVALID);
    assert(xbot_image_rgb24(&im,2,0,&rgb)==XBOT_IMAGE_INVALID);
    {
        const uint8_t v[]={255,0,0,255, 0,255,255,255, 40,40,40,255};
        XbotImage c={v,sizeof v,12,3,1};
        assert(xbot_image_stats(&c,rect(0,0,2,1),&s)==0 && !s.hue_defined);
        assert(xbot_image_stats(&c,rect(2,0,1,1),&s)==0 && !s.hue_defined);
        assert(xbot_image_hsv(&c,2,0,&hsv)==0 && hsv.h==0 && hsv.s==0);
    }
    {
        /* V below 0.05 must not bias the region hue. */
        const uint8_t v[]={255,0,0,255, 0,0,4,255};
        XbotImage c={v,sizeof v,8,2,1};
        assert(xbot_image_stats(&c,rect(0,0,2,1),&s)==0 && s.hue_defined);
        assert(s.hue < 0.0001 || s.hue > 359.9999);
    }
}
static void histograms(void)
{
    const uint8_t a[]={255,0,0,255, 0,0,0,255};
    const uint8_t b[]={255,0,0,0, 255,0,0,0, 0,0,0,0, 0,0,0,0};
    XbotImage ia={a,sizeof a,8,2,1}, ib={b,sizeof b,16,4,1};
    XbotHistogram ha,hb;
    double d=-1;
    assert(!xbot_image_histogram(&ia,rect(0,0,2,1),&ha));
    assert(!xbot_image_histogram(&ib,rect(0,0,4,1),&hb));
    assert(ha.gray[54]==1 && ha.gray[0]==1 && ha.count==2);
    assert(!xbot_image_histogram_compare(&ha,&hb,1,&d)); NEAR(d,1,1e-12);
    assert(!xbot_image_histogram_compare(&ha,&hb,0,&d)); NEAR(d,1,1e-12);
    hb.gray[54]--; assert(xbot_image_histogram_compare(&ha,&hb,0,&d)==XBOT_IMAGE_INVALID);
    assert(d==1); hb.count=0; assert(xbot_image_histogram_compare(&ha,&hb,1,&d)==XBOT_IMAGE_INVALID);
}
static void searching(void)
{
    const uint8_t src[]={0,0,0,255, 255,255,255,255, 255,255,255,255, 0,0,0,255,
                         0,0,0,255, 255,255,255,255, 255,255,255,255, 0,0,0,255};
    const uint8_t tpl[]={255,255,255,255, 123,4,5,0};
    XbotImage im={src,sizeof src,16,4,2}, t={tpl,sizeof tpl,8,2,1};
    XbotSearchOptions o=options(XBOT_MATCH_RGB);
    XbotMatch out[16], saved[16]; size_t n=99;
    o.min_score=1; o.reference_x=2; o.reference_y=1;
    assert(!xbot_image_search(&im,rect(0,0,4,2),&t,&o,out,16,&n));
    assert(n==4 && out[0].rect.x==1 && out[0].rect.y==0 && out[1].rect.x==1 && out[1].rect.y==1);
    assert(out[2].rect.x==2 && out[3].rect.x==2);
    o.mode=XBOT_MATCH_GRAY; assert(!xbot_image_search(&im,rect(0,0,4,2),&t,&o,out,2,&n) && n==2);
    o.mode=XBOT_MATCH_BINARY; assert(!xbot_image_search(&im,rect(0,0,4,2),&t,&o,out,16,&n) && n==4);
    o.min_scale=1; o.max_scale=1.1; o.scale_count=3;
    assert(!xbot_image_search(&im,rect(0,0,4,2),&t,&o,out,16,&n) && n==4);
    NEAR(out[0].scale,1,1e-12);
    o.max_scale=2; o.scale_count=2; o.min_score=0;
    assert(!xbot_image_search(&im,rect(0,0,4,2),&t,&o,out,16,&n));
    assert(n==7 && out[0].score==1);
    memcpy(saved,out,sizeof out); n=42; o.max_samples=1;
    assert(xbot_image_search(&im,rect(0,0,4,2),&t,&o,out,16,&n)==XBOT_IMAGE_LIMIT);
    assert(n==42 && !memcmp(out,saved,sizeof out));
    o.max_samples=1000000; o.min_scale=NAN;
    assert(xbot_image_search(&im,rect(0,0,4,2),&t,&o,out,16,&n)==XBOT_IMAGE_INVALID && n==42);
    o=options(XBOT_MATCH_RGB);
    assert(!xbot_image_search(&im,rect(0,0,4,2),&t,&o,NULL,0,&n) && n==0);
    {
        const uint8_t blank[]={0,0,0,255, 0,0,0,255};
        const uint8_t tb[]={255,255,255,255, 0,0,0,255};
        const uint8_t trans[]={0,0,0,0};
        XbotImage bi={blank,sizeof blank,8,2,1}, bt={tb,sizeof tb,8,2,1};
        XbotImage masked={trans,sizeof trans,4,1,1};
        o=options(XBOT_MATCH_BINARY); o.min_score=0;
        assert(!xbot_image_search(&bi,rect(0,0,2,1),&bt,&o,out,16,&n) && n==1 && out[0].score==0);
        bt.data=blank; assert(!xbot_image_search(&bi,rect(0,0,2,1),&bt,&o,out,16,&n) && n==0); /* empty template is not a match */
        assert(!xbot_image_search(&bi,rect(0,0,2,1),&masked,&o,out,16,&n) && n==0);
    }
    {
        const uint8_t a[]={255,255,255,255, 255,255,255,255};
        const uint8_t b[]={255,255,255,255, 0,0,0,255};
        XbotImage ai={a,sizeof a,8,2,1}, bt={b,sizeof b,8,2,1};
        o=options(XBOT_MATCH_BINARY);
        assert(!xbot_image_search(&ai,rect(0,0,2,1),&bt,&o,out,16,&n) && n==1);
        NEAR(out[0].score,2.0/3,1e-12);
        o.mode=XBOT_MATCH_RGB;
        assert(!xbot_image_search(&ai,rect(0,0,2,1),&bt,&o,out,16,&n) && n==1);
        NEAR(out[0].score,0.5,1e-12);
        o.mode=XBOT_MATCH_GRAY;
        assert(!xbot_image_search(&ai,rect(0,0,2,1),&bt,&o,out,16,&n) && n==1);
        NEAR(out[0].score,0.5,1e-12);
        o.reference_x=1e100; n=91;
        assert(xbot_image_search(&ai,rect(0,0,2,1),&bt,&o,out,16,&n)==XBOT_IMAGE_INVALID && n==91);
    }
}
static void extended(void)
{
    const uint8_t pixels[]={100,20,30,255, 103,21,30,255, 100,24,30,255, 200,0,0,255};
    const uint8_t ta[]={100,20,30,255}, tb[]={200,0,0,255};
    XbotImage im={pixels,sizeof pixels,16,4,1};
    XbotImage ts[2]={{ta,sizeof ta,4,1,1},{tb,sizeof tb,4,1,1}};
    XbotSearchExOptions ex; XbotIndexedMatch out[8],old[8]; size_t n=0;
    memset(&ex,0,sizeof ex); ex.search=options(XBOT_MATCH_RGB); ex.search.min_score=1;
    ex.rgb_tolerance_enabled=1; ex.tolerance_r=3; ex.tolerance_g=1;
    assert(!xbot_image_search_many(&im,rect(0,0,4,1),ts,2,&ex,out,8,&n));
    assert(n==3 && out[0].match.rect.x==0 && out[0].template_index==0);
    assert(out[1].match.rect.x==1 && out[1].template_index==0);
    assert(out[2].match.rect.x==3 && out[2].template_index==1);
    ts[1]=ts[0];
    assert(!xbot_image_search_many(&im,rect(0,0,4,1),ts,2,&ex,out,1,&n));
    assert(n==1 && out[0].template_index==0);
    memset(out,0xa5,sizeof out); memcpy(old,out,sizeof out); n=77;
    ex.search.max_samples=7;
    assert(xbot_image_search_many(&im,rect(0,0,4,1),ts,2,&ex,out,8,&n)==XBOT_IMAGE_LIMIT);
    assert(n==77 && !memcmp(out,old,sizeof out));
    ex.search.max_samples=1000; ex.search.mode=XBOT_MATCH_BINARY;
    ex.binary_rule=XBOT_RULE_RGB_BOX; ex.color_low=0x64141e; ex.color_high=0x67151e;
    assert(!xbot_image_search_many(&im,rect(0,0,4,1),ts,1,&ex,out,8,&n));
    assert(n==2 && out[0].match.rect.x==0 && out[1].match.rect.x==1);
    ex.invert_binary=1;
    assert(!xbot_image_search_many(&im,rect(0,0,4,1),ts,1,&ex,out,8,&n) && n==0);
    ex.color_low=0xff0000; ex.color_high=0x00ffff; n=77;
    assert(xbot_image_search_many(&im,rect(0,0,4,1),ts,1,&ex,out,8,&n)==XBOT_IMAGE_INVALID && n==77);
    ex.color_low=0; ex.color_high=0xffffff; ex.invert_binary=2;
    assert(xbot_image_search_many(&im,rect(0,0,4,1),ts,1,&ex,out,8,&n)==XBOT_IMAGE_INVALID && n==77);
    {
        const uint8_t source[]={100,20,30,255, 103,22,30,255, 200,0,0,255};
        const uint8_t shape[]={100,20,30,255, 99,20,30,255, 8,8,8,0};
        XbotImage s={source,sizeof source,12,3,1}, t={shape,sizeof shape,12,3,1};
        memset(&ex,0,sizeof ex); ex.search=options(XBOT_MATCH_RGB);
        ex.rgb_tolerance_enabled=1; ex.tolerance_r=4; ex.tolerance_g=1;
        ex.search.min_score=0.5;
        assert(!xbot_image_search_many(&s,rect(0,0,3,1),&t,1,&ex,out,8,&n));
        assert(n==1 && out[0].match.score==0.5);
        ex.search.min_score=0.50001;
        assert(!xbot_image_search_many(&s,rect(0,0,3,1),&t,1,&ex,out,8,&n) && n==0);
        ex.search.mode=XBOT_MATCH_BINARY; ex.search.min_score=0;
        ex.binary_rule=XBOT_RULE_RGB_BOX; ex.color_low=0x63141e; ex.color_high=0x64141e;
        assert(!xbot_image_search_many(&s,rect(0,0,3,1),&t,1,&ex,out,8,&n));
        assert(n==1); NEAR(out[0].match.score,2.0/3,1e-12);
        ex.invert_binary=1;
        assert(!xbot_image_search_many(&s,rect(0,0,3,1),&t,1,&ex,out,8,&n) && n==0);
    }
}
static void nms_tests(void)
{
    /* Best hit at x=1 arrives after x=0; x=2 is suppressed but x=3 survives.
       Keeping only the pre-NMS top two would silently lose x=3. */
    const uint8_t pixels[]={90,90,90,255, 100,100,100,255, 100,100,100,255,
                            100,100,100,255, 90,90,90,255};
    const uint8_t shape[]={100,100,100,255,100,100,100,255};
    XbotImage im={pixels,sizeof pixels,20,5,1}, ts[2]={{shape,sizeof shape,8,2,1},{shape,sizeof shape,8,2,1}};
    XbotSearchExOptions ex; XbotIndexedMatch out[8],old[8]; size_t n=0;
    memset(&ex,0,sizeof ex); ex.search=options(XBOT_MATCH_RGB); ex.search.min_score=0.9;
    ex.search.reference_x=2;
    assert(!xbot_image_search_many_nms(&im,rect(0,0,5,1),ts,2,&ex,0.0,out,2,&n));
    assert(n==2 && out[0].match.rect.x==1 && out[0].template_index==0 && out[1].match.rect.x==3);
    assert(!xbot_image_search_many_nms(&im,rect(0,0,5,1),ts,2,&ex,1.0/3.0,out,4,&n));
    assert(n==4 && out[0].match.rect.x==1 && out[1].match.rect.x==2);
    assert(!xbot_image_search_many_nms(&im,rect(0,0,5,1),ts,2,&ex,1,out,4,&n) && n==4);
    assert(!xbot_image_search_many_nms(&im,rect(0,0,5,1),ts,2,&ex,0,NULL,0,&n) && n==0);
    memset(out,0xa5,sizeof out); memcpy(old,out,sizeof out); n=77;
    assert(xbot_image_search_many_nms(&im,rect(0,0,5,1),ts,2,&ex,NAN,out,4,&n)==XBOT_IMAGE_INVALID);
    assert(n==77 && !memcmp(out,old,sizeof out));
    ex.search.max_samples=31; /* one pass 16 comparisons, two passes need 32 */
    assert(xbot_image_search_many_nms(&im,rect(0,0,5,1),ts,2,&ex,0,out,2,&n)==XBOT_IMAGE_LIMIT);
    assert(n==77 && !memcmp(out,old,sizeof out));
    ex.search.max_samples=32;
    assert(!xbot_image_search_many_nms(&im,rect(0,0,5,1),ts,2,&ex,0,out,2,&n) && n==2);
    assert(!xbot_image_search_many(&im,rect(0,0,5,1),ts,2,&ex,out,4,&n) && n==4);
    assert(out[0].match.rect.x==1 && out[1].match.rect.x==2); /* legacy overlap retained */
    {
        uint8_t wide[3900*4]={0};
        XbotImage large={wide,sizeof wide,sizeof wide,3900,1}, dot={shape,4,4,1,1};
        XbotIndexedMatch big[256], before[256];
        memset(big,0xa5,sizeof big); memcpy(before,big,sizeof big); n=77;
        ex.search.max_samples=100000000;
        /* 998400 scans permitted, but 127296000 potential IoU checks rejected. */
        assert(xbot_image_search_many_nms(&large,rect(0,0,3900,1),&dot,1,&ex,0,big,256,&n)==XBOT_IMAGE_LIMIT);
        assert(n==77 && !memcmp(big,before,sizeof big));
    }
    {
        /* Independent sorted full-list oracle, including rounded duplicate scales. */
        XbotIndexedMatch all[64], expected[64]; size_t total, want, a, b, cap;
        double limits[]={0,0.25,0.5,1}; size_t k;
        ex.search.max_samples=1000000; ex.search.min_scale=1; ex.search.max_scale=2; ex.search.scale_count=3;
        assert(!xbot_image_search_many(&im,rect(0,0,5,1),ts,2,&ex,all,64,&total));
        for (k=0;k<4;++k) for (cap=1;cap<=8;++cap) {
            want=0;
            for (a=0;a<total && want<cap;++a) {
                XbotRect r=all[a].match.rect;
                for (b=0;b<want;++b) {
                    XbotRect q=expected[b].match.rect;
                    unsigned left=r.x>q.x?r.x:q.x, right=r.x+r.width<q.x+q.width?r.x+r.width:q.x+q.width;
                    unsigned top=r.y>q.y?r.y:q.y, bottom=r.y+r.height<q.y+q.height?r.y+r.height:q.y+q.height;
                    double overlap=right>left && bottom>top ? (double)(right-left)*(bottom-top) : 0;
                    double iou=overlap/((double)r.width*r.height+(double)q.width*q.height-overlap);
                    if (iou>limits[k]) break;
                }
                if (b==want) expected[want++]=all[a];
            }
            assert(!xbot_image_search_many_nms(&im,rect(0,0,5,1),ts,2,&ex,limits[k],out,cap,&n));
            assert(n==want);
            for (a=0;a<n;++a) {
                assert(out[a].match.rect.x==expected[a].match.rect.x && out[a].match.rect.y==expected[a].match.rect.y &&
                    out[a].match.rect.width==expected[a].match.rect.width && out[a].match.rect.height==expected[a].match.rect.height &&
                    out[a].match.score==expected[a].match.score && out[a].match.scale==expected[a].match.scale &&
                    out[a].template_index==expected[a].template_index);
            }
        }
    }
}
/* Optional real UI screenshot benchmark, NOT production acceptance. Convert the
   tracked ide/docs/assets/toolchain-real.png to 1600x1000 RGBA8 using Pillow:
   python -c "from PIL import Image; open('build/tmp/xbot-real.rgba','wb').write(Image.open('ide/docs/assets/toolchain-real.png').convert('RGBA').tobytes())"
   Pass the raw file path as argv[1]. ROI and crop coordinates are fixed; C
   clock() timing excludes decode, file IO, and template extraction. */
static void real_fixture(const char *path)
{
    const size_t bytes=(size_t)1600*1000*4;
    uint8_t *data=(uint8_t *)malloc(bytes), shape[8*8*4];
    XbotImage im, t; XbotSearchExOptions ex; XbotIndexedMatch out[4];
    size_t n; int i, y; clock_t start, end; FILE *f;
    assert(data); f=fopen(path,"rb"); assert(f);
    assert(fread(data,1,bytes,f)==bytes && fgetc(f)==EOF); fclose(f);
    for (y=0;y<8;++y) memcpy(shape+y*32,data+((size_t)(40+y)*1600+40)*4,32);
    im.data=data; im.size=bytes; im.stride=6400; im.width=1600; im.height=1000;
    t.data=shape; t.size=sizeof shape; t.stride=32; t.width=t.height=8;
    memset(&ex,0,sizeof ex); ex.search=options(XBOT_MATCH_RGB); ex.search.min_score=1;
    ex.search.max_samples=100000000; ex.search.reference_x=44; ex.search.reference_y=44;
    start=clock();
    for (i=0;i<5;++i) {
        assert(!xbot_image_search_many_nms(&im,rect(0,0,128,96),&t,1,&ex,0.3,out,4,&n));
        assert(n>=1 && out[0].match.rect.x==40 && out[0].match.rect.y==40 && out[0].match.score==1);
    }
    end=clock();
    printf("real screenshot ROI 128x96, template 8x8, NMS cap 4: 5 calls clock() %.3f ms/call, retained %zu (not acceptance)\n",
           1000.0*(double)(end-start)/CLOCKS_PER_SEC/5,n);
    shape[0]=(uint8_t)(shape[0]==255 ? 254 : shape[0]+1);
    assert(!xbot_image_search_many(&im,rect(40,40,8,8),&t,1,&ex,out,4,&n) && n==0);
    ex.search.min_score=0;
    assert(!xbot_image_search_many(&im,rect(40,40,8,8),&t,1,&ex,out,4,&n) && n==1);
    NEAR(out[0].match.score,1.0-1.0/(255*8*8*3),1e-12);
    free(data);
}
int main(int argc, char **argv) {
    basics(); histograms(); searching(); extended(); nms_tests();
    if (argc>1) real_fixture(argv[1]);
    puts("xbot image tests passed"); return 0;
}
