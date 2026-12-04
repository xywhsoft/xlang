#ifndef XL_XGE_OWNERSHIP_PERF_H
#define XL_XGE_OWNERSHIP_PERF_H
#include <xge3_runtime.h>

uint64_t own_perf_clock(void);
uint64_t own_perf_frequency(void);
bool own_perf_fail_allocation(void);
bool own_perf_fail_allocation_after(uint64_t successful);
bool own_perf_clear_allocation_failure(void);
void own_perf_counters_begin(void);
void own_perf_counters_end(void);
int own_perf_text_fixture(int mode, char** data, size_t* size);
/* Same straight-line work as the xlang loops. The pointer is never retained. */
int64_t own_perf_shape_loop(xge_shape_ex shape, int64_t count, int64_t operation);
int64_t own_perf_text_loop(xge_shape_ex shape, int64_t count, bool copy);
int64_t own_perf_bytes_scan(xge_shape_ex shape, int64_t count);
void own_perf_c_prepare(bool checked);
void own_perf_c_finish(void);
int64_t own_perf_c_loop(int64_t count, int64_t operation, bool checked);
int64_t own_perf_c_local_write(int64_t count);
void own_perf_lifetime_phases(int64_t count);
int64_t own_perf_paint_batch(xge_svg_paint paint, int64_t count);
int64_t own_perf_paint_views(XL6_ForeignView* paint, int64_t count);
int64_t own_perf_paint_checked(XL6_ForeignView* paint, int64_t count);
#endif
