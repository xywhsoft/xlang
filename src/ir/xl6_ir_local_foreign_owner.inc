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
        !xl6ForeignCallFactsEqual(&drop->foreignCall,&empty)) return NULL;
    return destroy;
}

XL6_IrLocalForeignOwner xl6IrLocalForeignOwnerPlan(const XL6_IrModule* module,const XL6_IrFunction* function)
{
    const XL6_IrLocalForeignOwner none={0};
    if (function->kind!=XL6_IR_FUNCTION_USER) return none;
    XL6_IrLocalForeignOwner plan={0};
    size_t end=function->firstInstruction+function->instructionCount;
    for (size_t i=function->firstInstruction;i<end;++i) {
        const XL6_IrInstruction* call=&module->instructions[i];
        const XL6_IrCallTarget* destroy=xl6IrLocalForeignOwnerFactory(module,call);
        if (!destroy) continue;
        if (plan.type || function->returnType==call->type) return none;
        plan=(XL6_IrLocalForeignOwner){call->type,i,destroy};
    }
    if (!plan.type) return none;

    for (size_t i=0;i<module->storageCount;++i) {
        const XL6_IrStorage* storage=&module->storages[i];
        if (storage->owner!=function->declaration || storage->type!=plan.type) continue;
        if (storage->cellType || (storage->kind!=XL6_IR_STORAGE_LOCAL &&
            storage->kind!=XL6_IR_STORAGE_TEMPORARY)) return none;
    }
    for (size_t i=0;i<module->closureCaptureCount;++i) {
        const XL6_IrClosureCapture* capture=&module->closureCaptures[i];
        if (capture->type!=plan.type) continue;
        const XL6_IrStorage* storage=xl6IrStorageGet(module,capture->sourceSymbol);
        if (storage && storage->owner==function->declaration) return none;
    }
    for (size_t i=function->firstInstruction;i<end;++i) {
        const XL6_IrInstruction* instruction=&module->instructions[i];
        const XL6_IrStorage* storage=instruction->targetSymbol ? xl6IrStorageGet(module,instruction->targetSymbol) : NULL;
        bool slot=storage && storage->type==plan.type;
        bool uses=false;
        for (size_t p=0;p<instruction->operandCount;++p) {
            const XL6_IrInstruction* operand=xl6IrValueDefinition(module,module->operands[instruction->firstOperand+p],NULL);
            if (operand && operand->type==plan.type) uses=true;
        }
        if (!slot && !uses && instruction->type!=plan.type) continue;
        if (slot && (storage->owner!=function->declaration || storage->cellType ||
            (storage->kind!=XL6_IR_STORAGE_LOCAL && storage->kind!=XL6_IR_STORAGE_TEMPORARY))) return none;
        if (i==plan.factoryIndex) continue;

        switch (instruction->kind) {
        case XL6_IR_INSTR_LOAD:
        case XL6_IR_INSTR_STORE:
        case XL6_IR_INSTR_RELEASE:
        case XL6_IR_INSTR_STORAGE_TAKE:
            if (!slot) return none;
            break;
        case XL6_IR_INSTR_NULL:
        case XL6_IR_INSTR_ERROR_TEST:
        case XL6_IR_INSTR_VALUE_RELEASE:
            break;
        case XL6_IR_INSTR_CALL:
            if (!uses || !xl6IrForeignReadLoopTarget(module,instruction)) return none;
            break;
        default:
            return none;
        }
    }
    return plan;
}
