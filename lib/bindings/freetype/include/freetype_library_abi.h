#pragma once

#include "freetype_glyph_abi.h"

#include "freetype_attachment_abi.h"
#include <stdbool.h>

typedef struct {
    xrtownershipref reference;
    bool (*Hold)(const void *);
    bool (*Drop)(const void *);
} xl_ft_reader_owner;

FT_Error xl_ft_reader_new(void *library, FT_ULong size,
    xl_ft_attachment_read, void *, const xl_ft_reader_owner *,
    xl_ft_attachment_close, void *, const xl_ft_reader_owner *, void **);
FT_Error xl_ft_reader_open(void *, FT_Long);
FT_Error xl_ft_reader_open_options(void *, FT_Long, FT_UInt);
FT_Error xl_ft_reader_error(void *);

typedef struct xl_ft_incremental_request xl_ft_incremental_request;
typedef FT_Error (*xl_ft_incremental_callback)(xl_ft_incremental_request *, void *);
FT_Error xl_ft_incremental_new(void *library, int metrics, xl_ft_incremental_callback,
                                void *, const xl_ft_reader_owner *, void **);
FT_Error xl_ft_incremental_path(void *, const char *, FT_Long, FT_UInt);
FT_Error xl_ft_incremental_memory(void *, const uint8_t *, size_t, FT_Long, FT_UInt);
FT_Error xl_ft_incremental_take_error(void *);
int xl_ft_incremental_event(const xl_ft_incremental_request *);
FT_UInt xl_ft_incremental_index(const xl_ft_incremental_request *);
FT_UInt xl_ft_incremental_length(const xl_ft_incremental_request *);
FT_Error xl_ft_incremental_supply(xl_ft_incremental_request *, const uint8_t *, size_t, size_t, size_t);
int xl_ft_incremental_vertical(const xl_ft_incremental_request *);
FT_Long xl_ft_incremental_metric(const xl_ft_incremental_request *, int);
FT_Error xl_ft_incremental_update(xl_ft_incremental_request *, FT_Long, FT_Long, FT_Long, FT_Long);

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
FT_Error xl_ft_library_open_options(void *, const char *, FT_Long, FT_UInt, void **);
FT_Error xl_ft_library_open_memory(void *, const uint8_t *, size_t, FT_Long, void **);
FT_Error xl_ft_library_open_memory_options(void *, const uint8_t *, size_t, FT_Long, FT_UInt, void **);
