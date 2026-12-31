static bool xl6IrCgenComparisonLocal(const XL6_IrModule* module,const XL6_IrFunction* function,
    const XL6_IrInstruction* read,size_t uses)
{
    if (read->kind!=XL6_IR_INSTR_LOAD) return false;
    const XL6_IrCgenValueSite* site=xl6IrCgenValueSite(module,read->result);
    const XL6_IrStorage* slot=xl6IrCgenStorageGet(module,read->targetSymbol);
    return site && !site->reassigned && site->useCount==uses && slot && slot->type==read->type &&
        slot->owner==function->declaration && !slot->cellType &&
        (slot->kind==XL6_IR_STORAGE_PARAMETER || slot->kind==XL6_IR_STORAGE_LOCAL);
}

/* Only borrow a direct local or parameter read. Even a pure-looking call
 * can run user code and replace an earlier operand before equality. */
static const XL6_IrInstruction* xl6IrCgenComparisonReadStart(const XL6_IrModule* module,
    const XL6_IrFunction* function,const XL6_IrInstruction* copy)
{
    const XL6_IrInstruction* first=module->instructions+function->firstInstruction;
    if (copy<=first || copy->operandCount!=1) return NULL;
    const XL6_IrInstruction* read=copy-1;
    if (read->result!=module->operands[copy->firstOperand] || read->type!=copy->type) return NULL;
    if (read->kind==XL6_IR_INSTR_NULLABLE_UNWRAP) {
        const XL6_IrCgenValueSite* unwrapped=xl6IrCgenValueSite(module,read->result);
        if (read==first || read->operandCount!=1 || !unwrapped || unwrapped->reassigned ||
            unwrapped->useCount!=1 || read[-1].result!=module->operands[read->firstOperand]) return NULL;
        --read;
    }
    return xl6IrCgenComparisonLocal(module,function,read,1) ? read : NULL;
}

/* Both arms of (local ?? "literal") must enter the same owning join.
 * Accept only a checked producer followed by a direct store and jump. */
static const XL6_IrInstruction* xl6IrCgenComparisonArm(const XL6_IrModule* module,
    const XL6_IrFunction* function,const XL6_IrInstruction* store,const XL6_IrInstruction* join)
{
    if (store->kind!=XL6_IR_INSTR_STORE || store->operandCount!=1 ||
        store->type!=join->type || store>=join) return NULL;
    XL6_IrValueId id=module->operands[store->firstOperand];
    const XL6_IrInstruction* call=xl6IrCgenValueDefinition(module,id,NULL);
    const XL6_IrCgenValueSite* site=xl6IrCgenValueSite(module,id);
    if (!call || call<module->instructions+function->firstInstruction || call+1>=store ||
        call->kind!=XL6_IR_INSTR_RUNTIME_CALL || call->type!=join->type ||
        !site || site->reassigned || site->useCount!=2) return NULL;
    const XL6_IrBlock* success=xl6IrCgenUniqueCheckedSuccess(module,function,call+1,id);
    if (!success || success->instructionCount!=2 || module->instructions+success->firstInstruction!=store ||
        store[1].kind!=XL6_IR_INSTR_JUMP) return NULL;
    return call;
}

/* The only allowed control flow before the comparison is the null test,
 * one unwrap/copy or literal, their error checks, and the join transfer.
 * A call, captured input, extra reader or different incoming edge means
 * the original snapshot and all of its cleanup must be kept. */
static bool xl6IrCgenPlanCoalescedComparison(const XL6_IrModule* module,const XL6_IrFunction* function,
    XL6_IrCgenValueIndex* table,const XL6_IrInstruction* join,const XL6_IrInstruction* store,
    const XL6_IrInstruction* load,const XL6_IrStorage* slot,const XL6_IrInstruction** suffix)
{
    if (store-join!=2 || store+1!=load || load+1!=*suffix ||
        join[1].kind!=XL6_IR_INSTR_MOVE || join[1].targetSymbol!=join->targetSymbol ||
        join[1].operandCount!=1 || module->operands[join[1].firstOperand]!=join->result) return false;
    const XL6_IrStorage* merged=xl6IrCgenStorageGet(module,join->targetSymbol);
    if (!merged || merged==slot || merged->kind!=XL6_IR_STORAGE_TEMPORARY || merged->cellType ||
        merged->type!=slot->type || merged->owner!=function->declaration) return false;
    const XL6_IrInstruction* copy=NULL;
    const XL6_IrInstruction* literal=NULL;
    const XL6_IrInstruction* first=module->instructions+function->firstInstruction;
    const XL6_IrInstruction* end=first+function->instructionCount;
    XL6_IrBlockId target=0;
    for (const XL6_IrInstruction* ins=first;ins<end;++ins) {
        if (ins->targetSymbol!=merged->symbol || ins==join || ins==join+1 ||
            ins->kind==XL6_IR_INSTR_RELEASE) continue;
        const XL6_IrInstruction* call=xl6IrCgenComparisonArm(module,function,ins,join);
        if (!call || (target && target!=ins[1].trueTarget)) return false;
        target=ins[1].trueTarget;
        if (call->runtimeOp==XL6_IR_RUNTIME_STRING_COPY && !copy) copy=call;
        else if (call->runtimeOp==XL6_IR_RUNTIME_STRING_FROM_UTF8 && !literal) literal=call;
        else return false;
    }
    if (!copy || !literal || copy-first<4 || copy->operandCount!=1 || literal->operandCount ||
        target<=function->firstBlock || target>function->firstBlock+function->blockCount ||
        target==function->entryBlock) return false;
    const XL6_IrBlock* merge=&module->blocks[target-1];
    if (merge->instructionCount<5 || module->instructions+merge->firstInstruction!=join) return false;
    const XL6_IrInstruction* read=copy-4;
    const XL6_IrInstruction* test=read+1;
    const XL6_IrInstruction* branch=test+1;
    const XL6_IrInstruction* unwrap=branch+1;
    if (!xl6IrCgenComparisonLocal(module,function,read,2) ||
        test->kind!=XL6_IR_INSTR_NULL_TEST || test->operandCount!=1 ||
        module->operands[test->firstOperand]!=read->result ||
        branch->kind!=XL6_IR_INSTR_BRANCH || branch->operandCount!=1 ||
        module->operands[branch->firstOperand]!=test->result ||
        unwrap->kind!=XL6_IR_INSTR_NULLABLE_UNWRAP || unwrap->operandCount!=1 ||
        module->operands[unwrap->firstOperand]!=read->result || unwrap->type!=copy->type ||
        module->operands[copy->firstOperand]!=unwrap->result) return false;
    const XL6_IrCgenValueSite* value=xl6IrCgenValueSite(module,unwrap->result);
    if (!value || value->reassigned || value->useCount!=1) return false;
    const XL6_IrBlock* fallback=xl6IrCgenUniqueSuccess(module,function,branch);
    if (!fallback || fallback->instructionCount!=2 ||
        module->instructions+fallback->firstInstruction!=literal ||
        branch->falseTarget<=function->firstBlock ||
        branch->falseTarget>function->firstBlock+function->blockCount ||
        branch->falseTarget==function->entryBlock) return false;
    const XL6_IrBlock* present=&module->blocks[branch->falseTarget-1];
    if (present->instructionCount!=3 || module->instructions+present->firstInstruction!=unwrap) return false;
    for (const XL6_IrInstruction* ins=first;ins<end;++ins) {
        if (ins!=branch && (ins->trueTarget==branch->falseTarget || ins->falseTarget==branch->falseTarget))
            return false;
        if (ins->falseTarget==target || (ins->trueTarget==target &&
            (ins==first || ins[-1].kind!=XL6_IR_INSTR_STORE || ins[-1].targetSymbol!=merged->symbol)))
            return false;
    }
    if (!xl6IrCgenEnsureTextPlan(module,table)) return false;
    table->textSlots[merged-module->storages]=(XL6_IrCgenTextSlot){.borrowed=true};
    table->textSlots[slot-module->storages]=(XL6_IrCgenTextSlot){.borrowed=true};
    table->textValues[copy->result]=(XL6_IrCgenTextValue){0,XL6_TEXT_VALUE_COMPARE_VIEW};
    table->textValues[literal->result]=(XL6_IrCgenTextValue){0,XL6_TEXT_VALUE_LITERAL};
    *suffix=read;
    return true;
}

/* A comparison can borrow a local read immediately before its proven suffix.
 * Without a suffix, accept only a literal: later arguments can run user code
 * before the call, but cannot invalidate its static bytes. */
static bool xl6IrCgenPlanTextInput(const XL6_IrModule* module,const XL6_IrFunction* function,
    XL6_IrCgenValueIndex* table,XL6_IrValueId input,const XL6_IrInstruction** suffix)
{
    const XL6_IrInstruction* load=xl6IrCgenValueDefinition(module,input,NULL);
    if (!load || load->kind!=XL6_IR_INSTR_LOAD || table->sites[input].useCount!=1 ||
        table->sites[input].reassigned) return false;
    const XL6_IrStorage* slot=xl6IrCgenStorageGet(module,load->targetSymbol);
    if (!slot || slot->kind!=XL6_IR_STORAGE_TEMPORARY || slot->cellType ||
        slot->owner!=function->declaration || slot->type!=load->type) return false;
    const XL6_IrInstruction* store=NULL;
    size_t end=function->firstInstruction+function->instructionCount;
    for (size_t i=function->firstInstruction;i<end;++i) {
        const XL6_IrInstruction* ins=&module->instructions[i];
        if (ins->targetSymbol!=slot->symbol || ins==load || ins->kind==XL6_IR_INSTR_RELEASE) continue;
        if (store || ins->kind!=XL6_IR_INSTR_STORE || ins->operandCount!=1 || ins>=load) return false;
        store=ins;
    }
    if (!store) return false;
    const XL6_IrInstruction* source=xl6IrCgenValueDefinition(module,module->operands[store->firstOperand],NULL);
    if (!source || source<module->instructions+function->firstInstruction || source+1>=store ||
        source->type!=slot->type ||
        table->sites[source->result].useCount!=2 || table->sites[source->result].reassigned) return false;
    if (suffix && source->kind==XL6_IR_INSTR_LOAD)
        return xl6IrCgenPlanCoalescedComparison(module,function,table,source,store,load,slot,suffix);
    if (source->kind!=XL6_IR_INSTR_RUNTIME_CALL) return false;
    bool literal=source->runtimeOp==XL6_IR_RUNTIME_STRING_FROM_UTF8;
    if (!literal && source->runtimeOp!=XL6_IR_RUNTIME_STRING_COPY) return false;
    const XL6_IrBlock* success=xl6IrCgenUniqueCheckedSuccess(module,function,source+1,source->result);
    if (!success || &module->instructions[success->firstInstruction]!=store) return false;
    bool contiguous=suffix && success->instructionCount>=3 && store+1==load && load+1==*suffix;
    const XL6_IrInstruction* first=source;
    if (!literal) {
        if (!contiguous) return false;
        first=xl6IrCgenComparisonReadStart(module,function,source);
        if (!first) return false;
    }
    if (!xl6IrCgenEnsureTextPlan(module,table)) return false;
    table->textSlots[slot-module->storages]=(XL6_IrCgenTextSlot){.borrowed=true};
    table->textValues[source->result]=(XL6_IrCgenTextValue){0,
        literal ? XL6_TEXT_VALUE_LITERAL : XL6_TEXT_VALUE_COMPARE_VIEW};
    if (contiguous) *suffix=first;
    return true;
}

/* The verified language ABI borrows a read-only parameter for the call.
 * Never use this rule for a consuming binding, foreign call or worker. */
static bool xl6IrCgenPlanLiteralArguments(const XL6_IrModule* module,const XL6_IrFunction* function,
    XL6_IrCgenValueIndex* table,const XL6_IrInstruction* call)
{
    const XL6_IrCallTarget* target=xl6IrCallTargetGet(module,call->targetSymbol);
    if (!target || target->kind!=XL6_IR_CALL_TARGET_INTERNAL || target->parameterCount!=call->operandCount ||
        !target->parameterTypes || !target->parameterAbis || !target->parameterPhysicalAbis ||
        !target->parameterLifetimes) return false;
    bool planned=false;
    for (size_t p=0;p<target->parameterCount;++p) {
        if (target->parameterAbis[p]!=XL6_IR_PARAMETER_ABI_BORROW ||
            target->parameterPhysicalAbis[p]!=XL6_IR_CALL_PARAMETER_PHYSICAL_DIRECT ||
            !target->parameterLifetimes[p].borrowReadOnly) continue;
        const XL6_IrType* type=xl6IrTypeGet(&module->types,target->parameterTypes[p]);
        if (!type || type->cAbi!=XL6_IR_C_ABI_MANAGED_STRING) continue;
        XL6_IrValueId id=module->operands[call->firstOperand+p];
        const XL6_IrInstruction* load=xl6IrCgenValueDefinition(module,id,NULL);
        if (!load || load->kind!=XL6_IR_INSTR_LOAD || load->type!=target->parameterTypes[p] ||
            load<=module->instructions+function->firstInstruction || load>=call) continue;
        /* The success block stores and loads the temporary together. The
         * intervening error path has variable size, so follow the stored
         * value back to its producer before running the full use check. */
        const XL6_IrInstruction* store=load-1;
        if (store->kind!=XL6_IR_INSTR_STORE || store->targetSymbol!=load->targetSymbol ||
            store->operandCount!=1) continue;
        const XL6_IrInstruction* source=xl6IrCgenValueDefinition(module,module->operands[store->firstOperand],NULL);
        if (!source || source->kind!=XL6_IR_INSTR_RUNTIME_CALL ||
            source->runtimeOp!=XL6_IR_RUNTIME_STRING_FROM_UTF8) continue;
        if (xl6IrCgenPlanTextInput(module,function,table,id,NULL)) planned=true;
    }
    return planned;
}
