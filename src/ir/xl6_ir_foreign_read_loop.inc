static bool xl6IrForeignReadLoopPlace(const XL6_IrModule* module,const XL6_IrFunction* function,
    XL6_SymbolId symbol)
{
    const XL6_IrStorage* storage=xl6IrStorageGet(module,symbol);
    if (!storage || storage->owner!=function->declaration || storage->cellType) return false;
    if (storage->kind==XL6_IR_STORAGE_LOCAL || storage->kind==XL6_IR_STORAGE_TEMPORARY) return true;
    if (storage->kind!=XL6_IR_STORAGE_PARAMETER) return false;
    const XL6_IrCallTarget* target=xl6IrCallTargetGet(module,function->symbol);
    if (!target) return false;
    for (size_t p=0;p<function->parameterCount;++p)
        if (module->functionParameters[function->firstParameter+p]==symbol)
            return target->parameterAbis[p]==XL6_IR_PARAMETER_ABI_BORROW ||
                target->parameterAbis[p]==XL6_IR_PARAMETER_ABI_OWNED ||
                target->parameterAbis[p]==XL6_IR_PARAMETER_ABI_VALUE;
    return false;
}

static bool xl6IrForeignReadLoopPlain(const XL6_IrModule* module,const XL6_IrFunction* function,
    const XL6_IrInstruction* instruction)
{
    const XL6_IrType* type=xl6IrTypeGet(&module->types,instruction->type);
    if (type && type->ownershipAbi!=XL6_IR_OWNERSHIP_ABI_TRIVIAL) return false;
    switch (instruction->kind) {
    case XL6_IR_INSTR_LOAD:
    case XL6_IR_INSTR_STORE: {
        if (!xl6IrForeignReadLoopPlace(module,function,instruction->targetSymbol)) return false;
        const XL6_IrStorage* storage=xl6IrStorageGet(module,instruction->targetSymbol);
        const XL6_IrType* stored=xl6IrTypeGet(&module->types,storage->type);
        return stored && stored->ownershipAbi==XL6_IR_OWNERSHIP_ABI_TRIVIAL;
    }
    case XL6_IR_INSTR_CONST:
    case XL6_IR_INSTR_VALUE:
    case XL6_IR_INSTR_BINARY:
    case XL6_IR_INSTR_UNARY:
    case XL6_IR_INSTR_SCALAR_CONVERT:
    case XL6_IR_INSTR_DISCARD:
    case XL6_IR_INSTR_BRANCH:
    case XL6_IR_INSTR_JUMP:
    case XL6_IR_INSTR_AGGREGATE_GET:
        return true;
    default:
        return false;
    }
}

static const XL6_IrCallTarget* xl6IrForeignDirectReceiver(const XL6_IrModule* module,
    const XL6_IrInstruction* call,bool allowChild)
{
    if (call->kind!=XL6_IR_INSTR_CALL || !call->operandCount) return NULL;
    const XL6_IrCallTarget* target=xl6IrCallTargetGet(module,call->targetSymbol);
    if (!target || target->kind!=XL6_IR_CALL_TARGET_EXTERN_C ||
        target->foreignOperationAbi!=XL6_IR_FOREIGN_OPERATION_CALL ||
        target->errorPhysicalAbi!=XL6_IR_CALL_ERROR_PHYSICAL_FOREIGN_SCOPE ||
        target->parameterCount!=call->operandCount || target->parameterAbis[0]!=XL6_IR_PARAMETER_ABI_BORROW ||
        target->parameterPhysicalAbis[0]!=XL6_IR_CALL_PARAMETER_PHYSICAL_FOREIGN_VIEW_BORROW ||
        target->nativeContextAbi || target->nativeServicesRequired || target->nativeResultAbi ||
        target->nativeArrayResultAbi || target->variadicAbi!=XL6_IR_CALL_VARIADIC_NONE) return NULL;
    const XL6_IrType* receiver=xl6IrTypeGet(&module->types,target->parameterTypes[0]);
    if (!receiver || receiver->kind!=XL6_IR_TYPE_CLASS || receiver->foreignScope ||
        (receiver->foreignLifetime!=XL6_FOREIGN_LIFETIME_OWNED &&
         !(allowChild && receiver->foreignLifetime==XL6_FOREIGN_LIFETIME_OWNER))) return NULL;
    for (size_t p=1;p<target->parameterCount;++p) {
        const XL6_IrType* parameter=xl6IrTypeGet(&module->types,target->parameterTypes[p]);
        if (!parameter || parameter->ownershipAbi!=XL6_IR_OWNERSHIP_ABI_TRIVIAL ||
            target->parameterAbis[p]!=XL6_IR_PARAMETER_ABI_VALUE ||
            target->parameterPhysicalAbis[p]!=XL6_IR_CALL_PARAMETER_PHYSICAL_DIRECT) return NULL;
    }
    return target;
}

static bool xl6IrForeignReadLoopTarget(const XL6_IrModule* module,const XL6_IrInstruction* call)
{
    const XL6_IrCallTarget* target=xl6IrForeignDirectReceiver(module,call,true);
    if (!target || !call->result ||
        target->executionBoundaryAbi!=XL6_IR_CALL_EXECUTION_FOREIGN_NONBLOCKING ||
        target->outputResultAbi!=XL6_IR_CALL_OUTPUT_RESULT_INT_STATUS ||
        target->resultConversionAbi!=XL6_IR_CALL_RESULT_CONVERSION_NATIVE_OUTPUT_VALUE) return false;
    const XL6_IrType* result=xl6IrTypeGet(&module->types,call->type);
    const XL6_IrType* receiver=xl6IrTypeGet(&module->types,target->parameterTypes[0]);
    const XL6_IrNode* declaration=xl6IrNodeGet(module,target->declaration);
    if (!result || result->ownershipAbi!=XL6_IR_OWNERSHIP_ABI_TRIVIAL ||
        !declaration || !(declaration->flags&XL6_AST_FLAG_FOREIGN_NO_RAISE) ||
        (target->effectAbi!=XL6_IR_CALL_EFFECT_PURE &&
         !xl6ForeignValueOutputIsStatusRead(declaration->foreignCall.valueOutput))) return false;
    if (receiver->foreignLifetime==XL6_FOREIGN_LIFETIME_OWNER &&
        !xl6ForeignValueOutputIsStatusLeaf(declaration->foreignCall.valueOutput)) return false;
    XL6_ForeignCallFacts facts={0};
    facts.outputIndexPlusOne=(uint32)target->parameterCount+1;
    facts.valueOutput=XL6_FOREIGN_VALUE_OUTPUT_STATUS |
        (declaration->foreignCall.valueOutput&(XL6_FOREIGN_VALUE_OUTPUT_STATUS_LEAF|XL6_FOREIGN_VALUE_OUTPUT_AUDITED));
    facts.successCode=target->nativeSuccessCode;
    return xl6ForeignCallFactsEqual(&declaration->foreignCall,&facts);
}

/* Only ordinary control-flow edges prolong the borrow. A checked failure
 * leaves the region before executing its existing cleanup continuation. */
static size_t xl6IrForeignReadLoopEdge(const XL6_IrFunction* function,XL6_IrBlockId target)
{
    return target>function->firstBlock && target<=function->firstBlock+function->blockCount
        ? target-function->firstBlock-1 : SIZE_MAX;
}

static void xl6IrForeignReadEdges(const XL6_IrFunction* function,const XL6_IrInstruction* term,size_t edges[2])
{
    edges[0]=xl6IrForeignReadLoopEdge(function,term->trueTarget);
    edges[1]=term->kind==XL6_IR_INSTR_BRANCH ? xl6IrForeignReadLoopEdge(function,term->falseTarget) : SIZE_MAX;
}

bool xl6IrForeignReadLoop(const XL6_IrModule* module,const XL6_IrFunction* function,
    size_t callIndex,unsigned char* blocks,bool forward)
{
    enum { PLAIN=1, REACHES_CALL=2, FROM_CALL=4, READ_CALL=8, CHECK=16, BACKWARD_TARGET=32 };
    const XL6_IrInstruction* call=&module->instructions[callIndex];
    if (!xl6IrForeignReadLoopTarget(module,call)) return false;
    const XL6_IrInstruction* receiver=xl6IrValueDefinition(module,module->operands[call->firstOperand],NULL);
    if (!receiver || receiver->kind!=XL6_IR_INSTR_LOAD ||
        !xl6IrForeignReadLoopPlace(module,function,receiver->targetSymbol)) return false;
    const XL6_IrType* receiverType=xl6IrTypeGet(&module->types,receiver->type);
    bool child=receiverType && receiverType->foreignLifetime==XL6_FOREIGN_LIFETIME_OWNER;
    for (size_t i=function->firstInstruction;i<function->firstInstruction+function->instructionCount;++i) {
        const XL6_IrInstruction* instruction=&module->instructions[i];
        if (instruction->kind==XL6_IR_INSTR_STORAGE_ADDRESS && instruction->targetSymbol==receiver->targetSymbol)
            return false;
    }

    size_t entry=SIZE_MAX;
    memset(blocks,0,function->blockCount);
    for (size_t b=0;b<function->blockCount;++b) {
        const XL6_IrBlock* block=&module->blocks[function->firstBlock+b];
        if (!block->instructionCount) continue;
        size_t end=block->firstInstruction+block->instructionCount;
        const XL6_IrInstruction* term=&module->instructions[end-1];
        if (forward && (term->kind==XL6_IR_INSTR_JUMP || term->kind==XL6_IR_INSTR_BRANCH || term->kind==XL6_IR_INSTR_ERROR_TEST)) {
            size_t next[2];xl6IrForeignReadEdges(function,term,next);
            for (size_t e=0;e<2;++e)
                if (next[e]!=SIZE_MAX && next[e]<=b) blocks[next[e]]|=BACKWARD_TARGET;
        }
        bool checkBlock=term->kind==XL6_IR_INSTR_ERROR_TEST,callBlock=false;
        if (checkBlock) {
            if (block->instructionCount<2) continue;
            const XL6_IrInstruction* site=&module->instructions[end-2];
            if (module->operands[term->firstOperand]!=site->result) continue;
            if (xl6IrForeignReadLoopTarget(module,site)) {
                const XL6_IrInstruction* load=xl6IrValueDefinition(module,module->operands[site->firstOperand],NULL);
                if (!load || load->kind!=XL6_IR_INSTR_LOAD || load->targetSymbol!=receiver->targetSymbol) continue;
                callBlock=true;
            /* A failed conversion can publish a diagnostic to native user
             * code, which can invalidate a watched child synchronously. */
            } else if (child || site->kind!=XL6_IR_INSTR_RUNTIME_CALL ||
                site->runtimeOp!=XL6_IR_RUNTIME_NATIVE_SCALAR_CONVERT_CHECKED) continue;
        } else if (term->kind!=XL6_IR_INSTR_JUMP && term->kind!=XL6_IR_INSTR_BRANCH) continue;
        bool plain=true;
        for (size_t i=block->firstInstruction;i<end;++i) {
            const XL6_IrInstruction* instruction=&module->instructions[i];
            if ((checkBlock && i>=end-2) ||
                (instruction->kind==XL6_IR_INSTR_LOAD && instruction->targetSymbol==receiver->targetSymbol)) continue;
            if (!xl6IrForeignReadLoopPlain(module,function,instruction)) { plain=false; break; }
        }
        if (plain) {
            blocks[b]|=PLAIN | (checkBlock ? CHECK : 0) | (callBlock ? READ_CALL : 0);
            if (callBlock && callIndex==end-2) entry=b;
        }
    }
    if (entry==SIZE_MAX) return false;
    if (forward) {
        /* Bound every path between reads. A plain loop can use its own
         * scalar backedge without retaining the native view across it. */
        for (size_t b=function->blockCount;b>entry;) {
            --b;
            if (!(blocks[b]&PLAIN)) continue;
            /* An unrelated loop owns its entry test, including zero trips. */
            if (blocks[b]&BACKWARD_TARGET) {
                blocks[b]=0;
                continue;
            }
            const XL6_IrBlock* block=&module->blocks[function->firstBlock+b];
            const XL6_IrInstruction* term=&module->instructions[block->firstInstruction+block->instructionCount-1];
            size_t next[2];xl6IrForeignReadEdges(function,term,next);
            if ((next[0]!=SIZE_MAX && next[0]<=b) || (next[1]!=SIZE_MAX && next[1]<=b)) {
                blocks[b]=0;
                continue;
            }
            if (blocks[b]&READ_CALL) blocks[b]|=REACHES_CALL;
            for (size_t e=0;e<2;++e)
                if (next[e]!=SIZE_MAX && (blocks[next[e]]&REACHES_CALL)) blocks[b]|=REACHES_CALL;
        }
        if (!(blocks[entry]&REACHES_CALL)) return false;
        blocks[entry]|=FROM_CALL;
        for (size_t b=entry;b<function->blockCount;++b) {
            if (!(blocks[b]&FROM_CALL)) continue;
            const XL6_IrBlock* block=&module->blocks[function->firstBlock+b];
            const XL6_IrInstruction* term=&module->instructions[block->firstInstruction+block->instructionCount-1];
            size_t next[2];xl6IrForeignReadEdges(function,term,next);
            for (size_t e=0;e<2;++e)
                if (next[e]!=SIZE_MAX && (blocks[next[e]]&REACHES_CALL)) blocks[next[e]]|=FROM_CALL;
        }
        for (size_t b=entry;b<function->blockCount;++b) {
            if ((blocks[b]&(CHECK|FROM_CALL))!=(CHECK|FROM_CALL)) continue;
            const XL6_IrBlock* block=&module->blocks[function->firstBlock+b];
            const XL6_IrInstruction* term=&module->instructions[block->firstInstruction+block->instructionCount-1];
            size_t failure=xl6IrForeignReadLoopEdge(function,term->falseTarget);
            if (failure!=SIZE_MAX && (blocks[failure]&FROM_CALL)) return false;
        }
    } else {
        blocks[entry]|=REACHES_CALL|FROM_CALL;
        bool changed;
        do {
            changed=false;
            for (size_t b=0;b<function->blockCount;++b) {
                if (!blocks[b]) continue;
                const XL6_IrBlock* block=&module->blocks[function->firstBlock+b];
                const XL6_IrInstruction* term=&module->instructions[block->firstInstruction+block->instructionCount-1];
                size_t next[2];xl6IrForeignReadEdges(function,term,next);
                for (size_t e=0;e<2;++e) {
                    if (next[e]==SIZE_MAX || !blocks[next[e]]) continue;
                    if ((blocks[next[e]]&REACHES_CALL) && !(blocks[b]&REACHES_CALL)) {
                        blocks[b]|=REACHES_CALL;changed=true;
                    }
                    if ((blocks[b]&FROM_CALL) && !(blocks[next[e]]&FROM_CALL)) {
                        blocks[next[e]]|=FROM_CALL;changed=true;
                    }
                }
            }
        } while (changed);
    }
    size_t members=0,reads=0;
    for (size_t b=0;b<function->blockCount;++b) {
        bool member=(blocks[b]&(REACHES_CALL|FROM_CALL))==(REACHES_CALL|FROM_CALL);
        if (member && (blocks[b]&READ_CALL)) ++reads;
        blocks[b]=member ? (blocks[b]&READ_CALL ? 3 : 1) : 0;
        members+=member;
    }
    /* A checked call has a distinct success continuation. */
    return forward ? reads>1 : members>1;
}
