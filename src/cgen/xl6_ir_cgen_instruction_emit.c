/* Dispatch one verified synchronous XLIR instruction.  RuntimeOp families are
 * delegated to closed domain emitters rather than recovered from source AST. */
static void xl6IrCgenEmitLocalForeignFactory(XL6_Output* out,
    const XL6_IrInstruction* instruction,size_t index,const XL6_IrLocalForeignOwner* owner)
{
    const XL6_IrCallTarget* target=owner->factory;
    unsigned result=instruction->result;
    xl6OutputPrintf(out,"    v%u = NULL;\n"
        "    xl6_foreign_error_scope fs%zu; xl6_foreign_error_result fr%zu;\n"
        "    if (xl6ForeignCallBegin(&fs%zu)) {\n"
        "      int native_status = %s(&v%u);\n"
        "      if (xrtGetError()) xl6ErrorScopeCaptureFailure(&fs%zu);\n"
        "      if (!fs%zu.failed && native_status != %d) {\n"
        "        xl6ForeignStatusFailureV1(native_status, \"%s\"); xl6ErrorScopeCaptureFailure(&fs%zu);\n"
        "      }\n"
        "      if (!fs%zu.failed && !v%u) { xrtSetErrorKind(XERR_STATE); xl6ErrorScopeCaptureFailure(&fs%zu); }\n"
        "      if (fs%zu.failed && v%u) { %s(v%u); v%u=NULL; }\n"
        "      fr%zu = xl6ForeignCallEnd(&fs%zu);\n"
        "    } else { fr%zu.ok = false; fr%zu.error = xrtTakeError(); }\n",
        result,index,index,index,target->cName,result,index,index,target->nativeSuccessCode,
        target->cName,index,index,result,index,index,result,owner->destroy->cName,result,result,index,index,index,index);
}

/* Lowering keeps a string rvalue in a temporary across the checked box. Only
 * steal that temporary when its sole observation is this exact conversion. */
static const XL6_IrStorage* xl6IrCgenStringBoxTemporary(const XL6_IrModule* module,
    const XL6_IrFunction* function,const XL6_IrInstruction* box,size_t index)
{
    if (box->runtimeOp!=XL6_IR_RUNTIME_XVALUE_STRING_COPY || box->operandCount!=1 ||
        index-function->firstInstruction<2) return NULL;
    const XL6_IrInstruction* load=&module->instructions[index-1];
    const XL6_IrInstruction* store=&module->instructions[index-2];
    if (load->kind!=XL6_IR_INSTR_LOAD || load->result!=module->operands[box->firstOperand] ||
        store->kind!=XL6_IR_INSTR_STORE || store->targetSymbol!=load->targetSymbol ||
        store->operandCount!=1) return NULL;
    const XL6_IrStorage* slot=xl6IrCgenStorageGet(module,load->targetSymbol);
    if (!slot || slot->kind!=XL6_IR_STORAGE_TEMPORARY || slot->owner!=function->declaration || slot->cellType)
        return NULL;
    XL6_IrValueId source=module->operands[store->firstOperand];
    const XL6_IrInstruction* def=xl6IrCgenValueDefinition(module,source,NULL);
    const XL6_IrCallTarget* target=def && def->kind==XL6_IR_INSTR_CALL
        ? xl6IrCallTargetGet(module,def->targetSymbol) : NULL;
    const XL6_ForeignOwnedOutputContract* output=target ? xl6IrForeignOwnedOutputGet(module,target) : NULL;
    if (!output || output->kind!=XL6_FOREIGN_OWNED_OUTPUT_TEXT || output->scalarIndexPlusOne) return NULL;
    for (size_t i=function->firstInstruction;i<function->firstInstruction+function->instructionCount;++i) {
        const XL6_IrInstruction* use=&module->instructions[i];
        if (use==box || use==load || use==store) continue;
        if (use->targetSymbol==slot->symbol && use->kind!=XL6_IR_INSTR_RELEASE) return NULL;
        for (size_t p=0;p<use->operandCount;++p)
            if (module->operands[use->firstOperand+p]==load->result) return NULL;
    }
    return slot;
}

static bool xl6IrCgenTextViewRead(const XL6_IrModule* module,const XL6_IrInstruction* use,size_t operand)
{
    if (use->kind==XL6_IR_INSTR_RUNTIME_CALL)
        return use->runtimeOp==XL6_IR_RUNTIME_STRING_EQUAL ||
            (operand==0 && use->runtimeOp==XL6_IR_RUNTIME_STRING_UTF8_COUNT);
    if (use->kind!=XL6_IR_INSTR_CALL || operand!=0) return false;
    const XL6_IrCallTarget* target=xl6IrCallTargetGet(module,use->targetSymbol);
    return target && (target->runtimeBridge==XL6_IR_RUNTIME_BRIDGE_STRING_BYTE_LEN ||
        xl6IrDirectTextByteLengthTarget(target));
}

typedef struct XL6_IrCgenTextRead {
    const XL6_IrInstruction* load;
    const XL6_IrInstruction* read;
} XL6_IrCgenTextRead;

enum {
    XL6_TEXT_VALUE_OMIT=1,
    XL6_TEXT_VALUE_BORROW,
    XL6_TEXT_VALUE_LENGTH,
    XL6_TEXT_VALUE_LITERAL,
    XL6_TEXT_VALUE_LENGTH_CLEAN
};

static const XL6_IrBlock* xl6IrCgenUniqueSuccess(const XL6_IrModule* module,
    const XL6_IrFunction* function,const XL6_IrInstruction* edge)
{
    XL6_IrBlockId target=edge->trueTarget;
    if (target<=function->firstBlock ||
        target>function->firstBlock+function->blockCount || target==function->entryBlock) return NULL;
    for (size_t i=function->firstInstruction;i<function->firstInstruction+function->instructionCount;++i) {
        const XL6_IrInstruction* ins=&module->instructions[i];
        if (ins!=edge && (ins->trueTarget==target || ins->falseTarget==target)) return NULL;
    }
    return &module->blocks[target-1];
}

static const XL6_IrBlock* xl6IrCgenUniqueCheckedSuccess(const XL6_IrModule* module,
    const XL6_IrFunction* function,const XL6_IrInstruction* test,XL6_IrValueId value)
{
    if (test->kind!=XL6_IR_INSTR_ERROR_TEST || test->operandCount!=1 ||
        module->operands[test->firstOperand]!=value) return NULL;
    return xl6IrCgenUniqueSuccess(module,function,test);
}

/* A right-hand string literal adds a checked allocation and one success
 * edge. It can only initialize its own temporary before the comparison. */
static bool xl6IrCgenTextViewReadPath(const XL6_IrModule* module,const XL6_IrFunction* function,
    const XL6_IrBlock* block,const XL6_IrInstruction* store,const XL6_IrInstruction* read)
{
    const XL6_IrInstruction* stop=&module->instructions[block->firstInstruction+block->instructionCount];
    bool literalSeen=false;
    for (const XL6_IrInstruction* ins=store+1;ins<stop;++ins) {
        if (ins==read) return true;
        if (ins->kind==XL6_IR_INSTR_LOAD || ins->kind==XL6_IR_INSTR_CONST) continue;
        if (literalSeen || ins->kind!=XL6_IR_INSTR_RUNTIME_CALL ||
            ins->runtimeOp!=XL6_IR_RUNTIME_STRING_FROM_UTF8 || stop-ins!=2) return false;
        const XL6_IrBlock* next=xl6IrCgenUniqueCheckedSuccess(module,function,ins+1,ins->result);
        if (!next || next->instructionCount<2) return false;
        const XL6_IrInstruction* literalStore=&module->instructions[next->firstInstruction];
        if (literalStore->kind!=XL6_IR_INSTR_STORE ||
            literalStore->operandCount!=1 || module->operands[literalStore->firstOperand]!=ins->result ||
            literalStore->targetSymbol==store->targetSymbol) return false;
        const XL6_IrStorage* slot=xl6IrCgenStorageGet(module,literalStore->targetSymbol);
        if (!slot || slot->kind!=XL6_IR_STORAGE_TEMPORARY || slot->cellType ||
            slot->owner!=function->declaration || slot->type!=ins->type) return false;
        literalSeen=true;
        stop=literalStore+next->instructionCount;
        ins=literalStore;
    }
    return false;
}

/* Only borrow when the verified success path cannot release or replace the
 * original var before the sole read. The temporary cannot expose the view. */
static const XL6_IrStorage* xl6IrCgenTextViewTemporary(const XL6_IrModule* module,
    const XL6_IrFunction* function,const XL6_IrInstruction* conversion,XL6_IrCgenTextRead* proof)
{
    if (conversion->kind!=XL6_IR_INSTR_RUNTIME_CALL ||
        conversion->runtimeOp!=XL6_IR_RUNTIME_XVALUE_TO_STRING || conversion->operandCount!=1) return NULL;
    size_t first=function->firstInstruction;
    size_t end=first+function->instructionCount;
    if ((size_t)(conversion-module->instructions)+1>=end) return NULL;
    const XL6_IrInstruction* test=conversion+1;
    const XL6_IrBlock* success=xl6IrCgenUniqueCheckedSuccess(module,function,test,conversion->result);
    if (!success || success->instructionCount<3) return NULL;
    const XL6_IrInstruction* store=&module->instructions[success->firstInstruction];
    if (store->kind!=XL6_IR_INSTR_STORE || store->operandCount!=1 ||
        module->operands[store->firstOperand]!=conversion->result) return NULL;
    const XL6_IrStorage* slot=xl6IrCgenStorageGet(module,store->targetSymbol);
    if (!slot || slot->kind!=XL6_IR_STORAGE_TEMPORARY || slot->cellType ||
        slot->owner!=function->declaration || slot->type!=conversion->type) return NULL;

    const XL6_IrCgenValueSite* converted=xl6IrCgenValueSite(module,conversion->result);
    if (converted && (converted->useCount!=2 || converted->reassigned)) return NULL;
    const XL6_IrInstruction* load=NULL;
    size_t successEnd=success->firstInstruction+success->instructionCount;
    for (size_t i=first;i<end;++i) {
        const XL6_IrInstruction* ins=&module->instructions[i];
        if (ins->targetSymbol==slot->symbol && ins!=store && ins->kind!=XL6_IR_INSTR_RELEASE) {
            if (load || ins->kind!=XL6_IR_INSTR_LOAD || ins<=store || i>=successEnd) return NULL;
            load=ins;
        }
        if (converted || ins==test || ins==store) continue;
        for (size_t p=0;p<ins->operandCount;++p)
            if (module->operands[ins->firstOperand+p]==conversion->result) return NULL;
    }
    if (!load) return NULL;
    const XL6_IrInstruction* read=NULL;
    const XL6_IrCgenValueSite* loaded=xl6IrCgenValueSite(module,load->result);
    if (loaded && (loaded->useCount!=1 || loaded->reassigned)) return NULL;
    size_t readStart=loaded ? loaded->firstUse-1 : first;
    size_t readEnd=loaded ? loaded->firstUse : end;
    for (size_t i=readStart;i<readEnd;++i) {
        const XL6_IrInstruction* ins=&module->instructions[i];
        for (size_t p=0;p<ins->operandCount;++p) {
            if (module->operands[ins->firstOperand+p]!=load->result) continue;
            if (read || ins<=load || !xl6IrCgenTextViewRead(module,ins,p)) return NULL;
            read=ins;
        }
    }
    if (!read || !xl6IrCgenTextViewReadPath(module,function,success,store,read)) return NULL;
    if (proof) { proof->read=read; proof->load=load; }
    return slot;
}

static const XL6_IrCgenTextValue* xl6IrCgenTextValue(const XL6_IrModule* module,XL6_IrValueId value)
{
    const XL6_IrCgenValueIndex* table=xl6IrCgenActiveValues;
    if (!table || table->module!=module || !table->textValues || value>=table->count) return NULL;
    const XL6_IrCgenTextValue* text=&table->textValues[value];
    return text->operation ? text : NULL;
}

static const XL6_IrCgenTextSlot* xl6IrCgenTextSlot(const XL6_IrModule* module,const XL6_IrStorage* slot)
{
    const XL6_IrCgenValueIndex* table=xl6IrCgenActiveValues;
    if (!slot || !table || table->module!=module || !table->textSlots) return NULL;
    const XL6_IrCgenTextSlot* text=&table->textSlots[slot-module->storages];
    return text->owner || text->borrowed ? text : NULL;
}

static XL6_IrValueId xl6IrCgenPrivateArrayView(const XL6_IrModule* module,XL6_IrValueId value)
{
    const XL6_IrCgenValueSite* site=xl6IrCgenValueSite(module,value);
    return site ? site->arrayView : XL6_IR_VALUE_INVALID;
}

static const XL6_IrCgenArraySlot* xl6IrCgenPrivateArraySlot(
    const XL6_IrModule* module,const XL6_IrStorage* slot)
{
    const XL6_IrCgenValueIndex* table=xl6IrCgenActiveValues;
    if (!slot || !table || table->module!=module || !table->arraySlots) return NULL;
    const XL6_IrCgenArraySlot* entry=&table->arraySlots[slot-module->storages];
    return entry->iterator || entry->elidedScalar || entry->borrowedValue || entry->localI64Array ? entry : NULL;
}

static bool xl6IrCgenArrayReleaseOmitted(const XL6_IrCgenArraySlot* array)
{
    return array && (array->onStack || array->borrowedValue ||
        (array->localI64Array && array->borrowedSnapshot));
}

static const XL6_IrInstruction* xl6IrCgenBorrowedXvalueCleanupEnd(
    const XL6_IrModule* module,const XL6_IrInstruction* begin,size_t remaining)
{
    if (remaining<4 || begin->kind!=XL6_IR_INSTR_CLEANUP_BEGIN ||
        begin->errorScope!=(size_t)(begin-module->instructions)+1) return NULL;
    const XL6_IrInstruction* end=begin+1;
    while (end<begin+remaining-2 && end->kind==XL6_IR_INSTR_RELEASE &&
           end->errorScope==begin->errorScope) ++end;
    if (end==begin+1 || end!=begin+remaining-2 || end->kind!=XL6_IR_INSTR_CLEANUP_END ||
        end->errorScope!=begin->errorScope || !end->result ||
        end[1].kind!=XL6_IR_INSTR_ERROR_TEST || end[1].operandCount!=1 ||
        module->operands[end[1].firstOperand]!=end->result) return NULL;
    return end;
}

/* One staged store, one load, and one release on each call outcome. */
enum { XL6_CGEN_DIRECT_BORROW_USES = 3, XL6_CGEN_STAGED_BORROW_USES = 4 };

/* Index publication and staged uses once. A captured or address-taken
 * slot may be replaced by reentrant code while a call is active. */
static bool xl6IrCgenIndexBorrowSlots(const XL6_IrModule* module,XL6_IrCgenValueIndex* table)
{
    if (table->borrowSlots) return true;
    table->borrowSlots=calloc(module->storageCount,sizeof(*table->borrowSlots));
    if (!table->borrowSlots) return false;
    for (size_t i=0;i<module->closureCaptureCount;++i) {
        const XL6_IrStorage* storage=xl6IrCgenStorageGet(module,module->closureCaptures[i].sourceSymbol);
        if (storage) table->borrowSlots[storage-module->storages].mayAlias=true;
    }
    for (size_t i=0;i<module->instructionCount;++i) {
        const XL6_IrInstruction* use=&module->instructions[i];
        if (!use->targetSymbol) continue;
        const XL6_IrStorage* storage=xl6IrCgenStorageGet(module,use->targetSymbol);
        if (!storage) continue;
        XL6_IrCgenBorrowSlot* slot=&table->borrowSlots[storage-module->storages];
        if (slot->uses<=XL6_CGEN_STAGED_BORROW_USES) ++slot->uses;
        if (use->kind==XL6_IR_INSTR_STORE && slot->stores<2) ++slot->stores;
        if (use->kind!=XL6_IR_INSTR_LOAD && use->kind!=XL6_IR_INSTR_STORE &&
            use->kind!=XL6_IR_INSTR_MOVE && use->kind!=XL6_IR_INSTR_RELEASE)
            slot->mayAlias=true;
    }
    return true;
}

/* Match one unescaped staging slot and the owner that remains live for
 * the call. The caller has checked the releases on every outcome. */
static bool xl6IrCgenBorrowStagedXvalue(const XL6_IrModule* module,
    const XL6_IrFunction* function,XL6_IrCgenValueIndex* table,
    const XL6_IrInstruction* input,bool call,unsigned expectedUses)
{
    const XL6_IrInstruction* store=input-1;
    const XL6_IrInstruction* retain=input-2;
    const XL6_IrInstruction* source=input-3;
    const XL6_IrStorage* stage=xl6IrCgenStorageGet(module,input->targetSymbol);
    const XL6_IrStorage* owner=xl6IrCgenStorageGet(module,source->targetSymbol);
    if (!stage || !owner || stage==owner || stage->kind!=XL6_IR_STORAGE_TEMPORARY ||
        stage->owner!=function->declaration || owner->owner!=function->declaration ||
        stage->cellType || owner->cellType || owner->type!=stage->type || input->type!=stage->type ||
        source->kind!=XL6_IR_INSTR_LOAD || source->type!=stage->type ||
        retain->kind!=XL6_IR_INSTR_RUNTIME_CALL || retain->runtimeOp!=XL6_IR_RUNTIME_XVALUE_RETAIN ||
        retain->operandCount!=1 || module->operands[retain->firstOperand]!=source->result ||
        !retain->result || table->sites[retain->result].useCount!=1 || table->sites[retain->result].reassigned ||
        store->kind!=XL6_IR_INSTR_STORE || store->targetSymbol!=stage->symbol ||
        store->operandCount!=1 || module->operands[store->firstOperand]!=retain->result)
        return false;
    if (owner->kind!=XL6_IR_STORAGE_LOCAL) {
        XL6_IrParameterAbi abi=xl6IrCgenStorageParameterAbi(module,owner,NULL);
        /* Ordinary managed BORROW parameters already have their local
         * owner after the function's verified entry adaptation. */
        if (owner->kind!=XL6_IR_STORAGE_PARAMETER ||
            (abi!=XL6_IR_PARAMETER_ABI_VALUE &&
             (!call || (abi!=XL6_IR_PARAMETER_ABI_BORROW && abi!=XL6_IR_PARAMETER_ABI_OWNED))))
            return false;
    }
    if (!xl6IrCgenIndexBorrowSlots(module,table)) return false;
    const XL6_IrCgenBorrowSlot* stagedUse=&table->borrowSlots[stage-module->storages];
    if (stagedUse->uses!=expectedUses || stagedUse->mayAlias ||
        table->borrowSlots[owner-module->storages].mayAlias) return false;
    if (!table->arraySlots)
        table->arraySlots=calloc(module->storageCount,sizeof(*table->arraySlots));
    if (!table->arraySlots) return false;
    XL6_IrCgenArraySlot* slot=&table->arraySlots[stage-module->storages];
    slot->borrowedValue=source->result;
    slot->borrowedCall=call;
    table->sites[retain->result].borrowedXvalueRetain=true;
    return true;
}

static bool xl6IrCgenDirectBorrowScalar(const XL6_IrModule* module,XL6_IrTypeId id)
{
    const XL6_IrType* type=xl6IrTypeGet(&module->types,id);
    return type && type->ownershipAbi==XL6_IR_OWNERSHIP_ABI_TRIVIAL && type->nullAbi==XL6_IR_NULL_ABI_NONE &&
        (type->cAbi==XL6_IR_C_ABI_BOOL || type->cAbi==XL6_IR_C_ABI_I64 || type->cAbi==XL6_IR_C_ABI_U64 ||
         type->cAbi==XL6_IR_C_ABI_F64 || (type->cAbi>=XL6_IR_C_ABI_C_CHAR && type->cAbi<=XL6_IR_C_ABI_C_WCHAR));
}

/* A direct no-raise C call has no error edge between the call and argument
 * cleanup. Match one borrowed xvalue and only trivial scalar companions.
 * Cleanup itself can still fail and retains its original error branch. */
static void xl6IrCgenBorrowDirectArgument(const XL6_IrModule* module,const XL6_IrFunction* function,
    XL6_IrCgenValueIndex* table,const XL6_IrInstruction* start,const XL6_IrInstruction* end)
{
    const XL6_IrInstruction* call=end-3;
    if (call->kind!=XL6_IR_INSTR_CALL || call->dispatchSlot || !call->operandCount ||
        ((call->result || call->type) && !xl6IrCgenDirectBorrowScalar(module,call->type)) ||
        xl6IrCgenBorrowedXvalueCleanupEnd(module,call+1,4)!=end ||
        table->sites[end->result].reassigned || table->sites[end->result].useCount!=1) return;
    const XL6_IrCallTarget* target=xl6IrCallTargetGet(module,call->targetSymbol);
    if (!target || target->kind!=XL6_IR_CALL_TARGET_EXTERN_C || target->runtimeBridge!=XL6_IR_RUNTIME_BRIDGE_NONE ||
        target->foreignOperationAbi!=XL6_IR_FOREIGN_OPERATION_CALL || target->returnType!=call->type ||
        target->errorAbi!=XL6_IR_ERROR_ABI_NO_RAISE || target->errorPhysicalAbi!=XL6_IR_CALL_ERROR_PHYSICAL_NONE ||
        target->resultPhysicalAbi!=XL6_IR_CALL_RESULT_PHYSICAL_DIRECT ||
        target->resultConversionAbi!=XL6_IR_CALL_RESULT_CONVERSION_DIRECT ||
        target->variadicAbi!=XL6_IR_CALL_VARIADIC_NONE || target->parameterCount!=call->operandCount ||
        !target->parameterAbis || !target->parameterPhysicalAbis || !target->parameterTypes ||
        xl6IrForeignRetainGet(module,target)) return;
    XL6_IrValueId argument=0;
    for (size_t p=0;p<call->operandCount;++p) {
        if (target->parameterConstraintAbis && target->parameterConstraintAbis[p]!=XL6_IR_CALL_PARAMETER_CONSTRAINT_NONE) return;
        bool direct=target->parameterPhysicalAbis[p]==XL6_IR_CALL_PARAMETER_PHYSICAL_DIRECT;
        if (direct && target->parameterAbis[p]==XL6_IR_PARAMETER_ABI_VALUE &&
            xl6IrCgenDirectBorrowScalar(module,target->parameterTypes[p])) continue;
        const XL6_IrType* type=xl6IrTypeGet(&module->types,target->parameterTypes[p]);
        if (argument || target->parameterAbis[p]!=XL6_IR_PARAMETER_ABI_BORROW ||
            (!direct && target->parameterPhysicalAbis[p]!=XL6_IR_CALL_PARAMETER_PHYSICAL_CONST_XVALUE_BORROW) ||
            !type || type->cAbi!=XL6_IR_C_ABI_RUNTIME_XVALUE_PTR || xl6IrForeignDataSnapshotGet(module,target,p)) return;
        argument=module->operands[call->firstOperand+p];
    }
    if (!argument || table->sites[argument].useCount!=1 || table->sites[argument].reassigned) return;
    const XL6_IrInstruction* cursor=call;
    while (cursor>start && xl6IrCgenPureScalar(module,function,cursor-1)) --cursor;
    if (cursor<start+4 || cursor[-1].kind!=XL6_IR_INSTR_LOAD || cursor[-1].result!=argument ||
        cursor[-1].targetSymbol!=end[-1].targetSymbol) return;
    if (xl6IrCgenBorrowStagedXvalue(module,function,table,cursor-1,true,XL6_CGEN_DIRECT_BORROW_USES))
        table->sites[end->result].stackCleanupBranch=true;
}

static bool xl6IrCgenBorrowingArithmetic(const XL6_IrInstruction* instruction)
{
    /* These resident helpers borrow their inputs and return an independent
     * xvalue. In particular, dynamic + may concatenate arrays or strings. */
    XL6_IrRuntimeOp op=instruction->runtimeOp;
    return instruction->operandCount==2
        ? op>=XL6_IR_RUNTIME_XVALUE_BINARY_ADD && op<=XL6_IR_RUNTIME_XVALUE_BINARY_SHR
        : instruction->operandCount==1 &&
          op>=XL6_IR_RUNTIME_XVALUE_UNARY_POS && op<=XL6_IR_RUNTIME_XVALUE_UNARY_BIT_NOT;
}

/* These built-ins observe a receiver owned by the caller. Require plain
 * element storage so resizing cannot invoke a user initializer or drop.
 * This proves lifetime only. Shared arrays still use their normal methods. */
static bool xl6IrCgenArrayExtentMethod(const XL6_IrModule* module,const XL6_IrInstruction* call)
{
    if (call->kind!=XL6_IR_INSTR_RUNTIME_CALL || call->runtimeOp!=XL6_IR_RUNTIME_XVALUE_TYPED_COLLECTION_METHOD ||
        call->collectionAbi!=XL6_IR_COLLECTION_ARRAY ||
        (call->typedCollectionOp!=XL6_IR_TYPED_COLLECTION_RESERVE &&
         call->typedCollectionOp!=XL6_IR_TYPED_COLLECTION_RESIZE &&
         call->typedCollectionOp!=XL6_IR_TYPED_COLLECTION_CAPACITY) ||
        call->operandCount!=(call->typedCollectionOp==XL6_IR_TYPED_COLLECTION_CAPACITY ? 1u : 2u)) return false;
    const XL6_IrInstruction* load=xl6IrCgenValueDefinition(module,module->operands[call->firstOperand],NULL);
    const XL6_IrType* type=load ? xl6IrTypeGet(&module->types,load->type) : NULL;
    return type && type->sequenceLayout.role==XL6_IR_SEQUENCE_ROLE_ARRAY &&
        type->sequenceLayout.abi==XL6_IR_SEQUENCE_LAYOUT_PRIMITIVE_V2 &&
        type->sequenceLayout.transferAbi==XL6_IR_RUNTIME_RESOURCE_PAYLOAD_TRIVIAL_COPY;
}

/* Walk the evaluated operands and the matching cleanup releases backwards
 * through the caller's acquisition order. A later impure evaluation blocks
 * borrowing earlier operands. Already proved later operands can still use
 * their original owners while the remaining releases run normally. */
static bool xl6IrCgenPlanBorrowedXvalueOperands(const XL6_IrModule* module,
    const XL6_IrFunction* function)
{
    XL6_IrCgenValueIndex* table=xl6IrCgenActiveValues;
    if (!table || table->module!=module) return false;
    bool plannedArray=false;
    for (size_t b=function->firstBlock;b<function->firstBlock+function->blockCount;++b) {
        const XL6_IrBlock* block=&module->blocks[b];
        if (block->instructionCount<6) continue;
        const XL6_IrInstruction* start=&module->instructions[block->firstInstruction];
        const XL6_IrInstruction* consumer=start+block->instructionCount-2;
        const XL6_IrInstruction* test=consumer+1;
        if (consumer->kind==XL6_IR_INSTR_CLEANUP_END && block->instructionCount>=9) {
            xl6IrCgenBorrowDirectArgument(module,function,table,start,consumer);
            continue;
        }
        const XL6_IrCallTarget* target=NULL;
        bool arrayRead=false,extent=false;
        if (!consumer->result || table->sites[consumer->result].stackArrayOp ||
            table->sites[consumer->result].arrayView) continue;
        if (consumer->kind==XL6_IR_INSTR_CALL) {
            target=xl6IrCallTargetGet(module,consumer->targetSymbol);
            if (consumer->dispatchSlot || !target || target->kind!=XL6_IR_CALL_TARGET_INTERNAL ||
                target->parameterCount!=consumer->operandCount || !consumer->operandCount ||
                !target->parameterAbis || !target->parameterPhysicalAbis) continue;
        } else if (consumer->kind==XL6_IR_INSTR_RUNTIME_CALL) {
            arrayRead=consumer->operandCount==2 && xl6IrArrayScalarReadRuntimeOpIs(consumer->runtimeOp);
            extent=xl6IrCgenArrayExtentMethod(module,consumer);
            if (!arrayRead && !extent && !xl6IrCgenBorrowingArithmetic(consumer)) continue;
        } else continue;

        bool receiverOnly=arrayRead || extent;
        const XL6_IrBlock* normal=xl6IrCgenUniqueCheckedSuccess(module,function,test,consumer->result);
        if (!normal || test->falseTarget==test->trueTarget ||
            test->falseTarget<=function->firstBlock ||
            test->falseTarget>function->firstBlock+function->blockCount) continue;
        const XL6_IrInstruction* cleanup=&module->instructions[normal->firstInstruction];
        size_t cleanupCount=normal->instructionCount;
        if (!receiverOnly && cleanupCount>=5 && cleanup[0].kind==XL6_IR_INSTR_STORE &&
            cleanup[0].operandCount==1 && module->operands[cleanup[0].firstOperand]==consumer->result &&
            cleanup[0].targetSymbol==cleanup[1].evaluationResult &&
            cleanup[0].evaluationScope==cleanup[1].errorScope) {
            ++cleanup;
            --cleanupCount;
        }
        const XL6_IrInstruction* end=xl6IrCgenBorrowedXvalueCleanupEnd(module,cleanup,cleanupCount);
        if (!end || (receiverOnly && end!=cleanup+2) ||
            table->sites[end->result].reassigned || table->sites[end->result].useCount!=1) continue;
        const XL6_IrBlock* failure=&module->blocks[test->falseTarget-1];
        const XL6_IrInstruction* unwind=&module->instructions[failure->firstInstruction];
        if (failure->instructionCount<2 || unwind[0].kind!=XL6_IR_INSTR_ERROR_UNWIND_BEGIN) continue;

        if (!receiverOnly) {
            for (size_t p=0;p<consumer->operandCount;++p) {
                XL6_IrCgenValueSite* site=&table->sites[module->operands[consumer->firstOperand+p]];
                if (site->useCount!=1 || site->firstUse!=(size_t)(consumer-module->instructions)+1) continue;
                bool borrowed=target
                    ? target->parameterAbis[p]==XL6_IR_PARAMETER_ABI_BORROW &&
                      target->parameterPhysicalAbis[p]==XL6_IR_CALL_PARAMETER_PHYSICAL_DIRECT
                    : xl6IrRuntimeOperandOwnership(consumer->runtimeOp,p)==XL6_IR_OPERAND_OWNERSHIP_OBSERVE;
                if (borrowed)
                    site->borrowedCallArgument=true;
            }
        }

        const XL6_IrInstruction* cursor=consumer;
        /* reserve(payload.length) reads only the length of a direct bytes
         * slot. Never skip an arbitrary argument evaluation or a call. */
        if (extent && consumer->operandCount==2 && cursor[-1].kind==XL6_IR_INSTR_RUNTIME_CALL &&
            cursor[-1].runtimeOp==XL6_IR_RUNTIME_BYTES_LENGTH && cursor[-1].operandCount==1 &&
            cursor[-1].result==module->operands[consumer->firstOperand+1] &&
            cursor[-2].kind==XL6_IR_INSTR_LOAD && cursor[-2].result==module->operands[cursor[-1].firstOperand] &&
            xl6IrCgenDirectScalarSlot(module,function,cursor-2)) cursor-=2;
        bool anchoredAdd=consumer->kind==XL6_IR_INSTR_RUNTIME_CALL &&
            consumer->runtimeOp==XL6_IR_RUNTIME_XVALUE_BINARY_ADD && end==cleanup+3;
        const XL6_IrInstruction* drop=cleanup+1;
        for (;drop<end;++drop) {
            size_t unwindIndex=(size_t)(drop-cleanup);
            if (unwindIndex>=failure->instructionCount || unwind[unwindIndex].kind!=XL6_IR_INSTR_RELEASE ||
                unwind[unwindIndex].targetSymbol!=drop->targetSymbol ||
                unwind[unwindIndex].errorScope!=unwind[0].errorScope) break;
            while (cursor>start && xl6IrCgenPureScalar(module,function,cursor-1)) --cursor;
            if (cursor<start+4) break;
            const XL6_IrInstruction* input=cursor-1;
            if (input->kind!=XL6_IR_INSTR_LOAD || input->targetSymbol!=drop->targetSymbol ||
                table->sites[input->result].useCount!=1 || table->sites[input->result].reassigned) break;
            if (receiverOnly ? input->result!=module->operands[consumer->firstOperand] :
                !table->sites[input->result].borrowedCallArgument) break;
            if (!xl6IrCgenBorrowStagedXvalue(module,function,table,input,!arrayRead,XL6_CGEN_STAGED_BORROW_USES)) break;
            cursor=input-3;
            plannedArray|=arrayRead;
        }
        if (drop==end) {
            table->sites[end->result].stackCleanupBranch=true;
            /* Every operand borrows a live private slot or the activation's
             * guaranteed parameter lifetime. No callback can rebind its
             * owner during allocation. Keep the general runtime path for
             * all other shapes and for callers outside this proof. */
            if (anchoredAdd) table->sites[consumer->result].anchoredXvalueAdd=true;
        }
    }
    return plannedArray;
}

/* Array literals build a fresh array in a temporary and move it into the
 * source binding. No user code can observe either handle on this path. */
static const XL6_IrInstruction* xl6IrCgenFreshArrayLiteral(const XL6_IrModule* module,const XL6_IrFunction* function,
    const XL6_IrInstruction* binding)
{
    XL6_IrValueId value=module->operands[binding->firstOperand];
    size_t index;
    const XL6_IrInstruction* load=xl6IrCgenValueDefinition(module,value,&index);
    if (!load || load->kind!=XL6_IR_INSTR_LOAD ||
        index+1>=(size_t)(binding-module->instructions)) return NULL;
    const XL6_IrInstruction* move=binding-1;
    const XL6_IrStorage* temporary=xl6IrCgenStorageGet(module,load->targetSymbol);
    if (!temporary || temporary->kind!=XL6_IR_STORAGE_TEMPORARY || temporary->cellType ||
        temporary->owner!=function->declaration || move->kind!=XL6_IR_INSTR_MOVE ||
        move->targetSymbol!=load->targetSymbol || move->operandCount!=1 ||
        module->operands[move->firstOperand]!=value) return NULL;
    const XL6_IrNode* literal=xl6IrNodeGet(module,load->origin);
    if (!literal || literal->kind!=XL6_IR_NODE_COLLECTION) return NULL;
    const XL6_IrInstruction* create=NULL;
    size_t end=function->firstInstruction+function->instructionCount;
    for (size_t i=function->firstInstruction;i<end;++i) {
        const XL6_IrInstruction* use=&module->instructions[i];
        if (use->targetSymbol==temporary->symbol && use!=load && use!=move && use->kind!=XL6_IR_INSTR_RELEASE) {
            if (create || i>=index || use->kind!=XL6_IR_INSTR_STORE || use->operandCount!=1) return NULL;
            const XL6_IrInstruction* initial=xl6IrCgenValueDefinition(module,module->operands[use->firstOperand],NULL);
            if (!initial || initial->kind!=XL6_IR_INSTR_RUNTIME_CALL || initial->runtimeOp!=XL6_IR_RUNTIME_ARRAY_CREATE)
                return NULL;
            create=initial;
        }
        if (use==binding || use==move ||
            (use->kind==XL6_IR_INSTR_RUNTIME_CALL && use->runtimeOp==XL6_IR_RUNTIME_XVALUE_ARRAY_APPEND_NEW &&
             use->origin==load->origin && i<(size_t)(binding-module->instructions))) continue;
        for (size_t q=0;q<use->operandCount;++q)
            if (module->operands[use->firstOperand+q]==value) return NULL;
    }
    return create;
}

/* An immutable literal may be observed through Count or an already proved
 * scalar evaluation borrow. The second load is the borrow's temporary. */
static const XL6_IrInstruction* xl6IrCgenIndexedArrayUse(const XL6_IrModule* module,
    const XL6_IrInstruction* load,const XL6_IrInstruction** staged)
{
    XL6_IrCgenValueIndex* table=xl6IrCgenActiveValues;
    const XL6_IrCgenValueSite* observation=&table->sites[load->result];
    *staged=NULL;
    if (observation->useCount!=1 || observation->reassigned) return NULL;
    const XL6_IrInstruction* use=&module->instructions[observation->firstUse-1];
    if (use->kind!=XL6_IR_INSTR_RUNTIME_CALL || !use->result) return NULL;
    if (use->runtimeOp==XL6_IR_RUNTIME_XVALUE_COUNT && use->operandCount==1 &&
        !table->sites[use->result].reassigned && xl6IrCgenStackArrayTest(module,use) &&
        xl6IrCallErrorPhysicalUsesForeignScope(xl6IrCallInstructionErrorPhysicalAbi(module,use))) return use;
    if (!table->sites[use->result].borrowedXvalueRetain || use<module->instructions+1 || use-1!=load)
        return NULL;
    /* The receiver proof established retain, store, staged load, then read. */
    const XL6_IrInstruction* borrowed=use+2;
    const XL6_IrInstruction* read=&module->instructions[table->sites[borrowed->result].firstUse-1];
    if (read->runtimeOp!=XL6_IR_RUNTIME_XVALUE_ARRAY_AT_I64_INTEGER) return NULL;
    *staged=borrowed;
    return read;
}

static bool xl6IrCgenPlanIndexedStackArrays(const XL6_IrModule* module,
    const XL6_IrFunction* function,size_t* frameWords)
{
    XL6_IrCgenValueIndex* table=xl6IrCgenActiveValues;
    if (!table || table->module!=module || !table->arraySlots) return false;
    const XL6_IrInstruction* end=module->instructions+function->firstInstruction+function->instructionCount;
    bool planned=false;
    for (const XL6_IrInstruction* binding=module->instructions+function->firstInstruction;binding<end;++binding) {
        if (binding->kind!=XL6_IR_INSTR_STORE || binding->operandCount!=1) continue;
        const XL6_IrType* type=xl6IrTypeGet(&module->types,binding->type);
        if (!type || type->collectionAbi!=XL6_IR_COLLECTION_ARRAY ||
            type->kind!=XL6_IR_TYPE_GENERIC_INSTANCE || type->paramCount!=1 || !type->params) continue;
        const XL6_IrStorage* slot=xl6IrCgenStorageGet(module,binding->targetSymbol);
        if (!slot || slot->kind!=XL6_IR_STORAGE_LOCAL || slot->owner!=function->declaration ||
            slot->cellType || slot->type!=binding->type || xl6IrCgenPrivateArraySlot(module,slot)) continue;
        bool valid=true,hasIndex=false;
        for (size_t c=0;valid && c<module->closureCaptureCount;++c)
            valid=module->closureCaptures[c].sourceSymbol!=slot->symbol;
        for (const XL6_IrInstruction* ins=module->instructions+function->firstInstruction;valid && ins<end;++ins) {
            if (ins==binding || ins->targetSymbol!=slot->symbol || ins->kind==XL6_IR_INSTR_RELEASE) continue;
            const XL6_IrInstruction* staged=NULL;
            valid=ins->kind==XL6_IR_INSTR_LOAD && ins->result && ins->type==slot->type &&
                xl6IrCgenIndexedArrayUse(module,ins,&staged)!=NULL;
            hasIndex|=staged!=NULL;
        }
        if (!valid || !hasIndex) continue;
        const XL6_IrInstruction* create=xl6IrCgenFreshArrayLiteral(module,function,binding);
        XL6_IrCgenStackLiteral shape;
        if (!create || create->type!=slot->type ||
            !xl6IrCgenStackLiteralLayout(module,create,binding,type->params[0],*frameWords,&shape)) continue;

        XL6_IrValueId array=create->result;
        const XL6_IrStorage* literal=xl6IrCgenStorageGet(module,shape.load->targetSymbol);
        table->arraySlots[literal-module->storages]=(XL6_IrCgenArraySlot){.iterator=array,.onStack=true};
        table->arraySlots[slot-module->storages]=(XL6_IrCgenArraySlot){.iterator=array,.onStack=true};
        xl6IrCgenMarkStackArrayValue(table,create,array,XL6_STACK_ARRAY_STORAGE,shape.length);
        xl6IrCgenMarkStackLiteral(table,&shape,array,frameWords);
        for (const XL6_IrInstruction* load=module->instructions+function->firstInstruction;load<end;++load) {
            if (load->kind!=XL6_IR_INSTR_LOAD || load->targetSymbol!=slot->symbol) continue;
            const XL6_IrInstruction* staged;
            const XL6_IrInstruction* use=xl6IrCgenIndexedArrayUse(module,load,&staged);
            xl6IrCgenMarkStackArrayValue(table,load,array,XL6_STACK_ARRAY_OMIT,0);
            if (staged) xl6IrCgenMarkStackArrayValue(table,staged,array,XL6_STACK_ARRAY_OMIT,0);
            xl6IrCgenMarkStackArrayValue(table,use,array,
                staged ? XL6_STACK_ARRAY_INDEX : XL6_STACK_ARRAY_CHECKED_COUNT,shape.length);
        }
        planned=true;
    }
    return planned;
}

static bool xl6IrCgenPlanPrivateI64Arrays(const XL6_IrModule* module,
    const XL6_IrFunction* function,size_t* stackWords)
{
    XL6_IrCgenValueIndex* table=xl6IrCgenActiveValues;
    if (!table || table->module!=module) return false;
    bool planned=false;
    size_t first=function->firstInstruction;
    size_t end=first+function->instructionCount;
    for (size_t i=first;i<end;++i) {
        const XL6_IrInstruction* start=&module->instructions[i];
        /* An owned literal moves straight into the loop's Count temporary.
         * A named local instead goes through a shallow snapshot. */
        bool direct=start->kind==XL6_IR_INSTR_STORE && end-i>=3 &&
            start[1].kind==XL6_IR_INSTR_LOAD && start[1].targetSymbol==start->targetSymbol &&
            start[2].kind==XL6_IR_INSTR_RUNTIME_CALL && start[2].runtimeOp==XL6_IR_RUNTIME_XVALUE_COUNT;
        if (start->operandCount!=1 || (!direct && (function->kind!=XL6_IR_FUNCTION_USER ||
            start->kind!=XL6_IR_INSTR_RUNTIME_CALL || start->runtimeOp!=XL6_IR_RUNTIME_XVALUE_CLONE))) continue;
        const XL6_IrNode* loop=xl6IrNodeGet(module,start->origin);
        if (!loop || loop->kind!=XL6_IR_NODE_LOOP ||
            loop->loopResourceAbi!=(direct ? XL6_IR_LOOP_RESOURCE_XVALUE_OWNED_ITERATOR_RELEASE :
                                            XL6_IR_LOOP_RESOURCE_XVALUE_SHALLOW_SNAPSHOT_RELEASE) ||
            (loop->loopAbi!=XL6_IR_LOOP_ABI_XVALUE_ARRAY_I64_VALUE &&
             loop->loopAbi!=XL6_IR_LOOP_ABI_XVALUE_ARRAY_I64_INDEX_VALUE)) continue;
        XL6_IrValueId input=module->operands[start->firstOperand];
        const XL6_IrInstruction* load=xl6IrCgenValueDefinition(module,input,NULL);
        if (!load || load->kind!=XL6_IR_INSTR_LOAD || (!direct && table->sites[input].useCount!=1)) continue;
        const XL6_IrStorage* slot=xl6IrCgenStorageGet(module,load->targetSymbol);
        if (!slot || slot->kind!=(direct ? XL6_IR_STORAGE_TEMPORARY : XL6_IR_STORAGE_LOCAL) || slot->cellType ||
            slot->owner!=function->declaration) continue;
        bool captured=false;
        for (size_t c=0;c<module->closureCaptureCount;++c)
            if (module->closureCaptures[c].sourceSymbol==slot->symbol) { captured=true;break; }
        if (captured) continue;
        const XL6_IrInstruction* binding=direct ? start : NULL;
        const XL6_IrInstruction* count=NULL;
        const XL6_IrInstruction* item=NULL;
        for (size_t j=first;j<end;++j) {
            const XL6_IrInstruction* ins=&module->instructions[j];
            if (!direct && ins->targetSymbol==slot->symbol && ins!=load && ins->kind!=XL6_IR_INSTR_RELEASE) {
                if (binding || ins->kind!=XL6_IR_INSTR_STORE ||
                    j>=i || ins->operandCount!=1) { binding=NULL;break; }
                binding=ins;
            }
            if (ins->origin!=start->origin || ins->kind!=XL6_IR_INSTR_RUNTIME_CALL) continue;
            if (ins->runtimeOp==XL6_IR_RUNTIME_XVALUE_COUNT) {
                if (count) { binding=NULL;break; }
                count=ins;
            }
            if (ins->runtimeOp==XL6_IR_RUNTIME_XVALUE_ARRAY_AT_I64_INTEGER) {
                if (item) { binding=NULL;break; }
                item=ins;
            }
        }
        if (!binding || !count || !item || count<=start || item<=count) continue;
        const XL6_IrInstruction* create=xl6IrCgenFreshArrayLiteral(module,function,binding);
        if (!create) continue;
        if (!table->arraySlots) {
            table->arraySlots=calloc(module->storageCount,sizeof(*table->arraySlots));
            if (!table->arraySlots) return false;
        }
        if (!direct) {
            planned=true;
            table->arraySlots[slot-module->storages].iterator=start->result;
            /* Only a shallow snapshot can fall back to a cached heap view. */
            table->sites[module->operands[binding->firstOperand]].arrayView=start->result;
            table->sites[start->result].arrayView=item->result;
            table->sites[count->result].arrayView=start->result;
            table->sites[item->result].arrayView=start->result;
        }

        /* The hidden loop owner has one publication, from the same owned
         * value observed by Count. It can release its nonfinal reference
         * directly when the original slot still owns that value. */
        if (item->operandCount!=2 || count->operandCount!=1) continue;
        const XL6_IrInstruction* itemLoad=xl6IrCgenValueDefinition(module,module->operands[item->firstOperand],NULL);
        const XL6_IrStorage* snapshot=itemLoad && itemLoad->kind==XL6_IR_INSTR_LOAD
            ? xl6IrCgenStorageGet(module,itemLoad->targetSymbol) : NULL;
        if (!snapshot || snapshot==slot || snapshot->kind!=XL6_IR_STORAGE_LOCAL ||
            snapshot->type!=start->type || snapshot->owner!=function->declaration ||
            snapshot->declaration!=start->origin || snapshot->cellType) continue;
        const XL6_IrInstruction* publish=NULL;
        for (size_t j=first;j<end;++j) {
            const XL6_IrInstruction* ins=&module->instructions[j];
            if (ins->targetSymbol!=snapshot->symbol || ins==itemLoad || ins->kind==XL6_IR_INSTR_RELEASE) continue;
            if (publish || ins->kind!=XL6_IR_INSTR_STORE || ins->operandCount!=1 || ins<=count || ins>=item ||
                module->operands[ins->firstOperand]!=module->operands[count->firstOperand]) {
                publish=NULL;
                break;
            }
            publish=ins;
        }
        if (publish) {
            if (!direct) table->arraySlots[snapshot-module->storages]=
                (XL6_IrCgenArraySlot){.iterator=start->result,.source=slot->symbol};
            xl6IrCgenPlanStackArray(module,function,create,binding,load,direct ? NULL : start,count,item,publish,stackWords);
            if (table->sites[item->result].stackArrayOp==XL6_STACK_ARRAY_AT) planned=true;
        }
    }
    return planned;
}

static int xl6IrCgenEmitPrivateArray(XL6_Output* out,const XL6_IrModule* module,
    const XL6_IrInstruction* ins,size_t index,XL6_IrValueId view,XL6_DiagList* diags)
{
    unsigned result=ins->result;
    bool scoped=xl6IrCallErrorPhysicalUsesForeignScope(xl6IrCallInstructionErrorPhysicalAbi(module,ins));
    if (scoped) xl6OutputPrintf(out,"    xl6_foreign_error_result fr%zu={true,NULL};\n",index);
    if (ins->runtimeOp==XL6_IR_RUNTIME_XVALUE_CLONE) {
        const XL6_IrInstruction* item=xl6IrCgenValueDefinition(module,view,NULL);
        const XL6_IrType* receiver=xl6IrArrayScalarReadReceiverType(module,item);
        const XL6_IrType* element=xl6IrTypeGet(&module->types,item->type);
        unsigned input=module->operands[ins->firstOperand];
        xl6OutputPrintf(out,"    extern const int64_t* xl6ArrayPrivateI64DataV1(const xvalue*,uint64_t,uint64_t,size_t*);\n"
            "    bool private_array_attempt_%u=xrtGetError()==NULL;\n"
            "    if (private_array_attempt_%u && !private_array_cache_%u) "
            "private_array_cache_%u=xl6ArrayPrivateI64DataV1(v%u,0x%016llXULL,0x%016llXULL,&private_array_count_%u);\n"
            "    private_array_%u=private_array_attempt_%u ? private_array_cache_%u : NULL;\n"
            "    if (private_array_%u) v%u=xrtValueRetain(v%u); "
            "else if (private_array_attempt_%u && xrtGetError()) v%u=NULL; else {\n",
            result,result,result,result,input,(unsigned long long)receiver->typeValueId,
            (unsigned long long)element->typeValueId,result,result,result,result,result,result,input,result,result);
    } else if (ins->runtimeOp==XL6_IR_RUNTIME_XVALUE_COUNT) {
        xl6OutputPrintf(out,"    if (private_array_%u) v%u=(int64_t)private_array_count_%u; else {\n",
            (unsigned)view,result,(unsigned)view);
    } else {
        unsigned position=module->operands[ins->firstOperand+1];
        xl6OutputPrintf(out,"    if (private_array_%u && (uint64_t)v%u<private_array_count_%u) "
            "v%u=private_array_%u[(size_t)v%u]; else {\n",
            (unsigned)view,position,(unsigned)view,result,(unsigned)view,position);
    }
    if (!xl6IrCgenEmitRuntimeCallWithOutcome(out,module,ins,index,scoped,diags)) return 0;
    xl6OutputPuts("    }\n",out);
    return !xl6OutputHasFailed(out);
}

static bool xl6IrCgenEnsureTextPlan(const XL6_IrModule* module,XL6_IrCgenValueIndex* table)
{
    if (!table->textSlots) table->textSlots=calloc(module->storageCount,sizeof(*table->textSlots));
    if (!table->textValues) table->textValues=calloc(table->count,sizeof(*table->textValues));
    return table->textSlots && table->textValues;
}

/* Prove each comparison operand independently. Only the checked literal
 * may initialize this temporary, and only equality may read its bytes.
 * All cleanup paths must treat the static bytes as borrowed. */
static bool xl6IrCgenPlanTextComparisonLiteral(const XL6_IrModule* module,const XL6_IrFunction* function,
    XL6_IrCgenValueIndex* table,XL6_IrValueId input)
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
    const XL6_IrInstruction* literal=xl6IrCgenValueDefinition(module,module->operands[store->firstOperand],NULL);
    if (!literal || literal<module->instructions+function->firstInstruction || literal+1>=store ||
        literal->kind!=XL6_IR_INSTR_RUNTIME_CALL || literal->runtimeOp!=XL6_IR_RUNTIME_STRING_FROM_UTF8 ||
        literal->type!=slot->type || table->sites[literal->result].useCount!=2 ||
        table->sites[literal->result].reassigned) return false;
    const XL6_IrBlock* success=xl6IrCgenUniqueCheckedSuccess(module,function,literal+1,literal->result);
    if (!success || &module->instructions[success->firstInstruction]!=store ||
        !xl6IrCgenEnsureTextPlan(module,table)) return false;
    table->textSlots[slot-module->storages]=(XL6_IrCgenTextSlot){.borrowed=true};
    table->textValues[literal->result]=(XL6_IrCgenTextValue){0,XL6_TEXT_VALUE_LITERAL};
    return true;
}

typedef struct XL6_IrCgenUnboxedTextUse {
    const XL6_IrInstruction* load;
    const XL6_IrInstruction* conversion;
    const XL6_IrStorage* view;
    XL6_IrCgenTextRead proof;
} XL6_IrCgenUnboxedTextUse;

static void xl6IrCgenMarkUnboxedTextUse(const XL6_IrModule* module,const XL6_IrFunction* function,
    XL6_IrCgenValueIndex* table,XL6_IrCgenTextSlot* slot,const XL6_IrCgenUnboxedTextUse* use)
{
    unsigned owner=slot->owner;
    const XL6_IrCgenTextValue omit={owner,XL6_TEXT_VALUE_OMIT};
    table->textSlots[use->view-module->storages]=(XL6_IrCgenTextSlot){.owner=owner,.borrowed=true};
    table->textValues[use->load->result]=omit;
    table->textValues[use->conversion->result]=omit;
    table->textValues[use->proof.load->result]=(XL6_IrCgenTextValue){owner,XL6_TEXT_VALUE_BORROW};

    /* The admitted string has a known byte extent. Keep the diagnostic
     * test for an invalid limit or an ambient error. */
    const XL6_IrInstruction* read=use->proof.read;
    if (read->kind==XL6_IR_INSTR_CALL && (read->operandCount==1 || read->operandCount==2) &&
        xl6IrCallInstructionErrorPhysicalAbi(module,read)==XL6_IR_CALL_ERROR_PHYSICAL_XRT_THREAD_ERROR) {
        table->textValues[use->proof.load->result]=omit;
        table->textValues[read->result]=(XL6_IrCgenTextValue){owner,XL6_TEXT_VALUE_LENGTH};
        if (read+1 < module->instructions+function->firstInstruction+function->instructionCount &&
            read[1].trueTarget != read[1].falseTarget &&
            xl6IrCgenUniqueCheckedSuccess(module,function,read+1,read->result))
            slot->checkedLengthSuccess=read[1].trueTarget;
        if (read->operandCount==2) {
            XL6_IrValueId limit=module->operands[read->firstOperand+1];
            const XL6_IrInstruction* definition=xl6IrCgenValueDefinition(module,limit,NULL);
            if (definition && definition->kind==XL6_IR_INSTR_CONST && definition->immediateText &&
                !strcmp(definition->immediateText,"-1LL") && table->sites[limit].useCount==1)
                table->textValues[limit]=omit;
        }
    }
}

static bool xl6IrCgenTextReleaseOmitted(const XL6_IrCgenTextSlot* slot,size_t instructionIndex)
{
    return slot->borrowed || slot->skipRelease==instructionIndex+1;
}

static bool xl6IrCgenTextDiagnosticTransparent(const XL6_IrModule* module,
    const XL6_IrFunction* function,const XL6_IrInstruction* ins)
{
    const XL6_IrCgenTextValue* text=xl6IrCgenTextValue(module,ins->result);
    if (text && (text->operation==XL6_TEXT_VALUE_OMIT ||
        text->operation==XL6_TEXT_VALUE_BORROW || text->operation==XL6_TEXT_VALUE_LITERAL)) return true;
    if (ins->kind==XL6_IR_INSTR_STORE && ins->operandCount==1) {
        text=xl6IrCgenTextValue(module,module->operands[ins->firstOperand]);
        if (text && text->operation==XL6_TEXT_VALUE_OMIT) return true;
        return xl6IrCgenScalarType(module,ins->type) && xl6IrCgenDirectScalarStore(module,function,ins);
    }
    if (ins->kind==XL6_IR_INSTR_RELEASE) {
        const XL6_IrCgenTextSlot* slot=xl6IrCgenTextSlot(module,xl6IrCgenStorageGet(module,ins->targetSymbol));
        return slot && xl6IrCgenTextReleaseOmitted(slot,ins-module->instructions);
    }
    return xl6IrCgenPureScalar(module,function,ins);
}

static bool xl6IrCgenTextLimitConstantSafe(const XL6_IrModule* module,XL6_IrValueId limit,bool unlimited)
{
    const XL6_IrInstruction* def=xl6IrCgenValueDefinition(module,limit,NULL);
    const XL6_IrCgenValueSite* site=xl6IrCgenValueSite(module,limit);
    if (!def || !site || site->reassigned || def->kind!=XL6_IR_INSTR_CONST || !def->immediateText) return false;
    const char* literal=def->immediateText;
    if (unlimited && !strcmp(literal,"-1LL")) return true;
    if (literal[0]<'0' || literal[0]>'9') return false;
    char* suffix;
    unsigned long long number=strtoull(literal,&suffix,10);
    return number<=INT64_MAX && !strcmp(suffix,"LL");
}

static bool xl6IrCgenTextLengthLimitSafe(const XL6_IrModule* module,const XL6_IrInstruction* read)
{
    return read->operandCount==1 ||
        xl6IrCgenTextLimitConstantSafe(module,module->operands[read->firstOperand+1],true);
}

/* A successful checked byteLen observed an empty thread diagnostic. Carry
 * that observation through unique forward edges and instructions that cannot
 * touch the diagnostic. The next length must itself be unable to raise. */
static void xl6IrCgenReuseTextDiagnostic(const XL6_IrModule* module,const XL6_IrFunction* function,
    XL6_IrCgenValueIndex* table,const XL6_IrInstruction* read,const unsigned char* readBlocks,unsigned exitFlag)
{
    const XL6_IrCgenTextValue* text=xl6IrCgenTextValue(module,read->result);
    if (!text || (text->operation!=XL6_TEXT_VALUE_LENGTH && text->operation!=XL6_TEXT_VALUE_LENGTH_CLEAN) ||
        read+1>=module->instructions+function->firstInstruction+function->instructionCount ||
        read[1].trueTarget==read[1].falseTarget) return;
    const XL6_IrInstruction* edge=read+1;
    const XL6_IrBlock* block=xl6IrCgenUniqueCheckedSuccess(module,function,edge,read->result);
    while (block && block->instructionCount && block->firstInstruction>(size_t)(edge-module->instructions)) {
        if (readBlocks && (readBlocks[block-module->blocks-function->firstBlock]&exitFlag)) return;
        const XL6_IrInstruction* last=&module->instructions[block->firstInstruction+block->instructionCount-1];
        for (const XL6_IrInstruction* ins=&module->instructions[block->firstInstruction];ins<last;++ins) {
            text=xl6IrCgenTextValue(module,ins->result);
            if (text && (text->operation==XL6_TEXT_VALUE_LENGTH || text->operation==XL6_TEXT_VALUE_LENGTH_CLEAN)) {
                if (ins+1==last && last->kind==XL6_IR_INSTR_ERROR_TEST && last->operandCount==1 &&
                    module->operands[last->firstOperand]==ins->result && xl6IrCgenTextLengthLimitSafe(module,ins))
                    table->textValues[ins->result].operation=XL6_TEXT_VALUE_LENGTH_CLEAN;
                return;
            }
            if (!xl6IrCgenTextDiagnosticTransparent(module,function,ins)) return;
        }
        if (last->kind==XL6_IR_INSTR_ERROR_TEST && last->operandCount==1) {
            text=xl6IrCgenTextValue(module,module->operands[last->firstOperand]);
            if (!text || (text->operation!=XL6_TEXT_VALUE_OMIT && text->operation!=XL6_TEXT_VALUE_LITERAL)) return;
        } else if (last->kind!=XL6_IR_INSTR_JUMP) return;
        edge=last;
        block=xl6IrCgenUniqueSuccess(module,function,edge);
    }
}

static void xl6IrCgenPlanTextDiagnostics(const XL6_IrModule* module,const XL6_IrFunction* function,
    const unsigned char* readBlocks,unsigned exitFlag)
{
    XL6_IrCgenValueIndex* table=xl6IrCgenActiveValues;
    size_t end=function->firstInstruction+function->instructionCount;
    for (size_t i=function->firstInstruction;i<end;++i) {
        const XL6_IrInstruction* ins=&module->instructions[i];
        if (ins->kind==XL6_IR_INSTR_CALL)
            xl6IrCgenReuseTextDiagnostic(module,function,table,ins,readBlocks,exitFlag);
    }
}

/* Keep the native temporary as the one physical owner. The short var and
 * its read-only conversions borrow from that owner. Publish the plan only
 * after every observation has proved eligible. */
static bool xl6IrCgenPlanUnboxedText(const XL6_IrModule* module,const XL6_IrFunction* function)
{
    XL6_IrCgenValueIndex* table=xl6IrCgenActiveValues;
    if (!table || table->module!=module) return false;
    XL6_IrCgenUnboxedTextUse localUses[4];
    XL6_IrCgenUnboxedTextUse* uses=localUses;
    size_t capacity=sizeof(localUses)/sizeof(localUses[0]);
    bool planned=false;
    size_t first=function->firstInstruction;
    size_t end=first+function->instructionCount;
    for (size_t i=first;i+1<end;++i) {
        const XL6_IrInstruction* box=&module->instructions[i];
        if (box->kind!=XL6_IR_INSTR_RUNTIME_CALL) continue;
        if (box->runtimeOp==XL6_IR_RUNTIME_STRING_EQUAL && box->operandCount==2) {
            for (size_t p=0;p<2;++p)
                if (xl6IrCgenPlanTextComparisonLiteral(module,function,table,module->operands[box->firstOperand+p]))
                    planned=true;
        }
        if (box->runtimeOp!=XL6_IR_RUNTIME_XVALUE_STRING_COPY) continue;
        const XL6_IrStorage* original=xl6IrCgenStringBoxTemporary(module,function,box,i);
        if (!original || table->sites[box->result].useCount!=2 || table->sites[box->result].reassigned) continue;
        const XL6_IrBlock* success=xl6IrCgenUniqueCheckedSuccess(module,function,box+1,box->result);
        if (!success || success->instructionCount<2) continue;
        const XL6_IrInstruction* release=&module->instructions[success->firstInstruction];
        const XL6_IrInstruction* store=release+1;
        if (release->kind!=XL6_IR_INSTR_RELEASE || release->targetSymbol!=original->symbol ||
            store->kind!=XL6_IR_INSTR_STORE || store->operandCount!=1 ||
            module->operands[store->firstOperand]!=box->result) continue;
        const XL6_IrStorage* slot=xl6IrCgenStorageGet(module,store->targetSymbol);
        if (!slot || slot->kind!=XL6_IR_STORAGE_LOCAL || slot->cellType || slot->owner!=function->declaration) continue;
        bool shared=false;
        for (size_t c=0;c<module->closureCaptureCount;++c)
            if (module->closureCaptures[c].sourceSymbol==slot->symbol) { shared=true;break; }
        if (shared) continue;
        size_t count=0;
        bool eligible=true;
        for (size_t k=first;k<end;++k) {
            const XL6_IrInstruction* use=&module->instructions[k];
            if (use->targetSymbol!=slot->symbol || use==store || use->kind==XL6_IR_INSTR_RELEASE) continue;
            const XL6_IrCgenValueSite* loaded=xl6IrCgenValueSite(module,use->result);
            if (use<=store || use->kind!=XL6_IR_INSTR_LOAD || !loaded || loaded->useCount!=1 ||
                loaded->reassigned || loaded->firstUse<=k+1 || loaded->firstUse>end) {
                eligible=false;
                break;
            }
            const XL6_IrInstruction* conversion=&module->instructions[loaded->firstUse-1];
            XL6_IrCgenUnboxedTextUse text={.load=use,.conversion=conversion};
            text.view=xl6IrCgenTextViewTemporary(module,function,conversion,&text.proof);
            if (!text.view) { eligible=false;break; }
            if (count==capacity) {
                if (capacity>SIZE_MAX/2/sizeof(*uses)) { eligible=false;break; }
                XL6_IrCgenUnboxedTextUse* next=malloc(2*capacity*sizeof(*next));
                if (!next) { eligible=false;break; }
                memcpy(next,uses,count*sizeof(*next));
                if (uses!=localUses) free(uses);
                uses=next;
                capacity*=2;
            }
            uses[count++]=text;
        }
        if (!eligible || !count) continue;
        if (!xl6IrCgenEnsureTextPlan(module,table)) break;

        planned=true;
        unsigned owner=original->symbol;
        table->textSlots[original-module->storages]=(XL6_IrCgenTextSlot){.owner=owner,.skipRelease=success->firstInstruction+1};
        XL6_IrCgenTextSlot* textSlot=&table->textSlots[slot-module->storages];
        *textSlot=(XL6_IrCgenTextSlot){.owner=owner};
        const XL6_IrCgenTextValue omit={owner,XL6_TEXT_VALUE_OMIT};
        table->textValues[module->operands[box->firstOperand]]=omit;
        table->textValues[box->result]=omit;
        for (size_t k=0;k<count;++k) xl6IrCgenMarkUnboxedTextUse(module,function,table,textSlot,&uses[k]);
    }
    if (uses!=localUses) free(uses);
    return planned;
}

static const XL6_IrInstruction* xl6IrCgenTextViewRelease(const XL6_IrModule* module,
    const XL6_IrFunction* function,const XL6_IrStorage* slot)
{
    if (!slot || slot->kind!=XL6_IR_STORAGE_TEMPORARY) return NULL;
    const XL6_IrType* type=xl6IrTypeGet(&module->types,slot->type);
    if (!type || type->cAbi!=XL6_IR_C_ABI_MANAGED_STRING) return NULL;
    for (size_t i=function->firstInstruction;i<function->firstInstruction+function->instructionCount;++i) {
        const XL6_IrInstruction* store=&module->instructions[i];
        if (store->kind!=XL6_IR_INSTR_STORE || store->targetSymbol!=slot->symbol || store->operandCount!=1) continue;
        const XL6_IrInstruction* conversion=xl6IrCgenValueDefinition(module,module->operands[store->firstOperand],NULL);
        if (conversion && xl6IrCgenTextViewTemporary(module,function,conversion,NULL)==slot) return conversion;
        break;
    }
    return NULL;
}

static int xl6IrCgenEmitTextValue(XL6_Output* out,const XL6_IrModule* module,
    const XL6_IrInstruction* ins,const XL6_IrCgenTextValue* text)
{
    unsigned value=ins->result, owner=text->owner;
    switch (text->operation) {
    case XL6_TEXT_VALUE_BORROW:
        xl6OutputPrintf(out,"    v%u=(xlir_string){s%u.Data ? s%u.Data : \"\", s%u.Size};\n",value,owner,owner,owner);
        break;
    case XL6_TEXT_VALUE_LENGTH:
    case XL6_TEXT_VALUE_LENGTH_CLEAN: {
        unsigned limit=ins->operandCount==2 ? module->operands[ins->firstOperand+1] : 0;
        const XL6_IrCgenTextValue* immediate=xl6IrCgenTextValue(module,limit);
        if (!limit || (immediate && immediate->operation==XL6_TEXT_VALUE_OMIT))
            xl6OutputPrintf(out,"    v%u=(int64_t)s%u.Size;\n",value,owner);
        else
            xl6OutputPrintf(out,"    if (v%u<-1) { xrtSetErrorKind(XERR_RANGE); v%u=0; }\n"
                "    else v%u=v%u>=0 && (uint64_t)v%u<s%u.Size ? v%u : (int64_t)s%u.Size;\n",
                limit,value,value,limit,limit,owner,limit,owner);
        break;
    }
    case XL6_TEXT_VALUE_LITERAL:
        xl6OutputPrintf(out,"    static const unsigned char text_literal_%u[]=",value);
        xl6IrCgenEmitImmediateByteInitializer(out,ins->immediateData,ins->immediateSize);
        xl6OutputPrintf(out,";\n    v%u=(xlir_string){(const char*)text_literal_%u, %zu};\n",value,value,ins->immediateSize);
        break;
    }
    return !xl6OutputHasFailed(out);
}

/* An unboxed local view owns only its data pointer. Clear both fields
 * before freeing, without copying a whole view through the drop ABI. */
static void xl6IrCgenEmitLocalBufferDrop(XL6_Output* out,unsigned slot,bool skipNull,unsigned borrow)
{
    xl6OutputPrintf(out,"    { void* detached=(void*)s%u.Data; s%u.Data=NULL; s%u.Size=0; ",slot,slot,slot);
    if (borrow) xl6OutputPrintf(out,"if (detached && !text_borrow_%u) ",borrow);
    else if (skipNull) xl6OutputPuts("if (detached) ",out);
    xl6OutputPuts("xrtFree(detached); }\n",out);
}

static void xl6IrCgenEmitTextRelease(XL6_Output* out,const XL6_IrCgenTextSlot* slot,size_t instructionIndex)
{
    if (xl6IrCgenTextReleaseOmitted(slot,instructionIndex)) return;
    xl6IrCgenEmitLocalBufferDrop(out,slot->owner,true,0);
}

static bool xl6IrCgenLocalStringSlot(const XL6_IrModule* module,const XL6_IrFunction* function,
    const XL6_IrStorage* slot)
{
    if (!slot || slot->owner!=function->declaration || slot->cellType ||
        (slot->kind!=XL6_IR_STORAGE_LOCAL && slot->kind!=XL6_IR_STORAGE_TEMPORARY)) return false;
    const XL6_IrType* type=xl6IrTypeGet(&module->types,slot->type);
    return type && type->cAbi==XL6_IR_C_ABI_MANAGED_STRING &&
        type->ownershipAbi==XL6_IR_OWNERSHIP_ABI_MANAGED;
}

enum {
    XL6_CGEN_LOCAL_STRING_RELEASE = 1u,
    XL6_CGEN_LOCAL_XVALUE_TRANSFER = 2u,
    XL6_CGEN_LOCAL_NAMED_CALL = 4u
};

static bool xl6IrCgenLocalXvalueSlot(const XL6_IrModule* module,const XL6_IrFunction* function,
    const XL6_IrStorage* slot)
{
    if (!slot || slot->owner!=function->declaration || slot->cellType) return false;
    const XL6_IrType* type=xl6IrTypeGet(&module->types,slot->type);
    return type && type->cAbi==XL6_IR_C_ABI_RUNTIME_XVALUE_PTR &&
        type->ownershipAbi==XL6_IR_OWNERSHIP_ABI_MANAGED &&
        (slot->kind==XL6_IR_STORAGE_LOCAL || slot->kind==XL6_IR_STORAGE_TEMPORARY ||
         (slot->kind==XL6_IR_STORAGE_PARAMETER &&
          !xl6IrCgenParameterAbiIsIndirect(xl6IrCgenStorageParameterAbi(module,slot,NULL))));
}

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
