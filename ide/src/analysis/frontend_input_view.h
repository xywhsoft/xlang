#ifndef XLANG_ANALYSIS_FRONTEND_INPUT_VIEW_H
#define XLANG_ANALYSIS_FRONTEND_INPUT_VIEW_H
#include "analysis/input_view.h"
#include "src/compile/xl6_source_report.h"
/* Owners gate invalidation before passing a report. NULL means no available
 * owner. Read immutable captured rows, not mutable complete/error fields. */
int xlsInputReportInputs(const XL6_SourceReport* report,xls_inputs* inputs);
int xlsInputReportSource(const XL6_SourceReport* report,size_t index,xls_input_source* source);
int xlsInputReportProbe(const XL6_SourceReport* report,size_t index,xls_input_probe* probe);
/* Copy immutable report metadata into a zeroed destination. With copyText=0
 * all bodies remain borrowed, including on failure. The caller owns partial
 * output and detaches borrowed bodies before freeing it. */
int xlsInputReportCopy(const XL6_SourceReport* in,XL6_SourceReport* out,int copyText,
    size_t* charged,size_t limit,int (*cancelled)(void*),void* user);
#endif
