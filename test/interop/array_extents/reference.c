#include <stdint.h>
#include <stdlib.h>
#include <xruntime_decl.h>
#include <xge.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <time.h>
#endif

int64_t extent_ticks(void)
{
#ifdef _WIN32
    LARGE_INTEGER value;
    if (!QueryPerformanceCounter(&value)) abort();
    return value.QuadPart;
#else
    struct timespec value;
    if (clock_gettime(CLOCK_MONOTONIC,&value)) abort();
    return (int64_t)value.tv_sec*1000000000+value.tv_nsec;
#endif
}

#ifdef XGE_CONTROL_OFFSET
#if !defined(__TINYC__) || !defined(_WIN32) || !defined(__x86_64__)
#error Matched control offsets require the Windows x64 TinyCC JIT
#endif
#include <stdio.h>
int64_t extent_native(int64_t,int64_t,int64_t);
#endif

int64_t extent_frequency(void)
{
#ifdef XGE_CONTROL_OFFSET
    printf("native %d\n",(int)((uintptr_t)extent_native & 63));
#endif
#ifdef _WIN32
    LARGE_INTEGER value;
    if (!QueryPerformanceFrequency(&value)) abort();
    return value.QuadPart;
#else
    return 1000000000;
#endif
}

/* Both controls use the same table size. The cached control uses a single
 * count, as a C caller can do when the vector is private and stable. */
#ifdef XGE_CONTROL_OFFSET
__asm__(".p2align 6,0x90\n\t.space " XGE_CONTROL_OFFSET ",0x90");
#endif
int64_t extent_native(int64_t rounds,int64_t expected,int64_t cached)
{
#if defined(XGE_EXTENT_REPEATED)
    const int64_t checksum=171261503;
#elif defined(XGE_EXTENT_TWO_PASS)
    const int64_t checksum=58246727;
#elif defined(XGE_EXTENT_RESIZE_ONLY)
    const int64_t checksum=51691328;
#elif defined(XGE_EXTENT_ENDPOINTS)
    const int64_t checksum=51699902;
#else
    const int64_t checksum=53333249;
#endif
    if (rounds<1 || rounds>1000000 || expected!=checksum || (cached!=0 && cached!=1)) return -1;
    xge_shape_ex shape=NULL;
    if (xgeShapeExCreate(&shape) || xgeShapeExMoveTo(shape,0,0)) abort();
    for (int i=0;i<64;++i)
        if (xgeShapeExLineTo(shape,(float)i,(float)(i%11))) abort();
    int64_t total=0,start=extent_ticks();
    for (int64_t r=0;r<rounds;++r) {
        char* text=NULL;
        size_t n=0;
        if (xgeShapeExExportSvgPathData(shape,&text,&n) || !text || n!=383) abort();
        xtypedarray* offsets=xrtTypedArrayCreate(xrtTypeInt64());
        if (!offsets || !xrtTypedArrayResize(offsets,n)) abort();
#ifdef XGE_EXTENT_RESIZE_ONLY
        if (xrtTypedArrayCount(offsets)!=n) abort();
#else
        int64_t* items=xrtTypedArrayData(offsets);
        if (!items || xrtTypedArrayCount(offsets)!=n) abort();
        for (size_t i=0;i<n;++i) items[i]=(int64_t)i+4096;
#endif
        int64_t hash=0;
        if (cached) {
            for (size_t i=0;i<n;++i)
                hash=(hash*33+(int64_t)(n-i))&0xfffffff;
        } else {
            for (size_t i=0;i<n;++i)
                hash=(hash*33+(int64_t)(xrtTypedArrayCount(offsets)-i))&0xfffffff;
        }
#ifdef XGE_EXTENT_ENDPOINTS
        hash+=items[0]+items[n-1];
#elif !defined(XGE_EXTENT_RESIZE_ONLY)
        for (size_t i=0;i<n;++i) hash+=items[i];
#if defined(XGE_EXTENT_TWO_PASS) || defined(XGE_EXTENT_REPEATED)
#ifdef XGE_EXTENT_REPEATED
        for (int pass=0;pass<24;++pass)
#endif
        {
            items[0]=hash&255;
            for (size_t i=0;i<n;++i) hash+=items[i]*3;
        }
#endif
#endif
        total+=hash;
        xrtTypedArrayDestroy(offsets);
        xrtFree(text);
    }
    int64_t elapsed=extent_ticks()-start;
    if (total!=expected*rounds) abort();
    xgeShapeExDestroy(shape);
    return elapsed;
}
