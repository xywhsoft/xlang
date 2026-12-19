/* Compile against the same SDK and client as the extension. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define API
#include "../native/freetype_budget.h"

int main(void)
{
    XlFtBudget *budget = xl_ft_budget_new(0);
    assert(budget);
    BudgetUse use = {0};
    FT_Library library = NULL;
    assert(!budget_attach(&use, budget, &library));
    assert(FT_Get_Module(library, "truetype"));
    FT_Memory memory = &use.memory;
    XlFtMemoryUsage initial = xl_ft_budget_usage(budget);
    assert(initial.used && initial.libraries == 1 && initial.failures == 0);
    assert(memory->alloc(memory, 0) == NULL);
    memory->free(memory, NULL);
    unsigned char *block = memory->alloc(memory, 48);
    assert(block && (uintptr_t)block % _Alignof(max_align_t) == 0);
    memset(block, 0x5a, 48);

    xl_ft_budget_limit(budget, initial.used + 63);
    assert(!memory->realloc(memory, 48, 64, block));
    assert(budget->usage.used == initial.used + 48 && budget->usage.failures == 1);
    for (int i = 0; i != 48; ++i) assert(block[i] == 0x5a);
    xl_ft_budget_limit(budget, 1);
    xl_ft_budget_fail_next(budget);
    block = memory->realloc(memory, 48, 24, block);
    assert(block && budget->usage.used == initial.used + 24);
    xl_ft_budget_limit(budget, 0);
    assert(!memory->realloc(memory, 24, 64, block));
    assert(budget->usage.failures == 2 && budget->usage.used == initial.used + 24);
    block = memory->realloc(memory, 24, 64, block);
    assert(block && budget->usage.used == initial.used + 64);
    assert(budget->usage.reallocations == initial.reallocations + 2);
    for (int i = 0; i != 24; ++i) assert(block[i] == 0x5a);
    assert(!memory->realloc(memory, 64, 0, block));
    assert(budget->usage.used == initial.used && budget->usage.blocks == initial.blocks);
    assert(!FT_Done_Library(library));
    budget_detach(&use);
    assert(!budget->usage.used && !budget->usage.blocks && !budget->usage.libraries);

    /* Exercise multiple checkpoints inside the SDK's void module loader. */
    for (int i = 0; i < 16; ++i) {
        xl_ft_budget_limit(budget, 1 + (initial.used - 2) * i / 15);
        assert(budget_attach(&use, budget, &library) == FT_Err_Out_Of_Memory);
        assert(!library && !budget->usage.used && !budget->usage.blocks);
        assert(budget->references == 1 && !budget->usage.libraries);
    }
    assert(budget->usage.allocations == budget->usage.frees);
    xl_ft_budget_close(budget);
    puts("FreeType allocator resize and 16 startup limits ok");
    return 0;
}
