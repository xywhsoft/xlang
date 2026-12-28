/* A synchronous adapter can use the current code image without a heap
 * closure. Keep the ordinary evaluation and cleanup edges: the temporary
 * then contains NULL, and the checked call owns the activation instead.
 * Value-index construction is optional, so a missing proof always falls
 * back to closure construction. */
static XL6_SymbolId xl6IrCgenDirectSyncSymbol(const XL6_IrModule* module,XL6_IrValueId value)
{
    const XL6_IrCgenValueSite* site=xl6IrCgenValueSite(module,value);
    if (!site || !site->directSync || site->definition<2) return 0;
    const XL6_IrInstruction* load=&module->instructions[site->definition-1];
    if (load->kind!=XL6_IR_INSTR_LOAD) return 0;
    const XL6_IrInstruction* store=load-1;
    const XL6_IrCgenValueSite* made=xl6IrCgenValueSite(module,module->operands[store->firstOperand]);
    return module->instructions[made->definition-1].targetSymbol;
}

static void xl6IrCgenPlanDirectSync(const XL6_IrModule* module,const XL6_IrFunction* function)
{
    XL6_IrCgenValueIndex* index=xl6IrCgenActiveValues;
    if (!index || index->module!=module || !index->sites) return;
    size_t first=function->firstInstruction,end=first+function->instructionCount;
    for (size_t i=first;i+1<end;++i) {
        const XL6_IrInstruction* make=&module->instructions[i];
        if (make->kind!=XL6_IR_INSTR_CLOSURE_MAKE || make->operandCount || !make->result) continue;
        const XL6_IrCgenValueSite* owner=xl6IrCgenValueSite(module,make->result);
        if (!owner || owner->definition!=i+1 || owner->reassigned || owner->useCount!=2 ||
            owner->firstUse!=i+2) continue;
        const XL6_IrInstruction* check=make+1;
        if (check->kind!=XL6_IR_INSTR_ERROR_TEST || check->operandCount!=1 ||
            module->operands[check->firstOperand]!=make->result || !check->trueTarget ||
            check->trueTarget>module->blockCount) continue;
        const XL6_IrBlock* success=&module->blocks[check->trueTarget-1];
        size_t pos=success->firstInstruction;
        if (pos<=i+1 || pos+1>=end || success->instructionCount<2) continue;
        const XL6_IrInstruction* store=&module->instructions[pos];
        const XL6_IrInstruction* load=store+1;
        if (store->kind!=XL6_IR_INSTR_STORE || store->operandCount!=1 ||
            module->operands[store->firstOperand]!=make->result ||
            load->kind!=XL6_IR_INSTR_LOAD || load->targetSymbol!=store->targetSymbol ||
            !load->result || load->type!=make->type || store->type!=make->type) continue;
        const XL6_IrStorage* slot=xl6IrCgenStorageGet(module,store->targetSymbol);
        if (!slot || slot->kind!=XL6_IR_STORAGE_TEMPORARY || slot->cellType ||
            slot->type!=make->type) continue;
        const XL6_IrCgenValueSite* use=xl6IrCgenValueSite(module,load->result);
        if (!use || use->definition!=pos+2 || use->reassigned || use->useCount!=1 ||
            use->firstUse<=pos+2 || use->firstUse>end) continue;
        const XL6_IrInstruction* call=&module->instructions[use->firstUse-1];
        if (call->kind!=XL6_IR_INSTR_CALL) continue;
        const XL6_IrCallTarget* native=xl6IrCallTargetGet(module,call->targetSymbol);
        if (!native || native->kind!=XL6_IR_CALL_TARGET_EXTERN_C || !native->parameterPhysicalAbis ||
            call->operandCount!=native->parameterCount) continue;
        size_t p=0;
        while (p<call->operandCount && module->operands[call->firstOperand+p]!=load->result) ++p;
        if (p==call->operandCount ||
            native->parameterPhysicalAbis[p]!=XL6_IR_CALL_PARAMETER_PHYSICAL_SYNC_C_CALLBACK) continue;
        const XL6_IrNode* node=xl6IrNodeGet(module,make->origin);
        const XL6_IrClosureTarget* adapter=xl6IrCgenClosureTargetGet(module,make->targetSymbol);
        if (!node || node->namedCallableAbi!=XL6_IR_NAMED_CALLABLE_CAPTURE_FREE_ADAPTER ||
            !adapter || adapter->kind!=XL6_IR_CLOSURE_TARGET_NAMED_ADAPTER || adapter->captureCount ||
            adapter->forwardCallMetadata || adapter->signatureType!=make->type ||
            adapter->adaptedTargetSymbol!=node->namedCallableTargetSymbol ||
            xl6IrForeignCallbackSignature(module,native,p)!=xl6IrTypeGet(&module->types,make->type)) continue;
        const XL6_IrCallTarget* fn=xl6IrCallTargetGet(module,adapter->adaptedTargetSymbol);
        if (!fn || fn->kind!=XL6_IR_CALL_TARGET_INTERNAL) continue;
        /* Reject aliases, address-taking, other reads and assignments.
         * Only the compiler's cleanup of the protected borrow may remain. */
        bool privateSlot=true;
        for (size_t j=first;j<end;++j) {
            const XL6_IrInstruction* other=&module->instructions[j];
            if (other->targetSymbol==slot->symbol && other!=store && other!=load &&
                other->kind!=XL6_IR_INSTR_RELEASE) { privateSlot=false;break; }
        }
        if (!privateSlot) continue;
        index->sites[make->result].directSync=1;
        index->sites[load->result].directSync=1;
    }
}
