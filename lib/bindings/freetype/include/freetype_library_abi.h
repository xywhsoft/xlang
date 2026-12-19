#pragma once

#include "freetype_glyph_abi.h"

typedef struct XlFtBudget XlFtBudget;
typedef struct {
    size_t limit, used, peak, blocks;
    size_t allocations, reallocations, frees, failures, libraries;
} XlFtMemoryUsage;

XlFtBudget *xl_ft_budget_new(size_t);
void xl_ft_budget_close(XlFtBudget *);
XlFtMemoryUsage xl_ft_budget_usage(XlFtBudget *);
void xl_ft_budget_limit(XlFtBudget *, size_t);
void xl_ft_budget_fail_next(XlFtBudget *);
FT_Error xl_ft_library_budget(XlFtBudget *, void **);

FT_Error xl_ft_library_new(void **);
FT_Library xl_ft_library_native(void *);
FT_Error xl_ft_library_open(void *, const char *, FT_Long, void **);
FT_Error xl_ft_library_open_memory(void *, const uint8_t *, size_t, FT_Long, void **);
