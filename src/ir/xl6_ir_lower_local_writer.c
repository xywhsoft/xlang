static XL6_IrValueId xl6IrLowerLocalWriterCall(
    XL6_IrLowerContext* ctx, XL6_IrNodeId origin, const XL6_IrNode* node,
    const XL6_IrLocalWriterCall* call, const XL6_IrStorage* storage, XL6_IrTypeId resultType)
{
    XL6_IrValueId operands[3] = {0};
    XL6_IrCallArgument bindings[2];
    XL6_IrTypeId types[2];
    XL6_IrParameterAbi abis[2];
    const size_t count = call->site->argumentCount;
    size_t offset = storage ? 1 : 0;
    size_t evaluation = ctx->evaluationOwnerCount;
    for (size_t i = 0; i < count; ++i) {
        const XL6_IrCallArgument* binding = xl6IrCallSiteEvaluationArgument(ctx->module, call->site, i);
        if (!binding || binding->parameter >= count) return 0;
        bindings[i] = *binding;
        types[i] = call->target->parameterTypes[offset + binding->parameter];
        abis[i] = call->target->parameterAbis[offset + binding->parameter];
    }
    if (storage && !xl6IrLowerEmit(ctx, XL6_IR_INSTR_LOAD, call->site->receiver,
            storage->type, storage->symbol, NULL, 0, &operands[0])) return 0;
    for (size_t i = 0; i < count; ++i) {
        const XL6_IrCallArgument* binding = &bindings[i];
        size_t parameter = offset + binding->parameter;
        XL6_IrTypeId type = types[i];
        const XL6_IrNode* expression = xl6IrNodeGet(ctx->module, binding->expression);
        XL6_SymbolId temporary = 0;
        XL6_IrValueId argument = xl6IrLowerFixedCallArgumentAsType(ctx, origin, binding, type, operands, offset);
        if (!argument) return 0;
        operands[parameter] = xl6IrLowerAnchorResolvedCallBorrow(ctx, origin, binding->expression,
            expression, type, abis[i], argument, &temporary);
        if (!operands[parameter] || (temporary && !xl6IrLowerProtectEvaluationStorage(ctx, binding->expression,
                temporary, operands[parameter], 0, 0))) return 0;
    }
    XL6_IrValueId result = xl6IrLowerEmitRuntimeCall(ctx, origin, resultType,
        storage ? XL6_IR_RUNTIME_LOCAL_WRITER_CALL : XL6_IR_RUNTIME_LOCAL_WRITER_OPEN,
        operands, offset + count);
    if (!result || !xl6IrLowerEmitRuntimeErrorEdge(ctx, origin, node, result) ||
        !xl6IrLowerCompleteEvaluationBorrows(ctx, origin, evaluation, &result)) return 0;
    return result;
}

static int xl6IrLowerLocalWriterDeclaration(XL6_IrLowerContext* ctx, XL6_IrNodeId id, const XL6_IrNode* node)
{
    const XL6_IrFunction* function = &ctx->module->functions[ctx->functionIndex];
    if (function->kind != XL6_IR_FUNCTION_USER) return 0;
    XL6_IrNodeId init = xl6IrLocalWriterInitializer(ctx->module, id);
    if (!init) return 0;
    XL6_IrTypeId type = xl6IrTypeInternLocalWriter(ctx->module);
    XL6_IrLocalWriterCall call;
    if (!type || !xl6IrLocalWriterCallGet(ctx->module, init, &call) ||
        !xl6IrLowerRegisterStorage(ctx, XL6_IR_STORAGE_LOCAL, node->symbol, type, id, function->declaration)) {
        xl6IrLowerDiag(ctx, id, "XLIR cannot register local I/O writer storage");
        return 1;
    }
    for (size_t i = 0; i < ctx->module->cleanupActionCount; ++i) {
        XL6_IrCleanupAction* action = &ctx->module->cleanupActions[i];
        if (action->kind == XL6_IR_CLEANUP_RELEASE && action->targetSymbol == node->symbol)
            action->type = type;
    }
    XL6_IrValueId value = xl6IrLowerLocalWriterCall(ctx, init, xl6IrNodeGet(ctx->module, init), &call, NULL, type);
    if (!value || !xl6IrLowerEmit(ctx, XL6_IR_INSTR_STORE, id, type, node->symbol, &value, 1, NULL))
        xl6IrLowerDiag(ctx, id, "XLIR cannot initialize local I/O writer storage");
    return 1;
}

static int xl6IrLowerLocalWriterMethod(XL6_IrLowerContext* ctx, XL6_IrNodeId id,
    const XL6_IrNode* node, const XL6_IrCallSite* site, XL6_IrValueId* result)
{
    const XL6_IrNode* receiver = site ? xl6IrNodeGet(ctx->module, site->receiver) : NULL;
    const XL6_IrStorage* storage = receiver ? xl6IrStorageGet(ctx->module, receiver->targetSymbol) : NULL;
    const XL6_IrType* type = storage ? xl6IrTypeGet(&ctx->module->types, storage->type) : NULL;
    if (!type || type->kind != XL6_IR_TYPE_LOCAL_WRITER) return 0;
    XL6_IrLocalWriterCall call;
    if (!xl6IrLocalWriterCallGet(ctx->module, id, &call)) {
        xl6IrLowerDiag(ctx, id, "XLIR local I/O writer method has no exact native target");
        return 1;
    }
    *result = xl6IrLowerLocalWriterCall(ctx, id, node, &call, storage, call.native->returnType);
    if (!*result) xl6IrLowerDiag(ctx, id, "XLIR cannot lower local I/O writer method");
    if (call.failure) *result = XL6_IR_VALUE_INVALID;
    return 1;
}
