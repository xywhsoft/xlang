enum { XL6_STACK_ARRAY_MAX_LENGTH=64, XL6_STACK_ARRAY_FRAME_WORDS=512 };
_Static_assert(XL6_STACK_ARRAY_MAX_LENGTH < 128, "stack array length must fit its emission metadata");

static bool xl6IrCgenElidedArrayCarrier(const XL6_IrModule* module,XL6_IrValueId value)
{
    const XL6_IrCgenValueSite* site=xl6IrCgenValueSite(module,value);
    return site && (site->stackArrayOp==XL6_STACK_ARRAY_OMIT || site->stackArrayOp==XL6_STACK_ARRAY_STORAGE);
}

static bool xl6IrCgenStackArrayTest(const XL6_IrModule* module,const XL6_IrInstruction* instruction)
{
    const XL6_IrInstruction* test=instruction+1;
    return test<module->instructions+module->instructionCount &&
        test->kind==XL6_IR_INSTR_ERROR_TEST && test->operandCount==1 &&
        module->operands[test->firstOperand]==instruction->result;
}

static bool xl6IrCgenStackArrayCheckedUses(const XL6_IrModule* module,
    const XL6_IrInstruction* instruction,size_t uses)
{
    const XL6_IrCgenValueSite* site=xl6IrCgenValueSite(module,instruction->result);
    return site && !site->reassigned && site->useCount==uses && xl6IrCgenStackArrayTest(module,instruction);
}

static void xl6IrCgenMarkStackArrayValue(XL6_IrCgenValueIndex* table,
    const XL6_IrInstruction* instruction,XL6_IrValueId array,uint8_t operation,uint16_t index)
{
    XL6_IrCgenValueSite* site=&table->sites[instruction->result];
    site->arrayView=array;
    site->stackArrayOp=operation;
    site->stackArrayIndex=index;
}

/* The iterator element can disappear when it has one local scalar use.
 * Confirm that its address never escapes and that neither the load nor
 * the resulting expression crosses a write or call. */
static XL6_IrValueId xl6IrCgenForwardLoopElement(const XL6_IrModule* module,
    const XL6_IrFunction* function,const XL6_IrBlock* continuation,XL6_IrValueId value)
{
    const XL6_IrInstruction* binding=&module->instructions[continuation->firstInstruction];
    if (!xl6IrCgenDirectScalarStore(module,function,binding) ||
        module->operands[binding->firstOperand]!=value) return 0;
    const XL6_IrStorage* slot=xl6IrStorageGet(module,binding->targetSymbol);
    if (!slot || slot->kind!=XL6_IR_STORAGE_LOCAL) return 0;
    const XL6_IrInstruction* load=NULL;
    size_t end=function->firstInstruction+function->instructionCount;
    size_t continuationEnd=continuation->firstInstruction+continuation->instructionCount-1;
    for (size_t i=function->firstInstruction;i<end;++i) {
        const XL6_IrInstruction* ins=&module->instructions[i];
        if (ins==binding || ins->targetSymbol!=slot->symbol) continue;
        if (load || ins->kind!=XL6_IR_INSTR_LOAD || ins<binding ||
            i>=continuationEnd || !xl6IrCgenForwardedScalar(module,ins->result)) return 0;
        load=ins;
    }
    if (!load) return 0;
    for (const XL6_IrInstruction* ins=binding+1;ins<load;++ins)
        if (!xl6IrCgenPureScalar(module,function,ins)) return 0;
    XL6_IrCgenValueIndex* table=xl6IrCgenActiveValues;
    if (!table->arraySlots) table->arraySlots=calloc(module->storageCount,sizeof(*table->arraySlots));
    if (!table->arraySlots) return 0;
    table->arraySlots[slot-module->storages].elidedScalar=true;
    return load->result;
}

static bool xl6IrCgenArrayLoopCursor(const XL6_IrModule* module,const XL6_IrFunction* function,
    const XL6_IrInstruction* count,const XL6_IrInstruction* item,const XL6_IrInstruction* publish,
    const XL6_IrInstruction** fixedBound)
{
    /* The typed for lowering checks 0 <= cursor < count by starting at zero
     * and incrementing a hidden slot. Verify that shape before removing the
     * checked runtime read. User assignments to the loop index use a different slot. */
    const XL6_IrInstruction* cursor=xl6IrCgenValueDefinition(module,module->operands[item->firstOperand+1],NULL);
    if (!cursor || cursor->kind!=XL6_IR_INSTR_LOAD || cursor+1!=item) return false;
    size_t body=function->firstBlock+1;
    size_t blockEnd=function->firstBlock+function->blockCount;
    size_t itemIndex=(size_t)(item-module->instructions);
    while (body<blockEnd && (module->blocks[body].firstInstruction+2!=itemIndex ||
           module->blocks[body].instructionCount<3)) ++body;
    if (body==blockEnd || module->blocks[body-1].instructionCount!=4) return false;
    const XL6_IrInstruction* guard=&module->instructions[module->blocks[body-1].firstInstruction];
    if (guard[0].kind!=XL6_IR_INSTR_LOAD || guard[0].targetSymbol!=cursor->targetSymbol ||
        guard[1].kind!=XL6_IR_INSTR_LOAD || guard[2].kind!=XL6_IR_INSTR_BINARY || guard[2].opcode!=XL6_IR_OPCODE_LT ||
        guard[2].operandCount!=2 || module->operands[guard[2].firstOperand]!=guard[0].result ||
        module->operands[guard[2].firstOperand+1]!=guard[1].result || guard[3].kind!=XL6_IR_INSTR_BRANCH ||
        guard[3].trueTarget!=body+1 || guard[3].operandCount!=1 ||
        module->operands[guard[3].firstOperand]!=guard[2].result) return false;

    size_t end=function->firstInstruction+function->instructionCount;
    if ((size_t)(publish-module->instructions)+4>=end ||
        publish[1].kind!=XL6_IR_INSTR_CONST || !publish[1].immediateText || strcmp(publish[1].immediateText,"0LL") ||
        publish[2].kind!=XL6_IR_INSTR_STORE || publish[2].targetSymbol!=guard[1].targetSymbol ||
        publish[2].operandCount!=1 || module->operands[publish[2].firstOperand]!=count->result ||
        publish[3].kind!=XL6_IR_INSTR_STORE || publish[3].targetSymbol!=cursor->targetSymbol ||
        publish[3].operandCount!=1 || module->operands[publish[3].firstOperand]!=publish[1].result ||
        publish[4].kind!=XL6_IR_INSTR_JUMP || publish[4].trueTarget!=body) return false;

    const XL6_IrInstruction* advance=NULL;
    const XL6_IrInstruction* increment=NULL;
    bool uniqueBound=true;
    for (size_t j=function->firstInstruction;j<end;++j) {
        const XL6_IrInstruction* ins=&module->instructions[j];
        if (ins!=guard+3 && (ins->trueTarget==body+1 || ins->falseTarget==body+1)) return false;
        if (ins!=publish+4 && (ins->trueTarget==body || ins->falseTarget==body)) {
            if (advance) return false;
            advance=ins;
        }
        if (ins->targetSymbol==guard[1].targetSymbol && ins!=publish+2) {
            if (ins->kind!=XL6_IR_INSTR_LOAD) return false;
            if (ins!=guard+1) uniqueBound=false;
        }
        if (ins->targetSymbol!=cursor->targetSymbol || ins->kind==XL6_IR_INSTR_LOAD || ins==publish+3) continue;
        if (increment || ins->kind!=XL6_IR_INSTR_STORE || ins->operandCount!=1 || j+1>=end ||
            ins[1].kind!=XL6_IR_INSTR_JUMP || ins[1].trueTarget!=body) return false;
        increment=ins;
        const XL6_IrInstruction* next=xl6IrCgenValueDefinition(module,module->operands[ins->firstOperand],NULL);
        if (!next || next->kind!=XL6_IR_INSTR_BINARY || next->opcode!=XL6_IR_OPCODE_ADD || next->operandCount!=2) return false;
        const XL6_IrInstruction* current=xl6IrCgenValueDefinition(module,module->operands[next->firstOperand],NULL);
        const XL6_IrInstruction* step=xl6IrCgenValueDefinition(module,module->operands[next->firstOperand+1],NULL);
        if (!current || current->kind!=XL6_IR_INSTR_LOAD || current->targetSymbol!=cursor->targetSymbol ||
            !step || step->kind!=XL6_IR_INSTR_CONST || !step->immediateText || strcmp(step->immediateText,"1LL")) return false;
    }
    if (!increment || advance!=increment+1) return false;
    if (fixedBound && uniqueBound) *fixedBound=guard+1;
    return true;
}

/* The checked Count has only its status test and one publication. Replace
 * the hidden length load only when the comparison is its sole consumer. */
static bool xl6IrCgenFoldStackArrayBound(const XL6_IrModule* module,const XL6_IrFunction* function,
    const XL6_IrInstruction* bound,const XL6_IrInstruction* publication,XL6_IrValueId array,uint16_t length)
{
    if (!bound || !xl6IrCgenDirectScalarSlot(module,function,bound) ||
        !xl6IrCgenDirectScalarStore(module,function,publication)) return false;
    const XL6_IrType* type=xl6IrTypeGet(&module->types,bound->type);
    const XL6_IrStorage* storage=xl6IrStorageGet(module,bound->targetSymbol);
    if (!type || type->cAbi!=XL6_IR_C_ABI_I64 ||
        (storage->kind!=XL6_IR_STORAGE_LOCAL && storage->kind!=XL6_IR_STORAGE_TEMPORARY)) return false;
    XL6_IrCgenValueIndex* table=xl6IrCgenActiveValues;
    XL6_IrCgenValueSite* site=&table->sites[bound->result];
    const XL6_IrInstruction* compare=bound+1;
    if (site->reassigned || site->useCount!=1 || site->firstUse!=(size_t)(compare-module->instructions)+1 ||
        !xl6IrCgenPureScalar(module,function,compare) ||
        table->sites[compare->result].reassigned || table->sites[compare->result].useCount!=1) return false;
    xl6IrCgenMarkStackArrayValue(table,bound,array,XL6_STACK_ARRAY_BOUND,length);
    site->scalarDepth=1;
    table->arraySlots[storage-module->storages].elidedScalar=true;
    return true;
}

/* The chosen representation preserves the literal's scalar initialization
 * order and the safe point that follows each checked insertion. */
typedef struct XL6_IrCgenStackLiteral {
    const XL6_IrInstruction* load;
    const XL6_IrInstruction* appends[XL6_STACK_ARRAY_MAX_LENGTH];
    const XL6_IrInstruction* boxes[XL6_STACK_ARRAY_MAX_LENGTH];
    uint16_t length;
} XL6_IrCgenStackLiteral;

static bool xl6IrCgenStackLiteralLayout(const XL6_IrModule* module,
    const XL6_IrInstruction* create,const XL6_IrInstruction* binding,XL6_IrTypeId elementType,
    size_t frameWords,XL6_IrCgenStackLiteral* shape)
{
    const XL6_IrType* element=xl6IrTypeGet(&module->types,elementType);
    if (!element || element->kind!=XL6_IR_TYPE_BUILTIN || element->cAbi!=XL6_IR_C_ABI_I64 ||
        !element->displayName || strcmp(element->displayName,"int")!=0 ||
        !xl6IrCgenStackArrayCheckedUses(module,create,2) ||
        xl6IrCallErrorPhysicalUsesForeignScope(xl6IrCallInstructionErrorPhysicalAbi(module,create))) return false;

    XL6_IrCgenValueIndex* table=xl6IrCgenActiveValues;
    const XL6_IrInstruction* literal=xl6IrCgenValueDefinition(module,module->operands[binding->firstOperand],NULL);
    shape->load=literal;
    shape->length=0;
    for (const XL6_IrInstruction* ins=literal+1;ins<binding;++ins) {
        if (ins->kind!=XL6_IR_INSTR_RUNTIME_CALL || ins->runtimeOp!=XL6_IR_RUNTIME_XVALUE_ARRAY_APPEND_NEW ||
            ins->origin!=literal->origin || ins->operandCount!=2 ||
            module->operands[ins->firstOperand]!=literal->result) continue;
        const XL6_IrInstruction* box=xl6IrCgenValueDefinition(module,module->operands[ins->firstOperand+1],NULL);
        if (shape->length==XL6_STACK_ARRAY_MAX_LENGTH || !box || box<=literal || box>=ins || box->operandCount!=1 ||
            box->kind!=XL6_IR_INSTR_RUNTIME_CALL || box->runtimeOp!=XL6_IR_RUNTIME_XVALUE_I64 ||
            !xl6IrCgenStackArrayCheckedUses(module,box,2) || !xl6IrCgenStackArrayCheckedUses(module,ins,1) ||
            !xl6IrCallErrorPhysicalUsesForeignScope(xl6IrCallInstructionErrorPhysicalAbi(module,ins))) return false;
        const XL6_IrInstruction* scalar=xl6IrCgenValueDefinition(module,module->operands[box->firstOperand],NULL);
        if (!scalar || scalar->type!=elementType) return false;
        shape->appends[shape->length]=ins;
        shape->boxes[shape->length++]=box;
    }
    size_t words=shape->length ? shape->length : 1;
    const XL6_IrCgenValueSite* loaded=&table->sites[literal->result];
    return !loaded->reassigned && loaded->useCount==(size_t)shape->length+2 &&
        frameWords+words<=XL6_STACK_ARRAY_FRAME_WORDS;
}

static void xl6IrCgenMarkStackLiteral(XL6_IrCgenValueIndex* table,
    const XL6_IrCgenStackLiteral* shape,XL6_IrValueId array,size_t* frameWords)
{
    *frameWords+=shape->length ? shape->length : 1;
    xl6IrCgenMarkStackArrayValue(table,shape->load,array,XL6_STACK_ARRAY_OMIT,0);
    for (uint16_t i=0;i<shape->length;++i) {
        xl6IrCgenMarkStackArrayValue(table,shape->boxes[i],array,XL6_STACK_ARRAY_OMIT,0);
        xl6IrCgenMarkStackArrayValue(table,shape->appends[i],array,XL6_STACK_ARRAY_APPEND,i);
    }
}

static void xl6IrCgenPlanStackArray(const XL6_IrModule* module,const XL6_IrFunction* function,
    const XL6_IrInstruction* create,const XL6_IrInstruction* binding,const XL6_IrInstruction* sourceLoad,
    const XL6_IrInstruction* clone,const XL6_IrInstruction* count,const XL6_IrInstruction* item,
    const XL6_IrInstruction* publish,size_t* frameWords)
{
    XL6_IrCgenValueIndex* table=xl6IrCgenActiveValues;
    const XL6_IrInstruction* staged=xl6IrCgenValueDefinition(module,module->operands[count->firstOperand],NULL);
    const XL6_IrInstruction* snapshot=xl6IrCgenValueDefinition(module,module->operands[item->firstOperand],NULL);
    const XL6_IrInstruction* fixedBound=NULL;
    if (!staged || staged->kind!=XL6_IR_INSTR_LOAD || table->sites[staged->result].useCount!=3 ||
        !snapshot || table->sites[snapshot->result].useCount!=1 ||
        (clone && !xl6IrCgenStackArrayCheckedUses(module,clone,2)) ||
        !xl6IrCgenStackArrayCheckedUses(module,count,2) ||
        !xl6IrCgenArrayLoopCursor(module,function,count,item,publish,&fixedBound)) return;

    const XL6_IrInstruction* owner=clone ? clone : create;
    const XL6_IrStorage* stage=xl6IrStorageGet(module,staged->targetSymbol);
    const XL6_IrInstruction* take=publish-1;
    if (!stage || stage->kind!=XL6_IR_STORAGE_TEMPORARY || stage->owner!=function->declaration || stage->cellType ||
        stage->type!=owner->type || take->kind!=XL6_IR_INSTR_MOVE || take->operandCount!=1 ||
        take->targetSymbol!=stage->symbol || module->operands[take->firstOperand]!=staged->result) return;
    bool stagedOnce=false;
    size_t end=function->firstInstruction+function->instructionCount;
    for (size_t j=function->firstInstruction;j<end;++j) {
        const XL6_IrInstruction* ins=&module->instructions[j];
        if (ins->targetSymbol!=stage->symbol || ins==staged || ins==take || ins->kind==XL6_IR_INSTR_RELEASE) continue;
        if (stagedOnce || ins>=staged || ins->kind!=XL6_IR_INSTR_STORE || ins->operandCount!=1) return;
        if (clone ? (ins<=clone || module->operands[ins->firstOperand]!=clone->result) : ins!=binding) return;
        stagedOnce=true;
    }
    if (!stagedOnce) return;

    XL6_IrCgenStackLiteral shape;
    if (!xl6IrCgenStackLiteralLayout(module,create,binding,item->type,*frameWords,&shape)) return;

    const XL6_IrStorage* storage[]={xl6IrStorageGet(module,shape.load->targetSymbol),stage,
        xl6IrStorageGet(module,snapshot->targetSymbol),xl6IrStorageGet(module,sourceLoad->targetSymbol)};
    size_t slots=clone ? 4 : 3;
    for (size_t i=0;i<slots;++i) {
        if (!storage[i]) return;
    }
    for (size_t i=0;i<slots;++i) {
        XL6_IrCgenArraySlot* slot=&table->arraySlots[storage[i]-module->storages];
        slot->iterator=owner->result;
        slot->onStack=true;
    }
    XL6_IrValueId array=owner->result;
    if (clone) {
        xl6IrCgenMarkStackArrayValue(table,create,array,XL6_STACK_ARRAY_OMIT,0);
        xl6IrCgenMarkStackArrayValue(table,sourceLoad,array,XL6_STACK_ARRAY_OMIT,0);
    }
    xl6IrCgenMarkStackArrayValue(table,staged,array,XL6_STACK_ARRAY_OMIT,0);
    xl6IrCgenMarkStackArrayValue(table,snapshot,array,XL6_STACK_ARRAY_OMIT,0);
    xl6IrCgenMarkStackLiteral(table,&shape,array,frameWords);
    xl6IrCgenMarkStackArrayValue(table,owner,array,XL6_STACK_ARRAY_STORAGE,shape.length);
    bool fixed=function->kind==XL6_IR_FUNCTION_USER &&
        xl6IrCgenFoldStackArrayBound(module,function,fixedBound,publish+2,array,shape.length);
    xl6IrCgenMarkStackArrayValue(table,count,array,fixed ? XL6_STACK_ARRAY_OMIT : XL6_STACK_ARRAY_COUNT,shape.length);
    xl6IrCgenMarkStackArrayValue(table,item,array,XL6_STACK_ARRAY_AT,0);
}

static int xl6IrCgenEmitStackArrayValue(XL6_Output* out,const XL6_IrModule* module,
    const XL6_IrInstruction* instruction,const XL6_IrCgenValueSite* site)
{
    unsigned array=site->arrayView;
    unsigned result=instruction->result;
    switch (site->stackArrayOp) {
    case XL6_STACK_ARRAY_APPEND: {
        const XL6_IrInstruction* box=xl6IrCgenValueDefinition(module,module->operands[instruction->firstOperand+1],NULL);
        xl6OutputPrintf(out,"    stack_array_%u[%u]=v%u;\n",array,(unsigned)site->stackArrayIndex,
            (unsigned)module->operands[box->firstOperand]);
        break;
    }
    case XL6_STACK_ARRAY_COUNT:
    case XL6_STACK_ARRAY_CHECKED_COUNT:
        xl6OutputPrintf(out,"    v%u=%u;\n",result,(unsigned)site->stackArrayIndex);
        break;
    case XL6_STACK_ARRAY_AT:
        /* The typed for lowering controls the hidden index using this same
         * array's count. The user-visible ordinal is a separate local. */
        xl6OutputPrintf(out,"    v%u=stack_array_%u[(size_t)",result,array);
        xl6IrCgenPutScalarValue(out,module,module->operands[instruction->firstOperand+1]);
        xl6OutputPuts("];\n",out);
        break;
    }
    return !xl6OutputHasFailed(out);
}
