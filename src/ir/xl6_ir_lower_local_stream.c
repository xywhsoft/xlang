static XL6_IrValueId xl6IrLowerLocalStreamCall(
    XL6_IrLowerContext* ctx, XL6_IrNodeId origin, const XL6_IrNode* node,
    const XL6_IrLocalStreamCall* call, const XL6_IrStorage* storage,
    XL6_IrTypeId resultType, XL6_IrRuntimeOp op)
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
    XL6_IrValueId result = xl6IrLowerEmitRuntimeCall(ctx, origin, resultType, op, operands, offset + count);
    if (!result) return 0;
    const XL6_IrType* resultInfo = xl6IrTypeGet(&ctx->module->types, resultType);
    if (resultInfo && resultInfo->cAbi == XL6_IR_C_ABI_MANAGED_BYTES) {
        const XL6_IrLowerCallCleanup cleanup = {0};
        /* Use the native call's TLS outcome and roll back any owned bytes
         * separately on the failure edge. */
        if (!xl6IrLowerCompleteCall(ctx, origin, node, NULL, &result, NULL, &cleanup)) return 0;
    } else if (!xl6IrLowerEmitRuntimeErrorEdge(ctx, origin, node, result)) return 0;
    if (!xl6IrLowerCompleteEvaluationBorrows(ctx, origin, evaluation, &result)) return 0;
    return result;
}

static int xl6IrLowerLocalStreamDeclaration(XL6_IrLowerContext* ctx, XL6_IrNodeId id, const XL6_IrNode* node)
{
    const XL6_IrFunction* function = &ctx->module->functions[ctx->functionIndex];
    if (function->kind != XL6_IR_FUNCTION_USER) return 0;
    XL6_IrNodeId init = xl6IrLocalStreamInitializer(ctx->module, id);
    if (!init) return 0;
    XL6_IrLocalStreamCall call;
    if (!xl6IrLocalStreamCallGet(ctx->module, init, &call)) return 0;
    XL6_IrTypeId type = xl6IrTypeInternLocalStream(ctx->module, call.ownerKind);
    if (!type || !xl6IrLowerRegisterStorage(ctx, XL6_IR_STORAGE_LOCAL, node->symbol, type, id, function->declaration)) {
        xl6IrLowerDiag(ctx, id, "XLIR cannot register local file stream storage");
        return 1;
    }
    for (size_t i = 0; i < ctx->module->cleanupActionCount; ++i) {
        XL6_IrCleanupAction* action = &ctx->module->cleanupActions[i];
        if (action->kind == XL6_IR_CLEANUP_RELEASE && action->targetSymbol == node->symbol)
            action->type = type;
    }
    XL6_IrValueId value = xl6IrLowerLocalStreamCall(ctx, init, xl6IrNodeGet(ctx->module, init), &call, NULL,
        type, XL6_IR_RUNTIME_LOCAL_STREAM_OPEN);
    if (!value || !xl6IrLowerEmit(ctx, XL6_IR_INSTR_STORE, id, type, node->symbol, &value, 1, NULL))
        xl6IrLowerDiag(ctx, id, "XLIR cannot initialize local file stream storage");
    return 1;
}

static const XL6_IrStorage* xl6IrLowerLocalStreamReader(XL6_IrLowerContext* ctx, const XL6_IrLocalStreamCall* call)
{
    const XL6_IrNode* receiver = xl6IrNodeGet(ctx->module, call->site->receiver);
    const XL6_IrStorage* storage = receiver ? xl6IrStorageGet(ctx->module, receiver->targetSymbol) : NULL;
    const XL6_IrType* type = storage ? xl6IrTypeGet(&ctx->module->types, storage->type) : NULL;
    return type && type->kind == XL6_IR_TYPE_LOCAL_READER ? storage : NULL;
}

static int xl6IrLowerLocalStreamReadSpan(XL6_IrLowerContext* ctx, XL6_IrNodeId origin, XL6_IrValueId* result)
{
    const XL6_IrStorage* named = xl6IrLocalReadSpanStorage(ctx->module, origin);
    if (named) {
        if (!xl6IrLowerEmit(ctx, XL6_IR_INSTR_LOAD, origin, named->type, named->symbol, NULL, 0, result))
            xl6IrLowerDiag(ctx, origin, "XLIR cannot borrow local file byte span");
        return 1;
    }
    XL6_IrLocalStreamCall call;
    if (!xl6IrLocalStreamCallGet(ctx->module, origin, &call) || !xl6IrLocalStreamReadSpanSymbol(&call)) return 0;
    const XL6_IrStorage* storage = xl6IrLowerLocalStreamReader(ctx, &call);
    if (!storage) return 0;
    XL6_IrTypeId bytes = xl6IrTypeInternCOwnedBytes(ctx->module);
    *result = bytes ? xl6IrLowerLocalStreamCall(ctx, origin, xl6IrNodeGet(ctx->module, origin),
        &call, storage, bytes, XL6_IR_RUNTIME_LOCAL_STREAM_READ_SPAN) : XL6_IR_VALUE_INVALID;
    if (!*result) xl6IrLowerDiag(ctx, origin, "XLIR cannot lower local file reader byte span");
    return 1;
}

static int xl6IrLowerLocalReadSpanDeclaration(
    XL6_IrLowerContext* ctx, XL6_IrNodeId id, const XL6_IrNode* node)
{
    const XL6_IrFunction* function = &ctx->module->functions[ctx->functionIndex];
    if (function->kind != XL6_IR_FUNCTION_USER) return 0;
    XL6_IrNodeId init = xl6IrLocalReadSpanInitializer(ctx->module, id);
    XL6_IrLocalStreamCall call;
    if (!init || !xl6IrLocalStreamCallGet(ctx->module, init, &call) ||
        !xl6IrLowerLocalStreamReader(ctx, &call)) return 0;

    XL6_IrTypeId type = xl6IrTypeInternCOwnedBytes(ctx->module);
    XL6_IrValueId value = XL6_IR_VALUE_INVALID;
    if (!type || !xl6IrLowerRegisterStorage(ctx, XL6_IR_STORAGE_LOCAL, node->symbol, type, id, function->declaration)) {
        xl6IrLowerDiag(ctx, id, "XLIR cannot register local file byte span storage");
        return 1;
    }
    for (size_t i = 0; i < ctx->module->cleanupActionCount; ++i) {
        XL6_IrCleanupAction* action = &ctx->module->cleanupActions[i];
        if (action->kind == XL6_IR_CLEANUP_RELEASE && action->targetSymbol == node->symbol)
            action->type = type;
    }
    if (!xl6IrLowerLocalStreamReadSpan(ctx, init, &value) || !value ||
        !xl6IrLowerEmit(ctx, XL6_IR_INSTR_STORE, id, type, node->symbol, &value, 1, NULL))
        xl6IrLowerDiag(ctx, id, "XLIR cannot initialize local file byte span storage");
    return 1;
}

static int xl6IrLowerLocalStreamMethod(XL6_IrLowerContext* ctx, XL6_IrNodeId id,
    const XL6_IrNode* node, const XL6_IrCallSite* site, XL6_IrValueId* result)
{
    const XL6_IrNode* receiver = site ? xl6IrNodeGet(ctx->module, site->receiver) : NULL;
    const XL6_IrStorage* storage = receiver ? xl6IrStorageGet(ctx->module, receiver->targetSymbol) : NULL;
    const XL6_IrType* type = storage ? xl6IrTypeGet(&ctx->module->types, storage->type) : NULL;
    if (!type || (type->kind != XL6_IR_TYPE_LOCAL_WRITER && type->kind != XL6_IR_TYPE_LOCAL_READER)) return 0;
    XL6_IrLocalStreamCall call;
    if (!xl6IrLocalStreamCallGet(ctx->module, id, &call)) {
        xl6IrLowerDiag(ctx, id, "XLIR local file stream method has no exact native target");
        return 1;
    }
    *result = xl6IrLowerLocalStreamCall(ctx, id, node, &call, storage,
        call.native->returnType, XL6_IR_RUNTIME_LOCAL_STREAM_CALL);
    if (!*result) xl6IrLowerDiag(ctx, id, "XLIR cannot lower local file stream method");
    if (call.failure) *result = XL6_IR_VALUE_INVALID;
    return 1;
}
