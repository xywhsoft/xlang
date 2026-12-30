/* Dispatch one verified synchronous XLIR instruction.  RuntimeOp families are
 * delegated to closed domain emitters rather than recovered from source AST. */
/* Prove the zero-based unit progression from the lowered stores, guard
 * and latch. Explicit zero and unit arguments can produce the same loop. */
static const XL6_IrInstruction* xl6IrCgenUnitRangeLimitForValue(const XL6_IrModule* module,
    const XL6_IrFunction* function,const XL6_IrInstruction* access,size_t index,
    const XL6_IrInstruction* receiver,XL6_IrValueId subscriptValue)
{
    size_t subscriptIndex;
    const XL6_IrInstruction* subscript=xl6IrCgenValueDefinition(module,subscriptValue,&subscriptIndex);
    const XL6_IrCgenValueSite* site=xl6IrCgenValueSite(module,subscriptValue);
    if (!subscript || subscript->kind!=XL6_IR_INSTR_LOAD || !site || site->reassigned ||
        !xl6IrCgenDirectScalarSlot(module,function,subscript)) return NULL;
    size_t bodyId=function->firstBlock;
    size_t blockEnd=bodyId+function->blockCount;
    while (bodyId<blockEnd) {
        const XL6_IrBlock* block=&module->blocks[bodyId];
        if (index>=block->firstInstruction && index-block->firstInstruction<block->instructionCount) break;
        ++bodyId;
    }
    if (bodyId==blockEnd || bodyId==function->firstBlock) return NULL;
    const XL6_IrBlock* body=&module->blocks[bodyId];
    const XL6_IrInstruction* cursor=&module->instructions[body->firstInstruction];
    const XL6_IrInstruction* binding=cursor+1;
    if (index-body->firstInstruction<2 || subscriptIndex<body->firstInstruction+2 || subscriptIndex>=index ||
        receiver<binding+1 || receiver>=access || cursor->kind!=XL6_IR_INSTR_LOAD ||
        !xl6IrCgenDirectScalarStore(module,function,binding) || binding->targetSymbol!=subscript->targetSymbol ||
        module->operands[binding->firstOperand]!=cursor->result) return NULL;
    const XL6_IrStorage* indexSlot=xl6IrCgenStorageGet(module,binding->targetSymbol);
    const XL6_IrType* type=xl6IrTypeGet(&module->types,binding->type);
    XL6_IrCgenValueIndex* table=xl6IrCgenActiveValues;
    if (!type || type->cAbi!=XL6_IR_C_ABI_I64 || !xl6IrCgenScalarType(module,binding->type) ||
        cursor->type!=binding->type || indexSlot->kind!=XL6_IR_STORAGE_LOCAL ||
        !xl6IrCgenIndexBorrowSlots(module,table) || table->borrowSlots[indexSlot-module->storages].mayAlias)
        return NULL;

    const XL6_IrBlock* positive=&module->blocks[bodyId-1];
    if (positive->instructionCount!=4) return NULL;
    const XL6_IrInstruction* guard=&module->instructions[positive->firstInstruction];
    XL6_IrBlockId target=(XL6_IrBlockId)(bodyId+1);
    XL6_IrBlockId header=(XL6_IrBlockId)bodyId;
    if (guard[0].kind!=XL6_IR_INSTR_LOAD || guard[0].targetSymbol!=cursor->targetSymbol ||
        guard[1].kind!=XL6_IR_INSTR_LOAD || guard[2].kind!=XL6_IR_INSTR_BINARY ||
        guard[2].opcode!=XL6_IR_OPCODE_LT || guard[2].operandCount!=2 ||
        module->operands[guard[2].firstOperand]!=guard[0].result ||
        module->operands[guard[2].firstOperand+1]!=guard[1].result ||
        guard[3].kind!=XL6_IR_INSTR_BRANCH || guard[3].trueTarget!=target ||
        guard[3].operandCount!=1 || module->operands[guard[3].firstOperand]!=guard[2].result ||
        guard[3].origin!=binding->origin || guard[3].falseTarget==target ||
        function->entryBlock==target || function->entryBlock==header ||
        guard[0].targetSymbol==guard[1].targetSymbol) return NULL;
    for (unsigned k=0;k<2;++k) {
        const XL6_IrStorage* slot=xl6IrCgenStorageGet(module,guard[k].targetSymbol);
        if (guard[k].type!=binding->type || !xl6IrCgenDirectScalarSlot(module,function,&guard[k]) ||
            slot->kind!=XL6_IR_STORAGE_TEMPORARY || table->borrowSlots[slot-module->storages].mayAlias)
            return NULL;
    }

    const XL6_IrInstruction* first=module->instructions+function->firstInstruction;
    const XL6_IrInstruction* end=first+function->instructionCount;
    const XL6_IrInstruction* publish=NULL;
    const XL6_IrInstruction* advance=NULL;
    size_t cursorWrites=0,headerEdges=0;
    for (const XL6_IrInstruction* ins=first;ins<end;++ins) {
        if ((ins->trueTarget==target || ins->falseTarget==target) && ins!=&guard[3]) return NULL;
        if (ins->trueTarget==header || ins->falseTarget==header) ++headerEdges;
        if (ins->targetSymbol==indexSlot->symbol && ins!=binding &&
            ins->kind!=XL6_IR_INSTR_LOAD) return NULL;
        if (ins->targetSymbol==cursor->targetSymbol && ins->kind!=XL6_IR_INSTR_LOAD) {
            if (ins->kind!=XL6_IR_INSTR_STORE || ins->operandCount!=1 || ins->origin!=binding->origin) return NULL;
            ++cursorWrites;
            if (ins+1<end && ins[1].kind==XL6_IR_INSTR_JUMP && ins[1].trueTarget==header) advance=ins;
        }
        if (ins->targetSymbol==guard[1].targetSymbol && ins->kind!=XL6_IR_INSTR_LOAD) {
            if (publish || ins->kind!=XL6_IR_INSTR_STORE || ins->origin!=binding->origin ||
                ins->operandCount!=1) return NULL;
            publish=ins;
        }
    }
    if (headerEdges!=2 || cursorWrites!=2 || !advance || advance-first<2 || !publish || publish<=first ||
        publish+1>=guard || publish[-1].kind!=XL6_IR_INSTR_STORE ||
        publish[-1].targetSymbol!=cursor->targetSymbol || publish[-1].operandCount!=1 ||
        publish[1].kind!=XL6_IR_INSTR_JUMP || publish[1].trueTarget!=header) return NULL;
    const XL6_IrInstruction* zero=xl6IrCgenValueDefinition(module,module->operands[publish[-1].firstOperand],NULL);
    const XL6_IrInstruction* next=xl6IrCgenValueDefinition(module,module->operands[advance->firstOperand],NULL);
    if (!zero || zero->kind!=XL6_IR_INSTR_CONST || !zero->immediateText || strcmp(zero->immediateText,"0LL") ||
        next!=advance-1 || next->kind!=XL6_IR_INSTR_BINARY || next->opcode!=XL6_IR_OPCODE_ADD || next->operandCount!=2)
        return NULL;
    const XL6_IrInstruction* current=xl6IrCgenValueDefinition(module,module->operands[next->firstOperand],NULL);
    const XL6_IrInstruction* one=xl6IrCgenValueDefinition(module,module->operands[next->firstOperand+1],NULL);
    if (current!=advance-2 || current->kind!=XL6_IR_INSTR_LOAD || current->targetSymbol!=cursor->targetSymbol ||
        !one || one->kind!=XL6_IR_INSTR_CONST || !one->immediateText || strcmp(one->immediateText,"1LL")) return NULL;
    const XL6_IrInstruction* chain[]={zero,one,current,next,cursor,guard,guard+1,guard+2};
    for (size_t i=0;i<sizeof(chain)/sizeof(chain[0]);++i) {
        const XL6_IrCgenValueSite* def=xl6IrCgenValueSite(module,chain[i]->result);
        if (!def || def->reassigned || def->definition!=(size_t)(chain[i]-module->instructions)+1) return NULL;
    }
    if (zero->type!=binding->type || one->type!=binding->type ||
        current->type!=binding->type || next->type!=binding->type) return NULL;
    XL6_IrValueId limit=module->operands[publish->firstOperand];
    const XL6_IrCgenValueSite* value=xl6IrCgenValueSite(module,limit);
    return value && !value->reassigned ? xl6IrCgenValueDefinition(module,limit,NULL) : NULL;
}

static const XL6_IrInstruction* xl6IrCgenUnitRangeLimit(const XL6_IrModule* module,
    const XL6_IrFunction* function,const XL6_IrInstruction* access,size_t index,
    const XL6_IrInstruction* receiver)
{
    return xl6IrCgenUnitRangeLimitForValue(module,function,access,index,receiver,
        module->operands[access->firstOperand+1]);
}

static bool xl6IrCgenRawBytesRangeIndex(const XL6_IrModule* module,const XL6_IrFunction* function,
    const XL6_IrInstruction* access,size_t index,const XL6_IrInstruction* bytes,
    const XL6_IrLocalForeignPlan* plan,XL6_IrValueId* snapshot)
{
    if (access->runtimeOp!=XL6_IR_RUNTIME_BYTES_AT || access->operandCount!=2 ||
        !bytes || bytes->kind!=XL6_IR_INSTR_LOAD) return false;
    const XL6_IrStorage* bytesSlot=xl6IrCgenStorageGet(module,bytes->targetSymbol);
    if (!bytesSlot || !xl6IrLocalForeignStorage(plan,bytesSlot-module->storages)) return false;
    const XL6_IrInstruction* length=xl6IrCgenUnitRangeLimit(module,function,access,index,bytes);
    if (!length || length->kind!=XL6_IR_INSTR_RUNTIME_CALL ||
        length->runtimeOp!=XL6_IR_RUNTIME_BYTES_LENGTH || length->operandCount!=1) return false;
    size_t lengthIndex;
    const XL6_IrInstruction* source=xl6IrCgenValueDefinition(module,module->operands[length->firstOperand],&lengthIndex);
    if (!source || source->kind!=XL6_IR_INSTR_LOAD || source->targetSymbol!=bytesSlot->symbol) return false;
    /* The snapshot's buffer must still be the one indexed in the body. */
    size_t end=function->firstInstruction+function->instructionCount;
    for (size_t i=function->firstInstruction;i<end;++i) {
        const XL6_IrInstruction* ins=&module->instructions[i];
        if (ins->targetSymbol==bytesSlot->symbol &&
            ins->kind!=XL6_IR_INSTR_LOAD && ins->kind!=XL6_IR_INSTR_RELEASE &&
            (ins->kind!=XL6_IR_INSTR_STORE || i>lengthIndex)) return false;
    }
    if (snapshot) *snapshot=source->result;
    return true;
}

static bool xl6IrCgenStackArrayRangeIndex(const XL6_IrModule* module,const XL6_IrFunction* function,
    const XL6_IrInstruction* read,const XL6_IrCgenValueSite* array)
{
    const XL6_IrInstruction* receiver=xl6IrCgenValueDefinition(module,module->operands[read->firstOperand],NULL);
    if (!receiver || receiver->kind!=XL6_IR_INSTR_LOAD) return false;
    const XL6_IrInstruction* length=xl6IrCgenUnitRangeLimit(module,function,read,
        (size_t)(read-module->instructions),receiver);
    if (!length) return false;
    const XL6_IrCgenValueSite* bound=xl6IrCgenValueSite(module,length->result);
    return bound && bound->stackArrayOp==XL6_STACK_ARRAY_CHECKED_COUNT && bound->arrayView==array->arrayView;
}

static void xl6IrCgenEmitLeafCleanupBranch(XL6_Output* out,const XL6_IrInstruction* test,
    XL6_IrBlockId following,bool readHead)
{
    if (test->trueTarget==following)
        xl6OutputPrintf(out,"    if (!%s()) goto b%u;\n",
            readHead ? "xlir_complete_leaf_cleanup" : "xl6ErrorScopeCompleteLeafCleanupV1",
            (unsigned)test->falseTarget);
    else {
        if (readHead)
            xl6OutputPrintf(out,"    xlir_jump_if_leaf_cleanup_empty(b%u);\n",(unsigned)test->trueTarget);
        xl6OutputPrintf(out,"    if (xl6ErrorScopeCompleteLeafCleanupV1()) goto b%u;",(unsigned)test->trueTarget);
        if (test->falseTarget!=following)
            xl6OutputPrintf(out," else goto b%u;",(unsigned)test->falseTarget);
        xl6OutputPuts("\n",out);
    }
}

static void xl6IrCgenEmitStackArrayIndexTest(XL6_Output* out,const XL6_IrModule* module,
    const XL6_IrFunction* function,const XL6_IrInstruction* read,const XL6_IrInstruction* test,
    const XL6_IrCgenValueSite* array)
{
    unsigned length=array->stackArrayIndex;
    unsigned value=read->result;
    if (xl6IrCgenStackArrayRangeIndex(module,function,read,array)) {
        xl6OutputPrintf(out,"    v%u=stack_array_%u[(size_t)",value,(unsigned)array->arrayView);
        xl6IrCgenPutScalarValue(out,module,module->operands[read->firstOperand+1]);
        xl6OutputPuts("];\n",out);
        xl6IrCgenEmitLeafCleanupBranch(out,test,0,true);
        return;
    }
    xl6OutputPuts("    { int64_t stack_index=",out);
    xl6IrCgenPutScalarValue(out,module,module->operands[read->firstOperand+1]);
    xl6OutputPrintf(out,";\n      if (stack_index<0) stack_index+=%u;\n"
        "      if (stack_index<0 || stack_index>=%u) {\n"
        "        xl6_foreign_error_scope errors={0};\n"
        "        if (!xl6ForeignCallBegin(&errors)) abort();\n"
        "        xrtSetErrorKind(XERR_RANGE);\n"
        "        if (!xrtGetError()) xrtSetErrorKind(XERR_STATE);\n"
        "        xl6_foreign_error_result range_error=xl6ForeignCallEnd(&errors);\n"
        "        if (!range_error.ok) { xrtSetErrorTake(range_error.error); goto b%u; }\n"
        "        v%u=0; goto b%u;\n"
        "      }\n      v%u=stack_array_%u[(size_t)stack_index]; }\n",
        length,length,(unsigned)test->falseTarget,value,(unsigned)test->trueTarget,
        value,(unsigned)array->arrayView);
    xl6IrCgenEmitLeafCleanupBranch(out,test,0,true);
}

#include "src/cgen/xl6_ir_cgen_byte_loop.c"

static int xl6IrCgenEmitInstruction(
    XL6_Output* out, const XL6_IrModule* module,
    const XL6_IrFunction* function, const XL6_IrInstruction* instruction,
    const XL6_IrClosureTarget* closure,
    size_t instructionIndex, XL6_DiagList* diags,bool readLoop,XL6_IrBlockId leafSuccess,
    const XL6_IrLocalForeignPlan* plan,bool shortTextViews,unsigned localTransfers)
{
    if (localTransfers&XL6_CGEN_LOCAL_NAMED_CALL) {
        if (xl6IrCgenClosureType(module,instruction->type)) return 1;
        if (instruction->kind==XL6_IR_INSTR_CLOSURE_CALL) {
            XL6_IrInstruction call=xl6IrCgenNamedCall(module,instruction);
            return xl6IrCgenEmitDirectCall(out,module,&call,instructionIndex,diags,
                "XLIR local named call ABI is unresolved",XL6_CGEN_VIEW_CHECKED,false,0);
        }
    }
    const XL6_IrCgenTextValue* textValue=xl6IrCgenTextValue(module,instruction->result);
    if (textValue) return xl6IrCgenEmitTextValue(out,module,instruction,textValue);
    const XL6_IrCgenValueSite* site=xl6IrCgenValueSite(module,instruction->result);
    if (site && site->directSync && instruction->kind==XL6_IR_INSTR_CLOSURE_MAKE) {
        xl6OutputPrintf(out,"    v%u = NULL;\n",(unsigned)instruction->result);
        return !xl6OutputHasFailed(out);
    }
    if (site && (site->scalarDepth || site->borrowedXvalueRetain || site->unusedByteLoopLoad)) return 1;
    if (site && site->stackArrayOp)
        return xl6IrCgenEmitStackArrayValue(out,module,instruction,site);
    if (site && site->retainArraySnapshot) {
        xl6OutputPrintf(out,site->localI64Array ? "    v%u = v%u;\n" : "    v%u = xrtValueRetain(v%u);\n",
            (unsigned)instruction->result,(unsigned)module->operands[instruction->firstOperand]);
        return !xl6OutputHasFailed(out);
    }
    XL6_IrValueId byteView=instruction->runtimeOp==XL6_IR_RUNTIME_BYTES_LENGTH ||
        instruction->runtimeOp==XL6_IR_RUNTIME_BYTES_AT
        ? xl6IrCgenManagedByteLoopView(module,instruction->result) : 0;
    if (byteView && instruction->runtimeOp==XL6_IR_RUNTIME_BYTES_LENGTH) {
        unsigned id=(unsigned)instruction->result;
        unsigned owner=(unsigned)module->operands[instruction->firstOperand];
        if (site->reuseByteLoopView)
            xl6OutputPrintf(out,"    if (byte_view_%u.Size == SIZE_MAX) {\n"
                "        byte_view_%u = xlir_bytes_view_exact(v%u);\n"
                "        if (byte_view_%u.Size > (size_t)INT64_MAX) abort();\n"
                "    }\n",id,id,owner,id);
        else
            xl6OutputPrintf(out,"    xbytesview byte_view_%u = xlir_bytes_view_exact(v%u);\n"
                "    if (byte_view_%u.Size > (size_t)INT64_MAX) abort();\n",id,owner,id);
        xl6OutputPrintf(out,"    v%u = (int64_t)byte_view_%u.Size;\n",id,id);
        return !xl6OutputHasFailed(out);
    }
    if (byteView || xl6IrCgenBoundedByteLoopRead(module, instruction)) {
        const char* format=byteView ? "    v%u = byte_view_%u.Data[(size_t)v%u];\n" :
            "    v%u = ((const unsigned char*)v%u.Data)[(size_t)v%u];\n";
        xl6OutputPrintf(out, format,instruction->result,
            byteView ? byteView : module->operands[instruction->firstOperand],
            module->operands[instruction->firstOperand + 1]);
        return !xl6OutputHasFailed(out);
    }

    XL6_IrCgenViewMode mode=readLoop ? XL6_CGEN_VIEW_READ_LOOP : XL6_CGEN_VIEW_CHECKED;
    bool rawBytes=false;
    if (plan->owners) {
        const XL6_IrLocalForeignOwner* owner=xl6IrLocalForeignInstruction(plan,instructionIndex);
        rawBytes=owner && owner->rawBytes;
        if (rawBytes && instruction->kind==XL6_IR_INSTR_LOAD) {
            const XL6_IrCgenValueSite* site=xl6IrCgenValueSite(module,instruction->result);
            if (site && site->useCount==1 &&
                xl6IrCgenRawBytesRangeIndex(module,function,&module->instructions[site->firstUse-1],
                    site->firstUse-1,instruction,plan,NULL)) return 1;
        }
        if (owner && owner->factory) {
            xl6IrCgenEmitLocalForeignFactory(out,instruction,instructionIndex,owner);
            return !xl6OutputHasFailed(out);
        }
        if (owner && owner->rawCall) {
            xl6OutputPrintf(out,"    %s r%zu=xlir_raw_%u(",
                rawBytes ? "xlir_result_bytes_raw" : "xlir_result_foreign_raw",instructionIndex,
                (unsigned)instruction->targetSymbol);
            for (size_t p=0;p<instruction->operandCount;++p)
                xl6OutputPrintf(out,"%sv%u",p ? ", " : "",(unsigned)module->operands[instruction->firstOperand+p]);
            xl6OutputPuts(");\n",out);
            return !xl6OutputHasFailed(out);
        }
        const XL6_IrStorage* storage=instruction->targetSymbol ? xl6IrCgenStorageGet(module,instruction->targetSymbol) : NULL;
        const XL6_IrLocalForeignOwner* slot=storage ? xl6IrLocalForeignStorage(plan,storage-module->storages) : NULL;
        if (slot && instruction->kind==XL6_IR_INSTR_RELEASE) {
            unsigned symbol=storage->symbol;
            if (slot->rawBytes)
                xl6IrCgenEmitLocalBufferDrop(out,symbol,false,0);
            else {
                const XL6_IrType* type=xl6IrTypeGet(&module->types,storage->type);
                xl6OutputPrintf(out,"    { %s detached=s%u; s%u=NULL; if (detached) %s(detached); }\n",
                    type->cName,symbol,symbol,slot->destroy->cName);
            }
            return !xl6OutputHasFailed(out);
        }
        if (slot && instruction->kind==XL6_IR_INSTR_STORAGE_TAKE) {
            xl6OutputPrintf(out,slot->rawBytes ? "    v%u=s%u; s%u=(xbytesview){0};\n" : "    v%u=s%u; s%u=NULL;\n",(unsigned)instruction->result,
                (unsigned)storage->symbol,(unsigned)storage->symbol);
            return !xl6OutputHasFailed(out);
        }
        if (slot && instruction->kind==XL6_IR_INSTR_MOVE) {
            xl6OutputPrintf(out,slot->rawBytes ? "    s%u=(xbytesview){0};\n" : "    s%u=NULL;\n",
                (unsigned)storage->symbol);
            return !xl6OutputHasFailed(out);
        }
        if (owner && instruction->kind==XL6_IR_INSTR_NULL) {
            xl6OutputPrintf(out,rawBytes ? "    v%u=(xbytesview){0};\n" : "    v%u=NULL;\n",(unsigned)instruction->result);
            return !xl6OutputHasFailed(out);
        }
        if (instruction->operandCount && (instruction->kind==XL6_IR_INSTR_CALL ||
            instruction->kind==XL6_IR_INSTR_VALUE_RELEASE || instruction->kind==XL6_IR_INSTR_RUNTIME_CALL)) {
            XL6_IrValueId value=module->operands[instruction->firstOperand];
            size_t inputIndex;
            const XL6_IrInstruction* input=xl6IrCgenValueDefinition(module,value,&inputIndex);
            const XL6_IrLocalForeignOwner* source=input ? xl6IrLocalForeignInstruction(plan,inputIndex) : NULL;
            if (source) {
                if (instruction->kind==XL6_IR_INSTR_VALUE_RELEASE) {
                    if (source->rawBytes) xl6OutputPrintf(out,"    xrtFree((void*)v%u.Data);\n",(unsigned)value);
                    else xl6OutputPrintf(out,"    if (v%u) %s(v%u);\n",(unsigned)value,source->destroy->cName,(unsigned)value);
                    return !xl6OutputHasFailed(out);
                }
                if (instruction->kind==XL6_IR_INSTR_CALL) mode=XL6_CGEN_VIEW_LOCAL_OWNER;
                if (source->rawBytes && instruction->kind==XL6_IR_INSTR_RUNTIME_CALL) {
                    XL6_IrValueId snapshot;
                    if (instruction->runtimeOp==XL6_IR_RUNTIME_BYTES_LENGTH)
                        xl6OutputPrintf(out,"    v%u = (int64_t)v%u.Size;\n",(unsigned)instruction->result,(unsigned)value);
                    else if (xl6IrCgenRawBytesRangeIndex(module,function,instruction,instructionIndex,input,plan,&snapshot)) {
                        xl6OutputPrintf(out,"    v%u = (int64_t)v%u.Data[(size_t)",
                            (unsigned)instruction->result,(unsigned)snapshot);
                        xl6IrCgenPutScalarValue(out,module,module->operands[instruction->firstOperand+1]);
                        xl6OutputPuts("];\n",out);
                    }
                    else xl6OutputPrintf(out,"    size_t raw_bytes_index_%u;\n"
                        "    bool projection_ok_%u = xlir_sequence_index(v%u.Size, v%u, &raw_bytes_index_%u);\n"
                        "    if (projection_ok_%u) v%u = (int64_t)v%u.Data[raw_bytes_index_%u];\n",
                        (unsigned)instruction->result,(unsigned)instruction->result,(unsigned)value,
                        (unsigned)module->operands[instruction->firstOperand+1],(unsigned)instruction->result,
                        (unsigned)instruction->result,(unsigned)instruction->result,(unsigned)value,(unsigned)instruction->result);
                    return !xl6OutputHasFailed(out);
                }
            }
        }
    }
    switch ( instruction->kind ) {
            case XL6_IR_INSTR_CONST:
                if (xl6IrCgenResultStorageOmitted(module, instruction)) break;
                if ( instruction->immediateText == NULL ) return xl6IrCgenDiag(diags, module, instruction->origin, "XLIR constant has no canonical immediate payload");
                xl6OutputPrintf(out, "    v%u = %s;\n", (unsigned int)instruction->result, instruction->immediateText);
                break;
            case XL6_IR_INSTR_NULL:
                if ( !xl6IrCgenEmitNullInstruction(
                        out, module, instruction, diags) ) return 0;
                break;
            case XL6_IR_INSTR_NULL_TEST:
            case XL6_IR_INSTR_NULLABLE_WRAP:
            case XL6_IR_INSTR_NULLABLE_UNWRAP:
                if ( !xl6IrCgenEmitNullableInstruction(
                        out, module, instruction, diags) ) return 0;
                break;
            case XL6_IR_INSTR_C_ARRAY_BOUNDS:
            case XL6_IR_INSTR_C_ARRAY_GET:
            case XL6_IR_INSTR_C_ARRAY_SET:
            case XL6_IR_INSTR_AGGREGATE_ZERO:
            case XL6_IR_INSTR_AGGREGATE_GET:
            case XL6_IR_INSTR_AGGREGATE_SET:
                if (!xl6IrCgenEmitAggregateValueInstruction(out, module, instruction, diags)) return 0;
                break;
            case XL6_IR_INSTR_LOAD:
                {
                    const XL6_IrStorage* storage = xl6IrCgenStorageGet(module, instruction->targetSymbol);
                    XL6_IrParameterAbi parameterAbi =
                        xl6IrCgenStorageParameterAbi(module, storage, NULL);
                    size_t captureIndex;
                    if ( storage == NULL )
                    return xl6IrCgenDiag(diags, module, instruction->origin, "XLIR load has no explicit storage ABI");
                    if ( xl6IrCgenResultStorageOmitted(module, instruction) )
                        break;
                    const XL6_IrCgenArraySlot* array=xl6IrCgenPrivateArraySlot(module,storage);
                    if (array && array->borrowedValue) {
                        xl6OutputPrintf(out,"    v%u = v%u;\n",
                            (unsigned)instruction->result,(unsigned)array->borrowedValue);
                        break;
                    }
                    if ( storage->kind == XL6_IR_STORAGE_CAPTURE ) {
                        const XL6_IrClosureCapture* capture = xl6IrCgenCaptureGet(module, storage->symbol, &captureIndex);
                        if ( closure == NULL || capture == NULL || capture->type != storage->type )
                            return xl6IrCgenDiag(diags, module, instruction->origin,
                                                 "XLIR C emitter capture load ABI is unresolved");
                        xl6OutputPrintf(out, "    v%u = ((xlir_closure_env_%u*)environment)->c%lu;\n",
                                        (unsigned int)instruction->result,
                                        (unsigned int)closure->targetSymbol, (unsigned long)captureIndex);
                    } else {
                        xl6OutputPrintf(out, "    v%u = ", (unsigned int)instruction->result);
                        if ( xl6IrCgenParameterAbiIsIndirect(parameterAbi) )
                            xl6OutputPuts("*", out);
                        xl6IrCgenPutStorageName(out, module, instruction->targetSymbol);
                        xl6OutputPuts(";\n", out);
                    }
                }
                break;
            case XL6_IR_INSTR_STORE:
            case XL6_IR_INSTR_PRODUCT_STORE_MOVE:
                if (instruction->kind==XL6_IR_INSTR_STORE && instruction->operandCount==1) {
                    XL6_IrValueId value=module->operands[instruction->firstOperand];
                    if (xl6IrCgenElidedArrayCarrier(module,value)) break;
                    const XL6_IrCgenValueSite* carrier=xl6IrCgenValueSite(module,value);
                    if (carrier && carrier->borrowedXvalueRetain) break;
                    if (carrier && carrier->localI64Array) {
                        xl6OutputPrintf(out,"    s%u = v%u;\n",(unsigned)instruction->targetSymbol,(unsigned)value);
                        break;
                    }
                    const XL6_IrCgenTextValue* text=xl6IrCgenTextValue(module,value);
                    if (text && text->operation==XL6_TEXT_VALUE_OMIT) break;
                    if (xl6IrCgenForwardedScalar(module,value)) {
                        xl6OutputPrintf(out,"    s%u = ",(unsigned)instruction->targetSymbol);
                        xl6IrCgenPutScalarValue(out,module,value);
                        xl6OutputPuts(";\n",out);
                        break;
                    }
                }
                if (!xl6IrCgenEmitStorageCommit(out,module,instruction,SIZE_MAX,SIZE_MAX,diags)) return 0;
                if (instruction->kind==XL6_IR_INSTR_STORE && instruction->operandCount==1) {
                    XL6_IrValueId value=module->operands[instruction->firstOperand];
                    XL6_IrValueId array=xl6IrCgenPrivateArrayView(module,value);
                    if (array && xl6IrCgenValueDefinition(module,value,NULL)->kind==XL6_IR_INSTR_LOAD)
                        xl6OutputPrintf(out,"    private_array_cache_%u=NULL;\n",(unsigned)array);
                }
                break;
            case XL6_IR_INSTR_STORAGE_ADDRESS:
                {
                    const XL6_IrStorage* storage = xl6IrCgenStorageGet(
                        module, instruction->targetSymbol);
                    if ( storage == NULL )
                        return xl6IrCgenDiag(diags, module, instruction->origin,
                            "XLIR storage address has no explicit storage ABI");
                    xl6OutputPrintf(out, "    v%u = (void*)",
                        (unsigned int)instruction->result);
                    if ( !xl6IrCgenParameterAbiIsIndirect(
                             xl6IrCgenStorageParameterAbi(
                                 module, storage, NULL)) )
                        xl6OutputPuts("&", out);
                    xl6IrCgenPutStorageName(
                        out, module, instruction->targetSymbol);
                    xl6OutputPuts(";\n", out);
                }
                break;
            case XL6_IR_INSTR_CELL_NEW:
            case XL6_IR_INSTR_CELL_INIT:
            case XL6_IR_INSTR_CELL_LOAD:
            case XL6_IR_INSTR_CELL_STORE:
            case XL6_IR_INSTR_CELL_EXCHANGE:
            case XL6_IR_INSTR_CELL_RETAIN:
            case XL6_IR_INSTR_CELL_RELEASE:
                if (!xl6IrCgenEmitCellInstruction(out, module, instruction, closure,
                        SIZE_MAX, SIZE_MAX, diags)) return 0;
                break;
            case XL6_IR_INSTR_CLOSURE_MAKE:
                if ( !xl6IrCgenEmitClosureMakeInstruction(
                        out, module, instruction, instructionIndex, diags) ) return 0;
                break;
            case XL6_IR_INSTR_CLOSURE_CALL:
                if ( !xl6IrCgenEmitClosureCallInstruction(
                        out, module, instruction, instructionIndex, diags) ) return 0;
                break;
            case XL6_IR_INSTR_SCALAR_CONVERT:
                if (xl6IrCgenPureScalar(module,function,instruction)) {
                    XL6_IrValueId value=module->operands[instruction->firstOperand];
                    if (xl6IrCgenForwardedScalar(module,value)) {
                        xl6OutputPrintf(out,"    v%u = (%s)",(unsigned)instruction->result,
                            xl6IrCgenType(module,instruction->type));
                        xl6IrCgenPutScalarValue(out,module,value);
                        xl6OutputPuts(";\n",out);
                        break;
                    }
                }
                if (!xl6IrCgenEmitScalarConversion(out, module, instruction, diags)) return 0;
                break;
            case XL6_IR_INSTR_NATIVE_HANDLE_BIND:
                if ( instruction->result == XL6_IR_VALUE_INVALID ||
                     instruction->operandCount != 1 ||
                     xl6IrNativeHandleBindGet(module, instruction->origin) == NULL )
                    return xl6IrCgenDiag(diags, module, instruction->origin,
                                         "XLIR C emitter native handle bind ABI is unresolved");
                xl6OutputPrintf(out, "    v%u = (void*)v%u;\n",
                                (unsigned int)instruction->result,
                                (unsigned int)module->operands[instruction->firstOperand]);
                break;
            case XL6_IR_INSTR_NATIVE_HANDLE_PROJECT:
                if ( instruction->result == XL6_IR_VALUE_INVALID ||
                     instruction->operandCount != 1 )
                    return xl6IrCgenDiag(diags, module, instruction->origin,
                        "XLIR C emitter native handle projection ABI is unresolved");
                xl6OutputPrintf(out, "    v%u = (void*)v%u;\n",
                                (unsigned int)instruction->result,
                                (unsigned int)module->operands[instruction->firstOperand]);
                break;
            case XL6_IR_INSTR_PRODUCT_MAKE:
            case XL6_IR_INSTR_PRODUCT_GET:
            case XL6_IR_INSTR_PRODUCT_TAKE:
            case XL6_IR_INSTR_PRODUCT_DROP:
                if (!xl6IrCgenEmitProductInstruction(out, module, instruction, diags)) return 0;
                break;
            case XL6_IR_INSTR_FOREIGN_RESULT_ROLLBACK:
                if (!xl6IrCgenEmitForeignResultRollback(out, module, instruction)) return 0;
                break;
            case XL6_IR_INSTR_C_FUNCTION_ADDRESS:
                if (!xl6IrCgenEmitCFunctionAddress(out, module, instruction, diags)) return 0;
                break;
            case XL6_IR_INSTR_NATIVE_STATUS_OUT:
                if (!xl6IrCgenEmitNativeStatusOut(out, module, instruction, diags)) return 0;
                break;
            case XL6_IR_INSTR_CALL:
                if ( !xl6IrCgenEmitDirectCall(
                        out, module, instruction, instructionIndex, diags,
                        "XLIR C emitter call target or argument ABI is unresolved",mode,rawBytes,leafSuccess) )
                    return 0;
                break;
            case XL6_IR_INSTR_VIRTUAL_CALL:
                if (!xl6IrCgenEmitDispatchCallInstruction(out, module, instruction, diags)) return 0;
                break;
            case XL6_IR_INSTR_PROTOCOL_CALL:
                if ( !xl6IrCgenEmitDispatchCallInstruction(
                        out, module, instruction, diags) ) return 0;
                break;
            case XL6_IR_INSTR_ASYNC_START:
            case XL6_IR_INSTR_GENERATOR_START:
                if (!xl6IrCgenEmitLaunchCall(out, module, instruction, diags)) return 0;
                break;
            case XL6_IR_INSTR_GENERATOR_NEXT:
            case XL6_IR_INSTR_GENERATOR_ITEM_GET:
            case XL6_IR_INSTR_GENERATOR_ITEM_TAKE:
                if (!xl6IrCgenEmitGeneratorConsumerInstruction(out, module, instruction)) return 0;
                break;
            case XL6_IR_INSTR_BINARY:
                {
                    const char* op = xl6IrCgenOperator(instruction->opcode);
                    if ( op == NULL || instruction->operandCount != 2 )
                    return xl6IrCgenDiag(diags, module, instruction->origin, "XLIR C emitter has no deterministic binary operator rule");
                    xl6OutputPrintf(out,"    v%u = ",(unsigned)instruction->result);
                    xl6IrCgenPutScalarValue(out,module,module->operands[instruction->firstOperand]);
                    xl6OutputPrintf(out," %s ",op);
                    xl6IrCgenPutScalarValue(out,module,module->operands[instruction->firstOperand+1]);
                    xl6OutputPuts(";\n",out);
                }
                break;
            case XL6_IR_INSTR_UNARY:
                {
                    const char* op = xl6IrCgenOperator(instruction->opcode);
                    if ( op == NULL || instruction->operandCount != 1 )
                    return xl6IrCgenDiag(diags, module, instruction->origin, "XLIR C emitter has no deterministic unary operator rule");
                    xl6OutputPrintf(out,"    v%u = %s ",(unsigned)instruction->result,op);
                    xl6IrCgenPutScalarValue(out,module,module->operands[instruction->firstOperand]);
                    xl6OutputPuts(";\n",out);
                }
                break;
            case XL6_IR_INSTR_VALUE:
                if ( instruction->operandCount != 1 ||
                     ((instruction->result == XL6_IR_VALUE_INVALID) ==
                      (instruction->targetValue == XL6_IR_VALUE_INVALID)) )
                    return xl6IrCgenDiag(diags, module, instruction->origin,
                                         "XLIR value copy has no deterministic definition or merge target");
                xl6OutputPrintf(out, "    v%u = v%u;\n",
                                (unsigned int)(instruction->result != XL6_IR_VALUE_INVALID
                                                   ? instruction->result : instruction->targetValue),
                                (unsigned int)module->operands[instruction->firstOperand]);
                break;
            case XL6_IR_INSTR_DISCARD:
                if (instruction->operandCount==1 &&
                    xl6IrCgenForwardedScalar(module,module->operands[instruction->firstOperand])) break;
                if ( !xl6IrCgenEmitSimpleObservation(
                        out, module, instruction, diags) ) return 0;
                break;
            case XL6_IR_INSTR_RUNTIME_CALL:
                if (xl6IrCgenPrivateArrayView(module,instruction->result)) {
                    if (!xl6IrCgenEmitPrivateArray(out,module,instruction,instructionIndex,
                            xl6IrCgenPrivateArrayView(module,instruction->result),diags)) return 0;
                    break;
                }
                if (shortTextViews && xl6IrCgenTextViewTemporary(module,function,instruction,NULL)) {
                    unsigned result=instruction->result;
                    unsigned value=module->operands[instruction->firstOperand];
                    xl6OutputPrintf(out,"    bool text_borrow_%u = xrtValueType(v%u)==XVALUE_STRING && "
                        "xrtValueGetString(v%u,&v%u) && v%u.Data!=NULL;\n"
                        "    if (!text_borrow_%u) {\n",result,value,value,result,result,result);
                    if (!xl6IrCgenEmitRuntimeCallInstruction(out,module,instruction,instructionIndex,diags,NULL)) return 0;
                    xl6OutputPuts("    }\n",out);
                    break;
                }
                if (!xl6IrCgenEmitRuntimeCallInstruction(out,module,instruction,instructionIndex,diags,
                        xl6IrCgenStringBoxTemporary(module,function,instruction,instructionIndex)))
                    return 0;
                break;
            case XL6_IR_INSTR_RELEASE:
            case XL6_IR_INSTR_VALUE_RELEASE:
                {
                if (instruction->kind == XL6_IR_INSTR_VALUE_RELEASE) {
                    if (!xl6IrCgenEmitValueRelease(out, module, instruction, diags)) return 0;
                    break;
                }
                const XL6_IrStorage* storage = xl6IrCgenStorageGet(
                    module, instruction->targetSymbol);
                const XL6_IrCgenArraySlot* array=xl6IrCgenPrivateArraySlot(module,storage);
                if (xl6IrCgenArrayReleaseOmitted(array)) break;
                if (array && array->localI64Array) {
                    unsigned symbol=storage->symbol;
                    xl6OutputPrintf(out,"    { xtypedarray* detached=s%u; s%u=NULL; if (detached) xrtTypedArrayDestroy(detached); }\n",
                        symbol,symbol);
                    break;
                }
                if (array && !array->source)
                    xl6OutputPrintf(out,"    private_array_cache_%u=NULL;\n",(unsigned)array->iterator);
                const XL6_IrCgenTextSlot* textSlot=xl6IrCgenTextSlot(module,storage);
                if (textSlot) {
                    xl6IrCgenEmitTextRelease(out,textSlot,instructionIndex);
                    break;
                }
                const XL6_IrInstruction* text=shortTextViews ? xl6IrCgenTextViewRelease(module,function,storage) : NULL;
                if (text) {
                    xl6IrCgenEmitLocalBufferDrop(out,storage->symbol,true,text->result);
                    break;
                }
                int indirect = xl6IrCgenParameterAbiIsIndirect(
                    xl6IrCgenStorageParameterAbi(module, storage, NULL));
                const XL6_IrType* releasedType = xl6IrTypeGet(
                    &module->types, instruction->type);
                if ( storage == NULL || xl6IrCgenType(module, instruction->type) == NULL )
                    return xl6IrCgenDiag(diags, module, instruction->origin,
                                         "XLIR C emitter ownership runtime ABI is not implemented");
                if ((localTransfers&XL6_CGEN_LOCAL_STRING_RELEASE) && !indirect && storage->type==instruction->type &&
                    xl6IrCgenLocalStringSlot(module,function,storage)) {
                    xl6IrCgenEmitLocalBufferDrop(out,storage->symbol,false,0);
                    break;
                }
                if ((localTransfers&XL6_CGEN_LOCAL_XVALUE_TRANSFER) && storage->type==instruction->type &&
                    xl6IrCgenLocalXvalueSlot(module,function,storage)) {
                    unsigned symbol=storage->symbol;
                    xl6OutputPrintf(out,"    { xvalue* detached = s%u; s%u = NULL; xrtValueRelease(detached); }\n",
                        symbol,symbol);
                    break;
                }
                if ( releasedType->kind == XL6_IR_TYPE_TUPLE &&
                     releasedType->cAbi == XL6_IR_C_ABI_PRODUCT &&
                     xl6IrCgenProductDropNeeded(
                         module, instruction->type) ) {
                    xl6OutputPrintf(out, "    xlir_product_drop_t%u(",
                        (unsigned int)instruction->type);
                    if ( !indirect ) xl6OutputPuts("&", out);
                    xl6IrCgenPutStorageName(
                        out, module, instruction->targetSymbol);
                    xl6OutputPuts(");\n", out);
                    break;
                }
                xl6IrCgenEmitSuspendedErrorNote(out,module,instruction,indirect,SIZE_MAX,SIZE_MAX);
                if ( !xl6IrCgenEmitSymbolRelease(out, module, instruction->type,
                         instruction->targetSymbol, indirect) )
                    return xl6IrCgenDiag(diags, module, instruction->origin,
                        "XLIR storage release has no exact detached ownership ABI");
                break;
                }
            case XL6_IR_INSTR_RETAIN:
                if ( !xl6IrCgenEmitRetainInstruction(
                         out, module, instruction) )
                    return xl6IrCgenDiag(diags, module, instruction->origin,
                                         "XLIR C emitter retain ABI is unresolved");
                break;
            case XL6_IR_INSTR_MOVE:
            case XL6_IR_INSTR_STORAGE_TAKE:
                if (instruction->kind==XL6_IR_INSTR_MOVE && instruction->operandCount==1) {
                    const XL6_IrCgenValueSite* moved=xl6IrCgenValueSite(module,module->operands[instruction->firstOperand]);
                    if (moved && moved->localI64Array) {
                        xl6OutputPrintf(out,"    s%u = NULL;\n",(unsigned)instruction->targetSymbol);
                        break;
                    }
                }
                if (instruction->kind==XL6_IR_INSTR_MOVE && instruction->operandCount==1 &&
                    xl6IrCgenElidedArrayCarrier(module,module->operands[instruction->firstOperand])) break;
                if (!xl6IrCgenEmitMoveInstruction(out, module, instruction, SIZE_MAX, SIZE_MAX,
                    (localTransfers&XL6_CGEN_LOCAL_XVALUE_TRANSFER) &&
                    xl6IrCgenLocalXvalueSlot(module,function,xl6IrCgenStorageGet(module,instruction->targetSymbol)),
                    diags)) return 0;
                break;
            case XL6_IR_INSTR_TRAP_IF_FALSE:
                if ( !xl6IrCgenEmitSimpleObservation(
                        out, module, instruction, diags) ) return 0;
                break;
            case XL6_IR_INSTR_BRANCH:
                xl6IrCgenEmitScalarBranch(out,module,instruction,0);
                break;
            case XL6_IR_INSTR_JUMP:
                xl6OutputPrintf(out, "    goto b%u;\n", (unsigned int)instruction->trueTarget);
                break;
            case XL6_IR_INSTR_RETURN:
                /* Replaces the old "XLIR module initializer return ABI is not defined"
                 * rejection: zero-operand return is the explicit success ABI. */
                if(closure && (closure->kind==XL6_IR_CLOSURE_TARGET_BOUND_METHOD_ADAPTER || closure->kind==XL6_IR_CLOSURE_TARGET_RESULT_ADAPTER)) {
                    if(function->returnType!=XL6_IR_TYPE_INVALID)
                        xl6OutputPrintf(out,"    *xlir_bound_output = v%u;\n",(unsigned)module->operands[instruction->firstOperand]);
                    xl6OutputPuts("    return true;\n",out);
                } else if ( function->kind == XL6_IR_FUNCTION_MODULE_INIT ) {
                    if ( instruction->operandCount != 0 )
                        return xl6IrCgenDiag(diags, module, instruction->origin,
                                             "XLIR module initializer return has an invalid ABI");
                    xl6OutputPrintf(out, "    xlir_module_initialized = %d;\n",
                        module->abi.finalizerFunction != 0 ? 2 : 1);
                    xl6OutputPuts("    return 1;\n", out);
                } else if ( function->kind == XL6_IR_FUNCTION_MODULE_FINI ) {
                    if (module->abi.taskPoolAbi != XL6_IR_MODULE_TASK_POOL_NONE)
                        xl6OutputPuts("    xlir_async_pool_release();\n", out);
                    xl6OutputPuts("    xlir_module_initialized = 0;\n", out);
                    if (function->errorAbi == XL6_IR_ERROR_ABI_MAY_RAISE)
                        xl6OutputPrintf(out, "    return (%s){ true };\n",
                            xl6IrCgenErrorResultType(module, XL6_IR_TYPE_INVALID));
                    else xl6OutputPuts("    return;\n", out);
                } else if ( function->errorAbi == XL6_IR_ERROR_ABI_MAY_RAISE ) {
                    const char* resultType=plan->result.bytes ? "xlir_result_bytes_raw" :
                        plan->result.destroy ? "xlir_result_foreign_raw" :
                        xl6IrCgenErrorResultType(module,function->returnType);
                    if ( resultType == NULL ||
                         (function->returnType == XL6_IR_TYPE_INVALID
                            ? instruction->operandCount != 0 : instruction->operandCount != 1) )
                        return xl6IrCgenDiag(diags, module, instruction->origin,
                                             "XLIR C emitter error-result return ABI is unresolved");
                    if ( function->returnType == XL6_IR_TYPE_INVALID )
                        xl6OutputPrintf(out, "    return (%s){ true };\n", resultType);
                    else {
                        XL6_IrValueId value=module->operands[instruction->firstOperand];
                        size_t sourceIndex;
                        const XL6_IrInstruction* source=plan->owners ? xl6IrCgenValueDefinition(module,value,&sourceIndex) : NULL;
                        const XL6_IrLocalForeignOwner* owner=source ? xl6IrLocalForeignInstruction(plan,sourceIndex) : NULL;
                        if (owner && owner->rawBytes && !plan->result.bytes)
                            xl6OutputPrintf(out,"    { xvalue* boxed=xl6COutputBytesBoxV1(v%u);\n"
                                "      return (%s){boxed!=NULL,boxed}; }\n",(unsigned)value,resultType);
                        else xl6OutputPrintf(out,"    return (%s){ true, v%u };\n",resultType,(unsigned)value);
                    }
                } else if ( function->returnType == XL6_IR_TYPE_INVALID ) {
                    if ( instruction->operandCount != 0 ) return xl6IrCgenDiag(diags, module, instruction->origin, "XLIR void function return carries a value");
                    xl6OutputPuts("    return;\n", out);
                } else {
                    if ( instruction->operandCount != 1 ) return xl6IrCgenDiag(diags, module, instruction->origin, "XLIR C emitter requires a single lowered return value");
                    xl6OutputPrintf(out, "    return v%u;\n", (unsigned int)module->operands[instruction->firstOperand]);
                }
                break;
            case XL6_IR_INSTR_THROW:
                if(closure && (closure->kind==XL6_IR_CLOSURE_TARGET_BOUND_METHOD_ADAPTER || closure->kind==XL6_IR_CLOSURE_TARGET_RESULT_ADAPTER)) {
                    xl6OutputPuts("    return false;\n",out);
                } else if ( function->kind == XL6_IR_FUNCTION_MODULE_INIT ) {
                    if ( module->abi.finalizerFunction != 0 )
                        xl6OutputPuts(xl6IrModuleHasFinalizerWork(module)
                            ? "    xlir_module_fini_after_failure();\n" : "    xlir_module_fini();\n", out);
                    xl6OutputPuts("    return 0;\n", out);
                } else {
                    const char* resultType=plan->result.bytes ? "xlir_result_bytes_raw" :
                        plan->result.destroy ? "xlir_result_foreign_raw" :
                        xl6IrCgenErrorResultType(module,function->returnType);
                    if ( function->errorAbi != XL6_IR_ERROR_ABI_MAY_RAISE || resultType == NULL )
                        return xl6IrCgenDiag(diags, module, instruction->origin,
                                             "XLIR C emitter runtime exception ABI is not implemented");
                    if (function->kind == XL6_IR_FUNCTION_MODULE_FINI) {
                        if (module->abi.taskPoolAbi != XL6_IR_MODULE_TASK_POOL_NONE)
                            xl6OutputPuts("    xlir_async_pool_release();\n", out);
                        xl6OutputPuts("    xlir_module_initialized = 0;\n", out);
                    }
                    xl6OutputPrintf(out, "    return (%s){ false };\n", resultType);
                }
                break;
            case XL6_IR_INSTR_ERROR_TEST:
                {
                    size_t callIndex;
                    XL6_IrValueId value = module->operands[instruction->firstOperand];
                    const XL6_IrInstruction* source = xl6IrCgenValueDefinition(module, value, &callIndex);
                    if ( source == NULL )
                        return xl6IrCgenDiag(diags, module, instruction->origin,
                                             "XLIR C emitter error-result test has no source carrier");
                    const XL6_IrCgenValueSite* array=xl6IrCgenValueSite(module,value);
                    const XL6_IrCgenTextValue* text=xl6IrCgenTextValue(module,value);
                    if ((localTransfers&XL6_CGEN_LOCAL_NAMED_CALL) && source->kind==XL6_IR_INSTR_CLOSURE_CALL) {
                        XL6_IrInstruction call=xl6IrCgenNamedCall(module,source);
                        if (xl6IrCallInstructionErrorAbi(module,&call)==XL6_IR_ERROR_ABI_NO_RAISE)
                            xl6OutputPrintf(out,"    goto b%u;\n",(unsigned)instruction->trueTarget);
                        else if (!xl6IrCgenEmitCallErrorTest(out,module,&call,callIndex,"b",
                            instruction->trueTarget,instruction->falseTarget,diags)) return 0;
                    } else if ((source->kind==XL6_IR_INSTR_CLOSURE_MAKE &&
                                ((localTransfers&XL6_CGEN_LOCAL_NAMED_CALL) ||
                                 (xl6IrCgenValueSite(module,value) && xl6IrCgenValueSite(module,value)->directSync))) ||
                               xl6IrCgenBoundedByteLoopRead(module, source)) {
                        xl6OutputPrintf(out, "    goto b%u;\n", (unsigned)instruction->trueTarget);
                    } else if (array && array->stackArrayOp==XL6_STACK_ARRAY_INDEX) {
                        xl6IrCgenEmitStackArrayIndexTest(out,module,function,source,instruction,array);
                    } else if (array && array->stackArrayOp &&
                               (array->stackArrayOp==XL6_STACK_ARRAY_APPEND ||
                                array->stackArrayOp==XL6_STACK_ARRAY_AT ||
                                source->runtimeOp==XL6_IR_RUNTIME_XVALUE_COUNT)) {
                        /* Folding the length still leaves its checked boundary. */
                        xl6IrCgenEmitLeafCleanupBranch(out,instruction,0,true);
                    } else if (array && array->stackArrayOp) {
                        xl6OutputPrintf(out,"    goto b%u;\n",(unsigned)instruction->trueTarget);
                    } else if (text && (text->operation==XL6_TEXT_VALUE_OMIT || text->operation==XL6_TEXT_VALUE_LITERAL ||
                                         text->operation==XL6_TEXT_VALUE_LENGTH_CLEAN)) {
                        xl6OutputPrintf(out,"    goto b%u;\n",(unsigned)instruction->trueTarget);
                    } else if (plan->owners && source->kind==XL6_IR_INSTR_RUNTIME_CALL &&
                        source->runtimeOp==XL6_IR_RUNTIME_BYTES_AT &&
                        xl6IrCgenRawBytesRangeIndex(module,function,source,callIndex,
                            xl6IrCgenValueDefinition(module,module->operands[source->firstOperand],NULL),plan,NULL)) {
                        xl6OutputPrintf(out,"    goto b%u;\n",(unsigned)instruction->trueTarget);
                    } else if (source->kind == XL6_IR_INSTR_CLEANUP_END ||
                        (source->kind == XL6_IR_INSTR_RUNTIME_CALL && source->runtimeOp == XL6_IR_RUNTIME_STACK_CLEAR)) {
                        xl6OutputPrintf(out, "    if (v%u) goto b%u; else goto b%u;\n",
                            (unsigned int)value, (unsigned int)instruction->trueTarget,
                            (unsigned int)instruction->falseTarget);
                    } else if (xl6IrCallInstructionErrorAbi(module, source) == XL6_IR_ERROR_ABI_MAY_RAISE &&
                               xl6IrCallInstructionErrorPhysicalAbi(module, source) != XL6_IR_CALL_ERROR_PHYSICAL_INVALID) {
                        if (!xl6IrCgenEmitCallErrorTest(out, module, source, callIndex, "b",
                                instruction->trueTarget, instruction->falseTarget, diags)) return 0;
                    } else if ( source->kind == XL6_IR_INSTR_CLOSURE_CALL ) {
                        xl6OutputPrintf(out, "    if (c%lu) goto b%u; else goto b%u;\n",
                                        (unsigned long)callIndex,
                                        (unsigned int)instruction->trueTarget,
                                        (unsigned int)instruction->falseTarget);
                    } else if ( source->kind == XL6_IR_INSTR_AWAIT ) {
                        xl6OutputPrintf(out, "    if (await_ok_%u) goto b%u; else goto b%u;\n", (unsigned int)value,
                                        (unsigned int)instruction->trueTarget, (unsigned int)instruction->falseTarget);
                    } else if ( source->kind == XL6_IR_INSTR_GENERATOR_NEXT ) {
                        xl6IrCgenEmitGeneratorNextTest(out, callIndex, value, "b",
                            instruction->trueTarget, instruction->falseTarget);
                    } else if ( source->kind == XL6_IR_INSTR_RUNTIME_CALL &&
                                 (source->runtimeOp == XL6_IR_RUNTIME_INTEGER_CONVERT_CHECKED ||
                                 source->runtimeOp == XL6_IR_RUNTIME_STRING_TO_F64_CHECKED ||
                                 source->runtimeOp == XL6_IR_RUNTIME_STRING_TO_TIME_CHECKED ||
                                 source->runtimeOp == XL6_IR_RUNTIME_XVALUE_TO_TIME_CHECKED ||
                                  source->runtimeOp ==
                                      XL6_IR_RUNTIME_XVALUE_CAST_CHECKED ||
                                  source->runtimeOp ==
                                      XL6_IR_RUNTIME_XVALUE_UNION_CAST_CHECKED ||
                                  source->runtimeOp ==
                                      XL6_IR_RUNTIME_XVALUE_CLOSURE_CAST_CHECKED ||
                                  source->runtimeOp ==
                                      XL6_IR_RUNTIME_XVALUE_NOMINAL_CAST_CHECKED ||
                                 source->runtimeOp ==
                                     XL6_IR_RUNTIME_XVALUE_CAST_NULLABLE_STRING ||
                                 xl6IrCgenCheckedIntegerRuntimeOpIs(
                                     source->runtimeOp) ||
                                 source->runtimeOp == XL6_IR_RUNTIME_XVALUE_BINARY_DIV ||
                                 source->runtimeOp == XL6_IR_RUNTIME_XVALUE_BINARY_MOD ||
                                 source->runtimeOp == XL6_IR_RUNTIME_XVALUE_BINARY_SHL ||
                                 source->runtimeOp == XL6_IR_RUNTIME_XVALUE_BINARY_SHR ||
                                 source->runtimeOp == XL6_IR_RUNTIME_XVALUE_WEAK_CREATE ||
                                 source->runtimeOp == XL6_IR_RUNTIME_CHANNEL_CREATE ||
                                 xl6IrChannelSendSpecRuntime(source->runtimeOp) ||
                                 source->runtimeOp ==
                                      XL6_IR_RUNTIME_SPECIAL_QUEUE_CREATE ||
                                  source->runtimeOp ==
                                       XL6_IR_RUNTIME_SPECIAL_QUEUE_TRY_PUSH ||
                                  xl6IrCgenStackRuntimeOpIs(source->runtimeOp) ||
                                  xl6IrCgenAvlRuntimeOpMayRaise(
                                      source->runtimeOp) ||
                                  xl6IrCgenSyncRuntimeOpCreates(
                                      source->runtimeOp)) ) {
                        xl6OutputPrintf(out, "    if (xrtGetError() == NULL) goto b%u; else goto b%u;\n",
                                        (unsigned int)instruction->trueTarget, (unsigned int)instruction->falseTarget);
                    } else if ( source->kind == XL6_IR_INSTR_RUNTIME_CALL &&
                                (source->runtimeOp == XL6_IR_RUNTIME_XVALUE_CALLABLE_FROM_CLOSURE ||
                                 source->runtimeOp == XL6_IR_RUNTIME_XVALUE_NULLABLE_CLOSURE_BOX ||
                                 source->runtimeOp == XL6_IR_RUNTIME_XVALUE_DYNAMIC_CALL ||
                                 source->runtimeOp ==
                                     XL6_IR_RUNTIME_XVALUE_DYNAMIC_METHOD_CALL ||
                                 source->runtimeOp ==
                                     XL6_IR_RUNTIME_XVALUE_COLLECTION_CHECKED_CAST ||
                                 source->runtimeOp ==
                                     XL6_IR_RUNTIME_XVALUE_COLLECTION_CHECKED_REBIND ||
                                 source->runtimeOp == XL6_IR_RUNTIME_ARRAY_IMPORT_CHAIN ||
                                 source->runtimeOp == XL6_IR_RUNTIME_LIST_IMPORT_CHAIN ||
                                 source->runtimeOp == XL6_IR_RUNTIME_SET_IMPORT_CHAIN ||
                                 source->runtimeOp == XL6_IR_RUNTIME_DICT_IMPORT_CHAIN ||
                                  source->runtimeOp ==
                                      XL6_IR_RUNTIME_XVALUE_ITERATOR_CREATE_CHECKED ||
                                  source->runtimeOp == XL6_IR_RUNTIME_FUTURE_ALL_XVALUES ||
                                  source->runtimeOp == XL6_IR_RUNTIME_FUTURE_RACE ||
                                  source->runtimeOp ==
                                      XL6_IR_RUNTIME_FUTURE_ALL_XVALUES_ARRAY ||
                                  source->runtimeOp ==
                                      XL6_IR_RUNTIME_FUTURE_RACE_ARRAY ||
                                  source->runtimeOp ==
                                      XL6_IR_RUNTIME_FUTURE_WHEN_ANY_INDEX ||
                                  source->runtimeOp ==
                                      XL6_IR_RUNTIME_FUTURE_WHEN_ANY_INDEX_ARRAY ||
                                   source->runtimeOp ==
                                       XL6_IR_RUNTIME_THREAD_CREATE ||
                                   source->runtimeOp ==
                                       XL6_IR_RUNTIME_TASK_SPAWN_CLOSURE ||
                                   source->runtimeOp ==
                                       XL6_IR_RUNTIME_FUTURE_CONTINUE_CLOSURE) ) {
                        xl6OutputPrintf(out, "    if (v%u != NULL) goto b%u; else goto b%u;\n",
                                        (unsigned int)value,
                                        (unsigned int)instruction->trueTarget,
                                        (unsigned int)instruction->falseTarget);
                    } else {
                        return xl6IrCgenDiag(diags, module, instruction->origin,
                                             "XLIR C emitter error-result test has no supported source ABI");
                    }
                }
                break;
            case XL6_IR_INSTR_AWAIT:
                if ( !xl6IrCgenEmitBlockingAwaitInstruction(
                        out, module, instruction, diags,
                        "XLIR C emitter await result ABI is not implemented") ) return 0;
                break;
            case XL6_IR_INSTR_ERROR_RAISE:
            case XL6_IR_INSTR_CLEANUP_BEGIN:
            case XL6_IR_INSTR_CLEANUP_INHERIT_BEGIN:
            case XL6_IR_INSTR_CLEANUP_CAPTURE:
            case XL6_IR_INSTR_CLEANUP_FAIL:
            case XL6_IR_INSTR_CLEANUP_END:
            case XL6_IR_INSTR_ERROR_UNWIND_BEGIN:
            case XL6_IR_INSTR_ERROR_UNWIND_END:
            case XL6_IR_INSTR_ERROR_TAKE:
            case XL6_IR_INSTR_ERROR_SET_TAKE:
            case XL6_IR_INSTR_ERROR_CLEAR:
                if (!xl6IrCgenEmitErrorStateInstruction(out, module, instruction))
                    return xl6IrCgenDiag(diags, module, instruction->origin,
                        "XLIR error-state ownership ABI is unresolved");
                break;
            default:
                return xl6IrCgenDiag(diags, module, instruction->origin, "XLIR C emitter has no rule for this lowered instruction");
    }
    return !xl6OutputHasFailed(out);
}
