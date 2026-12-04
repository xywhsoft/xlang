#include "perf.h"
#include <__xl_runtime/xl6_foreign_view_abi.h>
#include <__xl_runtime/xl_foreign_error.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <time.h>
#endif

static void require(bool condition, const char* operation)
{
    if (condition) return;
    fprintf(stderr, "XGE ownership experiment failed: %s\n", operation);
    exit(1);
}
#define REQUIRE(expression) require((expression), #expression)

uint64_t own_perf_clock(void)
{
#ifdef _WIN32
    LARGE_INTEGER value;
    REQUIRE(QueryPerformanceCounter(&value));
    return (uint64_t)value.QuadPart;
#else
    struct timespec value;
    REQUIRE(clock_gettime(CLOCK_MONOTONIC, &value) == 0);
    return (uint64_t)value.tv_sec * UINT64_C(1000000000) + (uint64_t)value.tv_nsec;
#endif
}

uint64_t own_perf_frequency(void)
{
#ifdef _WIN32
    LARGE_INTEGER value;
    REQUIRE(QueryPerformanceFrequency(&value));
    return (uint64_t)value.QuadPart;
#else
    return UINT64_C(1000000000);
#endif
}

static xmemdebugsnapshot before;
bool own_perf_fail_allocation(void) { return xrtMemDebugFailAfter(0); }
bool own_perf_fail_allocation_after(uint64_t successful) { return xrtMemDebugFailAfter(successful); }
bool own_perf_clear_allocation_failure(void)
{
    bool triggered=xrtMemDebugFailTriggered();
    xrtMemDebugFailClear();
    return triggered;
}
void own_perf_counters_begin(void) { xrtMemDebugSnapshot(&before); }
int own_perf_text_fixture(int mode, char** data, size_t* size)
{
    *data=NULL;
    *size=0;
    if (mode==0) return 0;
    if (mode==3) { *size=1; return 0; }
    char* allocated=xrtMalloc(4);
    if (!allocated) return -1;
    memcpy(allocated,"a\0b",4);
    *data=allocated;
    *size=3;
    if (mode==2) { xrtSetErrorKind(XERR_ARGUMENT); return -1; }
    if (mode==4) allocated[0]=(char)0xff;
    if (mode==5) allocated[3]='x';
    return 0;
}
void own_perf_counters_end(void)
{
    xmemdebugsnapshot after;
    xrtMemDebugSnapshot(&after);
    REQUIRE(before.Enabled && after.Enabled);
    printf("counts %llu %llu %llu %lld %lld\n",
        (unsigned long long)(after.AllocCount-before.AllocCount),
        (unsigned long long)(after.FreeCount-before.FreeCount),
        (unsigned long long)(after.ReallocCount-before.ReallocCount),
        (long long)after.LiveCount-(long long)before.LiveCount,
        (long long)after.LiveBytes-(long long)before.LiveBytes);
}

static xge_shape_ex shape_create(void)
{
    xge_shape_ex shape = NULL;
    REQUIRE(xgeShapeExCreate(&shape) == XGE_OK && shape);
    return shape;
}

static void shape_setup(xge_shape_ex shape)
{
    REQUIRE(xgeShapeExId(shape, 7) == XGE_OK);
    REQUIRE(xgeShapeExMoveTo(shape, 0, 0) == XGE_OK);
    for (int i = 0; i < 64; ++i)
        REQUIRE(xgeShapeExLineTo(shape, (float)i, (float)(i % 11)) == XGE_OK);
}

static int64_t read_id(xge_shape_ex shape)
{
    uint32_t id = 0;
    REQUIRE(xgeShapeExIdGet(shape, &id) == XGE_OK);
    return id;
}

static int64_t read_bounds(xge_shape_ex shape)
{
    xge_rect_t bounds = {0};
    REQUIRE(xgeShapeExGetBounds(shape, 0.25f, &bounds) == XGE_OK);
    return (int64_t)(bounds.fW + bounds.fH);
}

int64_t own_perf_shape_loop(xge_shape_ex shape, int64_t count, int64_t operation)
{
    int64_t sum = 0;
    REQUIRE(shape && count >= 0 && (operation == 0 || operation == 1));
    if (operation == 0)
        for (int64_t i = 0; i < count; ++i) sum += read_id(shape);
    else
        for (int64_t i = 0; i < count; ++i) sum += read_bounds(shape);
    return sum;
}

static XL6_ForeignView* finish_create(XL6_ForeignResultProbeV1* probe, xge_shape_ex raw)
{
    REQUIRE(raw && xl6ForeignResultProbeObserveV1(probe, raw));
    XL6_ForeignView* view = xl6ForeignResultProbeMaterializeRootV1(probe);
    REQUIRE(view && xl6ForeignResultProbeEndV1(probe));
    return view;
}

static XL6_ForeignView* create_checked(void)
{
    XL6_ForeignResultProbeV1 probe = {0};
    REQUIRE(xl6ForeignResultProbeReserveRootV1(&probe, &xl6Xge3ShapePolicy, NULL, NULL, 0, 1, 0));
    return finish_create(&probe, shape_create());
}

static void expect_scope_end(xl6_error_scope* errors)
{
    xl6_error_result result = xl6ErrorScopeEndAtSafePointV1(errors);
    REQUIRE(result.ok && !result.error);
}

static int64_t checked_read(XL6_ForeignView* view, int64_t operation)
{
    xl6_error_scope errors = {0};
    XL6_ForeignViewCallV1 call = {0};
    REQUIRE(xl6ErrorScopeBegin(&errors));
    REQUIRE(xl6ForeignViewCallBeginV1(view, &call, NULL, 0));
    int64_t value = operation == 0 ? read_id(call.raw) : read_bounds(call.raw);
    REQUIRE(xl6ForeignViewCallEndV1(&call));
    expect_scope_end(&errors);
    return value;
}

static int64_t export_text(xge_shape_ex shape, bool copy)
{
    char* text = NULL;
    size_t length = 0;
    REQUIRE(xgeShapeExExportSvgPathData(shape, &text, &length) == XGE_OK && text && length);
    if (copy) {
        char* owned = xrtMalloc(length + 1);
        REQUIRE(owned);
        memcpy(owned, text, length + 1);
        xrtFree(text);
        text = owned;
    }
    int64_t result = (int64_t)length + (unsigned char)text[0];
    xrtFree(text);
    return result;
}

int64_t own_perf_bytes_scan(xge_shape_ex shape, int64_t count)
{
    char* data = NULL;
    size_t length = 0;
    REQUIRE(xgeShapeExExportSvgPathData(shape, &data, &length) == XGE_OK && data && length);
    const unsigned char* bytes = (const unsigned char*)data;
    int64_t sum = 0;
    for (int64_t pass = 0; pass < count; ++pass)
        for (size_t i = 0; i < length; ++i) sum += bytes[i];
    xrtFree(data);
    return sum;
}

static xge_shape_ex prepared_shape;
static XL6_ForeignView* prepared_view;

void own_perf_c_prepare(bool checked)
{
    REQUIRE(!prepared_shape && !prepared_view);
    prepared_shape = shape_create();
    shape_setup(prepared_shape);
    if (checked) {
        prepared_view = xl6ForeignViewCreateRootWithDomainV1(prepared_shape, &xl6Xge3ShapePolicy, NULL, NULL);
        REQUIRE(prepared_view);
    }
}

void own_perf_c_finish(void)
{
    if (prepared_view) REQUIRE(xl6ForeignViewReleaseV1(prepared_view));
    else xgeShapeExDestroy(prepared_shape);
    prepared_view = NULL;
    prepared_shape = NULL;
}

int64_t own_perf_c_loop(int64_t count, int64_t operation, bool checked)
{
    int64_t sum = 0;
    REQUIRE(count >= 0 && operation >= 0 && operation <= 2);
    if (operation == 2) {
        for (int64_t i = 0; i < count; ++i) {
            if (checked) {
                xl6_error_scope errors = {0};
                REQUIRE(xl6ErrorScopeBegin(&errors));
                XL6_ForeignView* view = create_checked();
                expect_scope_end(&errors);
                ++sum;
                REQUIRE(xl6ForeignViewReleaseV1(view));
            } else {
                xge_shape_ex shape = shape_create();
                ++sum;
                xgeShapeExDestroy(shape);
            }
        }
        return sum;
    }
    REQUIRE(prepared_shape && checked == (prepared_view != NULL));
    if (checked) {
        for (int64_t i = 0; i < count; ++i) sum += checked_read(prepared_view, operation);
    } else {
        sum = own_perf_shape_loop(prepared_shape, count, operation);
    }
    return sum;
}

int64_t own_perf_c_local_write(int64_t count)
{
    xge_shape_ex shape=shape_create();
    int64_t sum=0;
    for (int64_t i=0;i<count;++i) {
        REQUIRE(xgeShapeExId(shape,9)==XGE_OK);
        sum+=read_id(shape);
    }
    xgeShapeExDestroy(shape);
    return sum;
}

void own_perf_lifetime_phases(int64_t count)
{
    REQUIRE(count>0 && (uint64_t)count<=SIZE_MAX/sizeof(xge_shape_ex));
    xge_shape_ex* shapes=malloc((size_t)count*sizeof(*shapes));
    REQUIRE(shapes);
    uint64_t start=own_perf_clock();
    for (int64_t i=0;i<count;++i) shapes[i]=shape_create();
    uint64_t created=own_perf_clock();
    for (int64_t i=0;i<count;++i) xgeShapeExDestroy(shapes[i]);
    uint64_t destroyed=own_perf_clock();
    for (int64_t i=0;i<count;++i) {
        xl6_error_scope scope={0};
        REQUIRE(xl6ErrorScopeBegin(&scope));
        expect_scope_end(&scope);
    }
    uint64_t finished=own_perf_clock();
    free(shapes);
    printf("lifetime %llu %llu %llu %llu\n",(unsigned long long)(created-start),
        (unsigned long long)(destroyed-created),(unsigned long long)(finished-destroyed),
        (unsigned long long)own_perf_frequency());
}

int64_t own_perf_text_loop(xge_shape_ex shape, int64_t count, bool copy)
{
    int64_t sum = 0;
    for (int64_t i = 0; i < count; ++i) sum += export_text(shape, copy);
    return sum;
}

int64_t own_perf_paint_batch(xge_svg_paint paint, int64_t count)
{
    int64_t sum = 0;
    for (int64_t i = 0; i < count; ++i) {
        int visible = 0;
        if (xgeSvgPaintVisibleGet(paint, &visible) != XGE_OK) abort();
        sum += visible;
    }
    return sum;
}

/* Isolate view admission, including XGE's document hooks. Unexpected failures
 * terminate this benchmark. The checked control below handles XRT errors. */
int64_t own_perf_paint_views(XL6_ForeignView* paint, int64_t count)
{
    int64_t sum = 0;
    for (int64_t i = 0; i < count; ++i) {
        XL6_ForeignViewCallV1 call = {0};
        xl6_xge3_svg_call_t document = {0};
        int visible = 0;
        if (!xl6ForeignViewCallBeginV1(paint, &call, &document, sizeof(document))) abort();
        if (xgeSvgPaintVisibleGet((xge_svg_paint)call.raw, &visible) != XGE_OK) abort();
        if (!xl6ForeignViewCallEndV1(&call)) abort();
        sum += visible;
    }
    return sum;
}

/* Use the same view and error boundaries as the generated getter. Translate
 * failure to a negative benchmark result after retiring both scopes. */
int64_t own_perf_paint_checked(XL6_ForeignView* paint, int64_t count)
{
    int64_t sum = 0;
    for (int64_t i = 0; i < count; ++i) {
        xl6_foreign_error_scope errors = {0};
        XL6_ForeignViewCallV1 call = {0};
        xl6_xge3_svg_call_t document = {0};
        int visible = 0;
        if (!xl6ForeignCallBegin(&errors)) {
            xrtErrorFree(xrtTakeError());
            return -1;
        }
        if (!xl6ForeignViewCallBeginV1(paint, &call, &document, sizeof(document)))
            xl6ErrorScopeCaptureFailure(&errors);
        if (xrtGetError()) xl6ErrorScopeCaptureFailure(&errors);
        if (!errors.failed) {
            int status = xgeSvgPaintVisibleGet((xge_svg_paint)call.raw, &visible);
            if (status != XGE_OK) {
                if (!errors.failed && !xrtGetError())
                    xl6ForeignStatusFailureV1(status, "xgeSvgPaintVisibleGet");
                xl6ErrorScopeCaptureFailure(&errors);
            }
            if (errors.failed || xrtGetError()) visible = 0;
        }
        if (call.self && !xl6ForeignViewCallEndV1(&call))
            xl6ErrorScopeCaptureFailure(&errors);
        xl6_foreign_error_result result = xl6ForeignCallEnd(&errors);
        if (!result.ok) {
            xrtErrorFree(result.error);
            return -1;
        }
        sum += visible;
    }
    return sum;
}
