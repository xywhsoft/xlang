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

static bool xl6IrForeignReadLoopTarget(const XL6_IrModule* module,const XL6_IrInstruction* call)
{
    if (call->kind!=XL6_IR_INSTR_CALL || call->operandCount!=1 || !call->result) return false;
    const XL6_IrCallTarget* target=xl6IrCallTargetGet(module,call->targetSymbol);
    if (!target || target->kind!=XL6_IR_CALL_TARGET_EXTERN_C ||
        target->foreignOperationAbi!=XL6_IR_FOREIGN_OPERATION_CALL ||
        target->effectAbi!=XL6_IR_CALL_EFFECT_PURE ||
        target->executionBoundaryAbi!=XL6_IR_CALL_EXECUTION_FOREIGN_NONBLOCKING ||
        target->errorPhysicalAbi!=XL6_IR_CALL_ERROR_PHYSICAL_FOREIGN_SCOPE ||
        target->parameterCount!=1 || target->parameterAbis[0]!=XL6_IR_PARAMETER_ABI_BORROW ||
        target->parameterPhysicalAbis[0]!=XL6_IR_CALL_PARAMETER_PHYSICAL_FOREIGN_VIEW_BORROW ||
        target->outputResultAbi!=XL6_IR_CALL_OUTPUT_RESULT_INT_STATUS ||
        target->resultConversionAbi!=XL6_IR_CALL_RESULT_CONVERSION_NATIVE_OUTPUT_VALUE ||
        target->nativeContextAbi || target->nativeServicesRequired || target->nativeResultAbi ||
        target->nativeArrayResultAbi || target->variadicAbi!=XL6_IR_CALL_VARIADIC_NONE) return false;
    const XL6_IrType* receiver=xl6IrTypeGet(&module->types,target->parameterTypes[0]);
    const XL6_IrType* result=xl6IrTypeGet(&module->types,call->type);
    const XL6_IrNode* declaration=xl6IrNodeGet(module,target->declaration);
    if (!receiver || receiver->kind!=XL6_IR_TYPE_CLASS || receiver->foreignLifetime!=XL6_FOREIGN_LIFETIME_OWNED ||
        receiver->foreignScope || !result || result->ownershipAbi!=XL6_IR_OWNERSHIP_ABI_TRIVIAL ||
        !declaration || !(declaration->flags&XL6_AST_FLAG_FOREIGN_NO_RAISE)) return false;
    XL6_ForeignCallFacts facts={0};
    facts.outputIndexPlusOne=2;
    facts.valueOutput=XL6_FOREIGN_VALUE_OUTPUT_STATUS |
        (declaration->foreignCall.valueOutput&XL6_FOREIGN_VALUE_OUTPUT_STATUS_LEAF);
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

bool xl6IrForeignReadLoop(const XL6_IrModule* module,const XL6_IrFunction* function,
    size_t callIndex,unsigned char* blocks)
{
    enum { PLAIN=1, REACHES_CALL=2, FROM_CALL=4 };
    const XL6_IrInstruction* call=&module->instructions[callIndex];
    if (!xl6IrForeignReadLoopTarget(module,call)) return false;
    size_t receiverIndex;
    const XL6_IrInstruction* receiver=xl6IrValueDefinition(module,module->operands[call->firstOperand],&receiverIndex);
    if (!receiver || receiver->kind!=XL6_IR_INSTR_LOAD ||
        !xl6IrForeignReadLoopPlace(module,function,receiver->targetSymbol)) return false;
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
        bool callBlock=callIndex>=block->firstInstruction && callIndex<end;
        if (callBlock) {
            if (callIndex+2!=end || term->kind!=XL6_IR_INSTR_ERROR_TEST ||
                module->operands[term->firstOperand]!=call->result ||
                receiverIndex<block->firstInstruction || receiverIndex>=callIndex) return false;
        } else if (term->kind!=XL6_IR_INSTR_JUMP && term->kind!=XL6_IR_INSTR_BRANCH) continue;
        bool plain=true;
        for (size_t i=block->firstInstruction;i<end;++i) {
            if (callBlock && (i==receiverIndex || i==callIndex || i==end-1)) continue;
            if (!xl6IrForeignReadLoopPlain(module,function,&module->instructions[i])) { plain=false; break; }
        }
        if (plain) {
            blocks[b]=PLAIN;
            if (callBlock) entry=b;
        }
    }
    if (entry==SIZE_MAX) return false;
    blocks[entry]|=REACHES_CALL|FROM_CALL;
    bool changed;
    do {
        changed=false;
        for (size_t b=0;b<function->blockCount;++b) {
            if (!blocks[b]) continue;
            const XL6_IrBlock* block=&module->blocks[function->firstBlock+b];
            const XL6_IrInstruction* term=&module->instructions[block->firstInstruction+block->instructionCount-1];
            size_t next[]={xl6IrForeignReadLoopEdge(function,term->trueTarget),
                b==entry ? SIZE_MAX : xl6IrForeignReadLoopEdge(function,term->falseTarget)};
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
    size_t members=0;
    for (size_t b=0;b<function->blockCount;++b) {
        blocks[b]=(blocks[b]&(REACHES_CALL|FROM_CALL))==(REACHES_CALL|FROM_CALL);
        members+=blocks[b];
    }
    /* A checked call has a distinct success continuation. */
    return members>1;
}
