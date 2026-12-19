#pragma once

#include "../include/freetype_library_abi.h"
#include FT_MODULE_H
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

/* Serialize a shared budget and all its libraries together, like FT_Library.
 * Each library owns its FT_MemoryRec through the last dependent handle. */
struct XlFtBudget {
    XlFtMemoryUsage usage;
    size_t references;
    int fail_next;
};

typedef struct {
    struct FT_MemoryRec_ memory;
    XlFtBudget *budget;
    int refused;
} BudgetUse;

/* Preserve malloc alignment and account the original size even if a driver
 * passes a smaller logical size to realloc. */
typedef union {
    max_align_t alignment;
    size_t bytes;
} BudgetBlock;

API XlFtBudget *xl_ft_budget_new(size_t limit)
{
    XlFtBudget *budget = calloc(1, sizeof(*budget));
    if (budget) {
        budget->references = 1;
        budget->usage.limit = limit;
    }
    return budget;
}

API void xl_ft_budget_close(XlFtBudget *budget)
{
    if (budget && !--budget->references) free(budget);
}

API XlFtMemoryUsage xl_ft_budget_usage(XlFtBudget *budget)
{
    return budget->usage;
}

API void xl_ft_budget_limit(XlFtBudget *budget, size_t limit)
{
    budget->usage.limit = limit;
}

API void xl_ft_budget_fail_next(XlFtBudget *budget)
{
    budget->fail_next = 1;
}

static void budget_free(FT_Memory memory, void *data)
{
    if (!data) return;
    BudgetUse *use = memory->user;
    XlFtMemoryUsage *usage = &use->budget->usage;
    BudgetBlock *block = (BudgetBlock *)data - 1;
    usage->used -= block->bytes;
    --usage->blocks;
    ++usage->frees;
    free(block);
}

static void *budget_resize(FT_Memory memory, long previous, long size, void *data)
{
    (void)previous;
    if (size <= 0) {
        if (!size) budget_free(memory, data);
        return NULL;
    }
    BudgetUse *use = memory->user;
    XlFtBudget *budget = use->budget;
    XlFtMemoryUsage *usage = &budget->usage;
    BudgetBlock *old = data ? (BudgetBlock *)data - 1 : NULL;
    size_t before = old ? old->bytes : 0;
    size_t after = (size_t)size;
    size_t other = usage->used - before;
    if (after > before) {
        int inject = budget->fail_next;
        budget->fail_next = 0;
        if (inject || after > SIZE_MAX - sizeof(BudgetBlock) || after > SIZE_MAX - other ||
            (usage->limit && other + after > usage->limit)) goto refused;
    }

    /* A failed realloc leaves the old pointer, contents and counters intact. */
    BudgetBlock *block = realloc(old, sizeof(BudgetBlock) + after);
    if (!block) goto refused;
    block->bytes = after;
    if (before) ++usage->reallocations;
    else {
        ++usage->allocations;
        ++usage->blocks;
    }
    usage->used = other + after;
    if (usage->used > usage->peak) usage->peak = usage->used;
    return block + 1;

refused:
    ++usage->failures;
    use->refused = 1;
    return NULL;
}

static void *budget_alloc(FT_Memory memory, long size)
{
    return budget_resize(memory, 0, size, NULL);
}

static void budget_detach(BudgetUse *use)
{
    --use->budget->usage.libraries;
    xl_ft_budget_close(use->budget);
}

static FT_Error budget_attach(BudgetUse *use, XlFtBudget *budget, FT_Library *out)
{
    *out = NULL;
    if (!budget) return FT_Err_Invalid_Argument;
    if (budget->references == SIZE_MAX) return FT_Err_Out_Of_Memory;
    ++budget->references;
    ++budget->usage.libraries;
    use->budget = budget;
    use->refused = 0;
    use->memory.user = use;
    use->memory.alloc = budget_alloc;
    use->memory.free = budget_free;
    use->memory.realloc = budget_resize;
    FT_Library library = NULL;
    FT_Error error = FT_New_Library(&use->memory, &library);
    if (!error) {
        /* Both startup calls return void. Reject incomplete module sets. */
        FT_Add_Default_Modules(library);
        if (!use->refused) FT_Set_Default_Properties(library);
        if (!use->refused) {
            *out = library;
            return FT_Err_Ok;
        }
        FT_Done_Library(library);
        error = FT_Err_Out_Of_Memory;
    }
    budget_detach(use);
    return error;
}
