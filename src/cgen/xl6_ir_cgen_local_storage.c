/* Local ownership, borrowed text and private array plans for synchronous XLIR. */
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
    XL6_TEXT_VALUE_COMPARE_VIEW,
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
    if (read->kind!=XL6_IR_INSTR_LOAD) return NULL;
    const XL6_IrCgenValueSite* site=xl6IrCgenValueSite(module,read->result);
    const XL6_IrStorage* slot=xl6IrCgenStorageGet(module,read->targetSymbol);
    if (!site || site->reassigned || site->useCount!=1 || !slot || slot->type!=read->type ||
        slot->owner!=function->declaration || slot->cellType ||
        (slot->kind!=XL6_IR_STORAGE_PARAMETER && slot->kind!=XL6_IR_STORAGE_LOCAL)) return NULL;
    return read;
}

/* Work backwards from equality. A copy can borrow its source only if the
 * unique success edge stores and loads the comparison temporary immediately
 * before the already proven suffix. Static literals have no lifetime limit. */
static bool xl6IrCgenPlanComparisonInput(const XL6_IrModule* module,const XL6_IrFunction* function,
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
        source->kind!=XL6_IR_INSTR_RUNTIME_CALL || source->type!=slot->type ||
        table->sites[source->result].useCount!=2 || table->sites[source->result].reassigned) return false;
    bool literal=source->runtimeOp==XL6_IR_RUNTIME_STRING_FROM_UTF8;
    if (!literal && source->runtimeOp!=XL6_IR_RUNTIME_STRING_COPY) return false;
    const XL6_IrBlock* success=xl6IrCgenUniqueCheckedSuccess(module,function,source+1,source->result);
    if (!success || &module->instructions[success->firstInstruction]!=store) return false;
    bool contiguous=success->instructionCount>=3 && store+1==load && load+1==*suffix;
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
            const XL6_IrInstruction* suffix=box;
            const XL6_IrValueId* inputs=&module->operands[box->firstOperand];
            for (size_t p=2;p>0;--p)
                if (xl6IrCgenPlanComparisonInput(module,function,table,inputs[p-1],&suffix)) planned=true;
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
    case XL6_TEXT_VALUE_COMPARE_VIEW:
        /* Keep the ordinary null/error test. Only the ownership changes. */
        xl6OutputPrintf(out,"    v%u=v%u;\n",value,(unsigned)module->operands[ins->firstOperand]);
        break;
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
