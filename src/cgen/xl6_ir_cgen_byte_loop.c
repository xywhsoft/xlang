/* The primitive byte loop has one length, a zero initial ordinal and
 * one increment. Match those physical operations before using its guard. */
static bool xl6IrCgenByteLoopArgs(const XL6_IrModule* module, const XL6_IrInstruction* ins,
    XL6_IrValueId first, XL6_IrValueId second)
{
    size_t count = second ? 2 : 1;
    return ins->operandCount == count && ins->firstOperand <= module->operandCount &&
        count <= module->operandCount - ins->firstOperand &&
        module->operands[ins->firstOperand] == first &&
        (!second || module->operands[ins->firstOperand + 1] == second);
}

static const XL6_IrInstruction* xl6IrCgenByteLoopLast(const XL6_IrModule* module, XL6_IrBlockId id)
{
    const XL6_IrBlock* block = &module->blocks[id - 1];
    return block->instructionCount ? &module->instructions[block->firstInstruction + block->instructionCount - 1] : NULL;
}

typedef struct XL6_IrCgenByteLoopWalk {
    unsigned char* seen;
    size_t* queue;
    size_t tail;
    size_t firstBlock;
    size_t blockCount;
    XL6_IrBlockId guard;
    XL6_IrBlockId preheader;
} XL6_IrCgenByteLoopWalk;

static bool xl6IrCgenByteLoopEnqueue(XL6_IrCgenByteLoopWalk* walk, XL6_IrBlockId id, bool invalidated)
{
    if (!id || id == walk->guard || id == walk->preheader) return true;
    if (id <= walk->firstBlock || id - 1 - walk->firstBlock >= walk->blockCount) return false;
    size_t block = id - 1 - walk->firstBlock;
    unsigned char bit = invalidated ? 2 : 1;
    if (!(walk->seen[block] & bit)) {
        walk->seen[block] |= bit;
        walk->queue[walk->tail++] = 2 * block + invalidated;
    }
    return true;
}

/* Every advance has to follow the true edge of the guard, with the
 * snapshot still live and unchanged. Reentering through the preheader
 * starts a fresh length and ordinal. */
static bool xl6IrCgenByteLoopAdvanceSafe(const XL6_IrModule* module, const XL6_IrFunction* function,
    XL6_IrBlockId preheader, XL6_IrBlockId guard, XL6_IrBlockId body, XL6_IrBlockId advance,
    XL6_IrBlockId exitBlock, XL6_SymbolId snapshot)
{
    const size_t count = function->blockCount;
    if (count > SIZE_MAX / (2 * sizeof(size_t))) return false;
    XL6_IrCgenByteLoopWalk walk = {calloc(count, 1), malloc(2 * count * sizeof(size_t)),
        0, function->firstBlock, count, guard, preheader};
    bool ok = walk.seen && walk.queue &&
        xl6IrCgenByteLoopEnqueue(&walk, function->entryBlock, true) &&
        xl6IrCgenByteLoopEnqueue(&walk, exitBlock, true) &&
        xl6IrCgenByteLoopEnqueue(&walk, body, false);
    for (size_t i = 0; ok && i < walk.tail; ++i) {
        size_t state = walk.queue[i];
        XL6_IrBlockId id = (XL6_IrBlockId)(function->firstBlock + state / 2 + 1);
        bool invalidated = (state & 1) != 0;
        if (id == advance) {
            ok = !invalidated;
            continue;
        }
        const XL6_IrBlock* block = &module->blocks[id - 1];
        const XL6_IrInstruction* last = xl6IrCgenByteLoopLast(module, id);
        if (!last) {
            ok = false;
            break;
        }
        for (size_t n = 0; n < block->instructionCount && !invalidated; ++n) {
            const XL6_IrInstruction* ins = &module->instructions[block->firstInstruction + n];
            invalidated = ins->targetSymbol == snapshot && ins->kind != XL6_IR_INSTR_LOAD;
        }
        ok = xl6IrCgenByteLoopEnqueue(&walk, last->trueTarget, invalidated) &&
            xl6IrCgenByteLoopEnqueue(&walk, last->falseTarget, invalidated);
    }
    free(walk.queue);
    free(walk.seen);
    return ok;
}

typedef struct XL6_IrCgenByteLoopSetup {
    const XL6_IrInstruction* length;
    XL6_IrBlockId preheader;
    XL6_IrBlockId guard;
} XL6_IrCgenByteLoopSetup;

static bool xl6IrCgenByteLoopControl(const XL6_IrModule* module, const XL6_IrFunction* function,
    XL6_IrNodeId loopId, XL6_IrBlockId body, const XL6_IrInstruction* buffer, const XL6_IrInstruction* ordinal,
    XL6_IrRuntimeOp lengthOp, XL6_IrCgenByteLoopSetup* setup)
{
    XL6_IrBlockId guardId = body - 1, advanceId = body + 1;
    if (guardId <= function->firstBlock || advanceId > function->firstBlock + function->blockCount ||
        function->entryBlock == guardId || function->entryBlock == body) return false;

    const XL6_IrBlock* guardBlock = &module->blocks[guardId - 1];
    const XL6_IrBlock* advanceBlock = &module->blocks[advanceId - 1];
    if (guardBlock->instructionCount != 4 || advanceBlock->instructionCount != 5) return false;
    const XL6_IrInstruction* guard = &module->instructions[guardBlock->firstInstruction];
    const XL6_IrInstruction* advance = &module->instructions[advanceBlock->firstInstruction];
    const XL6_SymbolId cursor = ordinal->targetSymbol;
    const XL6_SymbolId limit = guard[1].targetSymbol;
    const XL6_IrStorage* cursorSlot = xl6IrCgenStorageGet(module, cursor);
    const XL6_IrStorage* limitSlot = xl6IrCgenStorageGet(module, limit);
    const XL6_IrType* integer = xl6IrTypeGet(&module->types, ordinal->type);
    if (!cursorSlot || !limitSlot || cursor == limit || !integer ||
        integer->cAbi != XL6_IR_C_ABI_I64 || integer->integerTarget != XL6_IR_INTEGER_TARGET_SIGNED_64 ||
        cursorSlot->kind != XL6_IR_STORAGE_TEMPORARY || limitSlot->kind != XL6_IR_STORAGE_TEMPORARY ||
        cursorSlot->cellType || limitSlot->cellType || cursorSlot->type != ordinal->type ||
        limitSlot->type != ordinal->type || cursorSlot->owner != function->declaration ||
        limitSlot->owner != function->declaration || cursorSlot->declaration != loopId ||
        limitSlot->declaration != loopId) return false;

    if (guard[0].kind != XL6_IR_INSTR_LOAD || guard[0].targetSymbol != cursor ||
        guard[0].type != ordinal->type || guard[1].kind != XL6_IR_INSTR_LOAD ||
        guard[1].type != ordinal->type || guard[2].kind != XL6_IR_INSTR_BINARY ||
        guard[2].opcode != XL6_IR_OPCODE_LT ||
        !xl6IrCgenByteLoopArgs(module, &guard[2], guard[0].result, guard[1].result) ||
        guard[3].kind != XL6_IR_INSTR_BRANCH || guard[3].trueTarget != body ||
        !guard[3].falseTarget || !xl6IrCgenByteLoopArgs(module, &guard[3], guard[2].result, 0)) return false;

    if (advance[0].kind != XL6_IR_INSTR_LOAD || advance[0].targetSymbol != cursor || advance[0].type != ordinal->type ||
        advance[1].kind != XL6_IR_INSTR_CONST || !advance[1].immediateText ||
        advance[1].type != ordinal->type || strcmp(advance[1].immediateText, "1LL") != 0 ||
        advance[2].kind != XL6_IR_INSTR_BINARY || advance[2].opcode != XL6_IR_OPCODE_ADD ||
        advance[2].type != ordinal->type ||
        !xl6IrCgenByteLoopArgs(module, &advance[2], advance[0].result, advance[1].result) ||
        advance[3].kind != XL6_IR_INSTR_STORE || advance[3].targetSymbol != cursor ||
        !xl6IrCgenByteLoopArgs(module, &advance[3], advance[2].result, 0) ||
        advance[4].kind != XL6_IR_INSTR_JUMP || advance[4].trueTarget != guardId || advance[4].falseTarget)
        return false;

    XL6_IrBlockId preheader = 0;
    const XL6_IrInstruction* init = NULL;
    for (size_t b = function->firstBlock; b < function->firstBlock + function->blockCount; ++b) {
        XL6_IrBlockId id = (XL6_IrBlockId)(b + 1);
        const XL6_IrBlock* block = &module->blocks[b];
        const XL6_IrInstruction* last = xl6IrCgenByteLoopLast(module, id);
        if (!last) continue;
        if (last != &guard[3] && (last->trueTarget == body || last->falseTarget == body)) return false;
        if (id == advanceId || (last->trueTarget != guardId && last->falseTarget != guardId)) continue;
        if (preheader || last->kind != XL6_IR_INSTR_JUMP || last->trueTarget != guardId ||
            last->falseTarget || block->instructionCount < 6) return false;
        preheader = id;
        init = last - 5;
    }
    if (!init || init[0].kind != XL6_IR_INSTR_LOAD || init[0].targetSymbol != buffer->targetSymbol ||
        init[0].type != buffer->type || init[1].kind != XL6_IR_INSTR_RUNTIME_CALL ||
        init[1].runtimeOp != lengthOp || init[1].type != ordinal->type ||
        !xl6IrCgenByteLoopArgs(module, &init[1], init[0].result, 0) ||
        init[2].kind != XL6_IR_INSTR_CONST || init[2].type != ordinal->type ||
        !init[2].immediateText || strcmp(init[2].immediateText, "0LL") != 0 ||
        init[3].kind != XL6_IR_INSTR_STORE || init[3].targetSymbol != limit ||
        !xl6IrCgenByteLoopArgs(module, &init[3], init[1].result, 0) ||
        init[4].kind != XL6_IR_INSTR_STORE || init[4].targetSymbol != cursor ||
        !xl6IrCgenByteLoopArgs(module, &init[4], init[2].result, 0)) return false;

    for (size_t i = function->firstInstruction; i < function->firstInstruction + function->instructionCount; ++i) {
        const XL6_IrInstruction* ins = &module->instructions[i];
        if (ins->targetSymbol == cursor || ins->targetSymbol == limit) {
            if (ins != &init[3] && ins != &init[4] && ins != &advance[3] && ins->kind != XL6_IR_INSTR_LOAD)
                return false;
        }
        if (ins->targetSymbol == buffer->targetSymbol && ins->kind != XL6_IR_INSTR_LOAD &&
            ins->kind != XL6_IR_INSTR_STORE && ins->kind != XL6_IR_INSTR_RELEASE) return false;
    }
    if (!xl6IrCgenByteLoopAdvanceSafe(module, function, preheader, guardId, body, advanceId,
        guard[3].falseTarget, buffer->targetSymbol)) return false;
    if (setup) *setup=(XL6_IrCgenByteLoopSetup){&init[1],preheader,guardId};
    return true;
}

static bool xl6IrCgenProveByteLoopRead(const XL6_IrModule* module, const XL6_IrFunction* function,
    const XL6_IrInstruction* access, XL6_IrCgenByteLoopSetup* setup)
{
    const XL6_IrNode* item = xl6IrNodeGet(module, access->origin);
    const XL6_IrNode* targets = item ? xl6IrNodeGet(module, item->parent) : NULL;
    const XL6_IrNode* loop = targets ? xl6IrNodeGet(module, targets->parent) : NULL;
    if (!loop || loop->kind != XL6_IR_NODE_LOOP || loop->sourceKind != XL6_AST_FOR || loop->childCount != 3 ||
        (loop->loopAbi != XL6_IR_LOOP_ABI_BYTES_VALUE && loop->loopAbi != XL6_IR_LOOP_ABI_BYTES_INDEX_VALUE) ||
        module->children[loop->firstChild] != item->parent) return false;

    XL6_IrNodeId iterator = module->children[loop->firstChild + 1];
    bool managed=access->runtimeOp==XL6_IR_RUNTIME_BYTES_AT;
    const XL6_IrStorage* named = managed ? NULL : xl6IrLocalReadSpanStorage(module, iterator);
    if (!iterator || (!managed && !named && xl6IrLocalReadSpanLoopSource(module, loop) != iterator)) return false;

    size_t index = (size_t)(access - module->instructions);
    if (!function) function=xl6IrCgenInstructionOwner(module,index);
    if (!function || function->kind!=XL6_IR_FUNCTION_USER) return false;
    for (size_t b = function->firstBlock; b < function->firstBlock + function->blockCount; ++b) {
        const XL6_IrBlock* block = &module->blocks[b];
        if (index < block->firstInstruction || index - block->firstInstruction >= block->instructionCount) continue;
        if (block->instructionCount != 4 || index != block->firstInstruction + 2) return false;
        const XL6_IrInstruction* buffer = access - 2;
        const XL6_IrInstruction* ordinal = access - 1;
        const XL6_IrInstruction* test = access + 1;
        const XL6_IrStorage* slot = xl6IrCgenStorageGet(module, buffer->targetSymbol);
        if (buffer->kind != XL6_IR_INSTR_LOAD || ordinal->kind != XL6_IR_INSTR_LOAD ||
            !slot || slot->owner != function->declaration || slot->cellType || buffer->type != slot->type ||
            (named ? slot != named : slot->declaration != targets->parent) ||
            !xl6IrCgenByteLoopArgs(module, access, buffer->result, ordinal->result) ||
            test->kind != XL6_IR_INSTR_ERROR_TEST || test->origin != targets->parent ||
            !xl6IrCgenByteLoopArgs(module, test, access->result, 0)) return false;
        if (managed) {
            const XL6_IrType* type=xl6IrTypeGet(&module->types,slot->type);
            if (!type || type->cAbi!=XL6_IR_C_ABI_MANAGED_BYTES || slot->kind!=XL6_IR_STORAGE_LOCAL)
                return false;
        }
        return xl6IrCgenByteLoopControl(module, function, targets->parent, (XL6_IrBlockId)(b + 1), buffer, ordinal,
            managed ? XL6_IR_RUNTIME_BYTES_LENGTH : XL6_IR_RUNTIME_CBYTES_LENGTH, setup);
    }
    return false;
}

/* Stop at the first snapshot drop on each path, including early exits. The
 * original owner must remain installed until then, so a skipped drop would
 * never have released the last reference or invoked an allocator callback. */
static bool xl6IrCgenByteLoopOwnerStable(const XL6_IrModule* module,const XL6_IrFunction* function,
    XL6_IrCgenByteLoopSetup setup,XL6_SymbolId owner,XL6_SymbolId snapshot)
{
    size_t count=function->blockCount;
    if (count>SIZE_MAX/sizeof(size_t)) return false;
    XL6_IrCgenByteLoopWalk walk={calloc(count,1),malloc(count*sizeof(size_t)),
        0,function->firstBlock,count,0,0};
    bool ok=walk.seen && walk.queue && xl6IrCgenByteLoopEnqueue(&walk,setup.guard,false);
    for (size_t i=0;ok && i<walk.tail;++i) {
        XL6_IrBlockId id=(XL6_IrBlockId)(function->firstBlock+walk.queue[i]/2+1);
        if (id==setup.preheader) { ok=false; break; }
        const XL6_IrBlock* block=&module->blocks[id-1];
        bool dropped=false;
        for (size_t n=0;n<block->instructionCount;++n) {
            const XL6_IrInstruction* ins=&module->instructions[block->firstInstruction+n];
            if (ins->targetSymbol==snapshot && ins->kind==XL6_IR_INSTR_RELEASE) { dropped=true; break; }
            if (ins->targetSymbol==owner && ins->kind!=XL6_IR_INSTR_LOAD) { ok=false; break; }
        }
        if (!ok || dropped) continue;
        const XL6_IrInstruction* last=xl6IrCgenByteLoopLast(module,id);
        ok=last && (last->trueTarget || last->falseTarget) &&
            xl6IrCgenByteLoopEnqueue(&walk,last->trueTarget,false) &&
            xl6IrCgenByteLoopEnqueue(&walk,last->falseTarget,false);
    }
    free(walk.queue);
    free(walk.seen);
    return ok;
}

/* The first visit still extracts and validates the view at the original
 * length operation. Cache it only if a subsequent visit is possible and
 * every path back to that operation preserves the same private owner. */
static bool xl6IrCgenByteLoopCanReuseView(const XL6_IrModule* module,const XL6_IrFunction* function,
    XL6_IrCgenByteLoopSetup setup,XL6_SymbolId owner)
{
    size_t count=function->blockCount;
    if (count>SIZE_MAX/(2*sizeof(size_t))) return false;
    XL6_IrCgenByteLoopWalk walk={calloc(count,1),malloc(2*count*sizeof(size_t)),
        0,function->firstBlock,count,0,0};
    bool ok=walk.seen && walk.queue && xl6IrCgenByteLoopEnqueue(&walk,setup.guard,false);
    bool repeats=false;
    for (size_t i=0;ok && i<walk.tail;++i) {
        size_t state=walk.queue[i];
        XL6_IrBlockId id=(XL6_IrBlockId)(function->firstBlock+state/2+1);
        bool changed=(state&1)!=0;
        const XL6_IrBlock* block=&module->blocks[id-1];
        const XL6_IrInstruction* last=xl6IrCgenByteLoopLast(module,id);
        if (!last) { ok=false; break; }
        const XL6_IrInstruction* end=id==setup.preheader ? setup.length : last+1;
        for (const XL6_IrInstruction* ins=&module->instructions[block->firstInstruction];ins<end && !changed;++ins)
            changed=ins->targetSymbol==owner && ins->kind!=XL6_IR_INSTR_LOAD;
        if (id==setup.preheader) {
            repeats=true;
            ok=!changed;
        } else {
            ok=xl6IrCgenByteLoopEnqueue(&walk,last->trueTarget,changed) &&
                xl6IrCgenByteLoopEnqueue(&walk,last->falseTarget,changed);
        }
    }
    free(walk.queue);
    free(walk.seen);
    return ok && repeats;
}

static XL6_SymbolId xl6IrCgenBorrowByteLoopSnapshot(const XL6_IrModule* module,const XL6_IrFunction* function,
    const XL6_IrInstruction* access,XL6_IrCgenByteLoopSetup setup,const XL6_IrLocalForeignPlan* localOwner,
    XL6_IrCgenValueIndex* table)
{
    const XL6_IrInstruction* length=setup.length;
    const XL6_IrBlock* preheader=&module->blocks[setup.preheader-1];
    if ((size_t)(length-module->instructions)-preheader->firstInstruction<4) return 0;
    const XL6_IrInstruction* source=length-4;
    const XL6_IrInstruction* retain=length-3;
    const XL6_IrInstruction* store=length-2;
    const XL6_IrStorage* owner=xl6IrCgenStorageGet(module,source->targetSymbol);
    const XL6_IrStorage* snapshot=xl6IrCgenStorageGet(module,length[-1].targetSymbol);
    if (!owner || !snapshot || owner==snapshot || owner->owner!=function->declaration || owner->cellType ||
        owner->type!=snapshot->type || source->type!=owner->type || retain->type!=owner->type || store->type!=owner->type ||
        source->kind!=XL6_IR_INSTR_LOAD || !source->result ||
        retain->kind!=XL6_IR_INSTR_RUNTIME_CALL || retain->runtimeOp!=XL6_IR_RUNTIME_BYTES_RETAIN ||
        !xl6IrCgenByteLoopArgs(module,retain,source->result,0) || !retain->result ||
        table->sites[retain->result].useCount!=1 || table->sites[retain->result].reassigned ||
        store->kind!=XL6_IR_INSTR_STORE || store->targetSymbol!=snapshot->symbol ||
        !xl6IrCgenByteLoopArgs(module,store,retain->result,0) ||
        table->sites[source->result].reassigned || xl6IrCgenPrivateArraySlot(module,owner) ||
        xl6IrLocalForeignInstruction(localOwner,(size_t)(source-module->instructions))) return 0;
    if (owner->kind!=XL6_IR_STORAGE_LOCAL) {
        size_t parameter;
        XL6_IrParameterAbi abi=xl6IrCgenStorageParameterAbi(module,owner,&parameter);
        const XL6_IrCallTarget* target=xl6IrCallTargetGet(module,function->symbol);
        if (owner->kind!=XL6_IR_STORAGE_PARAMETER || xl6IrCgenParameterAbiIsIndirect(abi) ||
            !xl6IrFunctionParameterBindingOwnsStorage(module,function,target,parameter)) return 0;
    }
    if (!xl6IrCgenIndexBorrowSlots(module,table) || table->borrowSlots[owner-module->storages].mayAlias ||
        table->borrowSlots[snapshot-module->storages].mayAlias) return 0;
    for (size_t i=function->firstInstruction;i<function->firstInstruction+function->instructionCount;++i) {
        const XL6_IrInstruction* ins=&module->instructions[i];
        if (ins->targetSymbol==snapshot->symbol && ins!=store && ins!=length-1 && ins!=access-2 &&
            ins->kind!=XL6_IR_INSTR_RELEASE) return 0;
    }
    if (!xl6IrCgenByteLoopOwnerStable(module,function,setup,owner->symbol,snapshot->symbol)) return 0;
    if (!table->arraySlots) table->arraySlots=calloc(module->storageCount,sizeof(*table->arraySlots));
    if (!table->arraySlots) return 0;
    table->arraySlots[snapshot-module->storages].borrowedValue=source->result;
    table->sites[retain->result].borrowedXvalueRetain=true;
    return owner->symbol;
}

static bool xl6IrCgenPlanManagedByteLoops(const XL6_IrModule* module,const XL6_IrFunction* function,
    const XL6_IrLocalForeignPlan* localOwner)
{
    XL6_IrCgenValueIndex* table=xl6IrCgenActiveValues;
    if (!table || table->module!=module) return false;
    bool planned=false;
    for (size_t i=function->firstInstruction;i<function->firstInstruction+function->instructionCount;++i) {
        const XL6_IrInstruction* access=&module->instructions[i];
        if (access->kind!=XL6_IR_INSTR_RUNTIME_CALL || access->runtimeOp!=XL6_IR_RUNTIME_BYTES_AT) continue;
        XL6_IrCgenByteLoopSetup setup={0};
        if (!xl6IrCgenProveByteLoopRead(module,function,access,&setup)) continue;
        const XL6_IrInstruction* length=setup.length;
        if (!length->result ||
            table->sites[length->result].reassigned || table->sites[access->result].reassigned ||
            xl6IrLocalForeignInstruction(localOwner,(size_t)(length-1-module->instructions))) continue;
        if (!table->managedByteLoopViews) {
            table->managedByteLoopViews=calloc(table->count,sizeof(*table->managedByteLoopViews));
            if (!table->managedByteLoopViews) return false;
        }
        /* This LOAD reads the hidden snapshot, which retains the byte shell
         * until loop exit. The cached view borrows that same immutable payload. */
        table->managedByteLoopViews[length->result]=length->result;
        table->managedByteLoopViews[access->result]=length->result;
        XL6_IrCgenValueSite* buffer=&table->sites[access[-2].result];
        if (buffer->useCount==1 && !buffer->reassigned) buffer->unusedByteLoopLoad=true;
        XL6_SymbolId owner=xl6IrCgenBorrowByteLoopSnapshot(module,function,access,setup,localOwner,table);
        if (owner && xl6IrCgenByteLoopCanReuseView(module,function,setup,owner))
            table->sites[length->result].reuseByteLoopView=true;
        planned=true;
    }
    return planned;
}

static XL6_IrValueId xl6IrCgenManagedByteLoopView(const XL6_IrModule* module,XL6_IrValueId value)
{
    const XL6_IrCgenValueIndex* table=xl6IrCgenActiveValues;
    return table && table->module==module && table->managedByteLoopViews && value<table->count
        ? table->managedByteLoopViews[value] : 0;
}

static bool xl6IrCgenBoundedByteLoopRead(const XL6_IrModule* module, const XL6_IrInstruction* access)
{
    XL6_IrCgenValueIndex* table = xl6IrCgenActiveValues;
    if (!table || table->module != module || !access || access->kind != XL6_IR_INSTR_RUNTIME_CALL ||
        !access->result || access->result >= table->count)
        return false;
    XL6_IrCgenValueSite* site = &table->sites[access->result];
    if (access->runtimeOp==XL6_IR_RUNTIME_BYTES_AT)
        return xl6IrCgenManagedByteLoopView(module,access->result)!=0;
    if (access->runtimeOp!=XL6_IR_RUNTIME_CBYTES_AT) return false;
    if (!site->byteLoopBounds) site->byteLoopBounds = xl6IrCgenProveByteLoopRead(module,NULL,access,NULL) ? 2 : 1;
    return site->byteLoopBounds == 2;
}

static bool xl6IrCgenDiscardByteLoopFailure(const XL6_IrModule* module, const XL6_IrFunction* function,
    XL6_IrBlockId id)
{
    if (id == function->entryBlock) return false;
    const XL6_IrBlock* block = &module->blocks[id - 1];
    if (!block->instructionCount) return false;
    const XL6_IrInstruction* first = &module->instructions[block->firstInstruction];
    const XL6_IrNode* loop = xl6IrNodeGet(module, first->origin);
    if (first->kind != XL6_IR_INSTR_ERROR_UNWIND_BEGIN || !loop ||
        (loop->loopAbi != XL6_IR_LOOP_ABI_BYTES_VALUE && loop->loopAbi != XL6_IR_LOOP_ABI_BYTES_INDEX_VALUE))
        return false;
    bool found = false;
    for (size_t b = function->firstBlock; b < function->firstBlock + function->blockCount; ++b) {
        const XL6_IrInstruction* edge = xl6IrCgenByteLoopLast(module, (XL6_IrBlockId)(b + 1));
        if (!edge) continue;
        if (edge->trueTarget == id) return false;
        if (edge->falseTarget != id) continue;
        if (found || edge->kind != XL6_IR_INSTR_ERROR_TEST || edge->origin != first->origin ||
            module->blocks[b].instructionCount != 4 || !xl6IrCgenBoundedByteLoopRead(module, edge - 1)) return false;
        found = true;
    }
    return found;
}
