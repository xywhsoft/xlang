#include "src/ir/xl6_ir_direct_bridge_types.h"

static void xl6IrCgenPutStorageName(
    XL6_Output* out, const XL6_IrModule* module, XL6_SymbolId symbol)
{
    const XL6_IrGlobalExport* exported = xl6IrGlobalExportGet(module, symbol);
    const XL6_IrExternGlobal* imported = xl6IrExternGlobalGet(module, symbol);
    if ( exported != NULL ) xl6OutputPuts(exported->cName, out);
    else if ( imported != NULL ) xl6OutputPuts(imported->cName, out);
    else xl6OutputPrintf(out, "s%u", (unsigned int)symbol);
}

/* Result carriers are named by the verified XLIR type pool.  The sole void
 * carrier has no TypeId; every concrete carrier is consumed verbatim here. */
static const char* xl6IrCgenErrorResultType(const XL6_IrModule* module, XL6_IrTypeId type)
{
    const XL6_IrType* item = xl6IrTypeGet(&module->types, type);
    if ( type == XL6_IR_TYPE_INVALID ) return "xlir_result_void";
    return item != NULL && item->errorResultCName[0] != '\0'
        ? item->errorResultCName : NULL;
}

/* The SSA id of a MAY_RAISE direct void call or any first-class void call is
 * an error-carrier token.  It has no C `vN` object and is consumed solely by
 * ERROR_TEST; direct calls map to `rN`, closure calls to their `cN` flag. */
static int xl6IrCgenIsVoidErrorCarrierCall(
    const XL6_IrModule* module, const XL6_IrInstruction* instruction)
{
    const XL6_IrCallTarget* target;
    const XL6_IrType* signature;
    if ( module == NULL || instruction == NULL ||
         instruction->type != XL6_IR_TYPE_INVALID ||
         instruction->result == XL6_IR_VALUE_INVALID ) return 0;
    if ( instruction->kind == XL6_IR_INSTR_CLOSURE_CALL ) {
        signature = xl6IrTypeGet(&module->types, instruction->calleeType);
        return signature != NULL && signature->kind == XL6_IR_TYPE_FUNCTION &&
               signature->cAbi == XL6_IR_C_ABI_CLOSURE_PTR &&
               signature->callableResultType == XL6_IR_TYPE_INVALID;
    }
    if ( instruction->kind == XL6_IR_INSTR_VIRTUAL_CALL ||
         instruction->kind == XL6_IR_INSTR_PROTOCOL_CALL )
        return xl6IrCallInstructionErrorAbi(module, instruction) == XL6_IR_ERROR_ABI_MAY_RAISE;
    if ( instruction->kind != XL6_IR_INSTR_CALL ) return 0;
    target = xl6IrCallTargetGet(module, instruction->targetSymbol);
    return target != NULL && target->kind != XL6_IR_CALL_TARGET_INTERNAL_ASYNC &&
           target->returnType == XL6_IR_TYPE_INVALID &&
           xl6IrCallInstructionErrorAbi(module, instruction) == XL6_IR_ERROR_ABI_MAY_RAISE;
}

/* These SSA markers have no addressable payload: checked void outcomes,
 * void await outcomes, and descriptor-bound logical empty arguments. */
static int xl6IrCgenIsControlCarrier(
    const XL6_IrModule* module, const XL6_IrInstruction* instruction)
{
    return xl6IrCgenIsVoidErrorCarrierCall(module, instruction) ||
           xl6IrInstructionIsZeroPayload(module, instruction) ||
           (instruction != NULL && instruction->kind == XL6_IR_INSTR_AWAIT &&
            instruction->asyncResultAbi == XL6_IR_ASYNC_RESULT_VOID &&
            instruction->type == XL6_IR_TYPE_INVALID &&
             instruction->result != XL6_IR_VALUE_INVALID);
}

/* SSA results and physical C locals are deliberately separate contracts.  A
 * borrowed LOAD may exist only to make an owner activation explicit to XLIR,
 * while a result-carrier call may expose only its success/failure outcome.
 * Every other explicit IR reference requires a material C value.  Keep this
 * closed and representation-only: it never recovers source intent or decides
 * whether an operation itself is dead. */
static bool xl6IrCgenInstructionUsesResult(
    const XL6_IrModule* module, const XL6_IrInstruction* definition);

static int xl6IrCgenScanInstructionUses(
    const XL6_IrModule* module, const XL6_IrInstruction* definition)
{
    XL6_IrValueId value = definition->result;
    size_t i, operand;
    for ( i = 0; i < module->instructionCount; ++i ) {
        const XL6_IrInstruction* user = &module->instructions[i];
        if ( user->targetValue == value || user->pendingFailure == value )
            return 1;
        for ( operand = 0; operand < user->operandCount; ++operand ) {
            if ( module->operands[user->firstOperand + operand] != value )
                continue;
            /* RESULT_CARRIER error tests read r<instruction>.ok.  The payload
             * is material only when another explicit consumer names it. */
            if ( user->kind == XL6_IR_INSTR_ERROR_TEST &&
                 xl6IrCallInstructionErrorPhysicalAbi(module, definition) ==
                     XL6_IR_CALL_ERROR_PHYSICAL_RESULT_CARRIER )
                continue;
            return 1;
        }
    }
    return 0;
}

static int xl6IrCgenResultHasMaterialUse(
    const XL6_IrModule* module, const XL6_IrInstruction* definition)
{
    XL6_IrValueId value;
    size_t i;
    if ( module == NULL || definition == NULL ||
         (value = definition->result) == XL6_IR_VALUE_INVALID ) return 0;
    if (xl6IrCgenInstructionUsesResult(module, definition)) return 1;
    /* Frame, capture and instantiation records are independent of operands. */
    for ( i = 0; i < module->callbackCaptureCount; ++i )
        if ( module->callbackCaptures[i].value == value ) return 1;
    for ( i = 0; i < module->asyncMachineFrameSlotCount; ++i )
        if ( module->asyncMachineFrameSlots[i].value == value ) return 1;
    for ( i = 0; i < module->asyncLiveSlotCount; ++i )
        if ( module->asyncLiveSlots[i].value == value ) return 1;
    for ( i = 0; i < module->asyncFrameActionCount; ++i )
        if ( module->asyncFrameActions[i].value == value ) return 1;
    for ( i = 0; i < module->asyncSuspensionCount; ++i )
        if ( module->asyncSuspensions[i].inputValue == value ||
             module->asyncSuspensions[i].resultValue == value ) return 1;
    for ( i = 0; i < module->generatorFrameSlotCount; ++i )
        if ( module->generatorFrameSlots[i].value == value ) return 1;
    for ( i = 0; i < module->generatorLiveSlotCount; ++i )
        if ( module->generatorLiveSlots[i].value == value ) return 1;
    for ( i = 0; i < module->generatorFrameActionCount; ++i )
        if ( module->generatorFrameActions[i].value == value ) return 1;
    for ( i = 0; i < module->generatorSuspensionCount; ++i )
        if ( module->generatorSuspensions[i].itemValue == value ) return 1;
    for ( i = 0; i < module->instantiationCount; ++i )
        if ( module->instantiations[i].receiver == value ) return 1;
    return 0;
}

static int xl6IrCgenResultStorageOmitted(
    const XL6_IrModule* module, const XL6_IrInstruction* instruction)
{
    const XL6_IrType* type;
    if ( module == NULL || instruction == NULL ||
         instruction->result == XL6_IR_VALUE_INVALID ||
         xl6IrCgenResultHasMaterialUse(module, instruction) ) return 0;
    if ( instruction->kind == XL6_IR_INSTR_LOAD )
        return xl6IrValueOwnershipGet(module, instruction->result) ==
            XL6_IR_OWNERSHIP_BORROW;
    type = xl6IrTypeGet(&module->types, instruction->type);
    if (instruction->kind == XL6_IR_INSTR_CONST && type != NULL &&
        type->ownershipAbi == XL6_IR_OWNERSHIP_ABI_TRIVIAL)
        return 1;
    return type != NULL &&
        type->ownershipAbi == XL6_IR_OWNERSHIP_ABI_TRIVIAL &&
        xl6IrValueOwnershipGet(module, instruction->result) ==
            XL6_IR_OWNERSHIP_COPY &&
        xl6IrCallInstructionErrorPhysicalAbi(module, instruction) ==
            XL6_IR_CALL_ERROR_PHYSICAL_RESULT_CARRIER;
}

static int xl6IrCgenIsEntryParameter(
    const XL6_IrModule* module, XL6_SymbolId symbol, size_t parameterIndex)
{
    return module->abi.entryKind == XL6_IR_MODULE_ENTRY_XLANG_MAIN &&
           module->abi.entrySymbol == symbol && parameterIndex == 0;
}

static XL6_IrParameterAbi xl6IrCgenStorageParameterAbi(
    const XL6_IrModule* module, const XL6_IrStorage* storage,
    size_t* outParameter)
{
    size_t functionIndex;
    if ( outParameter != NULL ) *outParameter = SIZE_MAX;
    if ( module == NULL || storage == NULL ||
         storage->kind != XL6_IR_STORAGE_PARAMETER )
        return XL6_IR_PARAMETER_ABI_INVALID;
    for ( functionIndex = 0; functionIndex < module->functionCount;
          ++functionIndex ) {
        const XL6_IrFunction* function = &module->functions[functionIndex];
        const XL6_IrCallTarget* target;
        const XL6_IrType* closureSignature = NULL;
        size_t parameter;
        if ( function->declaration != storage->owner ) continue;
        if (function->kind == XL6_IR_FUNCTION_ARGUMENT_DEFAULT) {
            for (parameter = 0; parameter < function->parameterCount; ++parameter)
                if (module->functionParameters[function->firstParameter + parameter] == storage->symbol) {
                    const XL6_IrType* type = xl6IrTypeGet(&module->types, storage->type);
                    if (outParameter) *outParameter = parameter;
                    return !storage->cellType && type && type->ownershipAbi == XL6_IR_OWNERSHIP_ABI_TRIVIAL
                        ? XL6_IR_PARAMETER_ABI_VALUE : XL6_IR_PARAMETER_ABI_BORROW;
                }
            continue;
        }
        if (function->kind == XL6_IR_FUNCTION_CLASS_FINI) {
            if (function->parameterCount != 1 ||
                module->functionParameters[function->firstParameter] != storage->symbol) continue;
            if (outParameter != NULL) *outParameter = 0;
            return XL6_IR_PARAMETER_ABI_BORROW;
        }
        target = xl6IrCallTargetGet(module, function->symbol);
        if ( target == NULL && function->kind == XL6_IR_FUNCTION_NAMED_ADAPTER ) {
            size_t closureIndex;
            for ( closureIndex = 0; closureIndex < module->closureTargetCount;
                  ++closureIndex ) {
                const XL6_IrClosureTarget* closure =
                    &module->closureTargets[closureIndex];
                if ( (closure->kind == XL6_IR_CLOSURE_TARGET_NAMED_ADAPTER ||
                      closure->kind == XL6_IR_CLOSURE_TARGET_BOUND_METHOD_ADAPTER ||
                      closure->kind == XL6_IR_CLOSURE_TARGET_RESULT_ADAPTER) &&
                     closure->targetSymbol == function->symbol ) {
                    closureSignature = xl6IrTypeGet(
                        &module->types, closure->signatureType);
                    break;
                }
            }
        }
        if ( (target == NULL && closureSignature == NULL) ||
             (target != NULL &&
              (target->parameterAbis == NULL ||
               target->parameterCount != function->parameterCount)) ||
             (closureSignature != NULL &&
              (closureSignature->parameterAbis == NULL ||
               closureSignature->paramCount != function->parameterCount)) )
            return XL6_IR_PARAMETER_ABI_INVALID;
        for ( parameter = 0; parameter < function->parameterCount; ++parameter )
            if ( module->functionParameters[function->firstParameter + parameter] ==
                     storage->symbol ) {
                if ( outParameter != NULL ) *outParameter = parameter;
                return target != NULL ? target->parameterAbis[parameter]
                    : closureSignature->parameterAbis[parameter];
            }
        return XL6_IR_PARAMETER_ABI_INVALID;
    }
    return XL6_IR_PARAMETER_ABI_INVALID;
}

static int xl6IrCgenParameterAbiIsIndirect(XL6_IrParameterAbi abi)
{
    return abi == XL6_IR_PARAMETER_ABI_INOUT ||
           abi == XL6_IR_PARAMETER_ABI_OUT;
}

/* The canonical language place can differ from an ordinary extern's fixed C
 * text argument. Both SSA calls and prepared dynamic witnesses use this map. */
static const char* xl6IrCgenDirectPlaceSuffix(
    const XL6_IrModule* module, const XL6_IrCallTarget* target, size_t parameter)
{
    const XL6_IrType* type = xl6IrTypeGet(&module->types, target->parameterTypes[parameter]);
    return type != NULL && type->cAbi == XL6_IR_C_ABI_MANAGED_STRING &&
        target->parameterPhysicalAbis[parameter]!=XL6_IR_CALL_PARAMETER_PHYSICAL_TEXT_VIEW_BORROW &&
        (target->kind == XL6_IR_CALL_TARGET_EXTERN_C || target->kind == XL6_IR_CALL_TARGET_NATIVE_FACTORY) &&
        target->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_NONE ? ".Data" : "";
}

static const char* xl6IrCgenNativeSlotTypeExpr(XL6_IrNativeSlotAbi);
static const char* xl6IrCgenSequenceTransferAbiToken(XL6_IrRuntimeResourcePayloadAbi);
static int xl6IrCgenEmitNativeServices(XL6_Output* out,const XL6_IrCallTarget* target)
{
    const unsigned mask=target->nativeServicesRequired;
    const unsigned runtime=mask&~XL6_IR_CALL_NATIVE_SERVICE_EXECUTION_SOURCE_V1;
    /* Orthogonal service views keep their existing physical ABI. When both
     * are required, runtime services precede execution services; neither is
     * stored implicitly in an object or inferred from its class spelling. */
    if((mask&~(XL6_IR_CALL_NATIVE_SERVICE_EXECUTION_SOURCE_V1|
        XL6_IR_CALL_NATIVE_SERVICE_EXECUTOR_V1|XL6_IR_CALL_NATIVE_SERVICE_DEADLINE_V1))||
        (!runtime&&!(mask&XL6_IR_CALL_NATIVE_SERVICE_EXECUTION_SOURCE_V1))||
        (runtime&&runtime!=XL6_IR_CALL_NATIVE_SERVICE_EXECUTOR_V1&&runtime!=(XL6_IR_CALL_NATIVE_SERVICE_EXECUTOR_V1|
        XL6_IR_CALL_NATIVE_SERVICE_DEADLINE_V1)))return 0;
    if(runtime){
        xl6OutputPuts("(XL6_RuntimeServicesV1){ .executor = xlir_continuation_executor",out);
        if(runtime&XL6_IR_CALL_NATIVE_SERVICE_DEADLINE_V1)xl6OutputPuts(", .deadline = xlir_deadline_source",out);
        xl6OutputPuts(" }",out);
    }
    if(mask&XL6_IR_CALL_NATIVE_SERVICE_EXECUTION_SOURCE_V1){
        if(runtime)xl6OutputPuts(", ",out);
        xl6OutputPuts("(XL6_ExecutionServicesV1){ xlir_execution_source }",out);
    }
    return !xl6OutputHasFailed(out);
}

static int xl6IrCgenEmitNativeContext(XL6_Output* out,const XL6_IrModule* module,const XL6_IrCallTarget* target)
{
    if(xl6IrNativeContextIsClassCallback(target->nativeContextAbi)){
        XL6_IrNativeClassCallbackPlan plan={0};
        if(!xl6IrNativeClassCallbackPlanBuild(module,target,&plan))return 0;
        if(target->nativeContextAbi==XL6_IR_CALL_NATIVE_CONTEXT_CLASS_PREDICATE_V1){
            xl6OutputPuts("(XL6_NativeClassResultContextV1){{",out);
            xl6IrCgenEmitCStringLiteral(out,plan.argumentField->name);
            xl6OutputPrintf(out,", %lu, %s()}, %s, &xlir_native_result_schema_t%u}",
                (unsigned long)strlen(plan.argumentField->name),plan.argumentField->nativeHandlePolicyCName,
                module->abi.codeOwnerAbi==XL6_IR_MODULE_CODE_OWNER_BIND_BEFORE_INIT?
                    "(xlir_code_owner.size != 0 ? &xlir_code_owner : NULL)":"NULL",(unsigned)plan.argument);
            return !xl6OutputHasFailed(out);
        }
        const XL6_IrClassIdentityPlan* result=xl6IrClassIdentityPlanGet(module,plan.result);
        if(!result)return 0;
        xl6OutputPuts("(XL6_NativeClassCallbackContextV1){{{",out);
        xl6IrCgenEmitCStringLiteral(out,plan.argumentField->name);
        xl6OutputPrintf(out,", %lu, %s()}, %s, &xlir_native_result_schema_t%u}, {",
            (unsigned long)strlen(plan.argumentField->name),plan.argumentField->nativeHandlePolicyCName,
            module->abi.codeOwnerAbi==XL6_IR_MODULE_CODE_OWNER_BIND_BEFORE_INIT?
                "(xlir_code_owner.size != 0 ? &xlir_code_owner : NULL)":"NULL",(unsigned)plan.argument);
        xl6IrCgenEmitCStringLiteral(out,plan.resultField->name);
        xl6OutputPrintf(out,", %lu, %s()}, UINT64_C(0x%016llX)}",
            (unsigned long)strlen(plan.resultField->name),plan.resultField->nativeHandlePolicyCName,
            (unsigned long long)result->identity);
        return !xl6OutputHasFailed(out);
    }
    if(target->nativeContextAbi==XL6_IR_CALL_NATIVE_CONTEXT_NULLARY_VOID_ARRAY_V1){
        const XL6_IrType* array=xl6IrTypeGet(&module->types,target->nativeContextType);
        const XL6_IrType* callback=array&&array->paramCount==1&&array->params?xl6IrTypeGet(&module->types,array->params[0]):NULL;
        if(!array||!callback)return 0;
        xl6OutputPrintf(out,"(XL6_NullaryVoidArrayContextV1){0x%016llXULL, 0x%016llXULL}",
            (unsigned long long)array->typeValueId,(unsigned long long)callback->typeValueId);
        return !xl6OutputHasFailed(out);
    }
    if(target->nativeContextAbi==XL6_IR_CALL_NATIVE_CONTEXT_CLASS_RESULT_V1) {
        const XL6_IrClassField* field=xl6IrNativeClassResultContextField(module,target);
        if(!field||!field->nativeHandlePolicyCName)return 0;
        xl6OutputPuts("(XL6_NativeClassResultContextV1){{",out);
        xl6IrCgenEmitCStringLiteral(out,field->name);
        xl6OutputPrintf(out,", %lu, %s()}, %s, &xlir_native_result_schema_t%u}",
            (unsigned long)strlen(field->name),field->nativeHandlePolicyCName,
            module->abi.codeOwnerAbi==XL6_IR_MODULE_CODE_OWNER_BIND_BEFORE_INIT?
                "(xlir_code_owner.size != 0 ? &xlir_code_owner : NULL)":"NULL",(unsigned)target->nativeContextType);
        return !xl6OutputHasFailed(out);
    }
    if(target->nativeContextAbi==XL6_IR_CALL_NATIVE_CONTEXT_CLASS_FIELD_V1) {
        const XL6_IrClassField* field=xl6IrNativeClassContextField(module,target);
        if(!field || !field->nativeHandlePolicyCName)return 0;
        xl6OutputPuts("(XL6_NativeClassFieldContextV1){",out);
        xl6IrCgenEmitCStringLiteral(out,field->name);
        xl6OutputPrintf(out,", %lu, %s()}",(unsigned long)strlen(field->name),field->nativeHandlePolicyCName);
        return !xl6OutputHasFailed(out);
    }
    if(target->nativeContextAbi==XL6_IR_CALL_NATIVE_CONTEXT_CLASS_ARRAY_V1) {
        const XL6_IrClassField* field=xl6IrNativeClassArrayContextField(module,target);
        const XL6_IrType* owner=xl6IrTypeGet(&module->types,target->nativeContextType);
        const XL6_IrType* element=owner && owner->params ? xl6IrTypeGet(&module->types,owner->params[0]) : NULL;
        const char* slot=owner ? xl6IrCgenNativeSlotTypeExpr(owner->sequenceLayout.slotAbi) : NULL;
        if(!field || !element || !slot || !field->nativeHandlePolicyCName)return 0;
        xl6OutputPrintf(out,"(XL6_NativeClassArrayContextV1){{0x%016llXULL, 0x%016llXULL, 3, sizeof(xvalue*), %s}, ",
            (unsigned long long)owner->typeValueId,(unsigned long long)element->typeValueId,slot);
        xl6IrCgenEmitCStringLiteral(out,field->name);
        xl6OutputPrintf(out,", %lu, %s()}",(unsigned long)strlen(field->name),field->nativeHandlePolicyCName);
        return !xl6OutputHasFailed(out);
    }
    if(target->nativeContextAbi==XL6_IR_CALL_NATIVE_CONTEXT_CHANNEL_SCHEMA_V1) {
        XL6_IrTypeId schemaId=0;
        if(!xl6IrChannelConstructionRecipe(module,target->nativeContextType,&schemaId,NULL))return 0;
        const XL6_IrType* owner=xl6IrTypeGet(&module->types,target->nativeContextType);
        const XL6_IrType* schema=xl6IrTypeGet(&module->types,schemaId);
        const XL6_IrType* element=xl6IrTypeGet(&module->types,owner->params[0]);
        XL6_IrNativeCallValuePlan value={0};
        if (!xl6IrNativeCallValuePlanBuild(module,target,&value)) return 0;
        const char* type=xl6IrCgenNativeCallValueEncoded(&value)?"xvalue*":xl6IrCgenType(module,owner->params[0]);
        const char* slot=xl6IrCgenNativeSlotTypeExpr(schema->sequenceLayout.slotAbi);
        const char* transfer=xl6IrCgenSequenceTransferAbiToken(schema->sequenceLayout.transferAbi);
        if(!type || !slot || !transfer || !element)return 0;
        xl6OutputPrintf(out,"(XL6_SequenceLayoutV1){0x%016llXULL, 0x%016llXULL, %s, sizeof(%s), %s}",
            (unsigned long long)owner->typeValueId,(unsigned long long)element->typeValueId,transfer,type,slot);
        return !xl6OutputHasFailed(out);
    }
    if(target->nativeContextAbi!=XL6_IR_CALL_NATIVE_CONTEXT_FUTURE_VALUE_V1)return 0;
    XL6_IrNativeCallValuePlan value={0};
    if (!xl6IrNativeCallValuePlanBuild(module,target,&value)) return 0;
    const XL6_IrType* type=xl6IrTypeGet(&module->types,target->nativeContextType);
    const char* name=xl6IrCgenNativeCallValueEncoded(&value)?"xvalue*":
        type?xl6IrCgenType(module,target->nativeContextType):NULL;
    const char* kind=NULL;
    switch(target->nativeContextPayloadAbi) {
    case XL6_IR_ASYNC_RESULT_VOID:kind="XL6_FUTURE_VALUE_VOID";break;
    case XL6_IR_ASYNC_RESULT_COPY_BOOL:case XL6_IR_ASYNC_RESULT_COPY_I64:
    case XL6_IR_ASYNC_RESULT_COPY_U64:case XL6_IR_ASYNC_RESULT_COPY_TYPE_ID:
    case XL6_IR_ASYNC_RESULT_COPY_F64:case XL6_IR_ASYNC_RESULT_COPY_TAGGED:
    case XL6_IR_ASYNC_RESULT_COPY_F32:case XL6_IR_ASYNC_RESULT_COPY_TIME:
    case XL6_IR_ASYNC_RESULT_COPY_RAW_POINTER:case XL6_IR_ASYNC_RESULT_COPY_CHAR:
    case XL6_IR_ASYNC_RESULT_COPY_C_SCALAR:
    case XL6_IR_ASYNC_RESULT_COPY_UNION:
        kind="XL6_FUTURE_VALUE_TRIVIAL";break;
    case XL6_IR_ASYNC_RESULT_OWNED_STRING:kind="XL6_FUTURE_VALUE_STRING";break;
    case XL6_IR_ASYNC_RESULT_RETAINED_XVALUE:kind="XL6_FUTURE_VALUE_XVALUE";break;
    case XL6_IR_ASYNC_RESULT_RETAINED_ERROR:kind="XL6_FUTURE_VALUE_ERROR";break;
    case XL6_IR_ASYNC_RESULT_RETAINED_CLOSURE:kind="XL6_FUTURE_VALUE_CLOSURE";break;
    case XL6_IR_ASYNC_RESULT_RETAINED_FUTURE:kind="XL6_FUTURE_VALUE_FUTURE";break;
    case XL6_IR_ASYNC_RESULT_RETAINED_GENERATOR:kind="XL6_FUTURE_VALUE_GENERATOR";break;
    case XL6_IR_ASYNC_RESULT_OWNED_NATIVE_VALUE:kind="XL6_FUTURE_VALUE_NATIVE";break;
    default:return 0;
    }
    /* A void Future has a logical null TypeId but no material C value slot.
     * Its descriptor still carries identity; no C type name is required. */
    if(!type || !kind || (!name && target->nativeContextPayloadAbi!=XL6_IR_ASYNC_RESULT_VOID))return 0;
    xl6OutputPrintf(out,"(XL6_FutureValueProfileV1){ sizeof(XL6_FutureValueProfileV1), %s, ",kind);
    if(target->nativeContextPayloadAbi==XL6_IR_ASYNC_RESULT_VOID)xl6OutputPuts("0",out);
    else xl6OutputPrintf(out,"sizeof(%s)",name);
    xl6OutputPrintf(out,", 0x%016llXULL, ",(unsigned long long)type->typeValueId);
    if(target->nativeContextPayloadAbi==XL6_IR_ASYNC_RESULT_OWNED_NATIVE_VALUE) {
        const XL6_IrNativeValuePlan* native=xl6IrNativeValuePlanForType(type);
        if(!native || !native->captureProfileSymbol)return 0;
        xl6OutputPrintf(out,"%s()",native->captureProfileSymbol);
    } else xl6OutputPuts("NULL",out);
    xl6OutputPuts(" }",out);return !xl6OutputHasFailed(out);
}
