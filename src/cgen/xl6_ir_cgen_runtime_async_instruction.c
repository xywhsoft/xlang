/* Callable, task, Future aggregate and dynamic-call RuntimeOp emission. */
static int xl6IrCgenEmitAsyncRuntimeInstruction(
    XL6_Output* out, const XL6_IrModule* module,
    const XL6_IrInstruction* instruction, size_t instructionIndex,
    XL6_DiagList* diags)
{
    if ( instruction->runtimeOp == XL6_IR_RUNTIME_XVALUE_CALLABLE_FROM_CLOSURE ) {
                    if ( !xl6IrCgenRuntimeCallableFromClosureAbi(module, instruction) )
                        return xl6IrCgenRuntimeEmitDiag(diags, module, instruction->origin,
                            "XLIR C emitter runtime callable construction ABI is unresolved");
                    xl6OutputPrintf(out,
                        "    v%u = xlir_closure_to_xvalue_scalar(v%u, xlir_xcall_entry_t%u, 0x%016llXULL);\n",
                        (unsigned int)instruction->result,
                        (unsigned int)module->operands[instruction->firstOperand],
                        (unsigned int)instruction->calleeType,
                        (unsigned long long)xl6IrTypeGet(
                            &module->types,
                            instruction->runtimeIdentityType)->typeValueId);
                } else if ( instruction->runtimeOp ==
                            XL6_IR_RUNTIME_XVALUE_NULLABLE_CLOSURE_BOX ) {
                    if ( !xl6IrCgenRuntimeNullableClosureBoxAbi(module, instruction) )
                        return xl6IrCgenRuntimeEmitDiag(diags, module, instruction->origin,
                            "XLIR C emitter nullable closure dynamic box ABI is unresolved");
                    xl6OutputPrintf(out,
                        "    v%u = v%u != NULL ? xlir_closure_to_xvalue_scalar(v%u, xlir_xcall_entry_t%u, 0x%016llXULL) : xrtValueRetain(xrtValueNull());\n",
                        (unsigned int)instruction->result,
                        (unsigned int)module->operands[instruction->firstOperand],
                        (unsigned int)module->operands[instruction->firstOperand],
                        (unsigned int)instruction->calleeType,
                        (unsigned long long)xl6IrTypeGet(
                            &module->types,
                            instruction->runtimeIdentityType)->typeValueId);
                } else if ( instruction->runtimeOp ==
                             XL6_IR_RUNTIME_TASK_SPAWN_CLOSURE ) {
                    size_t argument;
                    if ( !xl6IrCgenRuntimeTaskSpawnAbi(module, instruction) )
                        return xl6IrCgenRuntimeEmitDiag(diags, module, instruction->origin,
                            "XLIR C emitter task spawn closure ABI is unresolved");
                    xl6OutputPrintf(out,
                        "    v%u = xlir_task_spawn_start_%lu(v%u",
                        (unsigned int)instruction->result,
                        (unsigned long)instructionIndex,
                        (unsigned int)module->operands[
                            instruction->firstOperand]);
                    for ( argument = 1;
                          argument < instruction->operandCount; ++argument )
                        xl6OutputPrintf(out, ", v%u",
                            (unsigned int)module->operands[
                                instruction->firstOperand + argument]);
                    xl6OutputPuts(");\n", out);
                } else if ( instruction->runtimeOp ==
                            XL6_IR_RUNTIME_FUTURE_CONTINUE_CLOSURE ) {
                    if ( !xl6IrCgenRuntimeFutureContinuationAbi(
                             module, instruction) )
                        return xl6IrCgenRuntimeEmitDiag(diags, module,
                            instruction->origin,
                            "XLIR C emitter Future continuation ABI is unresolved");
                    xl6OutputPrintf(out,
                        "    v%u = xlir_future_continue_start_%lu(v%u, v%u);\n",
                        (unsigned int)instruction->result,
                        (unsigned long)instructionIndex,
                        (unsigned int)module->operands[
                            instruction->firstOperand],
                        (unsigned int)module->operands[
                            instruction->firstOperand + 1]);
                } else if ( instruction->runtimeOp == XL6_IR_RUNTIME_FUTURE_CANCEL ) {
                    if ( !xl6IrCgenRuntimeFutureCancelAbi(module, instruction) )
                        return xl6IrCgenRuntimeEmitDiag(diags, module, instruction->origin,
                            "XLIR C emitter runtime future cancel ABI is unresolved");
                    xl6OutputPrintf(out, "    v%u = xlir_future_cancel(v%u);\n",
                                    (unsigned int)instruction->result,
                                    (unsigned int)module->operands[instruction->firstOperand]);
                } else if ( instruction->runtimeOp ==
                                XL6_IR_RUNTIME_FUTURE_ALL_XVALUES_ARRAY ||
                            instruction->runtimeOp ==
                                XL6_IR_RUNTIME_FUTURE_RACE_ARRAY ) {
                    if ( !xl6IrCgenRuntimeFutureAggregateArrayAbi(
                             module, instruction) )
                        return xl6IrCgenRuntimeEmitDiag(diags, module, instruction->origin,
                            "XLIR C emitter runtime Future all/race array ABI is unresolved");
                    if ( instruction->runtimeOp ==
                         XL6_IR_RUNTIME_FUTURE_ALL_XVALUES_ARRAY ) {
                        if ( instruction->asyncResultAbi ==
                             XL6_IR_ASYNC_RESULT_VOID )
                            xl6OutputPrintf(out,
                                "    v%u = xl6FutureAggregateAllArrayV2(v%u, NULL, NULL);\n",
                                (unsigned int)instruction->result,
                                (unsigned int)module->operands[
                                    instruction->firstOperand]);
                        else
                            xl6OutputPrintf(out,
                                "    v%u = xl6FutureAggregateAllArrayV2(v%u, xlir_future_payload_box_t%u, xlir_future_aggregate_owner);\n",
                                (unsigned int)instruction->result,
                                (unsigned int)module->operands[
                                    instruction->firstOperand],
                                (unsigned int)instruction->payloadType);
                    }
                    else
                        xl6OutputPrintf(out,
                            "    v%u = xl6FutureAggregateRaceArrayV2(v%u);\n",
                            (unsigned int)instruction->result,
                            (unsigned int)module->operands[instruction->firstOperand]);
                } else if ( instruction->runtimeOp ==
                            XL6_IR_RUNTIME_FUTURE_WHEN_ANY_INDEX_ARRAY ) {
                    if ( !xl6IrCgenRuntimeFutureWhenAnyIndexArrayAbi(
                             module, instruction) )
                        return xl6IrCgenRuntimeEmitDiag(diags, module, instruction->origin,
                            "XLIR C emitter runtime Future array aggregate ABI is unresolved");
                    xl6OutputPrintf(out,
                        "    v%u = xl6FutureAggregateWhenAnyIndexArrayV2(v%u);\n",
                        (unsigned int)instruction->result,
                        (unsigned int)module->operands[instruction->firstOperand]);
                } else if ( instruction->runtimeOp ==
                            XL6_IR_RUNTIME_FUTURE_ALL_XVALUES ||
                            instruction->runtimeOp == XL6_IR_RUNTIME_FUTURE_RACE ||
                            instruction->runtimeOp ==
                                XL6_IR_RUNTIME_FUTURE_WHEN_ANY_INDEX ) {
                    size_t futureIndex;
                    if ( instruction->runtimeOp ==
                             XL6_IR_RUNTIME_FUTURE_WHEN_ANY_INDEX
                            ? !xl6IrCgenRuntimeFutureWhenAnyIndexAbi(
                                  module, instruction)
                            : !xl6IrCgenRuntimeFutureAggregateAbi(
                                  module, instruction) )
                        return xl6IrCgenRuntimeEmitDiag(diags, module, instruction->origin,
                            "XLIR C emitter runtime Future aggregate ABI is unresolved");
                    xl6OutputPrintf(out, "    xfuture* fa%lu[%lu] = {",
                                    (unsigned long)instructionIndex,
                                    (unsigned long)instruction->operandCount);
                    for ( futureIndex = 0;
                          futureIndex < instruction->operandCount; ++futureIndex )
                        xl6OutputPrintf(out, "%sv%u", futureIndex != 0 ? ", " : "",
                            (unsigned int)module->operands[
                                instruction->firstOperand + futureIndex]);
                    xl6OutputPuts("};\n", out);
                    if ( instruction->runtimeOp ==
                         XL6_IR_RUNTIME_FUTURE_ALL_XVALUES ) {
                        if ( instruction->asyncResultAbi ==
                             XL6_IR_ASYNC_RESULT_VOID )
                            xl6OutputPrintf(out,
                                "    v%u = xl6FutureAggregateAllV2(fa%lu, %lu, NULL, NULL);\n",
                                (unsigned int)instruction->result,
                                (unsigned long)instructionIndex,
                                (unsigned long)instruction->operandCount);
                        else
                            xl6OutputPrintf(out,
                                "    v%u = xl6FutureAggregateAllV2(fa%lu, %lu, xlir_future_payload_box_t%u, xlir_future_aggregate_owner);\n",
                                (unsigned int)instruction->result,
                                (unsigned long)instructionIndex,
                                (unsigned long)instruction->operandCount,
                                (unsigned int)instruction->payloadType);
                    }
                    else if ( instruction->runtimeOp ==
                              XL6_IR_RUNTIME_FUTURE_RACE )
                        xl6OutputPrintf(out,
                            "    v%u = xl6FutureAggregateRaceV2(fa%lu, %lu);\n",
                            (unsigned int)instruction->result, (unsigned long)instructionIndex,
                            (unsigned long)instruction->operandCount);
                    else
                        xl6OutputPrintf(out,
                            "    v%u = xl6FutureAggregateWhenAnyIndexV2(fa%lu, %lu);\n",
                            (unsigned int)instruction->result, (unsigned long)instructionIndex,
                            (unsigned long)instruction->operandCount);
                } else if ( instruction->runtimeOp == XL6_IR_RUNTIME_XVALUE_DYNAMIC_CALL ||
                            instruction->runtimeOp ==
                                XL6_IR_RUNTIME_XVALUE_DYNAMIC_METHOD_CALL ) {
                    const XL6_IrDynamicCallSite* site;
                    size_t argument;
                    if ( !xl6IrCgenRuntimeDynamicCallAbi(module, instruction) )
                        return xl6IrCgenRuntimeEmitDiag(diags, module, instruction->origin,
                            "XLIR C emitter runtime dynamic call ABI is unresolved");
                    site = &module->dynamicCallSites[
                        instruction->dynamicCallSite];
                    if ( site->positionalCount != 0 ) {
                        xl6OutputPrintf(out, "    xvalue* da%lu[%lu] = {",
                                        (unsigned long)instructionIndex,
                                        (unsigned long)site->positionalCount);
                        for ( argument = 0; argument < site->positionalCount;
                              ++argument )
                            xl6OutputPrintf(out, "%sv%u", argument != 0 ? ", " : "",
                                (unsigned int)module->operands[
                                    instruction->firstOperand + 1u + argument]);
                        xl6OutputPuts("};\n", out);
                    }
                    if ( site->keywordCount != 0 ) {
                        xl6OutputPrintf(out,
                            "    xlir_string_view dkn%lu[%lu] = {",
                            (unsigned long)instructionIndex,
                            (unsigned long)site->keywordCount);
                        for ( argument = 0; argument < site->keywordCount;
                              ++argument ) {
                            const XL6_IrDynamicCallArgument* keyword =
                                &module->dynamicCallArguments[
                                    site->firstArgument +
                                    site->positionalCount + argument];
                            xl6OutputPrintf(out, "%sxrtStrView(\"%s\")",
                                argument != 0 ? ", " : "", keyword->name);
                        }
                        xl6OutputPuts("};\n", out);
                        xl6OutputPrintf(out,
                            "    xvalue* dkv%lu[%lu] = {",
                            (unsigned long)instructionIndex,
                            (unsigned long)site->keywordCount);
                        for ( argument = 0; argument < site->keywordCount;
                              ++argument )
                            xl6OutputPrintf(out, "%sv%u",
                                argument != 0 ? ", " : "",
                                (unsigned int)module->operands[
                                    instruction->firstOperand + 1u +
                                    site->positionalCount + argument]);
                        xl6OutputPuts("};\n", out);
                    }
                    int product=site->resultAbi==XL6_IR_DYNAMIC_CALL_RESULT_OWNED_PRODUCT;
                    if(product) {
                        const XL6_IrType* resultType=xl6IrTypeGet(&module->types,site->resultType);
                        xl6OutputPrintf(out,"    v%u = (%s){0};\n",(unsigned)instruction->result,xl6IrCgenType(module,site->resultType));
                        xl6OutputPrintf(out,"    xvalue** dpo%lu[%lu] = {",(unsigned long)instructionIndex,(unsigned long)resultType->paramCount);
                        for(size_t field=0;field<resultType->paramCount;++field)
                            xl6OutputPrintf(out,"%s&v%u.e%lu",field?", ":"",(unsigned)instruction->result,(unsigned long)field);
                        xl6OutputPuts("};\n",out);
                        xl6OutputPrintf(out,"    bool projection_ok_%u = ",(unsigned)instruction->result);
                    } else xl6OutputPrintf(out, "    v%u = ",(unsigned int)instruction->result);
                    int method=instruction->runtimeOp==XL6_IR_RUNTIME_XVALUE_DYNAMIC_METHOD_CALL && site->kind==XL6_IR_DYNAMIC_CALL_METHOD;
                    if(method)xl6OutputPuts(product?"xl6DynamicDispatchProductTakeV1(":"xl6DynamicDispatchFirstTakeV1(",out);
                    else if ( instruction->runtimeOp == XL6_IR_RUNTIME_XVALUE_DYNAMIC_METHOD_CALL )
                        xl6OutputPrintf(out,
                            "xlir_dynamic_method_call_d%lu(",
                            (unsigned long)instruction->dynamicCallSite);
                    else if(product) xl6OutputPuts("xl6DynamicFunctionProductTakeV1(",out);
                    else xl6OutputPuts("xlir_xvalue_dynamic_call_owned(", out);
                    xl6OutputPrintf(out, "v%u, ",
                        (unsigned int)module->operands[
                            instruction->firstOperand]);
                    if(method)xl6OutputPrintf(out,"xlir_dynamic_method_vector_call_d%lu, ",(unsigned long)instruction->dynamicCallSite);
                    xl6OutputPrintf(out,"%lu, ",(unsigned long)site->positionalCount);
                    if ( site->positionalCount != 0 )
                        xl6OutputPrintf(out, "da%lu", (unsigned long)instructionIndex);
                    else xl6OutputPuts("NULL", out);
                    xl6OutputPrintf(out, ", %lu, ",
                        (unsigned long)site->keywordCount);
                    if ( site->keywordCount != 0 )
                        xl6OutputPrintf(out, "dkn%lu, dkv%lu",
                            (unsigned long)instructionIndex, (unsigned long)instructionIndex);
                    else xl6OutputPuts("NULL, NULL", out);
                    if(product)
                        xl6OutputPrintf(out,", %lu, dpo%lu",(unsigned long)xl6IrTypeGet(&module->types,site->resultType)->paramCount,(unsigned long)instructionIndex);
                    else if (instruction->runtimeOp == XL6_IR_RUNTIME_XVALUE_DYNAMIC_CALL)
                        xl6OutputPuts(site->resultAbi == XL6_IR_DYNAMIC_CALL_RESULT_DISCARD_TO_OWNED_UNIT
                            ? ", true" : ", false", out);
                    xl6OutputPuts(");\n", out);
                } else return 0;
    return 1;
}

#include "src/cgen/xl6_ir_cgen_local_stream.c"

static int xl6IrCgenEmitNativeArrayWrite(XL6_Output* out,const XL6_IrModule* module,
    const XL6_IrInstruction* instruction)
{
    bool set=instruction->runtimeOp==XL6_IR_RUNTIME_XVALUE_ARRAY_SET_I64_NEW;
    const XL6_IrValueId* args=&module->operands[instruction->firstOperand];
    const XL6_IrInstruction* box=xl6IrCgenValueDefinition(module,args[set ? 2 : 1],NULL);
    const XL6_IrInstruction* receiver=xl6IrCgenValueDefinition(module,args[0],NULL);
    const XL6_IrType* array=xl6IrTypeGet(&module->types,receiver->type);
    const XL6_IrType* element=xl6IrTypeGet(&module->types,array->sequenceLayout.elementType);
    xl6OutputPrintf(out,"    v%u = %s(v%u, 0x%016llXULL, 0x%016llXULL, 1, sizeof(int64_t), xrtTypeInt64(), ",
        (unsigned)instruction->result,set ? "xl6ArraySetV1" : "xl6ArrayPushV1",(unsigned)args[0],
        (unsigned long long)array->typeValueId,(unsigned long long)element->typeValueId);
    if (set) xl6OutputPrintf(out,"v%u, ",(unsigned)args[1]);
    xl6OutputPrintf(out,"&v%u);\n",(unsigned)module->operands[box->firstOperand]);
    return !xl6OutputHasFailed(out);
}

/* xrtTypeInt64 has an unrestricted domain and zero default. All operations
 * here keep the original error test and foreign scope, including the
 * portable path and resumption after a pending cleanup. */
static int xl6IrCgenEmitLocalI64Operation(XL6_Output* out,const XL6_IrModule* module,
    const XL6_IrInstruction* ins)
{
    unsigned result=ins->result;
    const XL6_IrValueId* args=module->operands+ins->firstOperand;
    unsigned array=args[0];
    switch (ins->runtimeOp) {
    case XL6_IR_RUNTIME_XVALUE_TYPED_COLLECTION_METHOD:
        if (ins->typedCollectionOp!=XL6_IR_TYPED_COLLECTION_CAPACITY) {
            unsigned n=args[1];
            xl6OutputPrintf(out,
                "    if (v%u<0 || (uint64_t)v%u>SIZE_MAX) { xrtSetErrorKind(XERR_RANGE); v%u=false; }\n"
                "    else { v%u=%s(v%u,(size_t)v%u);\n"
                "      if (!v%u && !xrtGetError()) xrtSetErrorKind(XERR_MEMORY); }\n",
                n,n,result,result,ins->typedCollectionOp==XL6_IR_TYPED_COLLECTION_RESIZE ?
                "xrtTypedArrayResize" : "xrtTypedArrayReserve",array,n,result);
            break;
        }
        /* fall through */
    case XL6_IR_RUNTIME_XVALUE_COUNT:
        xl6OutputPrintf(out,
            "    { size_t n=%s(v%u);\n"
            "      if (n>INT64_MAX) { xrtSetErrorKind(XERR_RANGE); v%u=0; } else v%u=(int64_t)n; }\n",
            ins->runtimeOp==XL6_IR_RUNTIME_XVALUE_COUNT ? "xrtTypedArrayCount" : "xrtTypedArrayCapacity",
            array,result,result);
        break;
    case XL6_IR_RUNTIME_XVALUE_ARRAY_APPEND_NEW: {
        const XL6_IrInstruction* box=xl6IrCgenValueDefinition(module,args[1],NULL);
        xl6OutputPrintf(out,
            "    v%u=xrtTypedArrayPush(v%u,&v%u);\n"
            "    if (!v%u && !xrtGetError()) xrtSetErrorKind(XERR_MEMORY);\n",
            result,array,(unsigned)module->operands[box->firstOperand],result);
        break;
    }
    case XL6_IR_RUNTIME_XVALUE_ARRAY_SET_I64_NEW: {
        const XL6_IrInstruction* box=xl6IrCgenValueDefinition(module,args[2],NULL);
        xl6OutputPrintf(out,
            "    { size_t at; v%u=xl6ArrayIndexV1(v%u,xrtTypedArrayCount(v%u),false,&at);\n"
            "      if (v%u) { int64_t* items=(int64_t*)xrtTypedArrayData(v%u);\n"
            "        if (items) items[at]=v%u;\n"
            "        else { if (!xrtGetError()) xrtSetErrorKind(XERR_STATE); v%u=false; } } }\n",
            result,(unsigned)args[1],array,result,array,(unsigned)module->operands[box->firstOperand],result);
        break;
    }
    case XL6_IR_RUNTIME_XVALUE_ARRAY_AT_I64_INTEGER: {
        /* Only the snapshot cursor has a proven nonnegative ordinal. */
        const XL6_IrInstruction* load=xl6IrCgenValueDefinition(module,array,NULL);
        const XL6_IrStorage* slot=load ? xl6IrCgenStorageGet(module,load->targetSymbol) : NULL;
        if (slot && xl6IrCgenActiveValues->arraySlots[slot-module->storages].borrowedSnapshot)
            xl6OutputPrintf(out,
                "    { const int64_t* p=(const int64_t*)xrtTypedArrayConstGet(v%u,(size_t)v%u);\n",
                array,(unsigned)args[1]);
        else xl6OutputPrintf(out,
            "    { size_t at; const int64_t* p=xl6ArrayIndexV1(v%u,xrtTypedArrayCount(v%u),false,&at)\n"
            "          ? (const int64_t*)xrtTypedArrayConstGet(v%u,at) : NULL;\n",
            (unsigned)args[1],array,array);
        xl6OutputPrintf(out,
            "      if (!p && !xrtGetError()) xrtSetErrorKind(XERR_STATE);\n"
            "      v%u=p ? *p : 0; }\n",result);
        break;
    }
    default: return 0;
    }
    return !xl6OutputHasFailed(out);
}

static int xl6IrCgenEmitRawRuntimeCallInstruction(
    XL6_Output* out, const XL6_IrModule* module,
    const XL6_IrInstruction* instruction, size_t instructionIndex,
    XL6_DiagList* diags)
{
    if (instruction->runtimeOp==XL6_IR_RUNTIME_ARRAY_CREATE) {
        const XL6_IrCgenValueSite* site=xl6IrCgenValueSite(module,instruction->result);
        if (site && site->localI64Array) {
            xl6OutputPrintf(out,"    v%u=xrtTypedArrayCreate(xrtTypeInt64());\n"
                "    if (!v%u && !xrtGetError()) xrtSetErrorKind(XERR_MEMORY);\n",
                (unsigned)instruction->result,(unsigned)instruction->result);
            return !xl6OutputHasFailed(out);
        }
    }
    if (instruction->operandCount) {
        const XL6_IrCgenValueSite* input=xl6IrCgenValueSite(module,module->operands[instruction->firstOperand]);
        if (input && input->localI64Array) return xl6IrCgenEmitLocalI64Operation(out,module,instruction);
    }
    if (instruction->runtimeOp==XL6_IR_RUNTIME_XVALUE_ARRAY_APPEND_NEW ||
        instruction->runtimeOp==XL6_IR_RUNTIME_XVALUE_ARRAY_SET_I64_NEW) {
        const XL6_IrCgenValueSite* site=xl6IrCgenValueSite(module,instruction->result);
        if (site && site->nativeArrayWrite) return xl6IrCgenEmitNativeArrayWrite(out,module,instruction);
    }
    if (xl6IrRuntimeOpIsLocalOwner(instruction->runtimeOp))
        return xl6IrCgenEmitLocalStream(out, module, instruction, instructionIndex);
    int nativeSequence=xl6IrCgenNativeSequenceInstruction(out,module,instruction);
    if(nativeSequence)return nativeSequence>0;
    int emitted = xl6IrCgenEmitScalarRuntimeInstruction(
        out, module, instruction, diags);
    if ( emitted < 0 ) return 0;
    if ( emitted > 0 ) return 1;
    emitted = xl6IrCgenEmitCollectionRuntimeInstruction(
        out, module, instruction, diags);
    if ( emitted < 0 ) return 0;
    if ( emitted > 0 ) return 1;
    emitted = xl6IrCgenEmitAsyncRuntimeInstruction(
        out, module, instruction, instructionIndex, diags);
    if ( emitted < 0 ) return 0;
    if ( emitted > 0 ) return 1;
    return xl6IrCgenDiag(diags, module, instruction->origin,
        "XLIR C emitter runtime operation ABI is unresolved");
}

/* The IR fixes which RuntimeOps can invoke language callbacks. Their native
 * result (including true/false) never substitutes for that callback outcome. */
static int xl6IrCgenEmitRuntimeCallWithOutcome(
    XL6_Output* out, const XL6_IrModule* module,
    const XL6_IrInstruction* instruction, size_t instructionIndex,
    bool scoped, XL6_DiagList* diags)
{
    const bool createsOwner = scoped && instruction->runtimeOp == XL6_IR_RUNTIME_LOCAL_LEAF_CREATE;
    const XL6_IrType* type = createsOwner ? xl6IrTypeGet(&module->types, instruction->type) : NULL;
    const bool canSkipCall = createsOwner || (scoped &&
        (instruction->runtimeOp == XL6_IR_RUNTIME_LOCAL_LEAF_READ ||
         instruction->runtimeOp == XL6_IR_RUNTIME_LOCAL_STREAM_READ_SPAN));
    if (scoped) {
        /* Scope setup can fail before a local constructor or borrowed call
         * without skipping any consumption of its inputs. */
        xl6OutputPrintf(out, canSkipCall
            ? "    xl6_foreign_error_scope fs%lu = {0};\n    if (xl6ForeignCallBegin(&fs%lu)) {\n"
            : "    xl6_foreign_error_scope fs%lu = {0};\n    if (!xl6ForeignCallBegin(&fs%lu)) abort();\n",
            (unsigned long)instructionIndex, (unsigned long)instructionIndex);
    }
    if (!xl6IrCgenEmitRawRuntimeCallInstruction(out, module, instruction, instructionIndex, diags)) return 0;
    if (scoped) xl6OutputPrintf(out, "    fr%lu = xl6ForeignCallEnd(&fs%lu);\n",
        (unsigned long)instructionIndex, (unsigned long)instructionIndex);
    if (type && !xl6IrLocalOwnerIsPod(type->kind)) {
        const char* destroy = xl6IrCgenStorageReleaseFunction(type);
        if (!destroy) return 0;
        xl6OutputPrintf(out, "    if (v%u && !fr%lu.ok) { %s(v%u); v%u = NULL; }\n",
            instruction->result, (unsigned long)instructionIndex, destroy, instruction->result, instruction->result);
    }
    if (canSkipCall) {
        const char* type = xl6IrCgenType(module, instruction->type);
        if (!type) return 0;
        xl6OutputPrintf(out,
            "    } else { v%u = (%s){0}; fr%lu = (xl6_foreign_error_result){false, xrtTakeError()}; }\n",
            (unsigned)instruction->result, type, (unsigned long)instructionIndex);
    }
    return !xl6OutputHasFailed(out);
}

static int xl6IrCgenEmitRuntimeCallInstruction(
    XL6_Output* out, const XL6_IrModule* module,
    const XL6_IrInstruction* instruction, size_t instructionIndex,
    XL6_DiagList* diags,const XL6_IrStorage* textOwner)
{
    bool scoped=xl6IrCallErrorPhysicalUsesForeignScope(xl6IrCallInstructionErrorPhysicalAbi(module,instruction));
    /* Only the synchronous owner analysis can offer a disposable text
     * temporary. Preserve it for ordinary unwind if boxing fails. */
    if (textOwner && !scoped && instruction->runtimeOp==XL6_IR_RUNTIME_XVALUE_STRING_COPY &&
        xl6IrCgenSharedXValueRuntimeAbi(module,instruction)) {
        unsigned slot=textOwner->symbol;
        xl6OutputPrintf(out,"    { str moved_text=(str)s%u.Data;\n"
            "      v%u=xrtValueStringTakeTerminated(&moved_text,s%u.Size);\n"
            "      if (v%u) s%u=(xlir_string){0}; }\n",slot,(unsigned)instruction->result,
            slot,(unsigned)instruction->result,slot);
        return !xl6OutputHasFailed(out);
    }
    if (scoped) xl6OutputPrintf(out,"    xl6_foreign_error_result fr%zu;\n",instructionIndex);
    return xl6IrCgenEmitRuntimeCallWithOutcome(out,module,instruction,instructionIndex,scoped,diags);
}
