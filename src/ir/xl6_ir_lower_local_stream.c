static XL6_IrValueId xl6IrLowerLocalLeafTemporary(XL6_IrLowerContext*, XL6_IrNodeId, const XL6_IrLocalStreamCall*);

static XL6_IrValueId xl6IrLowerLocalStreamCall(
    XL6_IrLowerContext* ctx, XL6_IrNodeId origin, const XL6_IrNode* node,
    const XL6_IrLocalStreamCall* call, const XL6_IrStorage* storage,
    XL6_IrTypeId resultType, XL6_IrRuntimeOp op, XL6_IrValueId receiver)
{
    XL6_IrValueId operands[XL6_IR_LOCAL_OWNER_PARAMETER_LIMIT] = {0};
    XL6_IrCallArgument bindings[XL6_IR_LOCAL_OWNER_PARAMETER_LIMIT];
    XL6_IrTypeId types[XL6_IR_LOCAL_OWNER_PARAMETER_LIMIT];
    XL6_IrParameterAbi abis[XL6_IR_LOCAL_OWNER_PARAMETER_LIMIT];
    const size_t count = call->site->argumentCount;
    size_t offset = call->site->receiver ? 1 : 0;
    const size_t omit = call->omittedArgumentPlusOne;
    const size_t targetOffset = offset + (omit &&
        call->site->callKind == XL6_SEM_CALL_CONSTRUCTOR);
    operands[0] = receiver;
    size_t evaluation = ctx->evaluationOwnerCount;
    for (size_t i = 0; i < count; ++i) {
        const XL6_IrCallArgument* binding = xl6IrCallSiteEvaluationArgument(ctx->module, call->site, i);
        if (!binding || binding->parameter >= count) return 0;
        bindings[i] = *binding;
        types[i] = call->target->parameterTypes[targetOffset + binding->parameter];
        abis[i] = call->target->parameterAbis[targetOffset + binding->parameter];
    }
    if (storage && !xl6IrLowerEmit(ctx, XL6_IR_INSTR_LOAD, call->site->receiver,
            storage->type, storage->symbol, NULL, 0, &operands[0])) return 0;
    for (size_t i = 0; i < count; ++i) {
        const XL6_IrCallArgument* binding = &bindings[i];
        if (binding->parameter + 1 == omit) continue;
        size_t parameter = offset + binding->parameter - (omit && binding->parameter + 1 > omit);
        XL6_IrTypeId type = types[i];
        const XL6_IrNode* expression = xl6IrNodeGet(ctx->module, binding->expression);
        if (call->patternOptionsArgument && binding->expression == call->patternOptionsArgument) {
            if (expression && expression->kind == XL6_IR_NODE_NAME) {
                const XL6_IrStorage* slot = xl6IrStorageGet(ctx->module, expression->targetSymbol);
                const XL6_IrType* physical = slot ? xl6IrTypeGet(&ctx->module->types, slot->type) : NULL;
                if (!physical || physical->kind != XL6_IR_TYPE_LOCAL_PATTERN_OPTIONS ||
                    !xl6IrLowerEmit(ctx, XL6_IR_INSTR_LOAD, binding->expression, slot->type,
                        slot->symbol, NULL, 0, &operands[parameter])) return 0;
            } else {
                XL6_IrLocalStreamCall factory;
                if (!xl6IrLocalStreamCallGet(ctx->module, binding->expression, &factory) ||
                    !(operands[parameter] = xl6IrLowerLocalLeafTemporary(ctx, binding->expression, &factory))) return 0;
            }
            continue;
        }
        XL6_SymbolId temporary = 0;
        XL6_IrValueId argument = call->ownerKind == XL6_IR_TYPE_LOCAL_PATTERN
            ? xl6IrLowerCallArgumentAsType(ctx, origin, binding, type)
            : xl6IrLowerFixedCallArgumentAsType(ctx, origin, binding, type, operands, offset);
        if (!argument) return 0;
        operands[parameter] = xl6IrLowerAnchorResolvedCallBorrow(ctx, origin, binding->expression,
            expression, type, abis[i], argument, &temporary);
        if (!operands[parameter] || (temporary && !xl6IrLowerProtectEvaluationStorage(ctx, binding->expression,
                temporary, operands[parameter], 0, 0))) return 0;
    }
    if (call->localTimeArgument) {
        operands[count] = xl6IrLowerNode(ctx, call->localTimeArgument);
        if (!operands[count]) return 0;
    }
    XL6_IrValueId result = xl6IrLowerEmitRuntimeCall(ctx, origin, resultType, op, operands,
        call->native->parameterCount);
    if (!result) return 0;
    const XL6_IrType* resultInfo = xl6IrTypeGet(&ctx->module->types, resultType);
    if (op == XL6_IR_RUNTIME_LOCAL_LEAF_READ && call->native->errorAbi == XL6_IR_ERROR_ABI_NO_RAISE) {
        /* The immutable getter has no thread-error outcome to observe. */
    } else if (resultInfo && (resultInfo->cAbi == XL6_IR_C_ABI_MANAGED_BYTES ||
                             resultInfo->cAbi == XL6_IR_C_ABI_MANAGED_STRING)) {
        const XL6_IrLowerCallCleanup cleanup = {0};
        if (!xl6IrLowerCompleteCall(ctx, origin, node, NULL, &result, NULL, &cleanup)) return 0;
    } else if (!xl6IrLowerEmitRuntimeErrorEdge(ctx, origin, node, result)) return 0;
    if (!xl6IrLowerCompleteEvaluationBorrows(ctx, origin, evaluation, &result)) return 0;
    return result;
}

static XL6_IrValueId xl6IrLowerLocalLeafTemporary(
    XL6_IrLowerContext* ctx, XL6_IrNodeId origin, const XL6_IrLocalStreamCall* factory)
{
    XL6_IrTypeId type = xl6IrTypeInternLocalStream(ctx->module, factory->ownerKind);
    XL6_IrValueId value = type ? xl6IrLowerLocalStreamCall(ctx, origin, xl6IrNodeGet(ctx->module, origin), factory, NULL,
        type, XL6_IR_RUNTIME_LOCAL_LEAF_CREATE, 0) : 0;
    return value ? xl6IrLowerProtectOwnedBorrow(ctx, origin, value) : 0;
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
        xl6IrLowerDiag(ctx, id, "XLIR cannot register local native owner storage");
        return 1;
    }
    for (size_t i = 0; i < ctx->module->cleanupActionCount; ++i) {
        XL6_IrCleanupAction* action = &ctx->module->cleanupActions[i];
        if (action->kind == XL6_IR_CLEANUP_RELEASE && action->targetSymbol == node->symbol)
            action->type = type;
    }
    XL6_IrValueId value = xl6IrLowerLocalStreamCall(ctx, init, xl6IrNodeGet(ctx->module, init), &call, NULL,
        type, xl6IrLocalOwnerIsLeaf(call.ownerKind) ? XL6_IR_RUNTIME_LOCAL_LEAF_CREATE :
            XL6_IR_RUNTIME_LOCAL_STREAM_OPEN, 0);
    if (!value || !xl6IrLowerEmit(ctx, XL6_IR_INSTR_STORE, id, type, node->symbol, &value, 1, NULL))
        xl6IrLowerDiag(ctx, id, "XLIR cannot initialize local native owner storage");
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
        &call, storage, bytes, XL6_IR_RUNTIME_LOCAL_STREAM_READ_SPAN, 0) : XL6_IR_VALUE_INVALID;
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
    if (!site || !site->receiver) return 0;
    const XL6_IrNode* receiver = xl6IrNodeGet(ctx->module, site->receiver);
    const XL6_IrStorage* storage = receiver && receiver->kind == XL6_IR_NODE_NAME
        ? xl6IrStorageGet(ctx->module, receiver->targetSymbol) : NULL;
    const XL6_IrType* type = storage ? xl6IrTypeGet(&ctx->module->types, storage->type) : NULL;
    bool named = type && (type->kind == XL6_IR_TYPE_LOCAL_WRITER ||
        type->kind == XL6_IR_TYPE_LOCAL_READER || xl6IrLocalOwnerIsLeaf(type->kind));
    XL6_IrLocalStreamCall call;
    XL6_IrLocalStreamCall factory;
    if (!named) {
        if (!receiver || receiver->kind != XL6_IR_NODE_CALL ||
            !xl6IrLocalStreamCallGet(ctx->module, site->receiver, &factory) ||
            !xl6IrLocalOwnerIsLeaf(factory.ownerKind) || factory.site->receiver ||
            !xl6IrLocalPatternOptionsAvailable(ctx->module, factory.patternOptionsArgument)) return 0;
        const XL6_IrFunction* function = &ctx->module->functions[ctx->functionIndex];
        const XL6_IrNode* decl = xl6IrNodeGet(ctx->module, function->declaration);
        if (function->kind != XL6_IR_FUNCTION_MODULE_INIT &&
            (function->kind != XL6_IR_FUNCTION_USER || !decl || decl->sourceKind != XL6_AST_FUNC ||
             (decl->flags & XL6_AST_FLAG_ASYNC))) return 0;
    }
    if (!xl6IrLocalStreamCallGet(ctx->module, id, &call) || call.site != site ||
        (!named && call.ownerKind != factory.ownerKind)) {
        if (!named) return 0;
        xl6IrLowerDiag(ctx, id, "XLIR private native method has no exact target");
        return 1;
    }
    size_t evaluation = ctx->evaluationOwnerCount;
    XL6_IrValueId value = 0;
    if (!named) {
        value = xl6IrLowerLocalLeafTemporary(ctx, site->receiver, &factory);
        if (!value) {
            xl6IrLowerDiag(ctx, id, "XLIR cannot keep the native receiver alive");
            return 1;
        }
    }
    XL6_IrRuntimeOp op = xl6IrLocalOwnerIsLeaf(call.ownerKind)
        ? XL6_IR_RUNTIME_LOCAL_LEAF_READ : XL6_IR_RUNTIME_LOCAL_STREAM_CALL;
    *result = xl6IrLowerLocalStreamCall(ctx, id, node, &call, named ? storage : NULL,
        call.native->returnType, op, value);
    if (!*result || !xl6IrLowerCompleteEvaluationBorrows(ctx, id, evaluation, result))
        xl6IrLowerDiag(ctx, id, "XLIR cannot lower private native method");
    if (call.failure) *result = XL6_IR_VALUE_INVALID;
    return 1;
}
