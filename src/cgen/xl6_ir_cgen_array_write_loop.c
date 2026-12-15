/* Account for the lowered receiver slot even if its retain is elided.
 * The method may change the backing store. No pointer crosses it. */
static bool xl6IrCgenPrivateArrayExtent(const XL6_IrModule* module,const XL6_IrFunction* function,
    const XL6_IrInstruction* source,const XL6_IrInstruction* retain)
{
    const XL6_IrInstruction* end=module->instructions+function->firstInstruction+function->instructionCount;
    if (retain->kind!=XL6_IR_INSTR_RUNTIME_CALL || retain->runtimeOp!=XL6_IR_RUNTIME_XVALUE_RETAIN ||
        retain!=source+1 || end-retain<5 || !xl6IrCgenByteLoopArgs(module,retain,source->result,0)) return false;
    const XL6_IrInstruction* store=retain+1;
    const XL6_IrInstruction* load=store+1;
    const XL6_IrCgenValueSite* held=xl6IrCgenValueSite(module,retain->result);
    const XL6_IrCgenValueSite* input=xl6IrCgenValueSite(module,load->result);
    if (!held || held->reassigned || held->useCount!=1 || store->kind!=XL6_IR_INSTR_STORE ||
        !xl6IrCgenByteLoopArgs(module,store,retain->result,0) || load->kind!=XL6_IR_INSTR_LOAD ||
        store->targetSymbol!=load->targetSymbol || !input || input->reassigned || input->useCount!=1) return false;
    const XL6_IrStorage* stage=xl6IrCgenStorageGet(module,load->targetSymbol);
    if (!stage || stage->kind!=XL6_IR_STORAGE_TEMPORARY || stage->owner!=function->declaration ||
        stage->cellType || stage->type!=source->type || load->type!=stage->type) return false;
    const XL6_IrCgenBorrowSlot* slot=&xl6IrCgenActiveValues->borrowSlots[stage-module->storages];
    if (slot->mayAlias || slot->uses!=XL6_CGEN_STAGED_BORROW_USES) return false;
    const XL6_IrInstruction* call=&module->instructions[input->firstUse-1];
    if (call<=load || call>=end-1 || !xl6IrCgenArrayExtentMethod(module,call) ||
        module->operands[call->firstOperand]!=load->result) return false;
    const XL6_IrInstruction* test=call+1;
    const XL6_IrBlock* normal=xl6IrCgenUniqueCheckedSuccess(module,function,test,call->result);
    if (!normal || test->falseTarget==test->trueTarget || test->falseTarget<=function->firstBlock ||
        test->falseTarget>function->firstBlock+function->blockCount) return false;
    const XL6_IrBlock* error=&module->blocks[test->falseTarget-1];
    if (normal->instructionCount<2 || error->instructionCount<2) return false;
    const XL6_IrInstruction* cleanup=&module->instructions[normal->firstInstruction];
    const XL6_IrInstruction* unwind=&module->instructions[error->firstInstruction];
    return cleanup->kind==XL6_IR_INSTR_CLEANUP_BEGIN && unwind->kind==XL6_IR_INSTR_ERROR_UNWIND_BEGIN &&
        cleanup[1].kind==XL6_IR_INSTR_RELEASE && cleanup[1].targetSymbol==stage->symbol &&
        unwind[1].kind==XL6_IR_INSTR_RELEASE && unwind[1].targetSymbol==stage->symbol;
}

/* A local slot may still contain a published array. Follow both normal and
 * exceptional edges, resetting privacy only at a fresh literal. An escape
 * after the loop is harmless unless control can return with the same owner. */
static bool xl6IrCgenPrivateArrayAt(const XL6_IrModule* module,const XL6_IrFunction* function,
    const XL6_IrInstruction* receiver,const XL6_IrInstruction* access)
{
    const XL6_IrStorage* slot=xl6IrCgenStorageGet(module,receiver->targetSymbol);
    const size_t count=function->blockCount;
    if (!slot || slot->kind!=XL6_IR_STORAGE_LOCAL || count>SIZE_MAX/(2*sizeof(size_t))) return false;
    /* A typed local already passed the stronger whole-binding escape
     * proof, including any intervening scalar snapshot. */
    const XL6_IrCgenValueSite* owner=xl6IrCgenValueSite(module,receiver->result);
    if (owner && owner->localI64Array) return true;
    XL6_IrCgenByteLoopWalk walk={calloc(count,1),malloc(2*count*sizeof(size_t)),0,
        function->firstBlock,count,0,0};
    bool reached=false;
    bool ok=walk.seen && walk.queue && xl6IrCgenByteLoopEnqueue(&walk,function->entryBlock,true);
    for (size_t n=0;ok && n<walk.tail;++n) {
        size_t state=walk.queue[n];
        const XL6_IrBlock* block=&module->blocks[function->firstBlock+state/2];
        bool exposed=(state&1)!=0;
        if (!block->instructionCount) { ok=false; break; }
        const XL6_IrInstruction* start=&module->instructions[block->firstInstruction];
        const XL6_IrInstruction* last=start+block->instructionCount-1;
        if (last->kind==XL6_IR_INSTR_SWITCH) { ok=false; break; }
        for (const XL6_IrInstruction* ins=start;ok && ins<=last;++ins) {
            if (ins==access) { reached=true; ok=!exposed; }
            if (ins->targetSymbol!=slot->symbol) continue;
            if (ins->kind==XL6_IR_INSTR_STORE && ins->operandCount==1) {
                const XL6_IrInstruction* create=xl6IrCgenFreshArrayLiteral(module,function,ins);
                exposed=!create || create->type!=slot->type || !xl6IrCgenStackArrayCheckedUses(module,create,2);
                continue;
            }
            if (exposed) continue;
            exposed=true;
            if (ins->kind!=XL6_IR_INSTR_LOAD) continue;
            const XL6_IrCgenValueSite* site=xl6IrCgenValueSite(module,ins->result);
            if (!site || site->reassigned || site->useCount!=1) continue;
            const XL6_IrInstruction* use=&module->instructions[site->firstUse-1];
            const XL6_IrCgenValueSite* result=xl6IrCgenValueSite(module,use->result);
            const XL6_IrInstruction* staged=NULL;
            if ((result && result->nativeArrayWrite && module->operands[use->firstOperand]==ins->result) ||
                (use->kind==XL6_IR_INSTR_RUNTIME_CALL && use->runtimeOp==XL6_IR_RUNTIME_XVALUE_COUNT &&
                 xl6IrCgenByteLoopArgs(module,use,ins->result,0)) ||
                (result && result->borrowedXvalueRetain && xl6IrCgenIndexedArrayUse(module,ins,&staged) && staged) ||
                xl6IrCgenPrivateArrayExtent(module,function,ins,use)) exposed=false;
        }
        ok=ok && xl6IrCgenByteLoopEnqueue(&walk,last->trueTarget,exposed) &&
            xl6IrCgenByteLoopEnqueue(&walk,last->falseTarget,exposed);
    }
    free(walk.queue);
    free(walk.seen);
    return ok && reached;
}

typedef struct XL6_IrCgenWriteBlock {
    XL6_IrBlockId latch;
    XL6_IrBlockId outerExit;
    XL6_IrValueId releaseWrite;
    XL6_IrBlockId boundedTarget;
    bool appendSpan;
} XL6_IrCgenWriteBlock;

typedef struct XL6_IrCgenWriteLocals {
    bool indexed, pinnedSet, localLoop, repeatedSet, append, pinnedAppend, appendSpan, localAccess;
} XL6_IrCgenWriteLocals;

static bool xl6IrCgenBoundedStoreBody(const XL6_IrModule* module,const XL6_IrFunction* function,
    const XL6_IrInstruction* write,const XL6_IrInstruction* receiver,
    const XL6_IrInstruction* box,XL6_IrBlockId latchId);

/* Recover the exact number of remaining pushes from the lowered loop.
 * Both range and byte iteration use private cursor and limit temporaries.
 * The byte latch materializes its unit step locally. */
static bool xl6IrCgenAppendProgression(const XL6_IrModule* module,
    const XL6_IrBlock* body,XL6_IrBlockId latchId)
{
    const XL6_IrBlock* latch=&module->blocks[latchId-1];
    if (latch->instructionCount!=4 && latch->instructionCount!=5) return false;
    const XL6_IrInstruction* guard=&module->instructions[module->blocks[latchId-3].firstInstruction];
    const XL6_IrInstruction* load=&module->instructions[latch->firstInstruction];
    const XL6_IrInstruction* add=load+latch->instructionCount-3;
    if (guard[0].targetSymbol==guard[1].targetSymbol || guard[2].opcode!=XL6_IR_OPCODE_LT ||
        !xl6IrCgenByteLoopArgs(module,guard+2,guard[0].result,guard[1].result) ||
        load->kind!=XL6_IR_INSTR_LOAD || load->targetSymbol!=guard[0].targetSymbol ||
        add->kind!=XL6_IR_INSTR_BINARY || add->opcode!=XL6_IR_OPCODE_ADD ||
        add->operandCount!=2 || module->operands[add->firstOperand]!=load->result ||
        add[1].kind!=XL6_IR_INSTR_STORE || add[1].targetSymbol!=load->targetSymbol ||
        !xl6IrCgenByteLoopArgs(module,add+1,add->result,0)) return false;
    const XL6_IrValueId step=module->operands[add->firstOperand+1];
    const XL6_IrInstruction* one=xl6IrCgenValueDefinition(module,step,NULL);
    const XL6_IrCgenValueSite* site=xl6IrCgenValueSite(module,step);
    if (!one || one->kind!=XL6_IR_INSTR_CONST || !one->immediateText ||
        strcmp(one->immediateText,"1LL") || !site || site->reassigned ||
        (add!=load+1 && one!=load+1)) return false;
    for (unsigned k=0;k<2;++k) {
        const XL6_IrStorage* slot=xl6IrCgenStorageGet(module,guard[k].targetSymbol);
        const XL6_IrType* type=slot ? xl6IrTypeGet(&module->types,slot->type) : NULL;
        if (!type || slot->kind!=XL6_IR_STORAGE_TEMPORARY || type->cAbi!=XL6_IR_C_ABI_I64) return false;
        for (size_t i=0;i<body->instructionCount;++i) {
            const XL6_IrInstruction* ins=&module->instructions[body->firstInstruction+i];
            if (ins->kind==XL6_IR_INSTR_STORE && ins->targetSymbol==slot->symbol) return false;
        }
    }
    return true;
}

/* The inner exit must go straight to the enclosing scalar latch. Its
 * only successors are the final exit and a scalar setup that jumps back
 * to this same inner header. Keep the exit guard even when a later pass
 * is empty, since the last successful write can be several passes back. */
static XL6_IrBlockId xl6IrCgenRepeatedWriteExit(const XL6_IrModule* module,
    const XL6_IrFunction* function,size_t header)
{
    if (header-function->firstBlock<4) return 0;
    const XL6_IrBlock* exit=&module->blocks[header+3];
    if (exit->instructionCount!=1) return 0;
    const XL6_IrInstruction* edge=&module->instructions[exit->firstInstruction];
    if (edge->kind!=XL6_IR_INSTR_JUMP || edge->trueTarget!=header-1) return 0;
    const XL6_IrInstruction* jump=xl6IrCgenByteLoopLast(module,edge->trueTarget);
    if (!jump || !xl6IrCgenScalarLoopBackedge(module,function,header-2,jump)) return 0;
    for (size_t b=header-3;b<=header-2;++b) {
        const XL6_IrBlock* block=&module->blocks[b];
        if (!block->instructionCount) return 0;
        const XL6_IrInstruction* first=&module->instructions[block->firstInstruction];
        const XL6_IrInstruction* last=first+block->instructionCount-1;
        if (b==header-3 && (last->kind!=XL6_IR_INSTR_JUMP || last->trueTarget!=header+1)) return 0;
        for (const XL6_IrInstruction* ins=first;ins<last;++ins)
            if (!xl6IrCgenLoopScalar(module,function,ins)) return 0;
    }
    return (XL6_IrBlockId)header;
}

/* Only cross a backedge made entirely of scalar operations. A byte loop
 * may start with a proven in-bounds read from an immutable snapshot. Its
 * error edge has already been removed by the byte-loop proof. */
static XL6_IrCgenWriteBlock* xl6IrCgenPlanArrayWriteLoops(const XL6_IrModule* module,
    const XL6_IrFunction* function,XL6_IrCgenWriteLocals* locals)
{
    XL6_IrCgenValueIndex* table=xl6IrCgenActiveValues;
    if (!table || table->module!=module || !table->borrowSlots) return NULL;
    XL6_IrCgenWriteBlock* result=NULL;
    size_t end=function->firstBlock+function->blockCount;
    for (size_t header=function->firstBlock;header+3<end;++header) {
        if (module->blocks[header].instructionCount!=4) continue;
        const XL6_IrBlock* latch=&module->blocks[header+2];
        const XL6_IrInstruction* jump=xl6IrCgenByteLoopLast(module,(XL6_IrBlockId)(header+3));
        if (!jump || !xl6IrCgenScalarLoopBackedge(module,function,header+2,jump)) continue;
        const XL6_IrBlock* body=&module->blocks[header+1];
        if (body->instructionCount==4) {
            const XL6_IrInstruction* read=&module->instructions[body->firstInstruction+2];
            if (read->runtimeOp==XL6_IR_RUNTIME_BYTES_AT && xl6IrCgenBoundedByteLoopRead(module,read)) {
                body=xl6IrCgenUniqueCheckedSuccess(module,function,read+1,read->result);
                if (!body) continue;
            }
        }
        if (body->instructionCount<3) continue;
        const XL6_IrInstruction* first=&module->instructions[body->firstInstruction];
        const XL6_IrInstruction* box=first+body->instructionCount-2;
        if (box->runtimeOp!=XL6_IR_RUNTIME_XVALUE_I64 || !box->result ||
            table->sites[box->result].stackArrayOp!=XL6_STACK_ARRAY_OMIT) continue;
        const XL6_IrBlock* target=xl6IrCgenUniqueCheckedSuccess(module,function,box+1,box->result);
        if (!target || target->instructionCount!=2) continue;
        const XL6_IrInstruction* write=&module->instructions[target->firstInstruction];
        if (!write->result || !table->sites[write->result].nativeArrayWrite) continue;
        const XL6_IrInstruction* receiver=xl6IrCgenValueDefinition(module,module->operands[write->firstOperand],NULL);
        if (!receiver || receiver<first || receiver>=box) continue;
        const XL6_IrBlock* normal=xl6IrCgenUniqueCheckedSuccess(module,function,write+1,write->result);
        if (!normal || !normal->instructionCount) continue;
        const XL6_IrInstruction* next=&module->instructions[normal->firstInstruction];
        /* The hot edge can omit materializing true only for the error test
         * and an optional assertion or discard of that same result. */
        if (!xl6IrCgenStackArrayCheckedUses(module,write,next->kind==XL6_IR_INSTR_JUMP ? 1 : 2)) continue;
        if (normal->instructionCount==2 && next->kind==XL6_IR_INSTR_DISCARD &&
            xl6IrCgenByteLoopArgs(module,next,write->result,0)) ++next;
        else if (normal->instructionCount!=1) continue;
        else if (next->kind==XL6_IR_INSTR_BRANCH && xl6IrCgenByteLoopArgs(module,next,write->result,0)) {
            const XL6_IrBlock* pass=xl6IrCgenUniqueSuccess(module,function,next);
            if (!pass || pass->instructionCount!=1) continue;
            next=&module->instructions[pass->firstInstruction];
        }
        if (next->kind!=XL6_IR_INSTR_JUMP || next->trueTarget!=header+3) continue;
        bool pure=true;
        for (const XL6_IrInstruction* ins=first;ins<box;++ins)
            if (ins!=receiver && !xl6IrCgenLoopScalar(module,function,ins)) pure=false;
        for (const XL6_IrInstruction* ins=&module->instructions[latch->firstInstruction];ins<jump;++ins)
            if (!xl6IrCgenLoopScalar(module,function,ins)) pure=false;
        if (!pure || !xl6IrCgenPrivateArrayAt(module,function,receiver,write)) continue;
        if (!result) {
            result=calloc(function->blockCount,sizeof(*result));
            if (!result) break;
        }
        XL6_IrCgenWriteBlock* plan=&result[target-module->blocks-function->firstBlock];
        plan->latch=(XL6_IrBlockId)(header+3);
        bool local=table->sites[receiver->result].localI64Array;
        if (!local && body==&module->blocks[header+1]) {
            plan->outerExit=xl6IrCgenRepeatedWriteExit(module,function,header);
            if (plan->outerExit) result[plan->outerExit-1-function->firstBlock].releaseWrite=write->result;
        }
        if (write->runtimeOp==XL6_IR_RUNTIME_XVALUE_ARRAY_SET_I64_NEW) {
            locals->indexed=true;
            locals->pinnedSet|=!local;
            locals->repeatedSet|=plan->outerExit!=0;
            if (xl6IrCgenBoundedStoreBody(module,function,write,receiver,box,plan->latch))
                result[header+1-function->firstBlock].boundedTarget=box[1].trueTarget;
            else if (local) locals->localLoop=true;
        } else {
            locals->append=true;
            if (local) locals->localLoop=true;
            else locals->pinnedAppend=true;
            if (xl6IrCgenAppendProgression(module,body,plan->latch)) {
                plan->appendSpan=true;
                locals->appendSpan=true;
            }
        }
    }
    return result;
}

static void xl6IrCgenEmitWriteLocals(XL6_Output* out,const XL6_IrCgenWriteLocals* locals)
{
    xl6OutputPuts("#ifdef xlir_leaf_cleanup_head\n",out);
    if (locals->pinnedSet || locals->pinnedAppend) xl6OutputPuts("    XL6_Sequence* write_owner=NULL;\n",out);
    if (locals->localLoop) xl6OutputPuts("    bool write_active=false;\n",out);
    if (locals->append) xl6OutputPuts("    xtypedarray* write_storage=NULL;\n",out);
    xl6OutputPuts("    xl6_foreign_error_scope write_scope;\n",out);
    if (locals->indexed) xl6OutputPuts("    int64_t* write_items=NULL;\n    size_t write_count=0;\n",out);
    if (locals->appendSpan) xl6OutputPuts("    xlir_i64_tail write_tail={0};\n",out);
    if (locals->repeatedSet) xl6OutputPuts("    bool write_clean=false;\n",out);
    xl6OutputPuts("#endif\n",out);
}

/* A unit range can skip the scalar setup of the first item only if the
 * whole body is a single expression, with no effects or live temporaries. */
static bool xl6IrCgenBoundedStoreBody(const XL6_IrModule* module,const XL6_IrFunction* function,
    const XL6_IrInstruction* write,const XL6_IrInstruction* receiver,
    const XL6_IrInstruction* box,XL6_IrBlockId latchId)
{
    const XL6_IrBlock* body=&module->blocks[latchId-2];
    const XL6_IrInstruction* first=&module->instructions[body->firstInstruction];
    if (module->blocks[latchId-1].instructionCount!=4 || body->instructionCount<6 ||
        box!=first+body->instructionCount-2 || !xl6IrCgenUnitRangeLimit(module,function,write,
            (size_t)(box-module->instructions),receiver)) return false;
    const XL6_IrInstruction* subscript=xl6IrCgenValueDefinition(module,module->operands[write->firstOperand+1],NULL);
    const XL6_IrInstruction* item=xl6IrCgenValueDefinition(module,module->operands[box->firstOperand],NULL);
    const XL6_IrStorage* slot=xl6IrCgenStorageGet(module,first[1].targetSymbol);
    XL6_IrCgenValueIndex* table=xl6IrCgenActiveValues;
    if (!slot || table->borrowSlots[slot-module->storages].mayAlias ||
        !item || item<first+2 || item>=box || !xl6IrCgenPureScalar(module,function,item) ||
        table->sites[first->result].useCount!=1) return false;
    for (const XL6_IrInstruction* ins=first+2;ins<box;++ins) {
        if (!ins->result) return false;
        const XL6_IrCgenValueSite* site=&table->sites[ins->result];
        if (site->reassigned || site->useCount!=1) return false;
        if (ins==receiver || ins==subscript || ins==item) continue;
        if (!site->scalarDepth || !xl6IrCgenPureScalar(module,function,ins) ||
            site->firstUse>(size_t)(item-module->instructions)+1) return false;
    }
    return true;
}

static void xl6IrCgenEmitBoundedStores(XL6_Output* out,const XL6_IrModule* module,
    const XL6_IrInstruction* write,const XL6_IrInstruction* box,XL6_IrBlockId latchId)
{
    const XL6_IrInstruction* first=&module->instructions[module->blocks[latchId-2].firstInstruction];
    const XL6_IrInstruction* item=xl6IrCgenValueDefinition(module,module->operands[box->firstOperand],NULL);
    const XL6_IrInstruction* guard=&module->instructions[module->blocks[latchId-3].firstInstruction];
    unsigned cursor=guard[0].targetSymbol,limit=guard[1].targetSymbol,i=first[1].targetSymbol,id=write->result;
    /* The cursor is nonnegative even on resumption. Start one position
     * before it so the first element participates in the first group. */
    xl6OutputPrintf(out,
        "    { int64_t write_until=(uint64_t)s%u<=write_count ? s%u : (int64_t)write_count;\n"
        "      s%u=s%u-1;\n",limit,limit,i,cursor);
    /* Four fixed instructions bind the cursor and load the receiver and
     * subscript. Limit duplication to seven scalar operations. Substitute
     * the same parenthesized index in both the subscript and the RHS. */
    const bool group=box-first<=4+7;
    if (group) {
        xl6OutputPrintf(out,"#define xlir_store_at(s%u) write_items[(size_t)(s%u)]=",i,i);
        xl6IrCgenPutScalarExpression(out,module,item);
        /* The guard proves a positive limit. Subtract from the nonnegative
         * bound so even a range ending at INT64_MAX cannot wrap. */
        xl6OutputPrintf(out,"\n      while (s%u < write_until-4) {\n",i);
        for (unsigned offset=1;offset<=4;++offset) {
            xl6OutputPrintf(out,
                "        xlir_store_at((s%u+%u));\n"
                "        xlir_jump_if_leaf_cleanup_empty(write_more_%u_%u);\n"
                "        s%u+=%u; goto write_pause_%u;\n"
                "write_more_%u_%u:;\n",i,offset,id,offset,i,offset,id,id,offset);
        }
        xl6OutputPrintf(out,"        s%u+=4;\n      }\n"
            "      while (++s%u < write_until) {\n"
            "        xlir_store_at(s%u);\n#undef xlir_store_at\n",i,i,i);
    } else {
        xl6OutputPrintf(out,"      while (++s%u < write_until) {\n"
            "        write_items[(size_t)s%u]=",i,i);
        xl6IrCgenPutScalarExpression(out,module,item);
        xl6OutputPuts(";\n",out);
    }
    /* The safe point is still per item. Hand the exact committed ordinal
     * back to the checked path before draining, never a borrowed pointer. */
    xl6OutputPrintf(out,"        xlir_jump_if_leaf_cleanup_empty(write_continue_%u);\n",id);
    if (group) xl6OutputPrintf(out,"write_pause_%u:;\n",id);
    /* Commit the whole valid prefix, then fail at the first missing
     * position, including an empty array or a shrink during reentry. */
    xl6OutputPrintf(out,
        "        s%u=s%u; v%u=true; goto write_finish_%u;\n"
        "write_continue_%u:;\n"
        "      }\n"
        "      s%u=s%u;\n"
        "      if (s%u<s%u) { xrtSetErrorKind(XERR_RANGE); goto write_failed_%u; }\n"
        "      --s%u; }\n",cursor,i,id,id,id,cursor,i,i,limit,id,i);
}

/* The pin is acquired only on entry and after a drain. Keep storage checks
 * out of the repeated per-site code without moving any per-item operation. */
static void xl6IrCgenEmitIndexedWriteSupport(XL6_Output* out)
{
    xl6OutputPuts(
        "#ifdef xlir_leaf_cleanup_head\n"
        "static inline XL6_Sequence* xlir_i64_write_open(xl6_foreign_error_scope* scope,\n"
        "    const xvalue* value,uint64_t type,uint64_t element,size_t* count,int64_t** items)\n"
        "{\n"
        "    if (!xl6ForeignCallBegin(scope)) abort();\n"
        "    XL6_Sequence* owner=xl6SequenceBeginRoleV1(value,XL6_SEQUENCE_ARRAY_V1,type,element,1,sizeof(int64_t),xrtTypeInt64());\n"
        "    if (!owner) return NULL;\n"
        "    xtypedarray* storage=xl6SequenceStorageV1(owner);\n"
        "    *count=xrtTypedArrayCount(storage);\n"
        "    *items=(int64_t*)xrtTypedArrayData(storage);\n"
        "    if (*count && !*items) {\n"
        "        if (!xrtGetError()) xrtSetErrorKind(XERR_STATE);\n"
        "        xl6SequenceEndV1(owner);\n"
        "        return NULL;\n"
        "    }\n"
        "    return owner;\n"
        "}\n"
        "#endif\n",out);
}

/* Share the capacity boundary across sites. Publish the borrowed pointer
 * only after resizing the private primitive array without allocating. */
static void xl6IrCgenEmitAppendTailSupport(XL6_Output* out)
{
    xl6OutputPuts(
        "#ifdef xlir_leaf_cleanup_head\n"
        "typedef struct xlir_i64_tail { int64_t* items; size_t pos, end; } xlir_i64_tail;\n"
        "static inline bool xlir_i64_tail_open(xlir_i64_tail* tail, xtypedarray* storage,\n"
        "    const xl6_foreign_error_scope* scope, uint64_t left)\n"
        "{\n"
        "    size_t used=xrtTypedArrayCount(storage), cap=xrtTypedArrayCapacity(storage);\n"
        "    if (used>=cap) return true;\n"
        "    size_t end=left<cap-used ? used+(size_t)left : cap;\n"
        "    if (!xrtTypedArrayResize(storage,end)) return false;\n"
        "    int64_t* items=(int64_t*)xrtTypedArrayData(storage);\n"
        "    if (!items || scope->failed || xrtGetError()) {\n"
        "        (void)xrtTypedArrayResize(storage,used);\n"
        "        if (!items && !xrtGetError()) xrtSetErrorKind(XERR_STATE);\n"
        "        return false;\n"
        "    }\n"
        "    tail->items=items; tail->pos=used; tail->end=end;\n"
        "    return true;\n"
        "}\n"
        "#endif\n",out);
}

/* Grow only through the original checked push. Restore the exact committed
 * prefix before a cleanup can inspect the sequence or relocate storage. */
static int xl6IrCgenEmitAppendSpan(XL6_Output* out,const XL6_IrModule* module,
    const XL6_IrFunction* function,XL6_IrBlockId latchId,unsigned id,unsigned item,
    const XL6_IrInstruction* receiver,const XL6_IrInstruction* box,
    XL6_DiagList* diags,const XL6_IrLocalForeignPlan* owners)
{
    const XL6_IrInstruction* guard=&module->instructions[module->blocks[latchId-3].firstInstruction];
    const XL6_IrBlock* body=&module->blocks[latchId-2];
    const XL6_IrBlock* latch=&module->blocks[latchId-1];
    /* A scalar range can consume its reserved tail here. Byte iteration
     * has an additional checked block and must return to its own header.
     * Limit duplicated expressions to short bodies. */
    bool fill=body->instructionCount<=12 && body->instructionCount>=3 &&
        box==&module->instructions[body->firstInstruction+body->instructionCount-2] &&
        xl6IrCgenActiveValues->sites[receiver->result].useCount==1;
    xl6OutputPuts("      write_tail.pos=write_tail.end=0;\n    }\n",out);
    if (!fill) xl6OutputPrintf(out,
        "    if (write_tail.pos<write_tail.end) {\n"
        "      write_tail.items[write_tail.pos++]=v%u;\n"
        "      xlir_jump_if_leaf_cleanup_empty(write_next_%u);\n"
        "      if (write_tail.pos<write_tail.end && !xrtTypedArrayResize(write_storage,write_tail.pos)) goto write_failed_%u;\n"
        "    } else {\n",item,id,id);
    else xl6OutputPuts("    {\n",out);
    xl6OutputPrintf(out,
        "      if (!xrtTypedArrayPush(write_storage,&v%u)) {\n"
        "        if (!xrtGetError()) xrtSetErrorKind(XERR_MEMORY);\n"
        "        goto write_failed_%u;\n"
        "      }\n"
        "      if (!write_scope.failed && !xrtGetError()) { xlir_jump_if_leaf_cleanup_empty(write_extend_%u); }\n"
        "    }\n"
        "    v%u=true; goto write_finish_%u;\n"
        "write_extend_%u:;\n"
        "    { uint64_t left=(uint64_t)s%u-(uint64_t)s%u-1;\n"
        "      if (left>=4 && !xlir_i64_tail_open(&write_tail,write_storage,&write_scope,left)) goto write_failed_%u;\n"
        "    }\n",
        item,id,id,id,id,id,(unsigned)guard[1].targetSymbol,(unsigned)guard[0].targetSymbol,id);
    if (fill) {
        /* The remaining trip count bounds the reservation. Execute exactly
         * the original induction and scalar operations for every item.
         * On interruption the cursor still denotes the committed element. */
        xl6OutputPuts("    while (write_tail.pos<write_tail.end) {\n",out);
        const XL6_IrBlock* steps[]={latch,body};
        for (size_t k=0;k<2;++k) {
            size_t end=steps[k]->firstInstruction+steps[k]->instructionCount-1-k;
            for (size_t i=steps[k]->firstInstruction;i<end;++i) {
                const XL6_IrInstruction* ins=&module->instructions[i];
                if (ins!=receiver && !xl6IrCgenEmitInstruction(out,module,function,ins,NULL,i,diags,false,0,owners,true,0))
                    return 0;
            }
        }
        xl6OutputPrintf(out,
            "      write_tail.items[write_tail.pos++]=v%u;\n"
            "      xlir_jump_if_leaf_cleanup_empty(write_more_%u);\n"
            "      if (write_tail.pos<write_tail.end && !xrtTypedArrayResize(write_storage,write_tail.pos)) goto write_failed_%u;\n"
            "      v%u=true; goto write_finish_%u;\n"
            "write_more_%u:;\n"
            "    }\n",item,id,id,id,id,id);
    }
    xl6OutputPrintf(out,"    goto write_next_%u;\n",id);
    return !xl6OutputHasFailed(out);
}

/* Enter at the first actual write, never on a zero-trip path. The private
 * primitive constructor uses xl6SequenceAcceptPhysicalSlotV1 for int64_t.
 * A pending destructor must see the committed write with BUSY cleared.
 * Resume through the original error test and latch without replaying it. */
static int xl6IrCgenEmitPinnedArrayWrite(XL6_Output* out,const XL6_IrModule* module,
    const XL6_IrFunction* function,const XL6_IrInstruction* write,size_t index,
    const XL6_IrCgenWriteBlock* plan,bool bounded,XL6_DiagList* diags,const XL6_IrLocalForeignPlan* owners)
{
    XL6_IrBlockId latchId=plan->latch;
    const XL6_IrBlock* latch=&module->blocks[latchId-1];
    const XL6_IrInstruction* branch=xl6IrCgenByteLoopLast(module,latchId-2);
    const XL6_IrValueId* args=&module->operands[write->firstOperand];
    bool set=write->runtimeOp==XL6_IR_RUNTIME_XVALUE_ARRAY_SET_I64_NEW;
    const XL6_IrInstruction* receiver=xl6IrCgenValueDefinition(module,args[0],NULL);
    const XL6_IrInstruction* box=xl6IrCgenValueDefinition(module,args[set ? 2 : 1],NULL);
    const XL6_IrType* array=xl6IrTypeGet(&module->types,receiver->type);
    const XL6_IrType* element=xl6IrTypeGet(&module->types,array->sequenceLayout.elementType);
    unsigned id=write->result,item=module->operands[box->firstOperand];
    bool local=xl6IrCgenActiveValues->sites[receiver->result].localI64Array;
    xl6OutputPrintf(out,"#ifdef xlir_leaf_cleanup_head\n"
        "    xl6_foreign_error_result fr%zu;\n",index);
    if (local) {
        unsigned slot=bounded ? receiver->targetSymbol : args[0];
        const char* prefix=bounded ? "s" : "v";
        xl6OutputPuts(bounded ? "    {\n" : "    if (!write_active) {\n      write_active=true;\n",out);
        xl6OutputPuts("      if (!xl6ForeignCallBegin(&write_scope)) abort();\n",out);
        if (!set) xl6OutputPrintf(out,"      write_storage=v%u;\n",slot);
        else xl6OutputPrintf(out,
            "      write_count=xrtTypedArrayCount(%s%u);\n"
            "      write_items=(int64_t*)xrtTypedArrayData(%s%u);\n"
            "      if (write_count && !write_items) { if (!xrtGetError()) xrtSetErrorKind(XERR_STATE); goto write_failed_%u; }\n",
            prefix,slot,prefix,slot,id);
    } else {
        xl6OutputPuts("    if (!write_owner) {\n",out);
        xl6OutputPrintf(out,set ?
            "      write_owner=xlir_i64_write_open(&write_scope,%s%u,0x%016llXULL,0x%016llXULL,&write_count,&write_items);\n" :
            "      if (!xl6ForeignCallBegin(&write_scope)) abort();\n"
            "      write_owner=xl6SequenceBeginRoleV1(%s%u,XL6_SEQUENCE_ARRAY_V1,0x%016llXULL,0x%016llXULL,1,sizeof(int64_t),xrtTypeInt64());\n",
            bounded ? "s" : "v",(unsigned)(bounded ? receiver->targetSymbol : args[0]),
            (unsigned long long)array->typeValueId,(unsigned long long)element->typeValueId);
        xl6OutputPrintf(out,"      if (!write_owner) goto write_failed_%u;\n",id);
    }
    if (!local && !set) xl6OutputPuts("      write_storage=xl6SequenceStorageV1(write_owner);\n",out);
    if (set) {
        /* No fallible call remains between successful overwrites. Recheck
         * storage diagnostics on each acquisition, including after reentry. */
        if (plan->outerExit) xl6OutputPuts("      write_clean=!write_scope.failed && !xrtGetError();\n",out);
        xl6OutputPuts("    }\n",out);
        if (bounded) xl6OutputPrintf(out,"    goto write_next_%u;\n",id);
        else xl6OutputPrintf(out,
            "    { size_t at=(size_t)v%u;\n"
            "      if ((uint64_t)v%u >= (uint64_t)write_count && !xl6ArrayIndexV1(v%u,write_count,false,&at)) goto write_failed_%u;\n"
            "      write_items[at]=v%u; }\n"
            "    xlir_jump_if_leaf_cleanup_empty(write_next_%u);\n",
            (unsigned)args[1],(unsigned)args[1],(unsigned)args[1],id,item,id);
    } else if (plan->appendSpan) {
        if (!xl6IrCgenEmitAppendSpan(out,module,function,latchId,id,item,receiver,box,diags,owners)) return 0;
    } else {
        xl6OutputPrintf(out,"    }\n"
            "    if (!xrtTypedArrayPush(write_storage,&v%u)) {\n"
            "      if (!xrtGetError()) xrtSetErrorKind(XERR_MEMORY);\n"
            "      goto write_failed_%u;\n"
            "    }\n"
            "    if (!write_scope.failed && !xrtGetError()) { xlir_jump_if_leaf_cleanup_empty(write_next_%u); }\n",item,id,id);
    }
    if (!bounded && !plan->appendSpan) xl6OutputPrintf(out,"    v%u=true; goto write_finish_%u;\n",id,id);
    xl6OutputPrintf(out,"write_failed_%u: v%u=false;\nwrite_finish_%u:;\n",id,id,id);
    if (!local) xl6OutputPuts("    if (write_owner) { xl6SequenceEndV1(write_owner); write_owner=NULL; }\n",out);
    else if (!bounded) xl6OutputPuts("    write_active=false;\n",out);
    xl6OutputPrintf(out,
        "    fr%zu=xl6ForeignCallEnd(&write_scope);\n"
        "    goto write_checked_%u;\n"
        "write_next_%u:;\n",index,id,id);
    if (bounded) xl6IrCgenEmitBoundedStores(out,module,write,box,latchId);
    else {
        for (size_t i=latch->firstInstruction;i+1<latch->firstInstruction+latch->instructionCount;++i)
            if (!xl6IrCgenEmitInstruction(out,module,function,&module->instructions[i],NULL,i,diags,false,0,owners,true,0))
                return 0;
        xl6OutputPuts("    if (",out);
        xl6IrCgenPutScalarValue(out,module,module->operands[branch->firstOperand]);
        xl6OutputPrintf(out,") goto b%u;\n",(unsigned)branch->trueTarget);
    }
    if (plan->outerExit) {
        /* Append checks diagnostics at every push and tail acquisition. A storage
         * diagnostic on overwrite must fail before another pass starts. */
        xl6OutputPrintf(out,"    %sgoto b%u;\nwrite_release_%u:;\n",
            set ? "if (write_clean) " : "",(unsigned)branch->falseTarget,id);
    }
    if (!local) xl6OutputPuts("    xl6SequenceEndV1(write_owner); write_owner=NULL;\n",out);
    else if (!bounded) xl6OutputPuts("    write_active=false;\n",out);
    xl6OutputPrintf(out,
        "    fr%zu=xl6ErrorScopeEnd(&write_scope);\n"
        "    v%u=true;\n"
        "    if (fr%zu.ok) goto b%u;\n"
        "write_checked_%u:;\n#else\n",index,id,index,(unsigned)(plan->outerExit ? plan->outerExit : branch->falseTarget),id);
    if (!xl6IrCgenEmitRuntimeCallInstruction(out,module,write,index,diags,NULL)) return 0;
    xl6OutputPuts("#endif\n",out);
    return !xl6OutputHasFailed(out);
}
