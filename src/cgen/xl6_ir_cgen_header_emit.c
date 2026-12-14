#include "src/cgen/xl6_ir_cgen_native_header.h"

typedef struct XL6_IrCgenHeaderOpaqueNeeds {
    int string;
    int xvalue;
    int generator;
    int closure;
    int error;
    int future;
    int cell;
    int valueIterator;
} XL6_IrCgenHeaderOpaqueNeeds;

/* Public headers name an opaque carrier only when one of their emitted C
 * declarations actually uses it.  Merely having an internal type in XLIR is
 * not a public ABI fact. */
static void xl6IrCgenHeaderNeedType(
    const XL6_IrModule* module, XL6_IrTypeId type,
    XL6_IrCgenHeaderOpaqueNeeds* needs)
{
    const XL6_IrType* item = xl6IrTypeGet(&module->types, type);
    if ( item == NULL || needs == NULL ) return;
    switch ( item->cAbi ) {
    case XL6_IR_C_ABI_MANAGED_STRING: needs->string = 1; break;
    case XL6_IR_C_ABI_RUNTIME_XVALUE_PTR: needs->xvalue = 1; break;
    case XL6_IR_C_ABI_RUNTIME_GENERATOR_PTR: needs->generator = 1; break;
    case XL6_IR_C_ABI_CLOSURE_PTR: needs->closure = 1; break;
    case XL6_IR_C_ABI_RUNTIME_ERROR_PTR: needs->error = 1; break;
    case XL6_IR_C_ABI_RUNTIME_FUTURE_PTR: needs->future = 1; break;
    case XL6_IR_C_ABI_RUNTIME_CELL_PTR: needs->cell = 1; break;
    case XL6_IR_C_ABI_RUNTIME_VALUE_ITERATOR_PTR:
        needs->valueIterator = 1;
        break;
    default: break;
    }
}

static void xl6IrCgenHeaderMarkType(
    const XL6_IrModule* module, XL6_IrTypeId type,
    XL6_IrCgenHeaderOpaqueNeeds* needs, unsigned char* structuralTypes)
{
    const XL6_IrType* item = xl6IrTypeGet(&module->types, type);
    size_t parameter;
    if ( item == NULL || needs == NULL ) return;
    if ( !item->foreignHeader && item->cAbi != XL6_IR_C_ABI_PRODUCT &&
         item->cAbi != XL6_IR_C_ABI_C_ARRAY &&
         item->cAbi != XL6_IR_C_ABI_TAGGED_NULLABLE &&
         !xl6IrCAbiIsAggregate(item->cAbi) ) {
        xl6IrCgenHeaderNeedType(module, type, needs);
        return;
    }
    if ( structuralTypes == NULL || type == XL6_IR_TYPE_INVALID ||
         (size_t)type > module->types.count || structuralTypes[type - 1] )
        return;
    structuralTypes[type - 1] = 1;
    if(item->foreignOwner)xl6IrCgenHeaderMarkType(module,item->foreignOwner,needs,structuralTypes);
    if ( xl6IrCAbiIsAggregate(item->cAbi) ) {
        size_t layoutIndex;
        for ( layoutIndex = 0; layoutIndex < module->aggregateLayoutCount;
              ++layoutIndex ) {
            const XL6_IrAggregateLayout* layout = &module->aggregateLayouts[layoutIndex];
            size_t fieldOffset;
            if ( layout->type != type ) continue;
            for ( fieldOffset = 0; fieldOffset < layout->fieldCount;
                  ++fieldOffset )
                xl6IrCgenHeaderMarkType(
                    module,
                    module->aggregateFields[layout->firstField + fieldOffset].type,
                    needs, structuralTypes);
            return;
        }
        return;
    }
    for ( parameter = 0; parameter < item->paramCount; ++parameter )
        xl6IrCgenHeaderMarkType(
            module, item->params[parameter], needs, structuralTypes);
}

/* A raw callback is represented by its verified ISO C signature.  Its source
 * function TypeId is a private closure carrier and must not leak into the
 * generated header. */
static void xl6IrCgenHeaderMarkRawCallbackTypes(
    const XL6_IrModule* module, XL6_IrTypeId type,
    XL6_IrCgenHeaderOpaqueNeeds* needs, unsigned char* structuralTypes)
{
    const XL6_IrType* signature = xl6IrTypeGet(
        &module->types, xl6IrExportCallbackSignatureType(module, type));
    size_t parameter;
    if ( signature == NULL ) return;
    xl6IrCgenHeaderMarkType(
        module, signature->callableResultType, needs, structuralTypes);
    for ( parameter = 0; parameter < signature->paramCount; ++parameter )
        xl6IrCgenHeaderMarkType(
            module, signature->params[parameter], needs, structuralTypes);
}

static void xl6IrCgenCollectHeaderTypeNeeds(
    const XL6_IrModule* module, XL6_IrCgenHeaderOpaqueNeeds* needs,
    unsigned char* structuralTypes)
{
    size_t i, parameter;
    if ( module == NULL || needs == NULL ) return;

    /* Callback typedefs are shared by public exports and reachable foreign
     * dependencies, matching xl6IrCgenEmitCallbackTypes exactly. */
    for ( i = 0; i < module->exportCount; ++i ) {
        const XL6_IrExport* exported = &module->exports[i];
        if ( exported->returnValueAbi ==
                 XL6_IR_EXPORT_VALUE_TYPE_REPRESENTATION )
            xl6IrCgenHeaderMarkType(
                module, exported->returnType, needs, structuralTypes);
        for ( parameter = 0; parameter < exported->parameterCount; ++parameter ) {
            if ( xl6IrExportValueAbiIsCallback(
                     exported->parameterValueAbis[parameter]) )
                xl6IrCgenHeaderMarkRawCallbackTypes(
                    module, exported->parameterTypes[parameter], needs,
                    structuralTypes);
            else if ( exported->parameterValueAbis[parameter] ==
                          XL6_IR_EXPORT_VALUE_TYPE_REPRESENTATION )
                xl6IrCgenHeaderMarkType(
                    module, exported->parameterTypes[parameter], needs,
                    structuralTypes);
        }
    }
    for ( i = 0; i < module->globalExportCount; ++i )
        xl6IrCgenHeaderMarkType(
            module, module->globalExports[i].type, needs, structuralTypes);
    for ( i = 0; i < module->externGlobalCount; ++i )
        xl6IrCgenHeaderMarkType(
            module, module->externGlobals[i].type, needs, structuralTypes);

    for ( i = 0; i < module->callTargetCount; ++i ) {
        const XL6_IrCallTarget* target = &module->callTargets[i];
        if ( target->reachability == XL6_IR_REACHABILITY_UNREACHABLE ||
             (target->kind != XL6_IR_CALL_TARGET_EXTERN_C &&
              target->kind != XL6_IR_CALL_TARGET_NATIVE_FACTORY) ||
             target->runtimeBridge != XL6_IR_RUNTIME_BRIDGE_NONE ) continue;
        for ( parameter = 0; parameter < target->parameterCount; ++parameter )
            if ( target->parameterPhysicalAbis[parameter] == XL6_IR_CALL_PARAMETER_PHYSICAL_RAW_C_CALLBACK ||
                 target->parameterPhysicalAbis[parameter] == XL6_IR_CALL_PARAMETER_PHYSICAL_STATIC_C_CALLBACK )
                xl6IrCgenHeaderMarkRawCallbackTypes(
                    module, target->parameterTypes[parameter], needs,
                    structuralTypes);
        if ( target->returnType != XL6_IR_TYPE_INVALID &&
             (target->resultCAbi==XL6_IR_CALL_RESULT_C_ABI_TEXT_VIEW || target->resultCAbi==XL6_IR_CALL_RESULT_C_ABI_BYTES_VIEW ||
              target->resultCAbi==XL6_IR_CALL_RESULT_C_ABI_CONST_XVALUE_POINTER ||
             (target->resultCAbi != XL6_IR_CALL_RESULT_C_ABI_CHAR_POINTER &&
             target->resultConversionAbi !=
                 XL6_IR_CALL_RESULT_CONVERSION_BORROWED_VALUE_COPY)) )
            xl6IrCgenHeaderMarkType(
                module, xl6IrCgenPhysicalResultType(module, target), needs,
                structuralTypes);
        for ( parameter = 0; parameter < target->parameterCount; ++parameter )
            if ( target->parameterPhysicalAbis[parameter] == XL6_IR_CALL_PARAMETER_PHYSICAL_FOREIGN_SPAN_BORROW ||
                 target->parameterPhysicalAbis[parameter] == XL6_IR_CALL_PARAMETER_PHYSICAL_FOREIGN_REGION_BORROW ||
                 (target->parameterPhysicalAbis[parameter] == XL6_IR_CALL_PARAMETER_PHYSICAL_RETAINED_C_CALLBACK || target->parameterPhysicalAbis[parameter] == XL6_IR_CALL_PARAMETER_PHYSICAL_SYNC_C_CALLBACK) ||
                 target->parameterPhysicalAbis[parameter] == XL6_IR_CALL_PARAMETER_PHYSICAL_DIRECT ||
                 target->parameterPhysicalAbis[parameter] == XL6_IR_CALL_PARAMETER_PHYSICAL_CONST_NATIVE_POINTER_DIRECT ||
                 target->parameterPhysicalAbis[parameter] == XL6_IR_CALL_PARAMETER_PHYSICAL_CONST_XVALUE_BORROW ||
                 target->parameterPhysicalAbis[parameter] == XL6_IR_CALL_PARAMETER_PHYSICAL_TEXT_VIEW_BORROW ||
                 target->parameterPhysicalAbis[parameter] == XL6_IR_CALL_PARAMETER_PHYSICAL_TERMINATED_STRING_BORROW ||
                 target->parameterPhysicalAbis[parameter] == XL6_IR_CALL_PARAMETER_PHYSICAL_BYTES_VIEW_BORROW ||
                 xl6IrForeignViewBorrowPhysical(target->parameterPhysicalAbis[parameter]) ||
                 target->parameterPhysicalAbis[parameter] == XL6_IR_CALL_PARAMETER_PHYSICAL_CONST_C_AGGREGATE_BORROW )
                xl6IrCgenHeaderMarkType(
                    module, target->parameterTypes[parameter], needs,
                    structuralTypes);
    }
}

static void xl6IrCgenEmitHeaderOpaqueDeclarations(
    XL6_Output* out, const XL6_IrCgenHeaderOpaqueNeeds* needs)
{
    int emitted = 0;
    if ( needs->xvalue ) {
        xl6OutputPuts("typedef struct xvalue xvalue;\n", out); emitted = 1;
    }
    if ( needs->generator ) {
        xl6OutputPuts("typedef struct xlir_generator xlir_generator;\n", out); emitted = 1;
    }
    if ( needs->closure ) {
        xl6OutputPuts("typedef struct xlir_closure xlir_closure;\n", out); emitted = 1;
    }
    if ( needs->error ) {
        xl6OutputPuts("typedef struct xerror xerror;\n", out); emitted = 1;
    }
    if ( needs->future ) {
        xl6OutputPuts("typedef struct xfuture xfuture;\n", out); emitted = 1;
    }
    if ( needs->cell ) {
        xl6OutputPuts("typedef struct xlir_cell xlir_cell;\n", out); emitted = 1;
    }
    if ( needs->valueIterator ) {
        xl6OutputPuts(
            "typedef struct xlir_xvalue_iterator xlir_xvalue_iterator;\n", out);
        emitted = 1;
    }
    if ( emitted ) xl6OutputPuts("\n", out);
}

/* Foreign and export declarations are emitted from lowered records, exactly as
 * the implementation wrappers are.  The header cannot expose an unresolved
 * source declaration: a missing C ABI is rejected by the same preflight used
 * for the generated C translation unit. */
static int xl6IrCgenEmitHeaderBody(
    XL6_Output* out, const XL6_IrModule* module, const char* guardName, XL6_DiagList* diags,
    XL6_IrCgenHeaderBindingVisitor visitor, void* context,
    const XL6_IrCgenPlan* prepared, int nativeContract,
    bool staticLibrary)
{
    XL6_IrCgenHeaderOpaqueNeeds opaqueNeeds = {0};
    unsigned char* publicTypes = NULL;
    size_t i;
    if ( out == NULL || guardName == NULL || guardName[0] == '\0' ) return 0;
    if ( prepared ) {
        if ( !nativeContract || !module || prepared->module != module ||
             module->stage != XL6_IR_STAGE_LOWERED ) return 0;
    } else if ( !xl6IrCgenVerifyEmittable(module, diags) ) return 0;
    if ( module->types.count != 0 ) {
        publicTypes = (unsigned char*)xrtCalloc(
            module->types.count, sizeof(*publicTypes));
        if ( publicTypes == NULL )
            return xl6IrCgenDiag(
                diags, module, XL6_IR_NODE_INVALID,
                "XLIR C header public type reachability allocation failed");
    }
    if (visitor != NULL && out->kind != XL6_OUTPUT_BUFFER_MEMORY) {
        xrtFree(publicTypes);
        return xl6IrCgenDiag(diags, module, XL6_IR_NODE_INVALID,
                             "header binding queries require memory output");
    }
    xl6IrCgenCollectHeaderTypeNeeds(module, &opaqueNeeds, publicTypes);
    xl6OutputPrintf(out, "#ifndef %s\n#define %s\n\n", guardName, guardName);
    xl6IrCgenEmitPublicLinkage(out);
    xl6OutputPuts("#include <stdbool.h>\n#include <stddef.h>\n#include <stdint.h>\n#include <limits.h>\n#include <stdlib.h>\n#include <wchar.h>\n", out);
    if ( opaqueNeeds.string )
        xl6OutputPuts("#include <__xl_runtime/xrt_decl.h>\n"
            "#include <__xl_runtime/xruntime_decl.h>\n"
                      "/* Data/Size are exact UTF-8 bytes; Data[Size] is a trailing NUL sentinel. */\n"
                      "typedef xstrview xlir_string;\n", out);
    xl6OutputPuts("\n", out);
    xl6IrCgenEmitHeaderOpaqueDeclarations(out, &opaqueNeeds);
    xl6OutputPuts("#ifdef __cplusplus\nextern \"C\" {\n#endif\n\n", out);
    if (!staticLibrary) xl6OutputPuts(
        "#if defined(_WIN32) && (defined(XL6_USE_SHARED) || defined(XL6_BUILD_SHARED))\n"
        "/* Terminal DLL retirement: quiesce callers and release external resources first.\n"
        " * Failure forbids unload; after retirement only this retry entry is valid. */\n"
        "XLIR_C_API int xl_script_runtime_retire_checked(void);\n"
        "#endif\n\n", out);
    if (!staticLibrary && module->abi.codeOwnerAbi == XL6_IR_MODULE_CODE_OWNER_BIND_BEFORE_INIT) {
        xl6IrCgenEmitCodeOwnerDeclaration(out);
        xl6OutputPuts("/* Optional, once before any entry; host serializes binding and initialization. */\n"
            "XLIR_C_API int xl_script_bind_code_owner(const XL6_CodeOwner*);\n\n", out);
        xl6OutputPuts("/* Read-only global owning slots; caller guarantees code residency and whole-graph quiescence. */\n"
            "XLIR_C_API bool xl_script_module_ownership_trace(XL6_ModuleOwnershipVisit, void*);\n\n", out);
        if (module->abi.readBoundaryAbi == XL6_IR_MODULE_READ_BOUNDARY_RESIDENT_HOST_BIND_V1)
            xl6OutputPuts("#include <__xl_runtime/xl6_ownership_read_abi.h>\n"
                "/* Optional resident boundary, copied once before entry; no callbacks during binding. */\n"
                "XLIR_C_API int xl_script_bind_ownership_read_v1(const XL6_OwnershipReadBoundaryV1*);\n\n", out);
    }
    if ( !xl6IrCgenEmitUnionTypes(out, module, publicTypes, diags, visitor, context) ) {
        xrtFree(publicTypes);
        return 0;
    }
    if ( !xl6IrCgenEmitProductTypes(out, module, publicTypes, diags) ) {
        xrtFree(publicTypes);
        return 0;
    }
    xrtFree(publicTypes);
    if ( !xl6IrCgenEmitCallbackTypes(out, module, 1, diags) || !xl6IrCgenEmitNativeCallbackTypes(out,module) ) return 0;
    {
        size_t parameter;
        int needsLanguageFunction = 0;
        for ( i = 0; i < module->callTargetCount && !needsLanguageFunction; ++i ) {
            const XL6_IrCallTarget* target = &module->callTargets[i];
            if ( target->reachability == XL6_IR_REACHABILITY_UNREACHABLE ||
                 (target->kind != XL6_IR_CALL_TARGET_EXTERN_C &&
                  target->kind != XL6_IR_CALL_TARGET_NATIVE_FACTORY) ||
                 target->runtimeBridge != XL6_IR_RUNTIME_BRIDGE_NONE ) continue;
            for ( parameter = 0; parameter < target->parameterCount; ++parameter )
                if ( target->parameterPhysicalAbis[parameter] ==
                         XL6_IR_CALL_PARAMETER_PHYSICAL_LANGUAGE_FUNCTION_VALUE ) {
                    needsLanguageFunction = 1;
                    break;
                }
        }
        if ( needsLanguageFunction ) xl6IrCgenEmitLanguageFunctionType(out);
    }
    /* Sidecar C is compiled against this header. Use the very same physical
     * prototypes as the implementation, including native handle projection,
     * borrowed string results and raw callback typedefs. Runtime bridges own
     * their declarations and are deliberately excluded by the shared emitter. */
    for ( i = 0; i < module->callTargetCount; ++i ) {
        const XL6_IrCallTarget* target = &module->callTargets[i];
        if ( target->reachability != XL6_IR_REACHABILITY_UNREACHABLE &&
             (target->kind == XL6_IR_CALL_TARGET_EXTERN_C ||
              target->kind == XL6_IR_CALL_TARGET_NATIVE_FACTORY) &&
             !xl6IrCgenEmitExternPrototypeWithBindings(out, module, target, diags, visitor, context) ) return 0;
    }
    /* Imported storage is not a public export. C implementations supplied by
     * the host must nevertheless match its exact lowered declaration, just
     * as they must match the foreign function prototypes above. */
    if (nativeContract) {
        for (i = 0; i < module->externGlobalCount; ++i)
            if (!xl6IrCgenEmitExternGlobal(out, module,
                    &module->externGlobals[i], diags)) return 0;
    }
    if (module->exportCount != 0) {
        xl6IrCgenEmitForeignErrorDeclarations(out, 1);
        xl6OutputPuts(
            "\n"
            "/* Export failures return zero/void and publish to the nearest shared\n"
            " * foreign error scope. A NULL diagnostic does not imply success.\n"
            " * For a total status, bracket calls with xl6ForeignCallBegin/End\n"
            " * and consume result.error with xrtErrorFree.\n"
            " * Successful entries preserve the caller's previous diagnostic. */\n\n", out);
    }
    for ( i = 0; i < module->globalExportCount; ++i ) {
        const XL6_IrGlobalExport* exported = &module->globalExports[i];
        const char* type = xl6IrCgenType(module, exported->type);
        if ( type == NULL )
            return xl6IrCgenDiag(diags, module, exported->declaration,
                                 "XLIR C header does not support global export ABI");
        xl6OutputPuts("XLIR_C_API extern ", out);
        if ( exported->mutability == XL6_IR_GLOBAL_CONST ) xl6OutputPuts("const ", out);
        size_t startByte;
        xl6OutputPrintf(out, "%s ", type);
        startByte = out->buffer.Size;
        xl6OutputPuts(exported->cName, out);
        if (visitor != NULL && !visitor(context, exported->storageSymbol,
                exported->cName, "global", startByte, out->buffer.Size))
            return xl6IrCgenDiag(diags, module, exported->declaration,
                                 "cannot collect bounded C header binding");
        xl6OutputPuts(";\n", out);
    }
    if ( module->globalExportCount != 0 && module->exportCount != 0 ) xl6OutputPuts("\n", out);
    for ( i = 0; i < module->exportCount; ++i ) {
        const XL6_IrExport* exported = &module->exports[i];
        const XL6_IrCallTarget* target = xl6IrCallTargetGet(module, exported->symbol);
        const char* returnType;
        size_t parameterIndex;
        if ( exported->cName == NULL || target == NULL ||
             target->kind != XL6_IR_CALL_TARGET_INTERNAL )
            return xl6IrCgenDiag(diags, module, exported->declaration,
                                 "XLIR C header export linkage ABI is unresolved");
        returnType = exported->returnAbi == XL6_IR_EXPORT_RETURN_VOID
            ? "void" : xl6IrCgenExportValueType(
                module, exported->returnType, exported->returnValueAbi);
        if ( returnType == NULL )
            return xl6IrCgenDiag(diags, module, exported->declaration,
                                 "XLIR C header does not support export return ABI");
        size_t startByte;
        xl6OutputPrintf(out, "XLIR_C_API %s ", returnType);
        startByte = out->buffer.Size;
        xl6OutputPuts(exported->cName, out);
        if (visitor != NULL && !visitor(context, exported->symbol,
                exported->cName, "function", startByte, out->buffer.Size))
            return xl6IrCgenDiag(diags, module, exported->declaration,
                                 "cannot collect bounded C header binding");
        xl6OutputPutc('(', out);
        if ( exported->parameterCount == 0 ) xl6OutputPuts("void", out);
        for ( parameterIndex = 0; parameterIndex < exported->parameterCount; ++parameterIndex ) {
            if ( parameterIndex > 0 ) xl6OutputPuts(", ", out);
            if ( !xl6IrCgenEmitExportParameter(
                    out, module, exported, parameterIndex, 0, diags) ) return 0;
        }
        xl6OutputPuts(");\n", out);
    }
    xl6OutputPuts("\n#ifdef __cplusplus\n}\n#endif\n\n#endif\n", out);
    return !xl6OutputHasFailed(out);
}

int xl6IrCgenEmitHeaderWithBindings(
    XL6_Output* out, const XL6_IrModule* module, const char* guardName, XL6_DiagList* diags,
    XL6_IrCgenHeaderBindingVisitor visitor, void* context)
{
    return xl6IrCgenEmitHeaderBody(out, module, guardName, diags, visitor, context, NULL, 0, false);
}

int xl6IrCgenEmitHeader(XL6_Output* out, const XL6_IrModule* module,
    const char* guardName, XL6_DiagList* diags)
{
    return xl6IrCgenEmitHeaderWithBindings(out, module, guardName, diags, NULL, NULL);
}

int xl6IrCgenEmitPreparedNativeHeader(XL6_Output* out, const XL6_IrCgenPlan* plan,
    const char* guardName, XL6_DiagList* diags)
{
    return plan && xl6IrCgenEmitHeaderBody(out, plan->module, guardName, diags,
        NULL, NULL, plan, 1, false);
}

int xl6IrCgenEmitNativeContractHeader(XL6_Output* out, const XL6_IrModule* module,
    const char* guardName, XL6_DiagList* diags)
{
    return xl6IrCgenEmitHeaderBody(out, module, guardName, diags, NULL, NULL, NULL, 1, false);
}

int xl6IrCgenEmitStaticHeader(XL6_Output* out, const XL6_IrModule* module,
    const char* guardName, XL6_DiagList* diags)
{
    return xl6IrCgenEmitHeaderBody(out, module, guardName, diags, NULL, NULL, NULL, 0, true);
}
