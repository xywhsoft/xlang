static bool xl6IrCgenTextLoopLimit(const XL6_IrModule* module,XL6_IrValueId value)
{
    if (xl6IrCgenTextLimitConstantSafe(module,value,true)) return true;
    const XL6_IrInstruction* def=xl6IrCgenValueDefinition(module,value,NULL);
    const XL6_IrCgenValueSite* site=xl6IrCgenValueSite(module,value);
    return def && site && !site->reassigned &&
        def->kind==XL6_IR_INSTR_BINARY && def->opcode==XL6_IR_OPCODE_BIT_AND && def->operandCount==2 &&
        (xl6IrCgenTextLimitConstantSafe(module,module->operands[def->firstOperand],false) ||
         xl6IrCgenTextLimitConstantSafe(module,module->operands[def->firstOperand+1],false));
}

static bool xl6IrCgenLoopScalar(const XL6_IrModule* module,const XL6_IrFunction* function,
    const XL6_IrInstruction* ins)
{
    if (ins->kind==XL6_IR_INSTR_DISCARD && ins->operandCount==1)
        return xl6IrCgenForwardedScalar(module,module->operands[ins->firstOperand]);
    return xl6IrCgenPureScalar(module,function,ins) ||
        (xl6IrCgenScalarType(module,ins->type) && xl6IrCgenDirectScalarStore(module,function,ins));
}

typedef struct XL6_IrCgenTextLoop {
    const XL6_IrInstruction *branch,*body,*load,*length;
    const XL6_IrBlock *normal,*latch;
} XL6_IrCgenTextLoop;

/* Only version the ordinary scalar backedge. The checked body has one
 * exact length observation, a stable direct view and no other effects. */
static bool xl6IrCgenPlanTextLoop(const XL6_IrModule* module,const XL6_IrFunction* function,
    size_t header,const unsigned char* readBlocks,XL6_IrCgenTextLoop* loop)
{
    if (module->blocks[header].instructionCount!=4 ||
        header+3>=function->firstBlock+function->blockCount) return false;
    const XL6_IrBlock* body=&module->blocks[header+1];
    const XL6_IrBlock* latch=&module->blocks[header+2];
    if (body->instructionCount<3 || !latch->instructionCount) return false;
    const XL6_IrInstruction* length=&module->instructions[body->firstInstruction+body->instructionCount-2];
    if (length->kind!=XL6_IR_INSTR_CALL || length->operandCount!=2 ||
        !xl6IrCgenDirectTextByteLength(xl6IrCallTargetGet(module,length->targetSymbol),
            xl6IrCallInstructionErrorPhysicalAbi(module,length))) return false;
    const XL6_IrInstruction* jump=&module->instructions[latch->firstInstruction+latch->instructionCount-1];
    const XL6_IrInstruction* branch=xl6IrCgenScalarLoopBackedge(module,function,header+2,jump);
    if (!branch || length[1].trueTarget==length[1].falseTarget) return false;
    const XL6_IrBlock* normal=xl6IrCgenUniqueCheckedSuccess(module,function,length+1,length->result);
    if (!normal || !normal->instructionCount) return false;
    if (readBlocks) {
        size_t offset=header-function->firstBlock;
        size_t normalOffset=(size_t)(normal-module->blocks)-function->firstBlock;
        if ((readBlocks[offset] | readBlocks[offset+1] | readBlocks[offset+2] |
            readBlocks[normalOffset])&XL6_CGEN_READ_MEMBER) return false;
    }
    const XL6_IrInstruction* next=&module->instructions[normal->firstInstruction+normal->instructionCount-1];
    if (next->kind!=XL6_IR_INSTR_JUMP || next->trueTarget!=header+3) return false;

    const XL6_IrValueId* inputs=&module->operands[length->firstOperand];
    const XL6_IrInstruction* load=xl6IrCgenValueDefinition(module,inputs[0],NULL);
    const XL6_IrCgenValueSite* view=xl6IrCgenValueSite(module,inputs[0]);
    const XL6_IrInstruction* first=&module->instructions[body->firstInstruction];
    if (!load || load<first || load>=length || load->kind!=XL6_IR_INSTR_LOAD ||
        !view || view->reassigned || view->useCount!=1 || !xl6IrCgenTextLoopLimit(module,inputs[1])) return false;
    const XL6_IrStorage* slot=xl6IrCgenStorageGet(module,load->targetSymbol);
    if (!slot || slot->cellType || slot->owner!=function->declaration || slot->type!=load->type ||
        (slot->kind!=XL6_IR_STORAGE_PARAMETER && !xl6IrCgenLocalStringSlot(module,function,slot)) ||
        xl6IrCgenParameterAbiIsIndirect(xl6IrCgenStorageParameterAbi(module,slot,NULL))) return false;
    for (size_t i=function->firstInstruction;i<function->firstInstruction+function->instructionCount;++i) {
        const XL6_IrInstruction* ins=&module->instructions[i];
        if (ins->kind==XL6_IR_INSTR_STORAGE_ADDRESS && ins->targetSymbol==slot->symbol) return false;
    }
    for (const XL6_IrInstruction* ins=first;ins<length;++ins)
        if (ins!=load && !xl6IrCgenLoopScalar(module,function,ins)) return false;
    for (const XL6_IrInstruction* ins=&module->instructions[normal->firstInstruction];ins<next;++ins)
        if (!xl6IrCgenLoopScalar(module,function,ins)) return false;
    for (const XL6_IrInstruction* ins=&module->instructions[latch->firstInstruction];ins<jump;++ins)
        if (!xl6IrCgenLoopScalar(module,function,ins)) return false;
    *loop=(XL6_IrCgenTextLoop){branch,first,load,length,normal,latch};
    return true;
}

/* A zero-trip loop never observes the diagnostic. If admission fails,
 * replay the unchanged CFG from its header with all original effects. */
static int xl6IrCgenEmitTextLoop(XL6_Output* out,const XL6_IrModule* module,
    const XL6_IrFunction* function,const XL6_IrCgenTextLoop* loop,
    XL6_DiagList* diags,const XL6_IrLocalForeignPlan* owners)
{
    XL6_IrValueId condition=module->operands[loop->branch->firstOperand];
    unsigned slot=loop->load->targetSymbol;
    unsigned limit=module->operands[loop->length->firstOperand+1];
    xl6OutputPuts("    if (",out);
    xl6IrCgenPutScalarValue(out,module,condition);
    xl6OutputPrintf(out,") {\n"
        "      size_t text_loop_extent=s%u.Size;\n"
        "      if (text_loop_extent<=INT64_MAX && text_loop_extent<SIZE_MAX &&\n"
        "          (s%u.Data || !text_loop_extent) && xrtGetError()==NULL) {\n"
        "        do {\n",slot,slot);
    for (const XL6_IrInstruction* ins=loop->body;ins<loop->length;++ins) {
        if (ins!=loop->load && !xl6IrCgenEmitInstruction(out,module,function,ins,NULL,
            ins-module->instructions,diags,false,0,owners,true,0)) return 0;
    }
    xl6OutputPrintf(out,"    v%u=(uint64_t)v%u<text_loop_extent ? v%u : (int64_t)text_loop_extent;\n",
        loop->length->result,limit,limit);
    const XL6_IrBlock* tail[]={loop->normal,loop->latch};
    for (size_t b=0;b<sizeof(tail)/sizeof(tail[0]);++b) {
        size_t first=tail[b]->firstInstruction;
        size_t last=first+tail[b]->instructionCount-1;
        for (size_t i=first;i<last;++i)
            if (!xl6IrCgenEmitInstruction(out,module,function,&module->instructions[i],NULL,
                i,diags,false,0,owners,true,0)) return 0;
    }
    xl6OutputPuts("        } while (",out);
    xl6IrCgenPutScalarValue(out,module,condition);
    xl6OutputPrintf(out,");\n        goto b%u;\n      }\n    }\n",(unsigned)loop->branch->falseTarget);
    return !xl6OutputHasFailed(out);
}

typedef struct XL6_IrCgenArrayLoop {
    const XL6_IrInstruction *branch,*item,*clone;
    const XL6_IrBlock *normal,*latch;
} XL6_IrCgenArrayLoop;

/* Only an unescaped clone can lend its native storage without holding a
 * read pin. Verify the checked clone-to-Count-to-loop ownership transfer. */
static const XL6_IrInstruction* xl6IrCgenPrivateLoopSnapshot(const XL6_IrModule* module,const XL6_IrFunction* function,
    const XL6_IrInstruction* item)
{
    const XL6_IrInstruction* load=item-2;
    const XL6_IrStorage* snapshot=xl6IrCgenStorageGet(module,load->targetSymbol);
    XL6_IrCgenValueIndex* table=xl6IrCgenActiveValues;
    if (load->kind!=XL6_IR_INSTR_LOAD || !snapshot || snapshot->cellType ||
        snapshot->kind!=XL6_IR_STORAGE_LOCAL || snapshot->owner!=function->declaration ||
        snapshot->declaration!=item->origin || !xl6IrCgenByteLoopArgs(module,item,load->result,load[1].result) ||
        !xl6IrCgenIndexBorrowSlots(module,table) || table->borrowSlots[snapshot-module->storages].mayAlias ||
        table->sites[load->result].useCount!=1) return NULL;

    const XL6_IrInstruction* first=&module->instructions[function->firstInstruction];
    const XL6_IrInstruction* publish=NULL;
    for (const XL6_IrInstruction* ins=first;ins<first+function->instructionCount;++ins) {
        if (ins->targetSymbol!=snapshot->symbol || ins==load || ins->kind==XL6_IR_INSTR_RELEASE) continue;
        if (publish || ins->kind!=XL6_IR_INSTR_STORE || ins->operandCount!=1 || ins>=item) return NULL;
        publish=ins;
    }
    if (!publish || publish==first || item-publish<5 || publish[2].kind!=XL6_IR_INSTR_STORE ||
        publish[2].operandCount!=1) return NULL;
    const XL6_IrInstruction* count=xl6IrCgenValueDefinition(module,module->operands[publish[2].firstOperand],NULL);
    if (!count || count-first<2 || count>=publish || count->kind!=XL6_IR_INSTR_RUNTIME_CALL ||
        count->runtimeOp!=XL6_IR_RUNTIME_XVALUE_COUNT || count->origin!=item->origin) return NULL;
    const XL6_IrInstruction* temporary=count-1;
    const XL6_IrInstruction* stage=count-2;
    if (temporary->kind!=XL6_IR_INSTR_LOAD || stage->kind!=XL6_IR_INSTR_STORE || stage->operandCount!=1 ||
        stage->targetSymbol!=temporary->targetSymbol || publish[-1].kind!=XL6_IR_INSTR_MOVE ||
        publish[-1].targetSymbol!=temporary->targetSymbol ||
        !xl6IrCgenByteLoopArgs(module,count,temporary->result,0) ||
        !xl6IrCgenByteLoopArgs(module,publish,temporary->result,0) ||
        !xl6IrCgenByteLoopArgs(module,publish-1,temporary->result,0) ||
        table->sites[temporary->result].reassigned || table->sites[temporary->result].useCount!=3) return NULL;
    const XL6_IrStorage* staged=xl6IrCgenStorageGet(module,temporary->targetSymbol);
    if (!staged || staged->cellType || staged->kind!=XL6_IR_STORAGE_TEMPORARY ||
        staged->owner!=function->declaration || staged->type!=snapshot->type ||
        table->borrowSlots[staged-module->storages].mayAlias) return NULL;
    for (const XL6_IrInstruction* ins=first;ins<first+function->instructionCount;++ins)
        if (ins->targetSymbol==staged->symbol && ins!=stage && ins!=temporary && ins!=publish-1 &&
            ins->kind!=XL6_IR_INSTR_RELEASE) return NULL;
    const XL6_IrInstruction* clone=xl6IrCgenValueDefinition(module,module->operands[stage->firstOperand],NULL);
    if (!clone || clone>=stage || clone->kind!=XL6_IR_INSTR_RUNTIME_CALL ||
        clone->runtimeOp!=XL6_IR_RUNTIME_XVALUE_CLONE || clone->origin!=item->origin ||
        table->sites[clone->result].reassigned || table->sites[clone->result].useCount!=2) return NULL;
    const XL6_IrBlock* staging=xl6IrCgenUniqueCheckedSuccess(module,function,clone+1,clone->result);
    const XL6_IrBlock* setup=xl6IrCgenUniqueCheckedSuccess(module,function,count+1,count->result);
    if (!staging || !setup || staging->instructionCount!=4 || setup->instructionCount!=6 ||
        staging->firstInstruction!=(size_t)(stage-module->instructions) ||
        setup->firstInstruction!=(size_t)(publish-1-module->instructions)) return NULL;
    return xl6IrCgenArrayLoopCursor(module,function,count,item,publish,NULL) ? clone : NULL;
}

static bool xl6IrCgenPlanArrayLoop(const XL6_IrModule* module,const XL6_IrFunction* function,
    size_t header,const unsigned char* readBlocks,XL6_IrCgenArrayLoop* loop)
{
    if (module->blocks[header].instructionCount!=4 || header+3>=function->firstBlock+function->blockCount ||
        (function->entryBlock>=header+1 && function->entryBlock<=header+3)) return false;
    const XL6_IrBlock* body=&module->blocks[header+1];
    const XL6_IrBlock* latch=&module->blocks[header+2];
    if (body->instructionCount!=4 || latch->instructionCount!=5) return false;
    const XL6_IrInstruction* item=&module->instructions[body->firstInstruction+2];
    if (item->kind!=XL6_IR_INSTR_RUNTIME_CALL || item->runtimeOp!=XL6_IR_RUNTIME_XVALUE_ARRAY_AT_I64_INTEGER ||
        xl6IrCgenPrivateArrayView(module,item->result) ||
        !xl6IrCallErrorPhysicalUsesForeignScope(xl6IrCallInstructionErrorPhysicalAbi(module,item))) return false;
    const XL6_IrNode* node=xl6IrNodeGet(module,item->origin);
    if (!node || node->loopResourceAbi!=XL6_IR_LOOP_RESOURCE_XVALUE_SHALLOW_SNAPSHOT_RELEASE ||
        (node->loopAbi!=XL6_IR_LOOP_ABI_XVALUE_ARRAY_I64_VALUE &&
         node->loopAbi!=XL6_IR_LOOP_ABI_XVALUE_ARRAY_I64_INDEX_VALUE)) return false;

    const XL6_IrInstruction* advance=&module->instructions[latch->firstInstruction+4];
    const XL6_IrInstruction* branch=xl6IrCgenScalarLoopBackedge(module,function,header+2,advance);
    const XL6_IrBlock* normal=xl6IrCgenUniqueCheckedSuccess(module,function,item+1,item->result);
    if (!branch || !normal || normal->instructionCount<2) return false;
    if (readBlocks) {
        size_t b=header-function->firstBlock;
        if (readBlocks[b] || readBlocks[b+1] || readBlocks[b+2] ||
            readBlocks[normal-module->blocks-function->firstBlock]) return false;
    }
    const XL6_IrInstruction* end=&module->instructions[normal->firstInstruction+normal->instructionCount-1];
    if (end->kind!=XL6_IR_INSTR_JUMP || end->trueTarget!=header+3) return false;
    for (const XL6_IrInstruction* ins=&module->instructions[normal->firstInstruction];ins<end;++ins)
        if (!xl6IrCgenLoopScalar(module,function,ins)) return false;
    for (const XL6_IrInstruction* ins=advance-4;ins<advance;++ins)
        if (!xl6IrCgenLoopScalar(module,function,ins)) return false;
    const XL6_IrInstruction* clone=xl6IrCgenPrivateLoopSnapshot(module,function,item);
    if (!clone) return false;
    *loop=(XL6_IrCgenArrayLoop){branch,item,clone,normal,latch};
    return true;
}

#include "src/cgen/xl6_ir_cgen_array_write_loop.c"

/* Only checked scalar loops can borrow. Keep the link to the receiver until
 * every use of the source has passed the same whole-binding proof. */
static bool xl6IrCgenAvailableArrayLoad(const XL6_IrModule* module,const XL6_IrInstruction* load,
    XL6_IrTypeId type)
{
    const XL6_IrStorage* slot=xl6IrCgenStorageGet(module,load->targetSymbol);
    return load->kind==XL6_IR_INSTR_LOAD && slot && slot->type==type && load->type==type &&
        xl6IrCgenValueDefinition(module,load->result,NULL)==load &&
        !xl6IrCgenActiveValues->sites[load->result].reassigned &&
        !xl6IrCgenActiveValues->borrowSlots[slot-module->storages].mayAlias &&
        !xl6IrCgenPrivateArraySlot(module,slot);
}

static void xl6IrCgenMarkLocalArrayLoad(const XL6_IrModule* module,const XL6_IrInstruction* load,bool borrowed)
{
    XL6_IrCgenValueIndex* table=xl6IrCgenActiveValues;
    const XL6_IrStorage* storage=xl6IrCgenStorageGet(module,load->targetSymbol);
    XL6_IrCgenArraySlot* slot=&table->arraySlots[storage-module->storages];
    slot->localI64Array=true;
    slot->borrowedSnapshot=borrowed;
    table->sites[load->result].localI64Array=true;
}

/* A call, unproved clone, escape or reassignment vetoes the entire
 * binding. Neither partial promotion nor a cached data pointer may
 * survive across two traversals. */
static void xl6IrCgenPlanArrayOwner(const XL6_IrModule* module,const XL6_IrFunction* function,
    const XL6_IrInstruction* load,XL6_IrTypeId itemType)
{
    if (!load || load->kind!=XL6_IR_INSTR_LOAD) return;
    const XL6_IrStorage* source=xl6IrCgenStorageGet(module,load->targetSymbol);
    const XL6_IrType* element=xl6IrTypeGet(&module->types,itemType);
    XL6_IrCgenValueIndex* table=xl6IrCgenActiveValues;
    if (!source || source->kind!=XL6_IR_STORAGE_LOCAL || source->owner!=function->declaration ||
        source->cellType || source->type!=load->type || table->borrowSlots[source-module->storages].mayAlias ||
        !element || element->kind!=XL6_IR_TYPE_BUILTIN || element->cAbi!=XL6_IR_C_ABI_I64 ||
        !element->displayName || strcmp(element->displayName,"int")!=0) return;

    const XL6_IrInstruction* binding=NULL;
    bool needsStorage=false,local=true,snapshots=false;
    size_t end=function->firstInstruction+function->instructionCount;
    for (size_t i=function->firstInstruction;i<end;++i) {
        const XL6_IrInstruction* ins=&module->instructions[i];
        if (ins->targetSymbol!=source->symbol || ins->kind==XL6_IR_INSTR_RELEASE) continue;
        if (ins->kind==XL6_IR_INSTR_STORE) {
            if (binding || ins>=load || ins->operandCount!=1) return;
            binding=ins;
            continue;
        }
        if (ins->kind!=XL6_IR_INSTR_LOAD || !binding) return;
        const XL6_IrCgenValueSite* site=&table->sites[ins->result];
        if (site->reassigned || site->useCount!=1) return;
        const XL6_IrInstruction* use=&module->instructions[site->firstUse-1];
        if (use->kind==XL6_IR_INSTR_RUNTIME_CALL && use->runtimeOp==XL6_IR_RUNTIME_XVALUE_CLONE &&
            use->result && table->sites[use->result].scalarSnapshotLoad && use==ins+1) {
            snapshots=true;
            continue;
        }
        const XL6_IrInstruction* staged=NULL;
        const XL6_IrInstruction* read=xl6IrCgenIndexedArrayUse(module,ins,&staged);
        if (read && staged && read->type==itemType && read->operandCount==2 && read->result &&
            module->operands[read->firstOperand]==staged->result && !table->sites[read->result].stackArrayOp &&
            !table->sites[read->result].arrayView && !table->sites[read->result].reassigned &&
            xl6IrCallErrorPhysicalUsesForeignScope(xl6IrCallInstructionErrorPhysicalAbi(module,read))) continue;
        /* Count and verified method temporaries never publish the array.
         * An indexed write must already have passed the native scalar
         * planner. Only the scalar loop itself may hold the snapshot. */
        if (use->kind==XL6_IR_INSTR_RUNTIME_CALL && use->runtimeOp==XL6_IR_RUNTIME_XVALUE_COUNT &&
            xl6IrCgenByteLoopArgs(module,use,ins->result,0)) continue;
        if (xl6IrCgenPrivateArrayExtent(module,function,ins,use)) {
            if (!table->sites[use->result].borrowedXvalueRetain) local=false;
            needsStorage=true;
            continue;
        }
        if (use->kind==XL6_IR_INSTR_RUNTIME_CALL &&
            (use->runtimeOp==XL6_IR_RUNTIME_XVALUE_ARRAY_SET_I64_NEW ||
             use->runtimeOp==XL6_IR_RUNTIME_XVALUE_ARRAY_APPEND_NEW) &&
            use->result && table->sites[use->result].nativeArrayWrite &&
            module->operands[use->firstOperand]==ins->result) {
            needsStorage=true;
            continue;
        }
        if (use->kind!=XL6_IR_INSTR_RUNTIME_CALL || use->runtimeOp!=XL6_IR_RUNTIME_XVALUE_ARRAY_APPEND_NEW ||
            use->operandCount!=2 || module->operands[use->firstOperand]!=ins->result) return;
        const XL6_IrInstruction* box=xl6IrCgenValueDefinition(module,module->operands[use->firstOperand+1],NULL);
        if (!box || box->kind!=XL6_IR_INSTR_RUNTIME_CALL || box->runtimeOp!=XL6_IR_RUNTIME_XVALUE_I64 ||
            box->operandCount!=1 || table->sites[box->result].reassigned) return;
        const XL6_IrInstruction* scalar=xl6IrCgenValueDefinition(module,module->operands[box->firstOperand],NULL);
        if (!scalar || scalar->type!=itemType) return;
        local=false;
        needsStorage=true;
    }
    if (!binding || !needsStorage) return;
    const XL6_IrInstruction* create=xl6IrCgenFreshArrayLiteral(module,function,binding);
    if (!create || create->type!=source->type || !xl6IrCgenStackArrayCheckedUses(module,create,2)) return;
    const XL6_IrInstruction* literal=xl6IrCgenValueDefinition(module,module->operands[binding->firstOperand],NULL);
    local=local && table->borrowSlots[source-module->storages].nativeI64Array &&
        xl6IrTypeGet(&module->types,source->type)->sequenceLayout.elementType==itemType &&
        literal==binding-2 && table->sites[literal->result].useCount==2 &&
        xl6IrCgenAvailableArrayLoad(module,literal,create->type) &&
        xl6IrCgenAvailableArrayLoad(module,load,create->type);
    if (local && !table->arraySlots) table->arraySlots=calloc(module->storageCount,sizeof(*table->arraySlots));
    if (local && table->arraySlots) {
        xl6IrCgenMarkLocalArrayLoad(module,literal,false);
        xl6IrCgenMarkLocalArrayLoad(module,load,false);
        table->sites[create->result].localI64Array=true;
    } else {
        if (!snapshots) return;
        local=false;
    }
    for (const XL6_IrInstruction* ins=binding+1;ins<module->instructions+end;++ins) {
        if (ins->targetSymbol!=binding->targetSymbol || ins->kind!=XL6_IR_INSTR_LOAD) continue;
        XL6_IrCgenValueSite* site=&table->sites[ins->result];
        const XL6_IrInstruction* use=&module->instructions[site->firstUse-1];
        if (use->runtimeOp==XL6_IR_RUNTIME_XVALUE_CLONE) {
            XL6_IrCgenValueSite* clone=&table->sites[use->result];
            clone->retainArraySnapshot=true;
            if (local) {
                const XL6_IrBlock* stage=&module->blocks[use[1].trueTarget-1];
                const XL6_IrInstruction* receiver=xl6IrCgenValueDefinition(module,clone->scalarSnapshotLoad,NULL);
                xl6IrCgenMarkLocalArrayLoad(module,&module->instructions[stage->firstInstruction+1],true);
                xl6IrCgenMarkLocalArrayLoad(module,receiver,true);
                clone->localI64Array=true;
            }
        }
        if (!local) continue;
        site->localI64Array=true;
        if (use->runtimeOp==XL6_IR_RUNTIME_XVALUE_RETAIN)
            table->sites[use[2].result].localI64Array=true;
    }
}

static bool xl6IrCgenNativeI64Array(const XL6_IrModule* module,XL6_IrTypeId id)
{
    const XL6_IrType* type=xl6IrTypeGet(&module->types,id);
    if (!type || type->collectionAbi!=XL6_IR_COLLECTION_ARRAY) return false;
    const XL6_IrSequenceLayout* layout=&type->sequenceLayout;
    return layout->role==XL6_IR_SEQUENCE_ROLE_ARRAY && layout->abi==XL6_IR_SEQUENCE_LAYOUT_PRIMITIVE_V2 &&
        layout->slotAbi==XL6_IR_NATIVE_SLOT_I64 && layout->admissionAbi==XL6_VALUE_ADMIT_I64 &&
        layout->transferAbi==XL6_IR_RUNTIME_RESOURCE_PAYLOAD_TRIVIAL_COPY && !layout->nullable;
}

/* A typed parameter can still be a wire array. Follow only the local, single
 * assignment chain from a resident constructor. Aliases may mutate the array,
 * but cannot replace a slot whose address never escapes. */
static bool xl6IrCgenNativeArrayLoad(const XL6_IrModule* module,const XL6_IrFunction* function,
    const XL6_IrInstruction* load)
{
    if (!load || load->kind!=XL6_IR_INSTR_LOAD || xl6IrCgenActiveValues->sites[load->result].reassigned)
        return false;
    const XL6_IrStorage* slot=xl6IrCgenStorageGet(module,load->targetSymbol);
    return slot && slot->owner==function->declaration && slot->type==load->type &&
        xl6IrCgenActiveValues->borrowSlots[slot-module->storages].nativeI64Array;
}

static void xl6IrCgenPlanNativeArrays(const XL6_IrModule* module,const XL6_IrFunction* function,
    size_t first,size_t end)
{
    XL6_IrCgenValueIndex* table=xl6IrCgenActiveValues;
    if (!xl6IrCgenIndexBorrowSlots(module,table)) return;
    for (size_t i=first;i<end;++i) {
        const XL6_IrInstruction* ins=&module->instructions[i];
        if (ins->kind==XL6_IR_INSTR_STORE && ins->operandCount==1 && xl6IrCgenNativeI64Array(module,ins->type)) {
            const XL6_IrStorage* slot=xl6IrCgenStorageGet(module,ins->targetSymbol);
            if (!slot || slot->cellType || slot->owner!=function->declaration || slot->type!=ins->type ||
                (slot->kind!=XL6_IR_STORAGE_TEMPORARY && slot->kind!=XL6_IR_STORAGE_LOCAL)) continue;
            XL6_IrCgenBorrowSlot* target=&table->borrowSlots[slot-module->storages];
            if (target->stores!=1 || target->mayAlias) continue;
            const XL6_IrInstruction* source=xl6IrCgenValueDefinition(module,module->operands[ins->firstOperand],NULL);
            if (!source || source>=ins || source->type!=ins->type || table->sites[source->result].reassigned) continue;
            target->nativeI64Array=(source->kind==XL6_IR_INSTR_RUNTIME_CALL &&
                source->runtimeOp==XL6_IR_RUNTIME_ARRAY_CREATE) || xl6IrCgenNativeArrayLoad(module,function,source);
            continue;
        }
        bool set=ins->runtimeOp==XL6_IR_RUNTIME_XVALUE_ARRAY_SET_I64_NEW;
        if (ins->kind!=XL6_IR_INSTR_RUNTIME_CALL || (!set && ins->runtimeOp!=XL6_IR_RUNTIME_XVALUE_ARRAY_APPEND_NEW) ||
            ins->operandCount!=(set ? 3u : 2u) || table->sites[ins->result].stackArrayOp) continue;
        const XL6_IrInstruction* receiver=xl6IrCgenValueDefinition(module,module->operands[ins->firstOperand],NULL);
        if (!xl6IrCgenNativeArrayLoad(module,function,receiver)) continue;
        const XL6_IrInstruction* box=xl6IrCgenValueDefinition(module,module->operands[ins->firstOperand+ins->operandCount-1],NULL);
        if (!box || box>=ins || box->kind!=XL6_IR_INSTR_RUNTIME_CALL || box->runtimeOp!=XL6_IR_RUNTIME_XVALUE_I64 ||
            box->operandCount!=1 || !xl6IrCgenStackArrayCheckedUses(module,box,2) ||
            xl6IrCallErrorPhysicalUsesForeignScope(xl6IrCallInstructionErrorPhysicalAbi(module,box)) ||
            !xl6IrCallErrorPhysicalUsesForeignScope(xl6IrCallInstructionErrorPhysicalAbi(module,ins))) continue;
        /* The checked box's sole consumer must be first on its success edge.
         * Keep the write's foreign scope, safe point and both error edges. */
        XL6_IrBlockId success=box[1].trueTarget;
        if (success<=function->firstBlock || success>function->firstBlock+function->blockCount ||
            module->blocks[success-1].firstInstruction!=i) continue;
        const XL6_IrInstruction* scalar=xl6IrCgenValueDefinition(module,module->operands[box->firstOperand],NULL);
        const XL6_IrType* array=xl6IrTypeGet(&module->types,receiver->type);
        if (!scalar || scalar->type!=array->sequenceLayout.elementType || table->sites[scalar->result].reassigned) continue;
        table->sites[box->result].stackArrayOp=XL6_STACK_ARRAY_OMIT;
        table->sites[ins->result].nativeArrayWrite=true;
    }
}

/* Match the borrowed receiver at the end of a range body. Only
 * subscript reads have a staging slot here, not for-each snapshots. */
static const XL6_IrInstruction* xl6IrCgenIndexedReceiver(const XL6_IrModule* module,
    const XL6_IrInstruction* first,const XL6_IrInstruction* read)
{
    if (read->kind!=XL6_IR_INSTR_RUNTIME_CALL || read->runtimeOp!=XL6_IR_RUNTIME_XVALUE_ARRAY_AT_I64_INTEGER ||
        read->operandCount!=2) return NULL;
    const XL6_IrInstruction* input=xl6IrCgenValueDefinition(module,module->operands[read->firstOperand],NULL);
    if (!input || input>=read || input-first<3 || !xl6IrCgenNativeI64Array(module,input->type) ||
        input[-3].kind!=XL6_IR_INSTR_LOAD) return NULL;
    const XL6_IrInstruction* staged=NULL;
    return xl6IrCgenIndexedArrayUse(module,input-3,&staged)==read && staged==input ? input : NULL;
}

static bool xl6IrCgenPlanArrayWritesAndSnapshots(const XL6_IrModule* module,const XL6_IrFunction* function,
    const unsigned char* readBlocks,bool* localAccess)
{
    if (!xl6IrCgenActiveValues || xl6IrCgenActiveValues->module!=module) return false;
    size_t end=function->firstInstruction+function->instructionCount;
    size_t first=end;
    bool writes=false,extent=false,clone=false;
    for (size_t i=function->firstInstruction;i<end;++i) {
        const XL6_IrInstruction* ins=&module->instructions[i];
        if (ins->runtimeOp==XL6_IR_RUNTIME_ARRAY_CREATE && first==end && xl6IrCgenNativeI64Array(module,ins->type)) first=i;
        if (ins->runtimeOp==XL6_IR_RUNTIME_XVALUE_ARRAY_APPEND_NEW ||
            ins->runtimeOp==XL6_IR_RUNTIME_XVALUE_ARRAY_SET_I64_NEW) writes=true;
        if (!extent && ins->runtimeOp==XL6_IR_RUNTIME_XVALUE_TYPED_COLLECTION_METHOD &&
            xl6IrCgenArrayExtentMethod(module,ins)) extent=true;
        if (ins->runtimeOp==XL6_IR_RUNTIME_XVALUE_CLONE) clone=true;
    }
    if (first==end || (!writes && !extent)) return false;
    xl6IrCgenPlanNativeArrays(module,function,first,end);
    XL6_IrCgenValueIndex* table=xl6IrCgenActiveValues;
    if (!table->borrowSlots) return writes;
    size_t blockEnd=function->firstBlock+function->blockCount;
    for (size_t b=function->firstBlock;clone && b<blockEnd;++b) {
        XL6_IrCgenArrayLoop loop;
        if (xl6IrCgenPlanArrayLoop(module,function,b,readBlocks,&loop) &&
            loop.clone->operandCount==1 &&
            !xl6IrCallErrorPhysicalUsesForeignScope(xl6IrCallInstructionErrorPhysicalAbi(module,loop.clone))) {
            const XL6_IrInstruction* load=xl6IrCgenValueDefinition(module,module->operands[loop.clone->firstOperand],NULL);
            const XL6_IrBlock* stage=&module->blocks[loop.clone[1].trueTarget-1];
            if (!load || load+1!=loop.clone || !xl6IrCgenNativeArrayLoad(module,function,load) ||
                xl6IrTypeGet(&module->types,load->type)->sequenceLayout.elementType!=loop.item->type ||
                !xl6IrCgenAvailableArrayLoad(module,&module->instructions[stage->firstInstruction+1],load->type) ||
                !xl6IrCgenAvailableArrayLoad(module,loop.item-2,load->type)) continue;
            table->sites[loop.clone->result].scalarSnapshotLoad=loop.item[-2].result;
        }
    }
    /* Classify all clones before choosing a representation for any owner.
     * A private builder need not have a subsequent traversal. */
    for (size_t i=first;i<end;++i) {
        const XL6_IrInstruction* use=&module->instructions[i];
        if (use->kind!=XL6_IR_INSTR_RUNTIME_CALL || !use->operandCount || !use->result) continue;
        const XL6_IrCgenValueSite* site=&table->sites[use->result];
        bool builder=!readBlocks && (site->nativeArrayWrite || (extent && site->borrowedXvalueRetain));
        if (site->reassigned || (!site->scalarSnapshotLoad && !builder)) continue;
        const XL6_IrInstruction* load=xl6IrCgenValueDefinition(module,module->operands[use->firstOperand],NULL);
        if (!xl6IrCgenNativeArrayLoad(module,function,load) || table->sites[load->result].localI64Array) continue;
        const XL6_IrStorage* slot=xl6IrCgenStorageGet(module,load->targetSymbol);
        if (slot->kind!=XL6_IR_STORAGE_LOCAL) continue;
        XL6_IrCgenBorrowSlot* owner=&table->borrowSlots[slot-module->storages];
        if (owner->arrayOwnerChecked) continue;
        owner->arrayOwnerChecked=true;
        const XL6_IrType* type=xl6IrTypeGet(&module->types,load->type);
        xl6IrCgenPlanArrayOwner(module,function,load,type->sequenceLayout.elementType);
        if (table->sites[load->result].localI64Array) *localAccess=true;
    }
    return writes;
}

typedef struct XL6_IrCgenExtentLoop {
    const XL6_IrInstruction *first,*receiver;
    XL6_IrBlockId success,afterCleanup;
} XL6_IrCgenExtentLoop;

/* A successful observation dominates the latch. The only path from the
 * read to the next iteration is scalar, with one extra cleanup for a
 * borrowed capacity or indexed receiver. */
static bool xl6IrCgenPlanArrayObservation(const XL6_IrModule* module,const XL6_IrFunction* function,
    const XL6_IrInstruction* branch,const XL6_IrInstruction* jump,bool indexed,XL6_IrCgenExtentLoop* plan)
{
    const XL6_IrBlock* body=&module->blocks[branch->trueTarget-1];
    if (body->instructionCount<3) return false;
    const XL6_IrInstruction* first=&module->instructions[body->firstInstruction];
    const XL6_IrInstruction* read=first+body->instructionCount-2;
    if (read->kind!=XL6_IR_INSTR_RUNTIME_CALL || read->operandCount!=(indexed ? 2u : 1u)) return false;
    bool capacity=read->runtimeOp==XL6_IR_RUNTIME_XVALUE_TYPED_COLLECTION_METHOD;
    const XL6_IrInstruction* input=read-1;
    if (indexed) {
        input=xl6IrCgenIndexedReceiver(module,first,read);
        if (!input) return false;
        for (const XL6_IrInstruction* ins=input+1;ins<read;++ins)
            if (!xl6IrCgenPureScalar(module,function,ins)) return false;
    } else if (capacity) {
        if (read-first<4 || read->typedCollectionOp!=XL6_IR_TYPED_COLLECTION_CAPACITY ||
            !xl6IrCgenArrayExtentMethod(module,read)) return false;
    } else if (read->runtimeOp!=XL6_IR_RUNTIME_XVALUE_COUNT) return false;
    const XL6_IrCgenValueSite* result=xl6IrCgenValueSite(module,read->result);
    if (!result || result->reassigned || result->stackArrayOp || result->arrayView ||
        !xl6IrCallErrorPhysicalUsesForeignScope(xl6IrCallInstructionErrorPhysicalAbi(module,read))) return false;
    const XL6_IrInstruction* receiver=capacity || indexed ? input-3 : input;
    const XL6_IrStorage* slot=xl6IrCgenStorageGet(module,receiver->targetSymbol);
    const XL6_IrType* type=xl6IrTypeGet(&module->types,receiver->type);
    XL6_IrCgenValueIndex* table=xl6IrCgenActiveValues;
    if (receiver->kind!=XL6_IR_INSTR_LOAD || !slot || slot->kind!=XL6_IR_STORAGE_LOCAL ||
        slot->cellType || slot->owner!=function->declaration || slot->type!=receiver->type ||
        !type || type->sequenceLayout.role!=XL6_IR_SEQUENCE_ROLE_ARRAY ||
        type->sequenceLayout.abi!=XL6_IR_SEQUENCE_LAYOUT_PRIMITIVE_V2 ||
        type->sequenceLayout.transferAbi!=XL6_IR_RUNTIME_RESOURCE_PAYLOAD_TRIVIAL_COPY ||
        module->operands[read->firstOperand]!=input->result ||
        !xl6IrCgenIndexBorrowSlots(module,table) || table->borrowSlots[slot-module->storages].mayAlias)
        return false;
    const XL6_IrBlock* normal=xl6IrCgenUniqueCheckedSuccess(module,function,read+1,read->result);
    if (!normal || read[1].trueTarget==read[1].falseTarget) return false;
    XL6_IrBlockId afterCleanup=0;
    if (capacity || indexed) {
        const XL6_IrInstruction* cleanup=&module->instructions[normal->firstInstruction];
        const XL6_IrInstruction* end=xl6IrCgenBorrowedXvalueCleanupEnd(module,cleanup,normal->instructionCount);
        if (!end || end!=cleanup+2 || !table->sites[end->result].stackCleanupBranch ||
            !table->sites[receiver[1].result].borrowedXvalueRetain || cleanup[1].targetSymbol!=input->targetSymbol ||
            end[1].trueTarget==end[1].falseTarget) return false;
        normal=xl6IrCgenUniqueCheckedSuccess(module,function,end+1,end->result);
        afterCleanup=end[1].trueTarget;
    }
    if (!normal || !normal->instructionCount) return false;
    const XL6_IrInstruction* next=&module->instructions[normal->firstInstruction+normal->instructionCount-1];
    const XL6_IrBlock* latch=body+1;
    if (next->kind!=XL6_IR_INSTR_JUMP || xl6IrCgenUniqueSuccess(module,function,next)!=latch) return false;
    for (const XL6_IrInstruction* ins=first;ins<receiver;++ins)
        if (!xl6IrCgenLoopScalar(module,function,ins)) return false;
    for (const XL6_IrInstruction* ins=&module->instructions[normal->firstInstruction];ins<next;++ins)
        if (!xl6IrCgenLoopScalar(module,function,ins)) return false;
    for (const XL6_IrInstruction* ins=&module->instructions[latch->firstInstruction];ins<jump;++ins)
        if (!xl6IrCgenLoopScalar(module,function,ins)) return false;
    if (!xl6IrCgenPrivateArrayAt(module,function,receiver,read)) return false;
    *plan=(XL6_IrCgenExtentLoop){first,receiver,read[1].trueTarget,afterCleanup};
    return true;
}

/* Keep the first iteration and the zero-trip guard unchanged. If work is
 * pending at the call, re-enter the checked body. Work arriving at the
 * second poll belongs to the original receiver cleanup and its error edge. */
static int xl6IrCgenEmitExtentBackedge(XL6_Output* out,const XL6_IrModule* module,
    const XL6_IrFunction* function,const XL6_IrInstruction* branch,const XL6_IrCgenExtentLoop* plan,
    XL6_DiagList* diags,const XL6_IrLocalForeignPlan* owners)
{
    xl6OutputPuts("    if (",out);
    xl6IrCgenPutScalarValue(out,module,module->operands[branch->firstOperand]);
    xl6OutputPuts(") {\n#ifdef xlir_leaf_cleanup_head\n      if (xlir_leaf_cleanup_head()==NULL) {\n",out);
    for (const XL6_IrInstruction* ins=plan->first;ins<plan->receiver;++ins)
        if (!xl6IrCgenEmitInstruction(out,module,function,ins,NULL,ins-module->instructions,
            diags,false,0,owners,true,0)) return 0;
    if (plan->afterCleanup)
        xl6OutputPrintf(out,"        xlir_jump_if_leaf_cleanup_empty(b%u);\n",(unsigned)plan->afterCleanup);
    xl6OutputPrintf(out,"        goto b%u;\n      }\n#endif\n      goto b%u;\n    }\n",
        (unsigned)plan->success,(unsigned)branch->trueTarget);
    return !xl6OutputHasFailed(out);
}

/* A direct range cursor is nonnegative. Its distance from the end
 * is also the exact magnitude for the spelling -1-i. Prove the same
 * progression as a bounded store before replacing the signed resolver. */
static int xl6IrCgenIndexDirection(const XL6_IrModule* module,const XL6_IrFunction* function,
    const XL6_IrInstruction* read,const XL6_IrCgenExtentLoop* plan)
{
    const XL6_IrInstruction* index=read-1;
    const XL6_IrInstruction* load=index;
    const XL6_IrCgenValueSite* site=xl6IrCgenValueSite(module,index->result);
    if (!site || site->useCount!=1 || site->reassigned ||
        module->operands[read->firstOperand+1]!=index->result || index->type!=read->type) return 0;
    if (index->kind==XL6_IR_INSTR_BINARY) {
        if (index!=plan->receiver+6 || index->opcode!=XL6_IR_OPCODE_SUB ||
            index[-2].kind!=XL6_IR_INSTR_CONST || index[-2].type!=index->type ||
            !index[-2].immediateText || strcmp(index[-2].immediateText,"-1LL") ||
            !xl6IrCgenForwardedScalar(module,index[-2].result) ||
            !xl6IrCgenForwardedScalar(module,index[-1].result) ||
            !xl6IrCgenByteLoopArgs(module,index,index[-2].result,index[-1].result)) return 0;
        load=index-1;
    } else if (index!=plan->receiver+4) return 0;
    if (load->kind!=XL6_IR_INSTR_LOAD || load->type!=read->type ||
        !xl6IrCgenUnitRangeLimitForValue(module,function,read,(size_t)(read-module->instructions),
            plan->receiver,load->result)) return 0;
    return index==load ? 1 : -1;
}

/* A single private scalar update can use its slot directly in the
 * loop. Restore the captured left operand before either checked exit. */
static const char* xl6IrCgenIndexUpdate(const XL6_IrModule* module,
    const XL6_IrInstruction* load,const XL6_IrInstruction* read,const XL6_IrBlock* normal)
{
    if (load->kind!=XL6_IR_INSTR_LOAD || load->type!=read->type || normal->instructionCount!=3) return NULL;
    const XL6_IrStorage* slot=xl6IrCgenStorageGet(module,load->targetSymbol);
    const XL6_IrCgenValueSite* value=xl6IrCgenValueSite(module,load->result);
    const XL6_IrInstruction* op=&module->instructions[normal->firstInstruction];
    if (!slot || slot->kind!=XL6_IR_STORAGE_LOCAL ||
        xl6IrCgenActiveValues->borrowSlots[slot-module->storages].mayAlias ||
        !value || value->reassigned || value->useCount!=1 || value->scalarDepth ||
        op->kind!=XL6_IR_INSTR_BINARY || op->type!=load->type ||
        !xl6IrCgenByteLoopArgs(module,op,load->result,read->result) ||
        !xl6IrCgenForwardedScalar(module,op->result) ||
        op[1].kind!=XL6_IR_INSTR_STORE || op[1].targetSymbol!=load->targetSymbol ||
        !xl6IrCgenByteLoopArgs(module,op+1,op->result,0)) return NULL;
    switch (op->opcode) {
    case XL6_IR_OPCODE_ADD: case XL6_IR_OPCODE_SUB: case XL6_IR_OPCODE_MUL:
    case XL6_IR_OPCODE_BIT_AND: case XL6_IR_OPCODE_BIT_OR: case XL6_IR_OPCODE_BIT_XOR:
        return xl6IrCgenOperator(op->opcode);
    default: return NULL;
    }
}

/* Enter the second half first for an odd remaining count. The hidden
 * cursor can be -1 there, but the actual subscript is cursor+1. Each
 * exit restores the current ordinal before invoking any cleanup. */
static void xl6IrCgenEmitIndexPair(XL6_Output* out,const XL6_IrInstruction* load,
    const XL6_IrInstruction* read,const char* update,int direction,unsigned cursor,
    unsigned index,XL6_IrBlockId header,XL6_IrBlockId success,XL6_IrBlockId failure)
{
    unsigned id=read->result;
    xl6OutputPrintf(out,
        "        if ((index_until-s%u)&1) { --s%u; goto index_odd_%u; }\n"
        "index_pair_%u:;\n",cursor,cursor,id,id);
    for (unsigned i=0;i<2;++i) {
        if (i) xl6OutputPrintf(out,"index_odd_%u:;\n",id);
        xl6OutputPrintf(out,"        xlir_jump_if_leaf_cleanup_empty(index_take_%u_%u);\n",id,i);
        if (i) xl6OutputPrintf(out,"        ++s%u;\n",cursor);
        xl6OutputPrintf(out,
            "        goto index_miss_%u;\n"
            "index_take_%u_%u:;\n"
            "        v%u=index_items[%s(s%u%s)];\n"
            "        xlir_jump_if_leaf_cleanup_empty(index_step_%u_%u);\n",
            id,id,i,id,direction>0 ? "" : "index_count-1-(size_t)",cursor,i ? "+1" : "",id,i);
        if (i) xl6OutputPrintf(out,"        ++s%u;\n",cursor);
        xl6OutputPrintf(out,
            "        goto index_drain_%u;\n"
            "index_step_%u_%u:;\n"
            "        s%u %s= v%u;\n",id,id,i,load->targetSymbol,update,id);
    }
    xl6OutputPrintf(out,
        "        if ((s%u+=2)<index_until) goto index_pair_%u;\n"
        "        goto b%u;\n"
        "index_drain_%u:;\n"
        "        v%u=s%u;\n"
        "        if (!xl6ErrorScopeCompleteLeafCleanupV1()) goto b%u;\n"
        "        goto b%u;\n"
        "index_miss_%u:;\n"
        "        v%u=s%u; v%u=%ss%u;\n"
        "      }\n    }\n#endif\n",cursor,id,(unsigned)header,id,load->result,load->targetSymbol,
        (unsigned)failure,(unsigned)success,id,load->result,load->targetSymbol,index,
        direction>0 ? "" : "-1-",cursor);
}

/* Enter after evaluating the first index. A miss or pending work at the
 * read falls through with this iteration's operands already materialized.
 * The second poll belongs to the receiver cleanup, after the value is read.
 * Never reuse an unpinned data pointer across either slow path. */
static int xl6IrCgenEmitIndexLoop(XL6_Output* out,const XL6_IrModule* module,
    const XL6_IrFunction* function,size_t body,const XL6_IrInstruction* read,
    XL6_DiagList* diags,const XL6_IrLocalForeignPlan* owners)
{
    if (body+2>=function->firstBlock+function->blockCount) return 1;
    const XL6_IrInstruction* jump=xl6IrCgenByteLoopLast(module,(XL6_IrBlockId)(body+2));
    const XL6_IrInstruction* branch=jump ? xl6IrCgenScalarLoopBackedge(module,function,body+1,jump) : NULL;
    XL6_IrCgenExtentLoop plan;
    if (!branch || !xl6IrCgenPlanArrayObservation(module,function,branch,jump,true,&plan)) return 1;
    const XL6_IrType* receiver=xl6IrArrayScalarReadReceiverType(module,read);
    const XL6_IrType* element=xl6IrTypeGet(&module->types,read->type);
    const XL6_IrValueId* args=&module->operands[read->firstOperand];
    if (!receiver || receiver->sequenceLayout.elementType!=read->type || !element ||
        element->cAbi!=XL6_IR_C_ABI_I64 || !element->displayName || strcmp(element->displayName,"int")!=0 ||
        xl6IrCgenForwardedScalar(module,args[1])) return 1;
    const XL6_IrBlock* normal=&module->blocks[plan.afterCleanup-1];
    const XL6_IrBlock* latch=&module->blocks[body+1];
    if (normal->instructionCount+latch->instructionCount+(size_t)(read-plan.first)>64) return 1;
    const XL6_IrInstruction* cleanup=xl6IrCgenByteLoopLast(module,plan.success);
    unsigned id=read->result;
    bool local=xl6IrCgenActiveValues->sites[args[0]].localI64Array;
    xl6OutputPuts("#ifdef xlir_leaf_cleanup_head\n    if (xrtGetError()==NULL) {\n",out);
    if (local) xl6OutputPrintf(out,
        "      size_t index_count=xrtTypedArrayCount(v%u);\n"
        "      const int64_t* index_items=(const int64_t*)xrtTypedArrayConstData(v%u);\n",args[0],args[0]);
    else xl6OutputPrintf(out,
        "      extern const int64_t* xl6ArrayPrivateI64DataV1(const xvalue*,uint64_t,uint64_t,size_t*);\n"
        "      size_t index_count=0;\n"
        "      const int64_t* index_items=xl6ArrayPrivateI64DataV1(v%u,0x%016llXULL,0x%016llXULL,&index_count);\n",
        args[0],(unsigned long long)receiver->typeValueId,(unsigned long long)element->typeValueId);
    int direction=xl6IrCgenIndexDirection(module,function,read,&plan);
    const XL6_IrInstruction* prefix=plan.first;
    const XL6_IrInstruction* indexEnd=read;
    unsigned cursor=branch[-3].targetSymbol,limit=branch[-2].targetSymbol;
    xl6OutputPuts("      if (xrtGetError()!=NULL) xrtErrorFree(xrtTakeError());\n",out);
    if (direction) {
        /* Only materialize the checked operand on a first-poll miss.
         * Keep the user-visible binding if any other instruction uses it. */
        const XL6_IrStorage* slot=xl6IrCgenStorageGet(module,prefix[1].targetSymbol);
        if (xl6IrCgenActiveValues->borrowSlots[slot-module->storages].uses==2 &&
            xl6IrCgenForwardedScalar(module,prefix->result)) prefix+=2;
        const char* update=prefix+1==plan.receiver && latch->instructionCount==4 &&
            jump[-1].targetSymbol==cursor && xl6IrCgenForwardedScalar(module,jump[-3].result) &&
            xl6IrCgenForwardedScalar(module,jump[-2].result)
            ? xl6IrCgenIndexUpdate(module,prefix,read,normal) : NULL;
        indexEnd=plan.receiver+4;
        xl6OutputPrintf(out,
            "      else if (index_items && (uint64_t)s%u<index_count && index_count<=INT64_MAX) {\n"
            "        int64_t index_until=(uint64_t)s%u<=index_count ? s%u : (int64_t)index_count;\n",
            cursor,limit,limit);
        if (update) {
            xl6IrCgenEmitIndexPair(out,prefix,read,update,direction,cursor,args[1],
                jump->trueTarget,plan.afterCleanup,cleanup->falseTarget);
            return !xl6OutputHasFailed(out);
        }
        xl6OutputPrintf(out,
            "        for (;;) {\n"
            "          xlir_jump_if_leaf_cleanup_empty(index_item_%u);\n"
            "          v%u=%ss%u; break;\n"
            "index_item_%u:;\n"
            "          v%u=index_items[%ss%u];\n",
            id,args[1],direction>0 ? "" : "-1-",cursor,
            id,id,direction>0 ? "" : "index_count-1-(size_t)",cursor);
    } else xl6OutputPrintf(out,
        "      else if (index_items && index_count<=INT64_MAX) for (;;) {\n"
        "        int64_t at=v%u;\n"
        "        if (at<0) at+=(int64_t)index_count;\n"
        "        if ((uint64_t)at>=index_count) break;\n"
        "        xlir_jump_if_leaf_cleanup_empty(index_item_%u);\n"
        "        break;\n"
        "index_item_%u:;\n"
        "        v%u=index_items[(size_t)at];\n",args[1],id,id,id);
    xl6OutputPrintf(out,
        "        xlir_jump_if_leaf_cleanup_empty(index_ready_%u);\n"
        "        if (!xl6ErrorScopeCompleteLeafCleanupV1()) goto b%u;\n"
        "        goto b%u;\n"
        "index_ready_%u:;\n",id,(unsigned)cleanup->falseTarget,
        (unsigned)plan.afterCleanup,id);
    const XL6_IrInstruction* start=&module->instructions[normal->firstInstruction];
    const XL6_IrInstruction* ranges[][2]={
        {start,start+normal->instructionCount-1},{&module->instructions[latch->firstInstruction],jump},
        {prefix,plan.receiver},{plan.receiver+4,indexEnd}
    };
    for (size_t r=0;r<sizeof(ranges)/sizeof(ranges[0]);++r) {
        /* At the first missing item, re-enter through the original
         * guard. It executes that item's prefix and checked error once. */
        if (r==2 && direction)
            xl6OutputPrintf(out,"          if (s%u>=index_until) goto b%u;\n",cursor,(unsigned)jump->trueTarget);
        else if (r==2) {
            xl6OutputPuts("        if (!(",out);
            xl6IrCgenPutScalarValue(out,module,module->operands[branch->firstOperand]);
            xl6OutputPrintf(out,")) goto b%u;\n",(unsigned)branch->falseTarget);
        }
        for (const XL6_IrInstruction* ins=ranges[r][0];ins<ranges[r][1];++ins)
            if (!xl6IrCgenEmitInstruction(out,module,function,ins,NULL,ins-module->instructions,
                diags,false,0,owners,true,0)) return 0;
    }
    if (direction) xl6OutputPuts("        }\n",out);
    xl6OutputPuts("      }\n    }\n#endif\n",out);
    return !xl6OutputHasFailed(out);
}

/* The checked item goes into a private binding, then directly into
 * one scalar assignment. No index binding or intermediate value can
 * be observed outside that expression. Keep other bodies unchanged. */
static XL6_IrValueId xl6IrCgenArrayFoldOperand(const XL6_IrModule* module,
    const XL6_IrFunction* function,const XL6_IrCgenArrayLoop* loop)
{
    XL6_IrCgenValueIndex* table=xl6IrCgenActiveValues;
    const XL6_IrInstruction* item=loop->item;
    const XL6_IrBlock* body=loop->normal;
    if (table->boundedRead || body->instructionCount<4 || body->instructionCount>16 ||
        table->sites[item[-1].result].useCount!=1 || table->sites[item->result].reassigned ||
        table->sites[item->result].useCount!=2) return 0;
    const XL6_IrInstruction* bind=&module->instructions[body->firstInstruction];
    const XL6_IrInstruction* store=bind+body->instructionCount-2;
    if (!xl6IrCgenDirectScalarStore(module,function,bind) || bind->type!=item->type ||
        !xl6IrCgenByteLoopArgs(module,bind,item->result,0) ||
        !xl6IrCgenDirectScalarStore(module,function,store) || store->type!=item->type ||
        !xl6IrCgenByteLoopArgs(module,store,store[-1].result,0)) return 0;
    const XL6_IrStorage* slot=xl6IrCgenStorageGet(module,bind->targetSymbol);
    const XL6_IrCgenBorrowSlot* binding=&table->borrowSlots[slot-module->storages];
    if (binding->mayAlias || binding->uses!=2) return 0;
    XL6_IrValueId operand=0;
    for (const XL6_IrInstruction* ins=bind+1;ins<store;++ins) {
        if (!xl6IrCgenPureScalar(module,function,ins)) return 0;
        const XL6_IrCgenValueSite* site=&table->sites[ins->result];
        if (!site->scalarDepth || site->reassigned || site->useCount!=1 ||
            site->firstUse<=(size_t)(ins-module->instructions)+1 ||
            site->firstUse>(size_t)(store-module->instructions)+1) return 0;
        if (ins->kind==XL6_IR_INSTR_LOAD && ins->targetSymbol==slot->symbol) operand=ins->result;
    }
    /* The cursor proof establishes a unit step. Only bypass the latch
     * if none of its intermediate results need materializing. */
    const XL6_IrInstruction* step=&module->instructions[loop->latch->firstInstruction];
    if (step[3].targetSymbol!=item[-1].targetSymbol ||
        !xl6IrCgenForwardedScalar(module,step[0].result) ||
        !xl6IrCgenForwardedScalar(module,step[1].result) ||
        !xl6IrCgenForwardedScalar(module,step[2].result)) return 0;
    return operand;
}

/* Enter at the second poll for an odd remainder. On either miss the
 * checked path gets the exact cursor and all prior scalar updates. */
static void xl6IrCgenEmitArrayFold(XL6_Output* out,const XL6_IrModule* module,
    const XL6_IrCgenArrayLoop* loop,XL6_IrValueId operand)
{
    const XL6_IrInstruction* store=&module->instructions[loop->normal->firstInstruction+loop->normal->instructionCount-2];
    unsigned id=loop->item->result,cursor=loop->item[-1].targetSymbol,limit=loop->branch[-2].targetSymbol;
    XL6_IrCgenBoundedRead read={.value=operand,.mode=XL6_CGEN_BOUNDED_SNAPSHOT};
    xl6OutputPrintf(out,"#define xlir_array_step(xlir_ordinal) s%u = ",store->targetSymbol);
    xl6IrCgenActiveValues->boundedRead=&read;
    xl6IrCgenPutScalarValue(out,module,module->operands[store->firstOperand]);
    xl6IrCgenActiveValues->boundedRead=NULL;
    xl6OutputPrintf(out,
        "\n        if ((s%u-s%u)&1) { --s%u; goto array_odd_%u; }\n"
        "array_pair_%u:;\n"
        "        xlir_jump_if_leaf_cleanup_pending(array_first_%u);\n"
        "        xlir_array_step(s%u);\n"
        "array_odd_%u:;\n"
        "        xlir_jump_if_leaf_cleanup_pending(array_second_%u);\n"
        "        xlir_array_step(s%u+1);\n"
        "#undef xlir_array_step\n"
        "        if ((s%u+=2)<s%u) goto array_pair_%u;\n",
        limit,cursor,cursor,id,id,id,cursor,id,id,cursor,cursor,limit,id);
}

static int xl6IrCgenEmitArrayLoop(XL6_Output* out,const XL6_IrModule* module,
    const XL6_IrFunction* function,const XL6_IrCgenArrayLoop* loop,XL6_DiagList* diags,
    const XL6_IrLocalForeignPlan* owners)
{
    const XL6_IrInstruction* item=loop->item;
    const XL6_IrType* receiver=xl6IrArrayScalarReadReceiverType(module,item);
    const XL6_IrType* element=xl6IrTypeGet(&module->types,item->type);
    XL6_IrValueId condition=module->operands[loop->branch->firstOperand];
    unsigned limit=loop->branch[-2].targetSymbol;
    unsigned id=item->result;
    bool local=xl6IrCgenActiveValues->sites[loop->clone->result].localI64Array;
    unsigned body=loop->branch->trueTarget;
    xl6OutputPrintf(out,"#ifdef xlir_leaf_cleanup_head\n    bool array_retry_%u;\n",body);
    if (!local) xl6OutputPuts("    extern const int64_t* xl6ArrayPrivateI64DataV1(const xvalue*,uint64_t,uint64_t,size_t*);\n",out);
    xl6OutputPuts("    if (",out);
    xl6IrCgenPutScalarValue(out,module,condition);
    if (local) xl6OutputPrintf(out,") {\n"
        "      const int64_t* array_items=(const int64_t*)xrtTypedArrayConstData(s%u);\n"
        "      if (array_items) {\n",item[-2].targetSymbol);
    else xl6OutputPrintf(out," && xrtGetError()==NULL) {\n"
        "      size_t array_count=0;\n"
        "      const int64_t* array_items=xl6ArrayPrivateI64DataV1(s%u,0x%016llXULL,0x%016llXULL,&array_count);\n"
        "      if (xrtGetError()!=NULL) xrtErrorFree(xrtTakeError());\n"
        "      else if (array_items && (uint64_t)s%u==array_count) {\n",
        item[-2].targetSymbol,(unsigned long long)receiver->typeValueId,
        (unsigned long long)element->typeValueId,limit);
    XL6_IrValueId operand=xl6IrCgenArrayFoldOperand(module,function,loop);
    if (operand) {
        xl6IrCgenEmitArrayFold(out,module,loop,operand);
        goto finish;
    }
    xl6OutputPrintf(out,
        "        do {\n"
        "          xlir_jump_if_leaf_cleanup_pending(array_first_%u);\n"
        "          v%u=array_items[(size_t)s%u];\n",
        id,id,item[-1].targetSymbol);
    /* Pending cleanup resumes at the original checked read for this ordinal.
     * That read can run user destructors and preserves their failure edge. */
    const XL6_IrCgenValueSite* ordinal=xl6IrCgenValueSite(module,item[-1].result);
    if (ordinal->useCount>1 && !xl6IrCgenEmitInstruction(out,module,function,item-1,NULL,
        item-1-module->instructions,diags,false,0,owners,true,0)) return 0;
    const XL6_IrBlock* tail[]={loop->normal,loop->latch};
    for (size_t b=0;b<sizeof(tail)/sizeof(tail[0]);++b) {
        size_t end=tail[b]->firstInstruction+tail[b]->instructionCount-1;
        for (size_t i=tail[b]->firstInstruction;i<end;++i)
            if (!xl6IrCgenEmitInstruction(out,module,function,&module->instructions[i],NULL,
                i,diags,false,0,owners,true,0)) return 0;
    }
    xl6OutputPuts("        } while (",out);
    xl6IrCgenPutScalarValue(out,module,condition);
    xl6OutputPuts(");\n",out);
finish:
    /* Fall through on the common empty-queue observation. Both failures
     * leave via the checked read. A second poll resumes one item later,
     * including the odd entry whose cursor was biased by minus one. */
    xl6OutputPrintf(out,"        goto b%u;\n",(unsigned)loop->branch->falseTarget);
    if (operand)
        xl6OutputPrintf(out,"array_second_%u:;\n        ++s%u;\n",id,item[-1].targetSymbol);
    xl6OutputPrintf(out,"array_first_%u:;\n        array_retry_%u=true; goto b%u;\n"
        "      }\n    }\n    array_retry_%u=false;\n#endif\n",id,body,body,body);
    return !xl6OutputHasFailed(out);
}
