static const XL6_IrCallTarget* xl6IrLocalForeignOwnerFactory(const XL6_IrModule* module,const XL6_IrInstruction* call)
{
    if (call->kind!=XL6_IR_INSTR_CALL || call->operandCount || !call->result) return NULL;
    const XL6_IrCallTarget* target=xl6IrCallTargetGet(module,call->targetSymbol);
    const XL6_IrNode* declaration=target ? xl6IrNodeGet(module,target->declaration) : NULL;
    const XL6_IrType* type=xl6IrTypeGet(&module->types,call->type);
    if (!target || !declaration || !type || type->kind!=XL6_IR_TYPE_CLASS ||
        type->foreignLifetime!=XL6_FOREIGN_LIFETIME_OWNED || type->foreignBase ||
        type->foreignScope || type->foreignWatch || type->foreignDomain || !type->foreignPolicy ||
        !type->foreignHeader || !type->cName[0] || target->kind!=XL6_IR_CALL_TARGET_EXTERN_C ||
        target->foreignOperationAbi!=XL6_IR_FOREIGN_OPERATION_CALL || target->returnType!=call->type ||
        target->parameterCount || target->variadicAbi!=XL6_IR_CALL_VARIADIC_NONE ||
        target->errorPhysicalAbi!=XL6_IR_CALL_ERROR_PHYSICAL_FOREIGN_SCOPE ||
        target->resultConversionAbi!=XL6_IR_CALL_RESULT_CONVERSION_NATIVE_VIEW_ADMIT ||
        target->nativeContextAbi || target->nativeServicesRequired || target->nativeResultAbi ||
        !(declaration->flags&XL6_AST_FLAG_FOREIGN_NO_RAISE)) return NULL;
    XL6_ForeignCallFacts facts={0};
    facts.outputIndexPlusOne=1;
    facts.borrowedViewResult=XL6_FOREIGN_VIEW_RESULT_OWNED_NATIVE;
    facts.successCode=target->nativeSuccessCode;
    facts.rollbackSymbol=declaration->foreignCall.rollbackSymbol;
    facts.inputMappingFacts=XL6_FOREIGN_FRESH_FACTORY;
    if (!xl6ForeignCallFactsEqual(&facts,&declaration->foreignCall)) return NULL;

    const XL6_IrCallTarget* destroy=xl6IrCallTargetGet(module,facts.rollbackSymbol);
    const XL6_IrNode* drop=destroy ? xl6IrNodeGet(module,destroy->declaration) : NULL;
    const XL6_ForeignCallFacts empty={0};
    if (!destroy || !drop || !(drop->flags&XL6_AST_FLAG_FOREIGN_NO_RAISE) ||
        destroy->kind!=XL6_IR_CALL_TARGET_EXTERN_C || destroy->foreignOperationAbi!=XL6_IR_FOREIGN_OPERATION_CALL ||
        destroy->parameterCount!=1 || destroy->parameterTypes[0]!=call->type ||
        destroy->parameterPhysicalAbis[0]!=XL6_IR_CALL_PARAMETER_PHYSICAL_FOREIGN_VIEW_BORROW ||
        destroy->returnType || destroy->variadicAbi!=XL6_IR_CALL_VARIADIC_NONE ||
        destroy->nativeContextAbi || destroy->nativeServicesRequired || destroy->nativeResultAbi ||
        (!xl6ForeignCallFactsEqual(&drop->foreignCall,&empty) &&
         !xl6ForeignCallIsLocalDrop(&drop->foreignCall))) return NULL;
    return destroy;
}

static bool xl6IrLocalForeignType(const XL6_IrModule* module,XL6_IrTypeId id)
{
    const XL6_IrType* type=xl6IrTypeGet(&module->types,id);
    return type && ((type->kind==XL6_IR_TYPE_CLASS && type->foreignLifetime==XL6_FOREIGN_LIFETIME_OWNED) ||
        (type->kind==XL6_IR_TYPE_BUILTIN && type->cAbi==XL6_IR_C_ABI_MANAGED_BYTES));
}

static bool xl6IrLocalForeignBytesProducer(const XL6_IrModule* module,const XL6_IrInstruction* instruction)
{
    if (instruction->kind!=XL6_IR_INSTR_CALL || !instruction->result) return false;
    const XL6_IrCallTarget* target=xl6IrCallTargetGet(module,instruction->targetSymbol);
    if (!target || target->kind!=XL6_IR_CALL_TARGET_EXTERN_C ||
        target->errorPhysicalAbi!=XL6_IR_CALL_ERROR_PHYSICAL_FOREIGN_SCOPE ||
        target->resultConversionAbi!=XL6_IR_CALL_RESULT_CONVERSION_NATIVE_OUTPUT_VALUE) return false;
    const XL6_ForeignOwnedOutputContract* output=xl6IrForeignOwnedOutputGet(module,target);
    return output && output->kind==XL6_FOREIGN_OWNED_OUTPUT_BYTES && !output->scalarIndexPlusOne;
}

static const XL6_IrLocalForeignReturn* xl6IrLocalForeignReturnedOwner(const XL6_IrModule*,
    const XL6_IrInstruction*,const XL6_IrLocalForeignReturn*);

/* Delay the box through a forwarding body with plain local observations.
 * A caught failure, a user call or externally visible stores need their
 * original allocation boundary. */
static bool xl6IrLocalForeignBytesReturn(const XL6_IrModule* module,const XL6_IrFunction* function,
    const XL6_IrLocalForeignReturn* returns)
{
    const XL6_IrType* result=xl6IrTypeGet(&module->types,function->returnType);
    if (!result || result->kind!=XL6_IR_TYPE_BUILTIN || result->cAbi!=XL6_IR_C_ABI_MANAGED_BYTES ||
        function->errorAbi!=XL6_IR_ERROR_ABI_MAY_RAISE) return false;
    size_t producers=0;
    for (size_t i=function->firstInstruction;i<function->firstInstruction+function->instructionCount;++i) {
        const XL6_IrInstruction* instruction=&module->instructions[i];
        switch (instruction->kind) {
        case XL6_IR_INSTR_CALL: {
            const XL6_IrLocalForeignReturn* returned=xl6IrLocalForeignReturnedOwner(module,instruction,returns);
            if (!(returned && returned->bytes) && !xl6IrLocalForeignBytesProducer(module,instruction)) return false;
            if (++producers>1) return false;
            break;
        }
        case XL6_IR_INSTR_STORE: {
            const XL6_IrStorage* slot=xl6IrStorageGet(module,instruction->targetSymbol);
            if (!slot || slot->owner!=function->declaration || slot->cellType ||
                (slot->kind!=XL6_IR_STORAGE_LOCAL && slot->kind!=XL6_IR_STORAGE_TEMPORARY)) return false;
            break;
        }
        case XL6_IR_INSTR_RELEASE:
        case XL6_IR_INSTR_VALUE_RELEASE:
            if (instruction->type!=function->returnType) return false;
            break;
        case XL6_IR_INSTR_RUNTIME_CALL:
            if (instruction->runtimeOp!=XL6_IR_RUNTIME_BYTES_LENGTH) return false;
            break;
        case XL6_IR_INSTR_CONST:
        case XL6_IR_INSTR_LOAD:
        case XL6_IR_INSTR_MOVE:
        case XL6_IR_INSTR_STORAGE_TAKE:
        case XL6_IR_INSTR_RETURN:
        case XL6_IR_INSTR_ERROR_TEST:
        case XL6_IR_INSTR_CLEANUP_BEGIN:
        case XL6_IR_INSTR_CLEANUP_END:
        case XL6_IR_INSTR_ERROR_UNWIND_BEGIN:
        case XL6_IR_INSTR_ERROR_UNWIND_END:
        case XL6_IR_INSTR_BRANCH:
        case XL6_IR_INSTR_JUMP:
        case XL6_IR_INSTR_THROW:
            break;
        default:
            return false;
        }
    }
    return producers==1;
}

static size_t xl6IrLocalForeignRoot(XL6_IrLocalForeignOwner* owners,size_t node)
{
    while (owners[node].parent!=node) {
        owners[node].parent=owners[owners[node].parent].parent;
        node=owners[node].parent;
    }
    return node;
}

static size_t xl6IrLocalForeignValue(const XL6_IrFunction* function,const size_t* valueNodes,XL6_IrValueId value)
{
    if (!value || value<function->firstValue || value-function->firstValue>=function->valueCount) return SIZE_MAX;
    size_t node=valueNodes[value-function->firstValue];
    return node ? node-1 : SIZE_MAX;
}

static bool xl6IrLocalForeignMethod(const XL6_IrModule* module,const XL6_IrInstruction* instruction)
{
    const XL6_IrCallTarget* target=xl6IrForeignDirectReceiver(module,instruction,false);
    if (!target) return false;
    if (xl6IrForeignReadLoopTarget(module,instruction)) return true;
    if (target->returnType) return false;
    const XL6_IrNode* declaration=xl6IrNodeGet(module,target->declaration);
    if (!declaration || !xl6ForeignResultIntStatus(declaration->foreignCall.borrowedViewResult)) return false;
    XL6_ForeignCallFacts facts={0};
    facts.borrowedViewResult=declaration->foreignCall.borrowedViewResult;
    facts.successCode=target->nativeSuccessCode;
    facts.inputMappingFacts=XL6_FOREIGN_LOCAL_RECEIVER;
    return (declaration->flags&XL6_AST_FLAG_FOREIGN_NO_RAISE) &&
        xl6ForeignCallFactsEqual(&facts,&declaration->foreignCall);
}

static const XL6_IrLocalForeignReturn* xl6IrLocalForeignReturnedOwner(const XL6_IrModule* module,
    const XL6_IrInstruction* call,const XL6_IrLocalForeignReturn* returns)
{
    if (!returns || call->kind!=XL6_IR_INSTR_CALL || !call->result) return NULL;
    const XL6_IrCallTarget* target=xl6IrCallTargetGet(module,call->targetSymbol);
    if (!target || target->kind!=XL6_IR_CALL_TARGET_INTERNAL || target->parameterCount!=call->operandCount ||
        target->errorPhysicalAbi!=XL6_IR_CALL_ERROR_PHYSICAL_RESULT_CARRIER) return NULL;
    const XL6_IrFunction* callee=xl6IrFunctionBySymbol(module,target->symbol);
    const XL6_IrLocalForeignReturn* result=callee ? &returns[callee-module->functions] : NULL;
    return result && (result->destroy || result->bytes) ? result : NULL;
}

XL6_IrLocalForeignPlan xl6IrLocalForeignOwnerPlan(const XL6_IrModule* module,const XL6_IrFunction* function,
    const XL6_IrLocalForeignReturn* returns,bool rawEntry,bool nativeFactories)
{
    XL6_IrLocalForeignPlan plan={0};
    if (function->kind!=XL6_IR_FUNCTION_USER || module->storageCount>SIZE_MAX-function->instructionCount) return plan;
    size_t end=function->firstInstruction+function->instructionCount;
    for (size_t i=function->firstInstruction;i<end;++i) {
        if (!(nativeFactories && xl6IrLocalForeignOwnerFactory(module,&module->instructions[i])) &&
            !xl6IrLocalForeignReturnedOwner(module,&module->instructions[i],returns) &&
            !xl6IrLocalForeignBytesProducer(module,&module->instructions[i])) continue;
        plan.owners=calloc(module->storageCount+function->instructionCount,sizeof(*plan.owners));
        break;
    }
    if (!plan.owners) return plan;
    size_t* valueNodes=calloc(function->valueCount,sizeof(*valueNodes));
    if (!valueNodes) {
        free(plan.owners);
        return (XL6_IrLocalForeignPlan){0};
    }
    plan.storageCount=module->storageCount;
    plan.instructionStart=function->firstInstruction;
    plan.instructionCount=function->instructionCount;
    bool lateBytes=xl6IrLocalForeignBytesReturn(module,function,returns);
    XL6_IrLocalForeignOwner* owners=plan.owners;
    size_t count=plan.storageCount+plan.instructionCount;
    for (size_t n=0;n<count;++n) owners[n].parent=n;
    for (size_t i=plan.instructionStart;i<end;++i) {
        const XL6_IrInstruction* instruction=&module->instructions[i];
        XL6_IrValueId value=instruction->result;
        if (value && value>=function->firstValue && value-function->firstValue<function->valueCount &&
            xl6IrLocalForeignType(module,instruction->type))
            valueNodes[value-function->firstValue]=plan.storageCount+i-plan.instructionStart+1;
    }

    /* Representation follows connected moves, rather than the nominal class.
     * A component is raw only when every producer and every use is known. */
    for (size_t i=plan.instructionStart;i<end;++i) {
        const XL6_IrInstruction* instruction=&module->instructions[i];
        const XL6_IrStorage* storage=xl6IrStorageGet(module,instruction->targetSymbol);
        if (!storage || !xl6IrLocalForeignType(module,storage->type)) continue;
        XL6_IrValueId value=XL6_IR_VALUE_INVALID;
        if (instruction->kind==XL6_IR_INSTR_LOAD || instruction->kind==XL6_IR_INSTR_STORAGE_TAKE)
            value=instruction->result;
        else if (instruction->kind==XL6_IR_INSTR_STORE && instruction->operandCount==1)
            value=module->operands[instruction->firstOperand];
        size_t node=xl6IrLocalForeignValue(function,valueNodes,value);
        if (node!=SIZE_MAX && storage->type==module->instructions[plan.instructionStart+node-plan.storageCount].type) {
            size_t slot=(size_t)(storage-module->storages);
            owners[xl6IrLocalForeignRoot(owners,node)].parent=xl6IrLocalForeignRoot(owners,slot);
        }
    }

    for (size_t s=0;s<plan.storageCount;++s) {
        const XL6_IrStorage* storage=&module->storages[s];
        if (storage->owner!=function->declaration || storage->cellType ||
            (storage->kind!=XL6_IR_STORAGE_LOCAL && storage->kind!=XL6_IR_STORAGE_TEMPORARY))
            owners[xl6IrLocalForeignRoot(owners,s)].escapes=true;
    }
    for (size_t c=0;c<module->closureCaptureCount;++c) {
        const XL6_IrStorage* storage=xl6IrStorageGet(module,module->closureCaptures[c].sourceSymbol);
        if (storage) owners[xl6IrLocalForeignRoot(owners,(size_t)(storage-module->storages))].escapes=true;
    }

    for (size_t i=plan.instructionStart;i<end;++i) {
        const XL6_IrInstruction* instruction=&module->instructions[i];
        const XL6_IrStorage* storage=xl6IrStorageGet(module,instruction->targetSymbol);
        if (storage && xl6IrLocalForeignType(module,storage->type)) {
            bool ordinary=instruction->kind==XL6_IR_INSTR_LOAD ||
                instruction->kind==XL6_IR_INSTR_STORAGE_TAKE || instruction->kind==XL6_IR_INSTR_RELEASE ||
                instruction->kind==XL6_IR_INSTR_MOVE ||
                (instruction->kind==XL6_IR_INSTR_STORE && instruction->operandCount==1 &&
                    xl6IrLocalForeignValue(function,valueNodes,module->operands[instruction->firstOperand])!=SIZE_MAX);
            if (!ordinary) owners[xl6IrLocalForeignRoot(owners,(size_t)(storage-module->storages))].escapes=true;
        }
        size_t node=xl6IrLocalForeignValue(function,valueNodes,instruction->result);
        if (node!=SIZE_MAX) {
            XL6_IrLocalForeignOwner* group=&owners[xl6IrLocalForeignRoot(owners,node)];
            const XL6_IrCallTarget* destroy=nativeFactories ? xl6IrLocalForeignOwnerFactory(module,instruction) : NULL;
            const XL6_IrLocalForeignReturn* returned=xl6IrLocalForeignReturnedOwner(module,instruction,returns);
            if (returned) {
                destroy=returned->destroy;
                owners[node].rawCall=true;
            }
            if (destroy) {
                if (group->destroy && group->destroy!=destroy) group->escapes=true;
                group->destroy=destroy;
                if (!returned) owners[node].factory=xl6IrCallTargetGet(module,instruction->targetSymbol);
            } else if ((returned && returned->bytes) || xl6IrLocalForeignBytesProducer(module,instruction))
                group->rawBytes=true;
            else if (instruction->kind!=XL6_IR_INSTR_NULL &&
                !((instruction->kind==XL6_IR_INSTR_LOAD || instruction->kind==XL6_IR_INSTR_STORAGE_TAKE) &&
                storage && storage->type==instruction->type)) group->escapes=true;
        }
        for (size_t p=0;p<instruction->operandCount;++p) {
            size_t input=xl6IrLocalForeignValue(function,valueNodes,module->operands[instruction->firstOperand+p]);
            if (input==SIZE_MAX) continue;
            const XL6_IrType* inputType=xl6IrTypeGet(&module->types,
                module->instructions[plan.instructionStart+input-plan.storageCount].type);
            if (instruction->kind==XL6_IR_INSTR_ERROR_TEST || instruction->kind==XL6_IR_INSTR_VALUE_RELEASE ||
                instruction->kind==XL6_IR_INSTR_MOVE ||
                (instruction->kind==XL6_IR_INSTR_RETURN && (rawEntry ||
                    (lateBytes && inputType->cAbi==XL6_IR_C_ABI_MANAGED_BYTES))) ||
                (instruction->kind==XL6_IR_INSTR_STORE && storage && instruction->operandCount==1 &&
                    storage->type==module->instructions[plan.instructionStart+input-plan.storageCount].type) ||
                (p==0 && xl6IrLocalForeignMethod(module,instruction)) ||
                (p==0 && inputType->cAbi==XL6_IR_C_ABI_MANAGED_BYTES &&
                    instruction->kind==XL6_IR_INSTR_RUNTIME_CALL &&
                    (instruction->runtimeOp==XL6_IR_RUNTIME_BYTES_LENGTH || instruction->runtimeOp==XL6_IR_RUNTIME_BYTES_AT)))
                continue;
            owners[xl6IrLocalForeignRoot(owners,input)].escapes=true;
        }
    }
    for (size_t n=0;n<count;++n) {
        const XL6_IrLocalForeignOwner* group=&owners[xl6IrLocalForeignRoot(owners,n)];
        owners[n].escapes=group->escapes;
        owners[n].destroy=group->destroy;
        owners[n].rawBytes=group->rawBytes;
    }
    if (rawEntry) {
        for (size_t i=plan.instructionStart;i<end;++i) {
            const XL6_IrInstruction* instruction=&module->instructions[i];
            if (instruction->kind!=XL6_IR_INSTR_RETURN) continue;
            size_t node=instruction->operandCount==1 ? xl6IrLocalForeignValue(function,valueNodes,
                module->operands[instruction->firstOperand]) : SIZE_MAX;
            if (node==SIZE_MAX || owners[node].escapes ||
                (!owners[node].destroy && !(lateBytes && owners[node].rawBytes)) ||
                ((plan.result.destroy || plan.result.bytes) &&
                    (plan.result.destroy!=owners[node].destroy || plan.result.bytes!=owners[node].rawBytes))) {
                plan.result=(XL6_IrLocalForeignReturn){0};
                break;
            }
            plan.result=(XL6_IrLocalForeignReturn){owners[node].destroy,owners[node].rawBytes};
        }
    }
    free(valueNodes);
    return plan;
}

const XL6_IrLocalForeignOwner* xl6IrLocalForeignInstruction(const XL6_IrLocalForeignPlan* plan,size_t index)
{
    if (!plan->owners || index<plan->instructionStart || index-plan->instructionStart>=plan->instructionCount)
        return NULL;
    const XL6_IrLocalForeignOwner* owner=&plan->owners[plan->storageCount+index-plan->instructionStart];
    return (owner->destroy || owner->rawBytes) && !owner->escapes ? owner : NULL;
}

const XL6_IrLocalForeignOwner* xl6IrLocalForeignStorage(const XL6_IrLocalForeignPlan* plan,size_t index)
{
    if (!plan->owners || index>=plan->storageCount) return NULL;
    const XL6_IrLocalForeignOwner* owner=&plan->owners[index];
    return (owner->destroy || owner->rawBytes) && !owner->escapes ? owner : NULL;
}
