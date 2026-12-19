#include "src/compile/xl6_source_report.h"
/* Debug instrumentation is a lowered-IR consumer.  The runtime receives only
 * canonical source spans and the function name fixed by lowering; it never
 * inspects AST nodes or reconstructs source semantics in Cgen. */
static void xl6IrCgenDebugCStringLiteral(XL6_Output* out, const char* text)
{
    const unsigned char* cursor = (const unsigned char*)(
        text != NULL ? text : "");
    xl6OutputPuts("\"", out);
    while ( *cursor != 0 ) {
        switch ( *cursor ) {
        case '\\': xl6OutputPuts("\\\\", out); break;
        case '"': xl6OutputPuts("\\\"", out); break;
        case '\n': xl6OutputPuts("\\n", out); break;
        case '\r': xl6OutputPuts("\\r", out); break;
        case '\t': xl6OutputPuts("\\t", out); break;
        default:
            if ( *cursor < 0x20 || *cursor == 0x7f )
                xl6OutputPrintf(out, "\\%03o", (unsigned int)*cursor);
            else
                xl6OutputPrintf(out, "%c", (int)*cursor);
            break;
        }
        ++cursor;
    }
    xl6OutputPuts("\"", out);
}

/* A statement may lower to many instructions in different blocks. Only its
 * first executable instruction is a source step. Re-entering a loop executes
 * that same probe again. Cleanup and failure continuations are not stops. */
static unsigned xl6IrDebugSiteOf(const XL6_IrModule* module, const XL6_IrInstruction* ins)
{
    unsigned id = ins->sourceSpan.debugSite;
    if (!id || id > module->debugSiteCount || module->debugSites[id-1].functionEntry ||
        ins->errorScope || ins->parameterScope || ins->exitStep) return 0;
    switch (ins->kind) {
    case XL6_IR_INSTR_CLEANUP_BEGIN: case XL6_IR_INSTR_CLEANUP_END:
    case XL6_IR_INSTR_CLEANUP_INHERIT_BEGIN: case XL6_IR_INSTR_CLEANUP_CAPTURE:
    case XL6_IR_INSTR_CLEANUP_FAIL: case XL6_IR_INSTR_RELEASE:
    case XL6_IR_INSTR_ERROR_UNWIND_BEGIN: case XL6_IR_INSTR_ERROR_UNWIND_END:
    case XL6_IR_INSTR_ERROR_TEST: case XL6_IR_INSTR_ERROR_CLEAR:
    case XL6_IR_INSTR_MOVE: case XL6_IR_INSTR_DROP: case XL6_IR_INSTR_THROW:
        return 0;
    default: return id;
    }
}

static int xl6IrCgenEmitDebugRuntime(XL6_Output* out, const XL6_IrModule* module,
                                     const XL6_IrCgenOptions* options)
{
    const char** owners = calloc(module->debugSiteCount+1, sizeof(*owners));
    if (!owners) return 0;
    for (size_t i = 0; i < module->functionCount; ++i) {
        const XL6_IrFunction* fn = module->functions+i;
        if (fn->kind == XL6_IR_FUNCTION_MODULE_FINI || fn->kind == XL6_IR_FUNCTION_CLASS_FINI) continue;
        const char* name = fn->debugName ? fn->debugName : "<function>";
        if (fn->debugEntry && fn->debugEntry<=module->debugSiteCount) owners[fn->debugEntry] = name;
        for (size_t j=fn->firstInstruction; j<fn->firstInstruction+fn->instructionCount; ++j) {
            unsigned id = xl6IrDebugSiteOf(module,module->instructions+j);
            if (id) owners[id] = name;
        }
    }
    xl6OutputPuts("typedef struct { const char *file,*name; int line,column,entry; } xld_site;\n"
                  "static const xld_site xld_sites[] = {\n    {0},\n",out);
    for (size_t i=0; i<module->debugSiteCount; ++i) {
        const XL6_IrDebugSite* site=module->debugSites+i;
        if (!owners[i+1] || (site->path && !strcmp(site->path,"<stdlib>"))) { xl6OutputPuts("    {0},\n",out); continue; }
        xl6OutputPuts("    {",out);
        xl6IrCgenDebugCStringLiteral(out,site->path ? site->path : options->debugSourcePath);
        xl6OutputPuts(",",out);
        xl6IrCgenDebugCStringLiteral(out,owners[i+1]);
        xl6OutputPrintf(out,",%d,%d,%d},\n",site->line,site->column,(int)site->functionEntry);
    }
    free(owners);
    xl6OutputPuts("};\n",out);
    bool objects=false,arrays=false;
    for (size_t i=0;i<module->storageCount;++i) {
        const XL6_IrStorage* storage=module->storages+i;
        if (!storage->debugName || !storage->debugSite || storage->debugSite>module->debugSiteCount) continue;
        const char* path=module->debugSites[storage->debugSite-1].path;
        if (path && !strcmp(path,"<stdlib>")) continue;
        const XL6_IrType* type=xl6IrTypeGet(&module->types,storage->type);
        if (!type || type->cAbi!=XL6_IR_C_ABI_RUNTIME_XVALUE_PTR) continue;
        objects=true;
    }
    for (size_t i=0;i<module->instructionCount && objects;++i)
        if (module->instructions[i].runtimeOp==XL6_IR_RUNTIME_ARRAY_CREATE) { arrays=true; break; }
    if (objects) xl6OutputPuts("#define XLD_OBJECTS 1\n",out);
    if (arrays) xl6OutputPuts("#define XLD_ARRAYS 1\n",out);
    if (options->debugReport) {
        const XL6_SourceReport* report=options->debugReport;
        xl6OutputPuts("#define XLD_HASHES 1\nstatic const char* xld_hashes[][2] = {\n",out);
        for (size_t i=0;i<report->count;++i) {
            const XL6_SourceReportItem* row=report->items+i;
            if (!(row->kind & XL6_SOURCE_REPORT_SOURCE) || !row->origin || strcmp(row->origin,"disk")) continue;
            xl6OutputPuts("    {",out); xl6IrCgenDebugCStringLiteral(out,row->path);
            xl6OutputPuts(",\"",out);
            for (size_t j=0;j<32;++j) xl6OutputPrintf(out,"%02x",(unsigned)row->rawSha256[j]);
            xl6OutputPuts("\"},\n",out);
        }
        xl6OutputPuts("    {NULL,NULL}};\nstatic const char* xld_preprocess=\"",out);
        for (size_t j=0;j<32;++j) xl6OutputPrintf(out,"%02x",(unsigned)report->preprocessSha256[j]);
        xl6OutputPuts("\";\n",out);
    }
    if (options->debugSourceText) {
        xl6OutputPuts("#define XLD_VIRTUAL_SOURCE 1\nstatic const char* xld_source_name=",out);
        xl6IrCgenDebugCStringLiteral(out,options->debugSourcePath);
        xl6OutputPuts(";\nstatic const char* xld_source_text=",out);
        xl6IrCgenDebugCStringLiteral(out,options->debugSourceText);
        xl6OutputPuts(";\n",out);
    }
    xl6OutputPuts("#include <__xl_runtime/xl6_debug_target.h>\n",out);
    return !xl6OutputHasFailed(out);
}

static int xl6IrDebugValueKind(const XL6_IrType* t)
{
    if (!t) return 0;
    switch(t->cAbi) {
    case XL6_IR_C_ABI_BOOL: case XL6_IR_C_ABI_C_BOOL: return 1;
    case XL6_IR_C_ABI_I64: case XL6_IR_C_ABI_TIME_I64:
    case XL6_IR_C_ABI_C_INT: case XL6_IR_C_ABI_C_SHORT:
    case XL6_IR_C_ABI_C_LONG: case XL6_IR_C_ABI_C_LONGLONG:
    case XL6_IR_C_ABI_C_CHAR: case XL6_IR_C_ABI_C_SCHAR: return 2;
    case XL6_IR_C_ABI_U64: case XL6_IR_C_ABI_C_UINT: case XL6_IR_C_ABI_C_USHORT:
    case XL6_IR_C_ABI_C_ULONG: case XL6_IR_C_ABI_C_ULONGLONG: case XL6_IR_C_ABI_C_UCHAR:
    case XL6_IR_C_ABI_C_SIZE: return 3;
    case XL6_IR_C_ABI_F64: case XL6_IR_C_ABI_C_FLOAT: case XL6_IR_C_ABI_C_DOUBLE: return 4;
    case XL6_IR_C_ABI_MANAGED_STRING: return 5;
    case XL6_IR_C_ABI_RUNTIME_XVALUE_PTR: return 6;
    default: return 0;
    }
}

static void xl6IrCgenDebugMachineEnter(XL6_Output* out, const XL6_IrModule* module,
    const XL6_IrFunction* fn, const XL6_IrCgenOptions* options,
    const XL6_IrAsyncMachine* asyncMachine, const XL6_IrGeneratorMachine* generator,
    const unsigned char* programBlocks)
{
    bool machine=asyncMachine || generator;
    xl6OutputPuts("    xld_var xld_vars[] = {\n        {0},\n",out);
    for (size_t i=0; i<module->storageCount; ++i) {
        const XL6_IrStorage* s=module->storages+i;
        bool param=s->kind==XL6_IR_STORAGE_PARAMETER;
        bool global=s->kind==XL6_IR_STORAGE_GLOBAL;
        if (!global && (!param && s->kind!=XL6_IR_STORAGE_LOCAL)) continue;
        if (!global && s->owner!=fn->declaration) continue;
        if (!s->debugName || !*s->debugName) continue;
        if (param) {
            size_t j=0;
            while (j<fn->parameterCount && module->functionParameters[fn->firstParameter+j]!=s->symbol) ++j;
            if (j==fn->parameterCount) continue;
        }
        const XL6_IrType* t=xl6IrTypeGet(&module->types,s->type);
        if (!t || (options->directNamedCalls && xl6IrCgenClosureType(module,s->type))) continue;
        const XL6_IrDebugSite* site=s->debugSite && s->debugSite<=module->debugSiteCount
            ? &module->debugSites[s->debugSite-1] : NULL;
        size_t slot=SIZE_MAX;
        if (asyncMachine && !global) {
            slot=xl6IrCgenAsyncFrameStorageSlot(module,asyncMachine,s->symbol);
            if (slot!=SIZE_MAX) slot-=asyncMachine->firstFrameSlot;
            else if (!xl6IrCgenAsyncLocalStorage(module,asyncMachine,fn,s->symbol) ||
                     !xl6IrCgenAsyncProgramReferencesStorage(module,asyncMachine,programBlocks,s->symbol)) continue;
        } else if (generator && !global) {
            slot=xl6IrCgenGeneratorFrameStorageSlot(module,generator,s->symbol);
            if (slot!=SIZE_MAX) slot-=generator->firstFrameSlot;
            else if (!xl6IrCgenGeneratorLocalStorage(module,generator,fn,s->symbol)) continue;
        }
        int kind = s->cellType ? 0 : xl6IrDebugValueKind(t);
        if (param && xl6IrCgenParameterAbiIsIndirect(xl6IrCgenStorageParameterAbi(module,s,NULL))) kind=0;
        xl6OutputPuts("        {",out);
        xl6IrCgenDebugCStringLiteral(out,s->debugName);
        xl6OutputPutc(',',out);
        xl6IrCgenDebugCStringLiteral(out,t->displayName ? t->displayName : t->name);
        const XL6_IrGlobalExport* exported=global?xl6IrGlobalExportGet(module,s->symbol):NULL;
        xl6OutputPrintf(out,",%u,%d,%d,%d,%d,%d,%d,", (unsigned)s->symbol,kind,
            global?2:param?1:0,param || exported || (global && fn->kind!=XL6_IR_FUNCTION_MODULE_INIT),
            site?site->line:0,site?site->scopeEnd:0,s->debugReadOnly || (exported && exported->mutability==XL6_IR_GLOBAL_CONST));
        if (kind && slot!=SIZE_MAX)
            xl6OutputPrintf(out,"(void*)&frame->f%lu,sizeof(frame->f%lu),&frame->xld_init[%lu]},\n",
                (unsigned long)slot,(unsigned long)slot,(unsigned long)slot);
        else if (kind) {
            xl6OutputPuts("(void*)&",out);
            xl6IrCgenPutStorageName(out,module,s->symbol);
            xl6OutputPuts(",sizeof(",out);
            xl6IrCgenPutStorageName(out,module,s->symbol);
            xl6OutputPuts("),NULL},\n",out);
        }
        else xl6OutputPuts("NULL,0,NULL},\n",out);
    }
    xl6OutputPuts(machine?"    };\n#define xld_current (*xld_activation)\n":"    };\n    xld_frame xld_current;\n",out);
    xl6OutputPuts("    xld_enter(&xld_current,",out);
    xl6IrCgenDebugCStringLiteral(out,fn->debugName ? fn->debugName : "<function>");
    xl6OutputPrintf(out,",%u,xld_vars+1,sizeof(xld_vars)/sizeof(xld_var)-1,%s);\n",
        (unsigned)fn->debugEntry,machine?"&frame->xld_task":"NULL");
}

static void xl6IrCgenDebugBefore(XL6_Output* out,const XL6_IrModule* module,
                                 const XL6_IrInstruction* ins,unsigned char* visited)
{
    unsigned site=xl6IrDebugSiteOf(module,ins);
    if (site && !visited[site]) {
        visited[site]=1;
        xl6OutputPrintf(out,"    xld_probe(&xld_current,%u,0);\n",site);
    }
    if (ins->kind==XL6_IR_INSTR_RETURN || ins->kind==XL6_IR_INSTR_THROW)
        xl6OutputPrintf(out,"    xld_leave(&xld_current,%d);\n",ins->kind==XL6_IR_INSTR_THROW);
}

static void xl6IrCgenDebugAfter(XL6_Output* out,const XL6_IrInstruction* ins)
{
    if (ins->kind==XL6_IR_INSTR_ERROR_RAISE)
        xl6OutputPrintf(out,"    xld_probe(&xld_current,%u,1);\n",(unsigned)ins->sourceSpan.debugSite);
    if (ins->kind==XL6_IR_INSTR_STORE || ins->kind==XL6_IR_INSTR_CELL_STORE)
        xl6OutputPrintf(out,"    xld_bound(&xld_current,%u);\n",(unsigned)ins->targetSymbol);
}
static void xl6IrCgenDebugMachineStep(XL6_Output* out,const XL6_IrModule* module,
                                       const XL6_IrFunction* fn,size_t index)
{
    unsigned site=xl6IrDebugSiteOf(module,module->instructions+index);
    if (!site) return;
    for (size_t j=fn->firstInstruction;j<index;++j)
        if (xl6IrDebugSiteOf(module,module->instructions+j)==site) return;
    xl6OutputPrintf(out,"    xld_probe(&xld_current,%u,0);\n",site);
}
