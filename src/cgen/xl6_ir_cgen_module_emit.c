/* A raw foreign declaration can introduce another producer or consumer
 * outside the verified machines, including a resident runtime address. */
static bool xl6IrCgenPrivateExecution(const XL6_IrModule* module, const XL6_IrCgenOptions* options)
{
    if (!options->emitMainWrapper || !options->exactExecutableNativeModules || options->debugMode ||
        module->exportCount || module->globalExportCount ||
        xl6IrCgenHasNativeGraph(module)) return false;
    for (size_t i=0;i<module->callTargetCount;++i) {
        const XL6_IrCallTarget* target=&module->callTargets[i];
        if (target->reachability!=XL6_IR_REACHABILITY_UNREACHABLE &&
            target->kind==XL6_IR_CALL_TARGET_EXTERN_C &&
            target->runtimeBridge==XL6_IR_RUNTIME_BRIDGE_NONE &&
            !xl6IrRuntimeDirectBridgeTargetMatches(module,target)) return false;
    }
    return true;
}

/* Bytes have the physical trace tag of a boxed value. Require the precise
 * storage ABI as well. A var holding bytes can later own a cursor or graph. */
bool xl6IrCgenPrivateByteOwners(const XL6_IrCgenPlan* plan)
{
    const XL6_IrModule* module=plan->module;
    if (!module || !plan->needs.needsBytesRuntime || !plan->needs.needsModuleOwnershipViews ||
        plan->needs.needsXValueCompareRuntime || module->asyncMachineCount || module->generatorMachineCount ||
        module->abi.entryArgumentAbi==XL6_IR_C_ABI_RUNTIME_XVALUE_PTR ||
        module->abi.readBoundaryAbi!=XL6_IR_MODULE_READ_BOUNDARY_NONE ||
        !xl6IrCgenPrivateExecution(module,&plan->options)) return false;
    bool bytes=false;
    for (size_t i=0;i<module->storageCount;++i) {
        const XL6_IrStorage* storage=&module->storages[i];
        if (storage->kind!=XL6_IR_STORAGE_GLOBAL || storage->moduleTraceAbi==XL6_IR_FRAME_TRACE_NONE ||
            storage->moduleTraceAbi==XL6_IR_FRAME_TRACE_ERROR) continue;
        const XL6_IrType* type=xl6IrTypeGet(&module->types,storage->type);
        if (storage->moduleTraceAbi!=XL6_IR_FRAME_TRACE_XVALUE || !type ||
            type->cAbi!=XL6_IR_C_ABI_MANAGED_BYTES) return false;
        bytes=true;
    }
    return bytes;
}

/* Apply the same resident policy to queued workers and global owners.
 * A global ready Future or generator needs the resident policy address
 * during retirement, even when its producer also qualifies for inlining. */
int xl6IrCgenTypedAsyncEligible(const XL6_IrCgenPlan* plan)
{
    const XL6_IrModule* module=plan->module;
    const XL6_IrCgenNeeds* needs=&plan->needs;
    if (!module || (!module->asyncMachineCount && !needs->needsModuleOwnershipViews) ||
        !xl6IrCgenPrivateExecution(module,&plan->options) ||
        module->abi.readBoundaryAbi!=XL6_IR_MODULE_READ_BOUNDARY_NONE ||
        module->abi.taskPoolAbi!=XL6_IR_MODULE_TASK_POOL_NONE ||
        module->abi.futureAggregateAbi!=XL6_IR_FUTURE_AGGREGATE_NONE ||
        module->abi.nativeFutureMapAbi!=XL6_IR_NATIVE_FUTURE_MAP_NONE ||
        module->abi.entryArgumentAbi==XL6_IR_C_ABI_RUNTIME_XVALUE_PTR ||
        needs->needsXValueFutureRuntime || needs->needsXValueFutureReader || needs->needsNativeFuturePayloadRuntime ||
        needs->needsFutureAwaitXValue || needs->needsFutureAwaitClosure ||
        needs->needsClosureRuntime || needs->needsCellRuntime ||
        needs->needsXValueRuntime || needs->needsBytesRuntime ||
        (module->generatorMachineCount && !xl6IrCgenPrivateGenerators(module))) return 0;
    for (size_t i=0;i<module->storageCount;++i) {
        const XL6_IrStorage* storage=&module->storages[i];
        if (storage->kind!=XL6_IR_STORAGE_GLOBAL) continue;
        switch (storage->moduleTraceAbi) {
        case XL6_IR_FRAME_TRACE_NONE: break;
        /* The typed catalog resolves native errors directly. A module
         * holding only errors needs no async producer or value adapter. */
        case XL6_IR_FRAME_TRACE_ERROR: break;
        case XL6_IR_FRAME_TRACE_FUTURE:
            if (!module->asyncMachineCount && !needs->privateReadyPayloads) return 0;
            break;
        case XL6_IR_FRAME_TRACE_GENERATOR:
            if (!module->generatorMachineCount) return 0;
            break;
        default: return 0;
        }
    }
    for (size_t i=0;i<module->callTargetCount;++i) {
        const XL6_IrCallTarget* target=&module->callTargets[i];
        if (target->reachability==XL6_IR_REACHABILITY_UNREACHABLE ||
            target->kind!=XL6_IR_CALL_TARGET_INTERNAL_ASYNC) continue;
        const XL6_IrCgenAsyncPayloadContract* contract=xl6IrCgenAsyncPayloadContract(target->asyncResultAbi);
        if (!contract || contract->ready==XL6_IR_CGEN_READY_NONE ||
            (target->asyncDispatch!=XL6_IR_ASYNC_DISPATCH_XRT_READY_FUTURE &&
             target->asyncDispatch!=XL6_IR_ASYNC_DISPATCH_FIXED_READY_QUEUE)) return 0;
    }
    for (size_t i=0;i<module->asyncMachineCount;++i) {
        const XL6_IrAsyncMachine* machine=&module->asyncMachines[i];
        if (machine->status!=XL6_IR_ASYNC_MACHINE_ANALYZED) return 0;
        for (size_t j=0;j<machine->frameSlotCount;++j) {
            const XL6_IrContinuationFrameSlot* slot=&module->asyncMachineFrameSlots[machine->firstFrameSlot+j];
            if ((slot->destroyAbi==XL6_IR_ASYNC_FRAME_DESTROY_NONE ||
                 slot->destroyAbi==XL6_IR_ASYNC_FRAME_DESTROY_FREE_STRING) && slot->traceAbi==XL6_IR_FRAME_TRACE_NONE) continue;
            if (slot->destroyAbi==XL6_IR_ASYNC_FRAME_DESTROY_FREE_ERROR && slot->traceAbi==XL6_IR_FRAME_TRACE_ERROR) continue;
            if (slot->destroyAbi==XL6_IR_ASYNC_FRAME_DESTROY_DESTROY_FUTURE && slot->traceAbi==XL6_IR_FRAME_TRACE_FUTURE) continue;
            return 0;
        }
    }
    return 1;
}

static unsigned xl6IrCgenReadyPayloadMask(const XL6_IrModule* module, const XL6_IrCgenNeeds* needs)
{
    unsigned mask=0;
    if (needs->needsXValueFutureRuntime || needs->needsXValueFutureReader ||
        needs->needsNativeFuturePayloadRuntime || needs->needsFutureContinuationRuntime ||
        needs->needsAsyncTaskRuntime || needs->needsTaskSpawnRuntime ||
        module->abi.continuationAbi!=XL6_IR_MODULE_CONTINUATION_NONE ||
        module->abi.taskPoolAbi!=XL6_IR_MODULE_TASK_POOL_NONE ||
        module->abi.futureAggregateAbi!=XL6_IR_FUTURE_AGGREGATE_NONE ||
        module->abi.nativeFutureMapAbi!=XL6_IR_NATIVE_FUTURE_MAP_NONE) return 0;
    for (size_t i=0;i<module->callTargetCount;++i) {
        const XL6_IrCallTarget* target=&module->callTargets[i];
        if (target->reachability==XL6_IR_REACHABILITY_UNREACHABLE ||
            target->kind!=XL6_IR_CALL_TARGET_INTERNAL_ASYNC) continue;
        const XL6_IrCgenAsyncPayloadContract* contract=xl6IrCgenAsyncPayloadContract(target->asyncResultAbi);
        if (target->asyncDispatch!=XL6_IR_ASYNC_DISPATCH_XRT_READY_FUTURE ||
            !contract || contract->ready==XL6_IR_CGEN_READY_NONE) return 0;
        mask|=1u << contract->ready;
    }
    return mask;
}

bool xl6IrCgenStorageReachable(const XL6_IrModule* module, const XL6_IrStorage* storage)
{
    if (storage->kind==XL6_IR_STORAGE_GLOBAL || storage->kind==XL6_IR_STORAGE_EXTERN_GLOBAL)
        return true;
    bool matched=false;
    for (size_t i=0;i<module->functionCount;++i) {
        const XL6_IrFunction* function=&module->functions[i];
        if (function->declaration!=storage->owner) continue;
        if (function->reachability!=XL6_IR_REACHABILITY_UNREACHABLE) return true;
        matched=true;
    }
    return !matched;
}

static void xl6IrCgenFreeIndex(XL6_IrCgenValueIndex* index)
{
    free(index->arraySlots);
    free(index->borrowSlots);
    free(index->managedByteLoopViews);
    free(index->storagePositions);
    free(index->textValues);
    free(index->textSlots);
    free(index->sites);
}

void xl6IrCgenEndArrayScope(XL6_IrCgenArrayScope* scope)
{
    if (!scope->values) return;
    if (xl6IrCgenActiveValues!=scope->values || !xl6IrCgenSetActiveValues(scope->previous)) abort();
    xl6IrCgenFreeIndex(scope->values);
    free(scope->values);
    *scope=(XL6_IrCgenArrayScope){0};
}

/* These scalar and span operations have their own dependency flags. Keep
 * those flags, including core value support for actual managed bytes. */
static bool xl6IrCgenScalarOrSpanOperation(const XL6_IrInstruction* ins)
{
    switch (ins->runtimeOp) {
    case XL6_IR_RUNTIME_C_PRINT: case XL6_IR_RUNTIME_C_PRINTLN:
    case XL6_IR_RUNTIME_ERROR_KIND_IS:
    case XL6_IR_RUNTIME_INTEGER_CONVERT_WRAPPING:
    case XL6_IR_RUNTIME_STRING_FROM_UTF8: case XL6_IR_RUNTIME_STRING_COPY:
    case XL6_IR_RUNTIME_STRING_EQUAL: case XL6_IR_RUNTIME_STRING_CONCAT:
    case XL6_IR_RUNTIME_STRING_ORDER_LT: case XL6_IR_RUNTIME_STRING_ORDER_LE:
    case XL6_IR_RUNTIME_STRING_ORDER_GT: case XL6_IR_RUNTIME_STRING_ORDER_GE:
    case XL6_IR_RUNTIME_BYTES_FROM_DATA: case XL6_IR_RUNTIME_BYTES_RETAIN:
    case XL6_IR_RUNTIME_BYTES_AT: case XL6_IR_RUNTIME_BYTES_SET_COPY:
    case XL6_IR_RUNTIME_BYTES_LENGTH: case XL6_IR_RUNTIME_BYTES_CONCAT:
    case XL6_IR_RUNTIME_BYTES_EQUAL:
    case XL6_IR_RUNTIME_BYTES_ORDER_LT: case XL6_IR_RUNTIME_BYTES_ORDER_LE:
    case XL6_IR_RUNTIME_BYTES_ORDER_GT: case XL6_IR_RUNTIME_BYTES_ORDER_GE:
    case XL6_IR_RUNTIME_CBYTES_LENGTH: case XL6_IR_RUNTIME_CBYTES_AT:
    case XL6_IR_RUNTIME_CBYTES_CONCAT:
    case XL6_IR_RUNTIME_C_COMPARE_EQ: case XL6_IR_RUNTIME_C_COMPARE_NE:
    case XL6_IR_RUNTIME_C_COMPARE_LT: case XL6_IR_RUNTIME_C_COMPARE_LE:
    case XL6_IR_RUNTIME_C_COMPARE_GT: case XL6_IR_RUNTIME_C_COMPARE_GE:
    case XL6_IR_RUNTIME_STATIC_BYTES_VIEW:
    case XL6_IR_RUNTIME_LOCAL_STREAM_READ_SPAN:
    case XL6_IR_RUNTIME_LOCAL_LEAF_READ: return true;
    default: return false;
    }
}

/* A local array view alone is insufficient: the literal, each boxed element,
 * the snapshot, the loop reads and every xvalue owner must have a stack lowering. */
static bool xl6IrCgenOnlyStackArrays(const XL6_IrModule* module,XL6_IrCgenValueIndex* index)
{
    for (size_t i=0;i<module->functionCount;++i) {
        const XL6_IrFunction* fn=&module->functions[i];
        if (fn->reachability==XL6_IR_REACHABILITY_UNREACHABLE ||
            (fn->kind!=XL6_IR_FUNCTION_MODULE_INIT &&
             (fn->kind!=XL6_IR_FUNCTION_USER || xl6IrCgenClosureTargetGet(module,fn->symbol)))) continue;
        size_t words=0;
        xl6IrCgenPlanPrivateI64Arrays(module,fn,&words);
    }
    if (!index->arraySlots) return false;
    for (size_t i=0;i<module->storageCount;++i) {
        const XL6_IrStorage* storage=&module->storages[i];
        const XL6_IrType* type=xl6IrTypeGet(&module->types,storage->type);
        if (type && type->cAbi==XL6_IR_C_ABI_RUNTIME_XVALUE_PTR && !index->arraySlots[i].onStack &&
            xl6IrCgenStorageReachable(module,storage)) return false;
    }
    bool created=false;
    for (size_t i=0;i<module->instructionCount;++i) {
        const XL6_IrInstruction* ins=&module->instructions[i];
        if (!xl6IrCgenInstructionIsReachable(module,i)) continue;
        const XL6_IrType* type=xl6IrTypeGet(&module->types,ins->type);
        if (ins->kind==XL6_IR_INSTR_RUNTIME_CALL) {
            if (xl6IrCgenScalarOrSpanOperation(ins) &&
                (!type || type->cAbi!=XL6_IR_C_ABI_RUNTIME_XVALUE_PTR)) continue;
            if (!xl6IrCgenStackArrayOperation(ins)) return false;
            if (ins->runtimeOp==XL6_IR_RUNTIME_ARRAY_CREATE) created=true;
        } else if (!ins->result || !type || type->cAbi!=XL6_IR_C_ABI_RUNTIME_XVALUE_PTR) continue;
        const XL6_IrCgenValueSite* site=xl6IrCgenValueSite(module,ins->result);
        if (!site || !site->stackArrayOp || site->reassigned) return false;
    }
    return created;
}

static bool xl6IrCgenPinStackArrays(const XL6_IrModule* module,XL6_IrCgenPlan* plan)
{
    XL6_IrCgenArrayScope* scope=plan->options.arrayScope;
    XL6_IrCgenNeeds needs=plan->needs;
    if (!scope || scope->values || !needs.needsArrayCreateRuntime || !needs.needsXValueArrayIntegerReadRuntime ||
        (needs.needsCOwnedPrintRuntime & (1u<<XL6_IR_PRINT_VALUE)) ||
        (needs.needsModuleOwnershipViews && !xl6IrCgenPrivateByteOwners(plan)) ||
        module->abi.entryArgumentAbi==XL6_IR_C_ABI_RUNTIME_XVALUE_PTR ||
        module->abi.readBoundaryAbi!=XL6_IR_MODULE_READ_BOUNDARY_NONE ||
        !xl6IrCgenPrivateExecution(module,&plan->options)) return false;
    needs.needsArrayCreateRuntime=needs.needsXValueCountRuntime=needs.needsXValueArrayRuntime=0;
    needs.needsXValueArrayReadRuntime=needs.needsXValueArrayIntegerReadRuntime=0;
    needs.needsXValueHandleRuntime=needs.needsNominalIdentityRuntime=0;
    needs.needsXValueRuntime=needs.needsBytesRuntime;
    /* Fail closed on additional consumers, including future need flags. */
    XL6_IrCgenNeeds other=needs;
    other.needsXValueRuntime=other.needsBytesRuntime=other.needsBytesSet=other.needsModuleOwnershipViews=0;
    other.needsBytesLength=other.needsBytesAt=other.needsBytesConcat=other.needsBytesCompare=0;
    other.needsStringRuntime=other.needsStringViews=other.needsStringViewOperations=0;
    other.needsStringComparisonOperation=0;
    other.needsCOwnedRuntime=other.needsTextAdapterDeclarations=other.needsStaticBytesView=0;
    other.localBinaryOutputOperations=other.needsSequenceIndexRuntime=other.needsWrappingIntegerRuntime=0;
    other.needsCOwnedPrintRuntime=other.needsRuntimeTrap=other.needsErrorRuntime=other.needsForeignErrorRuntime=0;
    other.needsResultVoid=other.needsResultI64=other.needsResultBool=other.needsResultU64=other.needsResultF64=0;
#define XL6_IR_CGEN_NEED(Type, Field, Group) if (other.Field) return false;
#include "src/cgen/xl6_ir_cgen_needs.inc"
#undef XL6_IR_CGEN_NEED
    XL6_IrCgenValueIndex* index=malloc(sizeof(*index));
    if (!index) return false;
    *index=xl6IrCgenBuildValueIndex(module);
    XL6_IrCgenValueIndex* previous=xl6IrCgenActiveValues;
    if (!index->sites || !xl6IrCgenSetActiveValues(index)) {
        xl6IrCgenFreeIndex(index);
        free(index);
        return false;
    }
    /* No second allocation or TLS install may invalidate the proof after
     * the resident and native providers have been removed. */
    *scope=(XL6_IrCgenArrayScope){index,previous};
    if (!xl6IrCgenOnlyStackArrays(module,index)) {
        xl6IrCgenEndArrayScope(scope);
        return false;
    }
    plan->needs=needs;
    return true;
}

static bool xl6IrCgenNamedValue(const XL6_IrModule* module,XL6_IrTypeId id,bool internal)
{
    const XL6_IrType* type=xl6IrTypeGet(&module->types,id);
    return type && type->kind==XL6_IR_TYPE_BUILTIN &&
        ((!internal && type->cAbi==XL6_IR_C_ABI_MANAGED_STRING) || type->cAbi==XL6_IR_C_ABI_BOOL ||
         type->cAbi==XL6_IR_C_ABI_I64 || type->cAbi==XL6_IR_C_ABI_F64);
}

/* A raw callback thunk is only published by the closure constructor. If
 * every load is a local invocation, its address cannot be observed. Actual
 * callback arguments, conversions and default programs remain excluded. */
static bool xl6IrCgenFixedTarget(const XL6_IrModule* module,const XL6_IrClosureTarget* closure)
{
    if (closure->kind!=XL6_IR_CLOSURE_TARGET_NAMED_ADAPTER || closure->captureCount ||
        closure->forwardCallMetadata) return false;
    const XL6_IrCallTarget* target=xl6IrCallTargetGet(module,closure->adaptedTargetSymbol);
    const XL6_IrType* sig=xl6IrTypeGet(&module->types,closure->signatureType);
    if (!target) return false;
    /* Language functions such as integer math.abs use the ordinary checked
     * result carrier. Restrict them to scalars with no ownership boundary. */
    bool internal=target->kind==XL6_IR_CALL_TARGET_INTERNAL;
    if (internal) {
        if (xl6IrCgenClosureTargetGet(module,target->symbol) ||
            (target->errorPhysicalAbi!=XL6_IR_CALL_ERROR_PHYSICAL_RESULT_CARRIER &&
             target->errorPhysicalAbi!=XL6_IR_CALL_ERROR_PHYSICAL_NONE)) return false;
    } else if (target->kind!=XL6_IR_CALL_TARGET_EXTERN_C || target->runtimeBridge==XL6_IR_RUNTIME_BRIDGE_NONE ||
               (target->errorPhysicalAbi!=XL6_IR_CALL_ERROR_PHYSICAL_XRT_THREAD_ERROR &&
                target->errorPhysicalAbi!=XL6_IR_CALL_ERROR_PHYSICAL_NONE)) return false;
    if (target->variadicAbi!=XL6_IR_CALL_VARIADIC_NONE ||
        target->resultPhysicalAbi!=XL6_IR_CALL_RESULT_PHYSICAL_DIRECT ||
        target->resultConversionAbi!=XL6_IR_CALL_RESULT_CONVERSION_DIRECT ||
        !sig || sig->callableErasureAbi!=XL6_IR_CALLABLE_ERASURE_FIXED ||
        sig->callableResultType!=target->returnType || !xl6IrCgenNamedValue(module,target->returnType,internal) ||
        sig->paramCount!=target->parameterCount || closure->callParameterCount!=sig->paramCount) return false;
    for (size_t p=0;p<sig->paramCount;++p) {
        if (closure->callParameterDefaultFunctions[p] || sig->params[p]!=target->parameterTypes[p] ||
            !xl6IrCgenNamedValue(module,sig->params[p],internal) ||
            sig->parameterAbis[p]!=target->parameterAbis[p] ||
            (sig->parameterAbis[p]!=XL6_IR_PARAMETER_ABI_VALUE &&
             (internal || sig->parameterAbis[p]!=XL6_IR_PARAMETER_ABI_BORROW)) ||
            target->parameterPhysicalAbis[p]!=XL6_IR_CALL_PARAMETER_PHYSICAL_DIRECT) return false;
    }
    return true;
}

/* Prove the complete set of uses before removing the CALL dependency.
 * The verified declaration initializer dominates reads of the local. No
 * alias, second write, indirect parameter or copy can observe its identity. */
static bool xl6IrCgenOnlyNamedCalls(const XL6_IrModule* module,const XL6_IrCgenValueIndex* index,bool* stored)
{
    size_t makes=0,stores=0;
    for (size_t f=0;f<module->functionCount;++f) {
        const XL6_IrFunction* fn=&module->functions[f];
        if (fn->reachability==XL6_IR_REACHABILITY_UNREACHABLE) continue;
        if (xl6IrCgenClosureType(module,fn->returnType)) return false;
        for (size_t i=fn->firstInstruction;i<fn->firstInstruction+fn->instructionCount;++i) {
            const XL6_IrInstruction* ins=&module->instructions[i];
            if (ins->kind==XL6_IR_INSTR_STORAGE_ADDRESS) return false;
            if (ins->kind==XL6_IR_INSTR_CLOSURE_CALL) {
                if (!xl6IrCgenClosureCallAbi(module,ins)) return false;
                const XL6_IrNode* node=xl6IrNodeGet(module,ins->origin);
                const XL6_IrValueId value=module->operands[ins->firstOperand];
                if (!node || value>=index->count || !index->sites[value].definition) return false;
                const XL6_IrInstruction* load=&module->instructions[index->sites[value].definition-1];
                if (load->kind!=XL6_IR_INSTR_LOAD || load->type!=ins->calleeType ||
                    load->targetSymbol!=node->targetSymbol || index->sites[value].definition>i) return false;
            }
            if (!xl6IrCgenClosureType(module,ins->type)) continue;
            if (fn->kind!=XL6_IR_FUNCTION_USER) return false;
            const XL6_IrCgenValueSite* site=&index->sites[ins->result];
            if (ins->kind==XL6_IR_INSTR_CLOSURE_MAKE) {
                if (ins->operandCount || site->reassigned || site->useCount!=2 ||
                    module->instructions[site->firstUse-1].kind!=XL6_IR_INSTR_ERROR_TEST) return false;
                ++makes;
                continue;
            }
            const XL6_IrStorage* slot=xl6IrCgenStorageGet(module,ins->targetSymbol);
            if (!slot || slot->type!=ins->type || slot->owner!=fn->declaration) return false;
            size_t pos=slot-module->storages;
            if (ins->kind==XL6_IR_INSTR_RELEASE && !ins->operandCount) continue;
            if (ins->kind==XL6_IR_INSTR_STORE && ins->operandCount==1) {
                const XL6_IrValueId value=module->operands[ins->firstOperand];
                if (stored[pos] || ins->origin!=slot->declaration || value>=index->count ||
                    !index->sites[value].definition || index->sites[value].definition>i) return false;
                const XL6_IrInstruction* make=&module->instructions[index->sites[value].definition-1];
                const XL6_IrValueInitializer* init=xl6IrValueInitializerGet(module,slot->declaration);
                const XL6_IrNode* node=init ? xl6IrNodeGet(module,init->expression) : NULL;
                const XL6_IrClosureTarget* closure=xl6IrCgenClosureTargetGet(module,make->targetSymbol);
                if (make->kind!=XL6_IR_INSTR_CLOSURE_MAKE || make->type!=ins->type ||
                    !node || init->abi!=XL6_IR_INITIALIZER_EXPLICIT || make->origin!=init->expression ||
                    node->namedCallableAbi!=XL6_IR_NAMED_CALLABLE_CAPTURE_FREE_ADAPTER ||
                    !closure || closure->signatureType!=ins->type ||
                    closure->adaptedTargetSymbol!=node->namedCallableTargetSymbol) return false;
                stored[pos]=true;
                ++stores;
            } else if (ins->kind==XL6_IR_INSTR_LOAD && stored[pos] && !site->reassigned && site->useCount==1) {
                const XL6_IrInstruction* use=&module->instructions[site->firstUse-1];
                if (use->kind!=XL6_IR_INSTR_CLOSURE_CALL || !use->operandCount ||
                    module->operands[use->firstOperand]!=ins->result) return false;
            } else return false;
        }
    }
    return makes && makes==stores;
}

static bool xl6IrCgenPrivateNamedCalls(const XL6_IrCgenPlan* plan)
{
    const XL6_IrModule* module=plan->module;
    const XL6_IrCgenNeeds* needs=&plan->needs;
    if (!needs->needsClosureRuntime || !module->closureTargetCount || !module->storageCount ||
        needs->needsXValueRuntime || needs->needsXCallRuntime || needs->needsCellRuntime ||
        needs->needsModuleOwnershipViews || needs->needsRawCallbackRuntime ||
        module->asyncMachineCount || module->generatorMachineCount || module->closureCaptureCount || module->callbackCaptureCount ||
        !xl6IrCgenPrivateExecution(module,&plan->options)) return false;
    for (size_t i=0;i<module->closureTargetCount;++i)
        if (!xl6IrCgenFixedTarget(module,&module->closureTargets[i])) return false;
    for (size_t i=0;i<module->storageCount;++i) {
        const XL6_IrStorage* slot=&module->storages[i];
        if (xl6IrCgenClosureType(module,slot->type) && (slot->kind!=XL6_IR_STORAGE_LOCAL || slot->cellType))
            return false;
    }
    XL6_IrCgenValueIndex index=xl6IrCgenBuildValueIndex(module);
    bool* stored=calloc(module->storageCount,sizeof(*stored));
    bool ok=index.sites && stored && xl6IrCgenOnlyNamedCalls(module,&index,stored);
    free(stored);
    xl6IrCgenFreeIndex(&index);
    return ok;
}

int xl6IrCgenPrepare(XL6_IrCgenPlan* plan, const XL6_IrModule* module,
                     XL6_DiagList* diags, const XL6_IrCgenOptions* options)
{
    if (!plan) return 0;
    plan->module = NULL;
    plan->options = options ? *options : (XL6_IrCgenOptions){0};
    if (!xl6IrCgenBuildNeeds(module,&plan->needs,diags,options)) return 0;
    if (!module->asyncMachineCount && (plan->needs.needsGeneratorRuntime || plan->needs.needsAsyncReadyRuntime) &&
        xl6IrCgenPrivateExecution(module,&plan->options)) {
        if (plan->needs.needsGeneratorRuntime)
            plan->needs.privateGeneratorControl = xl6IrCgenPrivateGenerators(module);
        if (plan->needs.needsAsyncReadyRuntime)
            plan->needs.privateReadyPayloads = xl6IrCgenReadyPayloadMask(module,&plan->needs);
    }
    plan->module = module;
    plan->options.directNamedCalls=xl6IrCgenPrivateNamedCalls(plan);
    if (plan->options.directNamedCalls) plan->needs.needsClosureRuntime=0;
    if (!xl6IrCgenPinStackArrays(module,plan)) plan->options.arrayScope=NULL;
    return 1;
}

static int xl6IrCgenEmitIndexedModule(XL6_Output* out, const XL6_IrModule* module,
                     XL6_DiagList* diags, const XL6_IrCgenOptions* options, XL6_IrCgenNeeds needs)
{
    size_t i;
    if (!xl6IrCgenVerifyEntryContract(module,diags,options)) return 0;
    if (needs.privateReadyPayloads && options->entryContract->managed)
        return xl6IrCgenDiag(diags,module,XL6_IR_NODE_INVALID,"XLIR graph lifetime requires resident Future policies");
    if (needs.privateGeneratorControl && options->entryContract->managed)
        return xl6IrCgenDiag(diags,module,XL6_IR_NODE_INVALID,"XLIR graph lifetime requires resident generator controls");
    if(options && options->emitMainWrapper && !options->entryContract->managed &&
        (needs.needsXValueClassFinalizerRuntime || needs.needsClassValueIdentityRuntime ||
         module->exportCount || needs.needsClosureRuntime || needs.needsCellRuntime ||
         needs.needsModuleOwnershipViews || module->abi.readBoundaryAbi!=XL6_IR_MODULE_READ_BOUNDARY_NONE))
        return xl6IrCgenDiag(diags,module,XL6_IR_NODE_INVALID,"XLIR executable contract omits required graph lifetime");
    if ( xl6IrCgenNeedsXrtDeclarations(&needs) )
        xl6OutputPuts(
            "#define XLIR_XRT_DECLARATIONS 1\n"
            "#include <__xl_runtime/xrt_decl.h>\n"
            "#include <__xl_runtime/xruntime_decl.h>\n", out);
    xl6OutputPuts("#include <stdbool.h>\n#include <stddef.h>\n#include <stdint.h>\n#include <limits.h>\n#include <stdio.h>\n#include <stdlib.h>\n#include <string.h>\n#include <wchar.h>\n", out);
    if(needs.needsCOwnedRuntime)
        xl6OutputPuts("#include <__xl_runtime/xl6_c_owned.h>\n",out);
    if(needs.needsOwnedTextOutput)
        xl6OutputPuts("#include <__xl_runtime/xl6_c_output_text.h>\n",out);
    if(needs.needsOwnedBytesOutput)
        xl6OutputPuts("#include <__xl_runtime/xl6_c_output_bytes.h>\n",out);
    if(needs.needsCOwnedPrintRuntime)
        xl6OutputPuts("#include <__xl_runtime/xl6_c_print.h>\n",out);
    if (needs.needsCOwnedPrintRuntime & (1u << XL6_IR_PRINT_BYTES))
        xl6OutputPuts("static bool xlir_print_bytes_check(size_t size)\n"
            "{\n"
            "    if (size > SIZE_MAX-2 || (size+2)/3 > (XXLON_INPUT_DEFAULT-9)/4) {\n"
            "        xrtSetErrorKind(XERR_RANGE); return false;\n"
            "    }\n"
            "    return true;\n"
            "}\n"
            "static bool xlir_print_bytes(xbytesview bytes)\n"
            "{\n"
            "    char text[4097];\n"
            "    if (!xrtConsoleWrite(XCONSOLE_STDOUT,(xstrview){\"bytes(\\\"\",7})) return false;\n"
            "    while (bytes.Size) {\n"
            "        /* Non-final chunks must consume whole Base64 triples. */\n"
            "        size_t take = bytes.Size < 3072u ? bytes.Size : 3072u;\n"
            "        size_t size;\n"
            "        if (!xrtBase64Encode(bytes.Data,take,text,sizeof(text),&size,NULL) ||\n"
            "            !xrtConsoleWrite(XCONSOLE_STDOUT,(xstrview){text,size})) return false;\n"
            "        bytes.Data += take; bytes.Size -= take;\n"
            "    }\n"
            "    return xrtConsoleWrite(XCONSOLE_STDOUT,(xstrview){\"\\\")\",2});\n"
            "}\n",out);
    if (needs.needsLogAdapterDeclarations)
        xl6OutputPuts("#include <__xl_runtime/xl6_log.h>\n", out);
    if (needs.needsTextAdapterDeclarations)
        xl6OutputPuts("#include <__xl_runtime/xl6_text_value.h>\n", out);
    /* SDK declarations follow the same resident component identity as linkage. */
    {
        int foreign=0,copy=0;
        for(size_t t=0;t<module->callTargetCount;++t) {
            XL6_ArtifactRuntimeId owner=module->callTargets[t].foreignOperationAbi==XL6_IR_FOREIGN_OPERATION_CALL ?
                xl6ArtifactRuntimeSymbolOwner(module->callTargets[t].cName) : XL6_ARTIFACT_RUNTIME_COUNT;
            foreign |= owner==XL6_ARTIFACT_FOREIGN_RESOURCE || owner==XL6_ARTIFACT_FOREIGN_NET || owner==XL6_ARTIFACT_FOREIGN_TCP ||
                owner==XL6_ARTIFACT_FOREIGN_TLS_STREAM || owner==XL6_ARTIFACT_FOREIGN_STREAM_HANDOFF;
            copy |= owner==XL6_ARTIFACT_VALUE_COPY_COLLECTIONS;
        }
        if(foreign)xl6OutputPuts("#include <__xl_runtime/xl6_foreign_resource.h>\n",out);
        if(copy)xl6OutputPuts("#include <__xl_runtime/xl6_value_copy.h>\n",out);
    }
    xl6IrCgenEmitPublicLinkage(out);
    xl6IrCgenEmitCodeOwnerBinding(out, module, options && options->emitStaticLibrary);
    if(module->abi.executionOwnershipAbi==XL6_IR_MODULE_EXECUTION_OWNERSHIP_RESIDENT_SOURCE_V1)
        xl6OutputPuts("#include <__xl_runtime/xl6_execution_module_abi.h>\n"
            "#include <__xl_runtime/xl6_execution_language.h>\n"
            "static XL6_ExecutionSourceV1* xlir_execution_source;\n",out);
    if (module->abi.continuationAbi == XL6_IR_MODULE_CONTINUATION_FIXED_WORKERS_V1) {
        xl6OutputPuts(
            "#define XLIR_RUNTIME_CONTINUATION 1\n"
            "#include <__xl_runtime/xl6_continuation_executor.h>\n"
            "#include <__xl_runtime/xl6_runtime_services.h>\n"
            "#include <__xl_runtime/xl6_continuation_future.h>\n"
            "/* Deployment resource policy, not a language type/effect inference. */\n"
            /* Tickets are linked into the executor on demand. A parked async
             * task and the callback which completes its I/O use separate tickets. */
            "#ifndef XLIR_CONTINUATION_CAPACITY\n#define XLIR_CONTINUATION_CAPACITY SIZE_MAX\n"
            "#define XLIR_DEFAULT_DEADLINE_CAPACITY 256\n"
            "#else\n#define XLIR_DEFAULT_DEADLINE_CAPACITY XLIR_CONTINUATION_CAPACITY\n#endif\n"
            "#ifndef XLIR_CONTINUATION_WORKERS\n#define XLIR_CONTINUATION_WORKERS 0\n#endif\n"
            "static XL6_ContinuationExecutor* xlir_continuation_executor;\n",out);
        if(module->abi.deadlineOwnershipAbi==XL6_IR_MODULE_DEADLINE_OWNERSHIP_RESIDENT_BINDINGS_JOIN_V1)
            xl6OutputPuts("#include <__xl_runtime/xl6_deadline_module_abi.h>\n"
                "#ifndef XLIR_DEADLINE_CAPACITY\n#define XLIR_DEADLINE_CAPACITY XLIR_DEFAULT_DEADLINE_CAPACITY\n#endif\n"
                "static XL6_DeadlineServiceV1* xlir_deadline_source;\n",out);
        xl6OutputPuts(
            "static int xlir_continuation_quiesce(bool wait)\n"
            "{\n",out);
        if(module->abi.deadlineOwnershipAbi==XL6_IR_MODULE_DEADLINE_OWNERSHIP_RESIDENT_BINDINGS_JOIN_V1)
            xl6OutputPuts("    xl6DeadlineServiceCloseV1(xlir_deadline_source);\n",out);
        xl6OutputPuts(
            "    xl6ContinuationExecutorClose(xlir_continuation_executor);\n"
            "    if (!(wait ? xl6ContinuationExecutorDestroyCompleted(xlir_continuation_executor)\n"
            "               : xl6ContinuationExecutorDestroy(xlir_continuation_executor))) return 0;\n"
            "    xlir_continuation_executor = NULL;\n",out);
        if(module->abi.deadlineOwnershipAbi==XL6_IR_MODULE_DEADLINE_OWNERSHIP_RESIDENT_BINDINGS_JOIN_V1)
            xl6OutputPuts("    if (!(wait ? xl6DeadlineServiceDestroyCompletedV1(xlir_deadline_source)\n"
                "               : xl6DeadlineServiceDestroyV1(xlir_deadline_source))) return 0;\n"
                "    xlir_deadline_source = NULL;\n",out);
        xl6OutputPuts("    return 1;\n}\n",out);
    }
    if ( !xl6IrCgenNeedsXrtDeclarations(&needs) &&
         (needs.needsXValueRuntime ||
         module->abi.entryKind == XL6_IR_MODULE_ENTRY_XLANG_MAIN ||
         (options != NULL && options->emitScriptEntry)) )
        xl6OutputPuts("typedef struct xvalue xvalue;\n", out);
    if ( !xl6IrCgenNeedsXrtDeclarations(&needs) &&
         (needs.needsErrorRuntime ||
         module->abi.entryKind == XL6_IR_MODULE_ENTRY_XLANG_MAIN ||
         (options != NULL && options->emitScriptEntry)) )
        xl6OutputPuts("typedef struct xerror xerror;\n", out);
    if ( !xl6IrCgenNeedsXrtDeclarations(&needs) )
        xl6OutputPuts("typedef struct xstrview { const char* Data; size_t Size; } xstrview;\n", out);
    xl6OutputPuts("typedef xstrview xlir_string_view;\n"
                   "/* Language string storage has exact UTF-8 bytes and Data[Size] as a NUL sentinel. */\n"
                   "typedef xstrview xlir_string;\n"
                   "/* Canonical C string literals have a compile-time byte extent, including embedded NUL. */\n"
                   "#define xlir_literal_view(literal) ((xlir_string_view){ (literal), sizeof(literal) - 1u })\n"
                   "typedef struct xlir_closure xlir_closure;\n"
                   "typedef struct xlir_generator xlir_generator;\n", out);
    if (options && options->profile && !xl6ProfileEmit(out,module,options,diags,
            (unsigned char*)options->profileSites)) return 0;
    if ( options != NULL && options->debugMode ) {
        xl6OutputPuts("#include <string.h>\n", out);
        if ( !xl6IrCgenEmitDebugRuntime(out, module, options) ) return 0;
    }
    if ( !xl6IrCgenEmitUnionTypes(out, module, NULL, diags, NULL, NULL) ) return 0;
    if ( !xl6IrCgenEmitProductTypes(out, module, NULL, diags) ) return 0;
    /* Adapters as well as function bodies consume the same product drop ABI. */
    for ( i = 0; i < module->types.count; ++i ) {
        XL6_IrTypeId type = (XL6_IrTypeId)(i + 1);
        if ( xl6IrCgenProductDropNeeded(module, type) &&
             !xl6IrCgenEmitProductDropPrototype(
                 out, module, type, diags) ) return 0;
    }
    if ( !xl6IrCgenEmitStructuralErrorResultTypes(out, module, diags,needs.needsCOwnedRuntime) ) return 0;
    if ( !xl6IrCgenEmitRuntimePrelude(out, module, &needs, diags) ) return 0;
    if ( !xl6IrCgenEmitNativeCallbackTypes(out,module) || !xl6IrCgenEmitNativeCallbackThunks(out,module) ) return 0;
    if ( !xl6IrCgenEmitRuntimeSupport(out, module, &needs, diags) ) return 0;
    xl6IrCgenEmitTccRuntime(out,module);
    if ( needs.needsXlangRuntime ) xl6EmitXlangRuntimeComponent(out);
    if ( !xl6IrCgenEmitXValueCoreRuntime(out, module, &needs, diags) ) return 0;
    if ( !xl6IrCgenEmitXValueContainerRuntime(out, module, &needs, diags) ) return 0;
    if ( !xl6IrCgenEmitXValueOperationRuntime(out, module, &needs,
            needs.needsXValueCompareRuntime && xl6IrCgenNeedsContainerEquality(module,options), diags) ) return 0;
    if ( !xl6IrCgenEmitStdlibBridgeRuntime(out, module, &needs, diags) ) return 0;
    if ( !xl6IrCgenEmitStringBridgeRuntime(out, &needs) ) return 0;
    if ( needs.needsFileBridgeRuntime )
        xl6CgenEmitFileRuntime(
            out, xl6IrCgenNeedsXrtDeclarations(&needs));
    if ( needs.needsBufferBridgeRuntime )
        xl6CgenEmitBufferRuntime(
            out, needs.needsFileBridgeRuntime,
            xl6IrCgenNeedsXrtDeclarations(&needs));
    if ( !xl6IrCgenEmitAsyncAndCallableRuntime(out, module, &needs,
            options && options->emitMainWrapper && options->entryContract &&
            options->entryContract->managed, diags) ) return 0;
    if ( !xl6IrCgenEmitResourceRuntime(out, module, &needs, diags) ) return 0;
    if (!xl6IrCgenCompiledPackagePrototypes(out,module,diags)) return 0;
    /* Dynamic adapters consume physical bridge definitions, not normalized
     * language prototypes. Emit them after every selected bridge family. */
    if ( needs.needsDynamicMethodRuntime &&
         !xl6IrCgenEmitDynamicMethodRuntime(out, module, diags) ) return 0;
    if ( !xl6IrCgenEmitModuleDefinitions(
            out, module, &needs, options, diags) ) return 0;
    if ((!options || !options->emitStaticLibrary) &&
        !xl6IrCgenEmitModuleOwnershipTrace(out, module, &needs)) return 0;
    if (!xl6IrCgenCompiledPackageDefinitions(out,module,needs.needsXlangRuntime,
            options && options->emitMainWrapper,diags)) return 0;
    if ( !xl6IrCgenEmitSyntheticScriptEntry(out, module,
            options != NULL && options->emitScriptEntry) ) return 0;
    return xl6IrCgenEmitHostBindings(out, module,
        options != NULL && options->emitScriptEntry,
        options != NULL && options->emitMainWrapper,
        options != NULL && options->debugMode,
        options != NULL && options->profile,
        needs.needsErrorRuntime,
        options!=NULL ? options->entryContract : NULL,
        diags);
}

int xl6IrCgenEmitCEx(XL6_Output* out,const XL6_IrModule* module,
                    XL6_DiagList* diags,const XL6_IrCgenOptions* options)
{
    XL6_IrCgenPlan plan;
    return out && xl6IrCgenPrepare(&plan,module,diags,options) &&
        xl6IrCgenEmitPrepared(out,&plan,diags);
}

static int xl6IrCgenEmitSelected(XL6_Output* out, const XL6_IrCgenPlan* plan, XL6_DiagList* diags)
{
    if (!out || !plan || !plan->module) return 0;
    const XL6_IrModule* module = plan->module;
    if (plan->options.arrayScope) {
        const XL6_IrCgenValueIndex* index=plan->options.arrayScope->values;
        if (!index || index!=xl6IrCgenActiveValues || index->module!=module)
            return xl6IrCgenDiag(diags,module,XL6_IR_NODE_INVALID,"XLIR array emission scope is no longer active");
        return xl6IrCgenEmitIndexedModule(out,module,diags,&plan->options,plan->needs);
    }
    XL6_IrCgenValueIndex* previous=xl6IrCgenActiveValues;
    XL6_IrCgenValueIndex index=xl6IrCgenBuildValueIndex(module);
    bool installed = index.sites && xl6IrCgenSetActiveValues(&index);
    int result=xl6IrCgenEmitIndexedModule(out,module,diags,&plan->options,plan->needs);
    if (installed && !xl6IrCgenSetActiveValues(previous)) abort();
    xl6IrCgenFreeIndex(&index);
    return result;
}

int xl6IrCgenEmitC(XL6_Output* out, const XL6_IrModule* module, XL6_DiagList* diags)
{
    return xl6IrCgenEmitCEx(out, module, diags, NULL);
}


int xl6IrCgenEmitPrepared(XL6_Output* out, const XL6_IrCgenPlan* plan, XL6_DiagList* diags)
{
    if (!plan || !plan->module || !plan->options.profile)
        return xl6IrCgenEmitSelected(out,plan,diags);
    XL6_IrCgenPlan selected=*plan;
    size_t n=plan->module->functionCount+plan->module->callTargetCount;
    unsigned char* mask=calloc(n+1,1);
    if (!mask) return 0;
    selected.options.profileSites=mask;
    int ok=xl6IrCgenEmitSelected(out,&selected,diags);
    free(mask);
    return ok;
}
