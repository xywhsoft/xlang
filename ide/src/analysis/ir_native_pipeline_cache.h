#ifndef XLS_IR_NATIVE_PIPELINE_CACHE_H
#define XLS_IR_NATIVE_PIPELINE_CACHE_H
#include "analysis/ir_native_call_cache.h"
#include "analysis/ir_native_handle_group.h"
#include "analysis/ir_native_name_cache.h"

typedef struct xls_ir_pipeline_caches {
 xls_ir_name_cache* names;
 xls_ir_call_cache* calls;
 xls_ir_handle_group* handles;
} xls_ir_pipeline_caches;
typedef struct xls_ir_pipeline_cache_limits {
 size_t names,calls,handles;
} xls_ir_pipeline_cache_limits;
typedef struct xls_ir_pipeline_cache_work {
 xls_ir_name_cache_work names;
 xls_ir_call_cache_work calls;
 xls_ir_handle_group_work handles;
} xls_ir_pipeline_cache_work;

/* Finish one native pipeline with all requested producers in original order.
 * Start at or before the earliest enabled phase, before its partial scan.
 * Each limit bounds the corresponding producer as in its single-cache API.
 * Previous is optional and borrowed until return. Output must be empty and
 * must not alias previous.
 * Only the fully validated module can publish the cache set. Ready is
 * idempotent and leaves the output empty. */
#if defined(XLS_NATIVE_IR_PIPELINE_COMPONENT) && XLS_NATIVE_IR_PIPELINE_COMPONENT
int xlsIrNativePipelineFinishCached(xls_ir_native_pipeline*,XL6_DiagList*,
 const xls_ir_pipeline_caches* previous,xls_ir_pipeline_cache_limits,
 xls_ir_pipeline_caches* out,xls_ir_pipeline_cache_work*,xls_ir_pipeline_status*);
void xlsIrPipelineCachesClear(xls_ir_pipeline_caches*);
#else
static inline int xlsIrNativePipelineFinishCached(xls_ir_native_pipeline* b,XL6_DiagList* d,
 const xls_ir_pipeline_caches* previous,xls_ir_pipeline_cache_limits limits,
 xls_ir_pipeline_caches* out,xls_ir_pipeline_cache_work* work,xls_ir_pipeline_status* status)
{
 (void)b;(void)d;(void)previous;(void)limits;(void)out;(void)work;
 if(status)*status=XLS_PIPELINE_UNAVAILABLE;
 return 0;
}
static inline void xlsIrPipelineCachesClear(xls_ir_pipeline_caches* caches)
{
 if(caches)*caches=(xls_ir_pipeline_caches){0};
}
#endif
#endif
