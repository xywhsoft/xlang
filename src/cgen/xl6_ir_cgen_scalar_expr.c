static bool xl6IrCgenScalarType(const XL6_IrModule* module,XL6_IrTypeId id)
{
    const XL6_IrType* type=xl6IrTypeGet(&module->types,id);
    return type && type->ownershipAbi==XL6_IR_OWNERSHIP_ABI_TRIVIAL &&
        type->nullAbi==XL6_IR_NULL_ABI_NONE &&
        (type->cAbi==XL6_IR_C_ABI_I64 || type->cAbi==XL6_IR_C_ABI_U64 || type->cAbi==XL6_IR_C_ABI_BOOL);
}

static bool xl6IrCgenDirectScalarSlot(const XL6_IrModule* module,const XL6_IrFunction* function,
    const XL6_IrInstruction* ins)
{
    const XL6_IrStorage* slot=xl6IrCgenStorageGet(module,ins->targetSymbol);
    return slot && slot->owner==function->declaration && !slot->cellType && slot->type==ins->type &&
        (slot->kind==XL6_IR_STORAGE_LOCAL || slot->kind==XL6_IR_STORAGE_TEMPORARY ||
         (slot->kind==XL6_IR_STORAGE_PARAMETER &&
          !xl6IrCgenParameterAbiIsIndirect(xl6IrCgenStorageParameterAbi(module,slot,NULL))));
}

static bool xl6IrCgenDirectScalarStore(const XL6_IrModule* module,const XL6_IrFunction* function,
    const XL6_IrInstruction* ins)
{
    return ins->kind==XL6_IR_INSTR_STORE && ins->operandCount==1 &&
        module->abi.slotTransferAbi==XL6_IR_SLOT_TRANSFER_RESIDENT_ORDERED_WRITES_V1 &&
        xl6IrCgenDirectScalarSlot(module,function,ins);
}

static bool xl6IrCgenPureScalar(const XL6_IrModule* module,const XL6_IrFunction* function,
    const XL6_IrInstruction* ins)
{
    if (!ins->result || !xl6IrCgenScalarType(module,ins->type)) return false;
    if (ins->kind==XL6_IR_INSTR_CONST) return ins->immediateText!=NULL;
    if (ins->kind==XL6_IR_INSTR_LOAD) return xl6IrCgenDirectScalarSlot(module,function,ins);
    if (ins->kind==XL6_IR_INSTR_UNARY) {
        if (ins->operandCount!=1 || !xl6IrCgenOperator(ins->opcode)) return false;
    } else if (ins->kind==XL6_IR_INSTR_BINARY) {
        if (ins->operandCount!=2 || ins->opcode==XL6_IR_OPCODE_DIV || ins->opcode==XL6_IR_OPCODE_MOD ||
            ins->opcode==XL6_IR_OPCODE_SHL || ins->opcode==XL6_IR_OPCODE_SHR || !xl6IrCgenOperator(ins->opcode)) return false;
    } else if (ins->kind==XL6_IR_INSTR_SCALAR_CONVERT) {
        if (ins->operandCount!=1 ||
            ins->scalarConversionAbi!=XL6_IR_SCALAR_CONVERSION_INTEGER_TO_INTEGER) return false;
    } else return false;
    for (size_t i=0;i<ins->operandCount;++i) {
        const XL6_IrInstruction* operand=xl6IrCgenValueDefinition(module,module->operands[ins->firstOperand+i],NULL);
        if (!operand || !xl6IrCgenScalarType(module,operand->type)) return false;
    }
    return true;
}

static bool xl6IrCgenForwardedScalar(const XL6_IrModule* module,XL6_IrValueId value)
{
    const XL6_IrCgenValueSite* site=xl6IrCgenValueSite(module,value);
    return site && site->scalarDepth;
}

/* Work backwards so each expression's consumer is known. Loads and arithmetic
 * stay within one uninterrupted run of scalar operations. A canonical literal
 * can also replace a single use across blocks without moving any effects. */
static void xl6IrCgenPlanScalarExpressions(const XL6_IrModule* module,const XL6_IrFunction* function)
{
    XL6_IrCgenValueIndex* table=xl6IrCgenActiveValues;
    if (!table || table->module!=module) return;
    size_t end=function->firstInstruction+function->instructionCount;
    for (size_t i=function->firstBlock;i<function->firstBlock+function->blockCount;++i) {
        const XL6_IrBlock* block=&module->blocks[i];
        size_t barrier=block->firstInstruction+block->instructionCount;
        for (size_t index=barrier;index>block->firstInstruction;) {
            const XL6_IrInstruction* ins=&module->instructions[--index];
            bool pure=xl6IrCgenPureScalar(module,function,ins);
            if (!pure) barrier=index;
            if (!pure) continue;
            XL6_IrCgenValueSite* site=&table->sites[ins->result];
            if (site->useCount!=1 || site->reassigned || site->stackArrayOp) continue;
            size_t use=site->firstUse-1;
            if (use<function->firstInstruction || use>=end ||
                (ins->kind!=XL6_IR_INSTR_CONST && (use<=index || use>barrier))) continue;
            const XL6_IrInstruction* consumer=&module->instructions[use];
            const XL6_IrCgenValueSite* output=xl6IrCgenValueSite(module,consumer->result);
            if (consumer->kind==XL6_IR_INSTR_DISCARD && ins->kind==XL6_IR_INSTR_LOAD &&
                consumer->operandCount==1) {
                site->scalarDepth=1;
                continue;
            }
            if (consumer->kind==XL6_IR_INSTR_STORE) {
                if (!xl6IrCgenDirectScalarStore(module,function,consumer)) continue;
            } else if (consumer->kind!=XL6_IR_INSTR_BRANCH &&
                       (!output || (output->stackArrayOp!=XL6_STACK_ARRAY_AT &&
                                    output->stackArrayOp!=XL6_STACK_ARRAY_INDEX &&
                                    !xl6IrCgenPureScalar(module,function,consumer)))) continue;
            unsigned depth=output ? output->scalarDepth+1u : 1u;
            if (depth<=12) site->scalarDepth=(uint8_t)depth;
        }
    }
}

static void xl6IrCgenPutScalarExpression(XL6_Output* out,const XL6_IrModule* module,
    const XL6_IrInstruction* ins);

static void xl6IrCgenPutScalarValue(XL6_Output* out,const XL6_IrModule* module,XL6_IrValueId value)
{
    const XL6_IrCgenValueSite* site=xl6IrCgenValueSite(module,value);
    if (!site || !site->scalarDepth) {
        xl6OutputPrintf(out,"v%u",(unsigned)value);
        return;
    }
    if (site->stackArrayOp==XL6_STACK_ARRAY_BOUND) {
        xl6OutputPrintf(out,"((int64_t)%u)",(unsigned)site->stackArrayIndex);
        return;
    }
    const XL6_IrCgenBoundedRead* read=xl6IrCgenActiveValues->boundedRead;
    if (read && read->value==value) {
        const char* format;
        switch (read->mode) {
        case XL6_CGEN_BOUNDED_SNAPSHOT:
            xl6OutputPuts("(array_items[(size_t)(xlir_ordinal)])",out);
            return;
        case XL6_CGEN_BOUNDED_STACK_ARRAY: format="(stack_array_%u[(size_t)"; break;
        case XL6_CGEN_BOUNDED_MANAGED_BYTES: format="((int64_t)byte_view_%u.Data[(size_t)"; break;
        default: format="((int64_t)v%u.Data[(size_t)"; break;
        }
        xl6OutputPrintf(out,format,(unsigned)read->buffer);
        xl6IrCgenPutScalarValue(out,module,read->subscript);
        xl6OutputPuts("])",out);
        return;
    }
    xl6IrCgenPutScalarExpression(out,module,xl6IrCgenValueDefinition(module,value,NULL));
}

static void xl6IrCgenPutScalarExpression(XL6_Output* out,const XL6_IrModule* module,
    const XL6_IrInstruction* ins)
{
    if (ins->kind==XL6_IR_INSTR_LOAD) {
        xl6OutputPrintf(out,"s%u",(unsigned)ins->targetSymbol);
        return;
    }
    /* Preserve the original temporary's C type, including the conversion
     * of an integer comparison to bool before its next consumer. */
    xl6OutputPrintf(out,"((%s)(",xl6IrCgenType(module,ins->type));
    if (ins->kind==XL6_IR_INSTR_CONST) xl6OutputPuts(ins->immediateText,out);
    else {
        if (ins->kind==XL6_IR_INSTR_UNARY) xl6OutputPrintf(out,"%s ",xl6IrCgenOperator(ins->opcode));
        xl6IrCgenPutScalarValue(out,module,module->operands[ins->firstOperand]);
        if (ins->kind==XL6_IR_INSTR_BINARY) {
            xl6OutputPrintf(out," %s ",xl6IrCgenOperator(ins->opcode));
            xl6IrCgenPutScalarValue(out,module,module->operands[ins->firstOperand+1]);
        }
    }
    xl6OutputPuts("))",out);
}

static void xl6IrCgenEmitScalarBranch(XL6_Output* out,const XL6_IrModule* module,
    const XL6_IrInstruction* branch,XL6_IrBlockId following)
{
    bool invert=following==branch->trueTarget;
    xl6OutputPuts(invert ? "    if (!(" : "    if (",out);
    xl6IrCgenPutScalarValue(out,module,module->operands[branch->firstOperand]);
    if (invert) xl6OutputPrintf(out,")) goto b%u;\n",(unsigned)branch->falseTarget);
    else {
        xl6OutputPrintf(out,") goto b%u;",(unsigned)branch->trueTarget);
        if (following!=branch->falseTarget) xl6OutputPrintf(out," else goto b%u;",(unsigned)branch->falseTarget);
        xl6OutputPuts("\n",out);
    }
}

/* Keep the entry test for zero trips. At the latch, branch straight back
 * to the body when the original header consists only of its condition. */
static const XL6_IrInstruction* xl6IrCgenScalarLoopBackedge(const XL6_IrModule* module,
    const XL6_IrFunction* function,size_t latch,const XL6_IrInstruction* jump)
{
    XL6_IrBlockId header=jump->trueTarget;
    if (jump->kind!=XL6_IR_INSTR_JUMP || header<=function->firstBlock ||
        (size_t)header+1!=latch) return NULL;
    const XL6_IrBlock* block=&module->blocks[header-1];
    if (block->instructionCount!=4) return NULL;
    const XL6_IrInstruction* guard=&module->instructions[block->firstInstruction];
    const XL6_IrInstruction* branch=guard+3;
    if (guard[0].kind!=XL6_IR_INSTR_LOAD || guard[1].kind!=XL6_IR_INSTR_LOAD ||
        guard[2].kind!=XL6_IR_INSTR_BINARY ||
        (guard[2].opcode!=XL6_IR_OPCODE_LT && guard[2].opcode!=XL6_IR_OPCODE_GT) ||
        branch->kind!=XL6_IR_INSTR_BRANCH || branch->trueTarget!=header+1 ||
        branch->falseTarget!=latch+2 || branch->operandCount!=1 ||
        module->operands[branch->firstOperand]!=guard[2].result) return NULL;
    for (size_t i=0;i<3;++i) {
        if (!xl6IrCgenPureScalar(module,function,guard+i) ||
            !xl6IrCgenForwardedScalar(module,guard[i].result)) return NULL;
    }
    return branch;
}
