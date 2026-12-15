/* Exercise both ordered reads and fallback scans on the same lowered module. */
#include "src/compile/xl6_compile_unit.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void expect_storage_error(XL6_IrModule* m, const char* message)
{
    XL6_DiagList errors;
    xl6DiagInit(&errors);
    assert(!xl6IrVerifyModule(m, &errors));
    assert(errors.count && strstr(errors.items[0].message, message));
    xl6DiagFree(&errors);
}

/* Exercise the same diagnostics with a small linear table and a larger
 * indexed one. No result from a previous verification may survive a change. */
static void check_storage_uses(unsigned count)
{
    char source[4096];
    size_t used = 0;
    for (unsigned i = 0; i < count; ++i) {
        int n = snprintf(source + used, sizeof(source) - used,
            "func sum%u(int seed) as int\n"
            "    int left = seed + 1\n    int right = seed + 2\n"
            "    return left + right\nend\nassert sum%u(1) == 5\n", i, i);
        assert(n > 0 && (size_t)n < sizeof(source) - used);
        used += (size_t)n;
    }
    XL6_CompileUnit unit;
    xl6CompileUnitInit(&unit);
    assert(xl6CompileUnitLoadSource(&unit, source, "storage_index.xl", 1));
    XL6_IrModule* m = &unit.ir;
    assert(xl6IrLowerModule(m, &unit.parse.diags));
    assert((m->storageCount > 16) == (count > 1));
    XL6_IrStorage *first = NULL, *last = NULL;
    for (size_t i = 0; i < m->storageCount; ++i) {
        if (m->storages[i].kind != XL6_IR_STORAGE_LOCAL) continue;
        last = &m->storages[i];
        if (!first) first = last;
    }
    assert(first && last != first);
    XL6_SymbolId saved = last->symbol;
    last->symbol = first->symbol;
    expect_storage_error(m, "storage symbol is ambiguous");
    last->symbol = saved;
    assert(xl6IrVerifyModule(m, NULL));

    XL6_IrInstruction* load = NULL;
    for (size_t i = 0; i < m->instructionCount; ++i) {
        XL6_IrInstruction* ins = &m->instructions[i];
        if (ins->kind == XL6_IR_INSTR_LOAD && ins->targetSymbol == saved) load = ins;
    }
    assert(load);
    load->targetSymbol = first->symbol;
    expect_storage_error(m, "write-only trivial storage");
    load->targetSymbol = saved;
    last->symbol = UINT32_MAX - 1024;
    expect_storage_error(m, "orphan trivial storage");
    last->symbol = saved;
    assert(xl6IrVerifyModule(m, NULL));
    xl6CompileUnitFree(&unit);
}

int main(void)
{
    check_storage_uses(1);
    check_storage_uses(12);
    char source[8192];
    const char* first =
        "extern \"projectionStatus\" @header(\"test/cases/foreign_projection_overloads.h\") "
        "@no_raise @c_result(\"status\",0) @c_pack(0,\"ProjectionDescriptor\",0,1) "
        "@c_pack_field(0,\"value\",0,\"value\") func accept(c_int value)\n";
    const char* last =
        "extern \"projectionStatus\" @header(\"test/cases/foreign_projection_overloads.h\") "
        "@no_raise @c_result(\"status\",0) @c_pack(0,\"ProjectionDescriptor\",0,2) "
        "@c_pack_field(0,\"value\",0,\"value\") @c_pack_field(0,\"scale\",1,\"value\") "
        "func accept(c_int value,c_int unused)\n";
    strcpy(source, first);
    size_t used = strlen(source);
    for (int i = 0; i < 24; ++i) {
        int n = snprintf(source + used, sizeof(source) - used,
            "extern \"native%d\" @no_raise @c_span(0,\"const void*\",\"size_t\",1) "
            "func measure%d(string data,int size=-1) as c_int\n"
            "int item%d = %d\n", i, i, i, i);
        assert(n > 0 && (size_t)n < sizeof(source) - used);
        used += (size_t)n;
    }
    assert(used + strlen(last) < sizeof(source));
    strcpy(source + used, last);

    XL6_CompileUnit unit;
    xl6CompileUnitInit(&unit);
    assert(xl6CompileUnitLoadSource(&unit, source, "declaration_index.xl", 1));
    XL6_IrModule* m = &unit.ir;
    assert(xl6IrLowerModule(m, &unit.parse.diags));
    assert(m->callTargetCount >= 26 && m->foreignParameterCount >= 24 && m->valueInitializerCount >= 24);
    assert(xl6IrVerifyModule(m, NULL));

    /* Distant declarations of one native entry still have to agree. */
    size_t found = 0;
    for (size_t i = 0; i < m->callTargetCount; ++i) {
        XL6_IrCallTarget* target = &m->callTargets[i];
        if (!target->cName || strcmp(target->cName, "projectionStatus")) continue;
        XL6_IrNode* node = &m->nodes[target->declaration - 1];
        node->foreignCall.successCode = target->nativeSuccessCode = 1;
        assert(!xl6IrVerifyModule(m, NULL));
        node->foreignCall.successCode = target->nativeSuccessCode = 0;
        ++found;
    }
    assert(found == 2);
    assert(xl6IrVerifyModule(m, NULL));

    XL6_ForeignParameterContract* params = m->foreignParameters;
    size_t p = m->foreignParameterCount - 1;
    XL6_ForeignParameterContract saved = params[0];
    params[0] = params[p];
    params[p] = saved;
    assert(xl6IrVerifyModule(m, NULL));
    params[p].spanLimitIndexPlusOne = 1;
    assert(!xl6IrVerifyModule(m, NULL));
    params[p] = saved;

    XL6_IrValueInitializer* init = m->valueInitializers;
    size_t v = m->valueInitializerCount - 1;
    XL6_IrValueInitializer start = init[0];
    init[0] = init[v];
    init[v] = start;
    assert(xl6IrVerifyModule(m, NULL));
    init[v] = init[0];
    assert(!xl6IrVerifyModule(m, NULL));
    init[v] = start;
    --m->valueInitializerCount;
    assert(!xl6IrVerifyModule(m, NULL));
    ++m->valueInitializerCount;
    assert(xl6IrVerifyModule(m, NULL));
    xl6CompileUnitFree(&unit);
    puts("IR declaration index checks passed");
    return 0;
}
