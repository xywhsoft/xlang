static XL6_IrValueId xl6IrLowerLocalOwnerTemporary(XL6_IrLowerContext*, XL6_IrNodeId, const XL6_IrLocalStreamCall*);
static XL6_IrValueId xl6IrLowerLocalXidCoalesce(XL6_IrLowerContext*, XL6_IrNodeId);
static XL6_IrValueId xl6IrLowerTextViewArgument(XL6_IrLowerContext*, XL6_IrNodeId, const XL6_IrCallArgument*, XL6_IrTypeId);
static bool xl6IrLowerLocalStreamReceiver(XL6_IrLowerContext*, const XL6_IrCallSite*,
    const XL6_IrStorage**, XL6_IrLocalStreamCall*, bool);

static bool xl6IrLowerLocalOwnerStorageMatches(const XL6_IrModule* module,
    XL6_IrNodeId origin, const XL6_IrStorage* storage, XL6_IrTypeKind kind)
{
    const XL6_IrType* type = storage ? xl6IrTypeGet(&module->types, storage->type) : NULL;
    return type && (type->kind == kind || (type->kind == XL6_IR_TYPE_LOCAL_XID_OPTIONAL &&
        kind == XL6_IR_TYPE_LOCAL_XID && xl6IrLocalXidRefinedName(module, origin)));
}

static XL6_IrValueId xl6IrLowerLocalOwnerStorageBorrow(XL6_IrLowerContext* ctx,
    XL6_IrNodeId origin, const XL6_IrStorage* storage, XL6_IrTypeKind kind)
{
    if (!xl6IrLowerLocalOwnerStorageMatches(ctx->module, origin, storage, kind)) return 0;
    XL6_IrValueId value;
    if (!xl6IrLowerEmit(ctx, XL6_IR_INSTR_LOAD, origin, storage->type, storage->symbol, NULL, 0, &value))
        return 0;
    const XL6_IrType* physical = xl6IrTypeGet(&ctx->module->types, storage->type);
    if (physical->kind == kind) return value;
    const XL6_IrTypeId element = xl6IrTypeInternLocalStream(ctx->module, XL6_IR_TYPE_LOCAL_XID);
    return element ? xl6IrLowerEmitRuntimeCall(ctx, origin, element, XL6_IR_RUNTIME_LOCAL_XID_SYNTAX,
        &value, 1) : 0;
}

static XL6_IrValueId xl6IrLowerLocalStreamCall(
    XL6_IrLowerContext* ctx, XL6_IrNodeId origin, const XL6_IrNode* node,
    const XL6_IrLocalStreamCall* call, const XL6_IrStorage* storage,
    XL6_IrTypeId resultType, XL6_IrRuntimeOp op, const XL6_IrLocalStreamCall* receiverFactory)
{
    XL6_IrValueId operands[XL6_IR_LOCAL_OWNER_PARAMETER_LIMIT] = {0};
    XL6_IrCallArgument bindings[XL6_IR_LOCAL_OWNER_PARAMETER_LIMIT];
    XL6_IrTypeId types[XL6_IR_LOCAL_OWNER_PARAMETER_LIMIT];
    XL6_IrParameterAbi abis[XL6_IR_LOCAL_OWNER_PARAMETER_LIMIT];
    const size_t count = call->site->argumentCount;
    const bool sip = call->ownerKind == XL6_IR_TYPE_LOCAL_SIPHASHER;
    const bool xid = call->ownerKind == XL6_IR_TYPE_LOCAL_XID || call->ownerKind == XL6_IR_TYPE_LOCAL_XID_OPTIONAL;
    size_t offset = call->site->receiver ? 1 : 0;
    const size_t omit = call->omittedArgumentPlusOne;
    const bool omitPattern = op == XL6_IR_RUNTIME_LOCAL_DIR_LIST_COUNT && xl6IrLocalDirectoryCountOmitsPattern(ctx->module, call);
    const bool omitPatternArgument = omitPattern && !call->forwardLiterals[1];
    const size_t targetOffset = offset + (omit &&
        call->site->callKind == XL6_SEM_CALL_CONSTRUCTOR);
    size_t evaluation = ctx->evaluationOwnerCount;
    for (size_t i = 0; i < count; ++i) {
        const XL6_IrCallArgument* binding = xl6IrCallSiteEvaluationArgument(ctx->module, call->site, i);
        if (!binding || binding->parameter >= count) return 0;
        bindings[i] = *binding;
        types[i] = call->target->parameterTypes[targetOffset + binding->parameter];
        abis[i] = call->target->parameterAbis[targetOffset + binding->parameter];
    }
    for (size_t i = 0; i <= count; ++i) {
        if (offset && i == call->site->receiverEvaluationIndex) {
            if (storage) {
                if (call->ownerKind == XL6_IR_TYPE_LOCAL_XID) {
                    operands[0] = xl6IrLowerLocalOwnerStorageBorrow(ctx, call->site->receiver, storage, call->ownerKind);
                    if (!operands[0]) return 0;
                } else if (!xl6IrLowerEmit(ctx, XL6_IR_INSTR_LOAD, call->site->receiver,
                        storage->type, storage->symbol, NULL, 0, &operands[0])) return 0;
            } else if (!receiverFactory ||
                !(operands[0] = xl6IrLowerLocalOwnerTemporary(ctx, call->site->receiver, receiverFactory)))
                return 0;
        }
        if (i == count) break;
        const XL6_IrCallArgument* binding = &bindings[i];
        if (binding->parameter + 1 == omit) continue;
        if (omitPatternArgument && binding->parameter == 1) continue;
        size_t parameter = offset + binding->parameter - (omit && binding->parameter + 1 > omit);
        XL6_IrTypeId type = types[i];
        const XL6_IrNode* expression = xl6IrNodeGet(ctx->module, binding->expression);
        const bool textView = (op == XL6_IR_RUNTIME_LOCAL_STREAM_READ_SPAN && call->binaryOutput &&
            (call->binaryOutput->bit & (XL6_IR_LOCAL_TEXT_OUTPUT_MASK | XL6_IR_LOCAL_COMPRESS_OUTPUT_MASK)) &&
            call->binaryOutput->inputAbi == XL6_IR_C_ABI_MANAGED_STRING) ||
            (call->netAddress && call->netAddress->result == XL6_IR_LOCAL_NET_ADDRESS_CREATE) || call->hash.symbol || xid;
        const bool sipText = sip && parameter == 1 &&
            call->native->runtimeBridgeOperation == XL6_IR_RUNTIME_BRIDGE_OPERATION_SIPHASHER_UPDATE_STRING;
        if (expression && expression->sourceKind == XL6_AST_STRING &&
            expression->literalDecoded && expression->storageType == type &&
            ((!parameter && textView) || sipText ||
             (parameter == 2 && xl6IrLocalChaCha20(call) &&
              call->binaryOutput->inputAbi == XL6_IR_C_ABI_MANAGED_STRING) ||
             (parameter == 1 && xl6IrLocalDigestKind(call->ownerKind) &&
              call->native->parameterAbis[parameter] == XL6_IR_PARAMETER_ABI_BORROW &&
              call->native->parameterPhysicalAbis[parameter] == XL6_IR_CALL_PARAMETER_PHYSICAL_DIRECT) ||
             xl6IrLocalDigestTextBorrow(ctx->module, origin, call->target, parameter))) {
            operands[parameter] = xl6IrLowerTextViewArgument(ctx, origin, binding, type);
            if (!operands[parameter]) return 0;
            continue;
        }
        if (xl6IrLocalSpanInput(call, parameter) || xl6IrLocalHashSpan(call, parameter)) {
            XL6_IrValueId owned = XL6_IR_VALUE_INVALID;
            if (xl6IrLowerLocalStreamReadSpan(ctx, binding->expression, &owned)) {
                operands[parameter] = xl6IrLowerProtectOwnedBorrow(ctx, binding->expression, owned);
                if (!operands[parameter]) return 0;
                continue;
            }
            if (!sip && !xid && !call->hash.symbol && !call->alternateSpan && !call->secondSpanArgument &&
                !(op == XL6_IR_RUNTIME_LOCAL_STREAM_READ_SPAN && xl6IrLocalHmac(call)) &&
                !xl6IrLocalReaderBytesFactory(call) && !xl6IrLocalFsFileWrite(call)) return 0;
        }
        const XL6_IrLocalOwnerArgument* owner = &call->ownerArguments[parameter];
        if (owner->origin) {
            if (binding->expression != owner->origin) return 0;
            if (expression && expression->kind == XL6_IR_NODE_NAME) {
                const XL6_IrStorage* slot = xl6IrStorageGet(ctx->module, expression->targetSymbol);
                operands[parameter] = xl6IrLowerLocalOwnerStorageBorrow(ctx, binding->expression, slot, owner->kind);
                if (!operands[parameter]) return 0;
            } else {
                XL6_IrLocalStreamCall factory;
                const bool podExpression = expression && (expression->kind == XL6_IR_NODE_CONDITIONAL ||
                    (expression->kind == XL6_IR_NODE_BINARY &&
                     (expression->opcode == XL6_IR_OPCODE_NULL_COALESCE || expression->sourceKind == XL6_AST_TYPE_AS)));
                if ((podExpression ? !xl6IrLocalTemporaryFactory(ctx->module, binding->expression, &factory) :
                     !xl6IrLocalStreamCallGet(ctx->module, binding->expression, &factory)) ||
                    !(operands[parameter] = xl6IrLowerLocalOwnerTemporary(ctx, binding->expression, &factory))) return 0;
            }
            continue;
        }
        XL6_SymbolId temporary = 0;
        XL6_IrValueId argument = call->ownerKind == XL6_IR_TYPE_LOCAL_PATTERN || omitPatternArgument ||
            (omit && call->binaryOutput)
            ? xl6IrLowerCallArgumentAsType(ctx, origin, binding, type)
            : xl6IrLowerFixedCallArgumentAsType(ctx, origin, binding, type, operands, offset);
        if (!argument) return 0;
        operands[parameter] = xl6IrLowerAnchorResolvedCallBorrow(ctx, origin, binding->expression,
            expression, type, abis[i], argument, &temporary);
        if (!operands[parameter] || (temporary && !xl6IrLowerProtectEvaluationStorage(ctx, binding->expression,
                temporary, operands[parameter], 0, 0))) return 0;
    }
    const bool fileByteWrapper = (xl6IrLocalFsFileRead(call) && call->forwardLiterals[2]) ||
        (xl6IrLocalFsFileWrite(call) && call->forwardLiterals[3]);
    if (fileByteWrapper && call->failure) {
        /* Evaluate in source order, then forward the positioned offset last. */
        const XL6_IrValueId offsetValue = operands[1];
        for (size_t p = 1; p < count; ++p) operands[p] = operands[p + 1];
        operands[count] = offsetValue;
    }
    XL6_IrValueId forwarded[XL6_IR_LOCAL_OWNER_PARAMETER_LIMIT];
    const XL6_IrValueId* arguments = operands;
    if (!sip && !call->crc32 && (omitPattern || fileByteWrapper || ((call->spanArgument || call->binaryOutput || op == XL6_IR_RUNTIME_LOCAL_DIR_LIST_COUNT ||
        op == XL6_IR_RUNTIME_LOCAL_REGEX_PRESENCE || op == XL6_IR_RUNTIME_LOCAL_REGEX_OFFSETS ||
        call->native->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_IO_COPY ||
        (call->ownerKind == XL6_IR_TYPE_LOCAL_PATH_PARTS && call->forwardLiterals[1]) ||
        (xl6IrRuntimeOpIsLocalOwnerCreate(op) && !omit)) &&
        call->native->parameterCount != count))) {
        size_t next = 0;
        size_t output = 0;
        for (size_t p = 0; p < call->native->parameterCount; ++p) {
            XL6_IrNodeId literal = call->forwardLiterals[p];
            if (p == 1 && omitPattern) {
                if (!literal) next++;
                continue;
            }
            XL6_IrValueId value = literal ? xl6IrLowerNodeAsType(ctx, origin, literal,
                xl6IrNodeGet(ctx->module, literal), call->native->parameterTypes[p]) : operands[next++];
            if (!value) return 0;
            forwarded[output++] = value;
        }
        arguments = forwarded;
    }
    const size_t argumentCount = xl6IrLocalRandomText(call) || call->hash.symbol || sip || call->crc32 ? call->target->parameterCount :
        call->native->parameterCount - omitPattern;
    XL6_IrValueId result = xl6IrLowerEmitRuntimeCall(ctx, origin, resultType, op, arguments, argumentCount);
    if (!result) return 0;
    const XL6_IrType* resultInfo = xl6IrTypeGet(&ctx->module->types, resultType);
    if (op == XL6_IR_RUNTIME_LOCAL_LEAF_READ &&
        (call->native->errorAbi == XL6_IR_ERROR_ABI_NO_RAISE || xl6IrLocalXidPureRead(call))) {
        /* The immutable getter has no thread-error outcome to observe. */
    } else if ((op == XL6_IR_RUNTIME_LOCAL_STREAM_READ_SPAN &&
                (call->ownerKind == XL6_IR_TYPE_LOCAL_BUFFER || xl6IrLocalRandomByteSpan(call))) ||
               (resultInfo && (resultInfo->cAbi == XL6_IR_C_ABI_MANAGED_BYTES ||
                               resultInfo->cAbi == XL6_IR_C_ABI_MANAGED_STRING))) {
        const XL6_IrLowerCallCleanup cleanup = {0};
        if (!xl6IrLowerCompleteCall(ctx, origin, node, NULL, &result, NULL, &cleanup)) return 0;
    } else if (!xl6IrLowerEmitRuntimeErrorEdge(ctx, origin, node, result)) return 0;
    if (!xl6IrLowerCompleteEvaluationBorrows(ctx, origin, evaluation, &result)) return 0;
    return result;
}

static XL6_IrValueId xl6IrLowerLocalDirListCount(XL6_IrLowerContext* ctx,
    XL6_IrNodeId origin, XL6_IrTypeId type, const XL6_IrLocalStreamCall* call)
{
    return xl6IrLowerLocalStreamCall(ctx, origin, xl6IrNodeGet(ctx->module, origin), call, NULL,
        type, XL6_IR_RUNTIME_LOCAL_DIR_LIST_COUNT, NULL);
}

static XL6_IrValueId xl6IrLowerLocalOwnerTemporary(
    XL6_IrLowerContext* ctx, XL6_IrNodeId origin, const XL6_IrLocalStreamCall* factory)
{
    if (!factory->site) {
        XL6_IrNodeId operand;
        if (xl6IrLocalXidOptionalSyntaxGet(ctx->module, origin, &operand)) {
            const XL6_IrTypeId type = xl6IrTypeInternLocalStream(ctx->module, XL6_IR_TYPE_LOCAL_XID_OPTIONAL);
            const XL6_IrValueId value = operand ? xl6IrLowerLocalPodOperand(ctx, operand, XL6_IR_TYPE_LOCAL_XID) : 0;
            return type && (!operand || value) ? xl6IrLowerEmitRuntimeCall(
                ctx, origin, type, XL6_IR_RUNTIME_LOCAL_XID_SYNTAX, operand ? &value : NULL, operand != 0) : 0;
        }
        operand = xl6IrLocalPodAliasOperand(ctx->module, origin);
        if (operand) return xl6IrLowerLocalPodOperand(ctx, operand, factory->ownerKind);
        const XL6_IrNode* node = xl6IrNodeGet(ctx->module, origin);
        if (node->kind == XL6_IR_NODE_CONDITIONAL) {
            const XL6_IrTypeId type = xl6IrTypeInternLocalStream(ctx->module, factory->ownerKind);
            return type ? xl6IrLowerConditionalAsType(ctx, origin, node, type) : 0;
        }
        operand = xl6IrLocalXidCheckedCastOperand(ctx->module, origin);
        return operand ? xl6IrLowerNominalNullableUnwrapCast(ctx, origin, node, operand) :
            xl6IrLowerLocalXidCoalesce(ctx, origin);
    }
    const XL6_IrStorage* receiver = NULL;
    XL6_IrLocalStreamCall receiverFactory;
    if (factory->site->receiver && !xl6IrLowerLocalStreamReceiver(ctx, factory->site, &receiver, &receiverFactory, false))
        return 0;
    XL6_IrTypeId type = xl6IrTypeInternLocalStream(ctx->module, xl6IrLocalFactoryStorageKind(factory));
    XL6_IrValueId value = type ? xl6IrLowerLocalStreamCall(ctx, origin, xl6IrNodeGet(ctx->module, origin), factory, receiver,
        type, xl6IrLocalOwnerIsLeaf(factory->ownerKind) ? XL6_IR_RUNTIME_LOCAL_LEAF_CREATE :
            XL6_IR_RUNTIME_LOCAL_STREAM_OPEN, factory->site->receiver && !receiver ? &receiverFactory : NULL) : 0;
    return value ? xl6IrLowerProtectOwnedBorrow(ctx, origin, value) : 0;
}

static int xl6IrLowerLocalStreamDeclaration(XL6_IrLowerContext* ctx, XL6_IrNodeId id, const XL6_IrNode* node)
{
    const XL6_IrFunction* function = &ctx->module->functions[ctx->functionIndex];
    if (function->kind != XL6_IR_FUNCTION_USER && function->kind != XL6_IR_FUNCTION_MODULE_INIT) return 0;
    XL6_IrNodeId init = xl6IrLocalStreamInitializer(ctx->module, id);
    if (!init) return 0;
    XL6_IrLocalStreamCall call;
    const XL6_IrNode* initializer = xl6IrNodeGet(ctx->module, init);
    if ((init == id || initializer->kind == XL6_IR_NODE_CONDITIONAL ||
         initializer->opcode == XL6_IR_OPCODE_NULL_COALESCE || initializer->sourceKind == XL6_AST_TYPE_AS) ?
        !xl6IrLocalTemporaryFactory(ctx->module, init, &call) :
        !xl6IrLocalStreamCallGet(ctx->module, init, &call)) return 0;
    XL6_IrTypeId type = xl6IrTypeInternLocalStream(ctx->module, xl6IrLocalFactoryStorageKind(&call));
    XL6_IrStorageKind kind = ctx->moduleTopLevel ? XL6_IR_STORAGE_GLOBAL : XL6_IR_STORAGE_LOCAL;
    if (!type || !xl6IrLowerRegisterStorage(ctx, kind, node->symbol, type, id, function->declaration)) {
        xl6IrLowerDiag(ctx, id, "XLIR cannot register local native owner storage");
        return 1;
    }
    for (size_t i = 0; i < ctx->module->cleanupActionCount; ++i) {
        XL6_IrCleanupAction* action = &ctx->module->cleanupActions[i];
        if (action->kind == XL6_IR_CLEANUP_RELEASE && action->targetSymbol == node->symbol) {
            action->type = type;
            if (xl6IrLocalOwnerIsPod(xl6IrLocalFactoryStorageKind(&call))) action->kind = XL6_IR_CLEANUP_END_STORAGE;
        }
    }
    const XL6_IrStorage* receiver = NULL;
    XL6_IrLocalStreamCall receiverFactory;
    const bool hasReceiver = call.site && call.site->receiver;
    if (hasReceiver && !xl6IrLowerLocalStreamReceiver(ctx, call.site, &receiver, &receiverFactory, false)) {
        xl6IrLowerDiag(ctx, id, "XLIR cannot recover the private native owner receiver");
        return 1;
    }
    XL6_IrValueId value = !call.site ? xl6IrLowerLocalOwnerTemporary(ctx, init, &call) :
        xl6IrLowerLocalStreamCall(ctx, init, xl6IrNodeGet(ctx->module, init), &call, receiver,
            type, xl6IrLocalOwnerIsLeaf(call.ownerKind) ? XL6_IR_RUNTIME_LOCAL_LEAF_CREATE :
                XL6_IR_RUNTIME_LOCAL_STREAM_OPEN, hasReceiver && !receiver ? &receiverFactory : NULL);
    if (!value || !xl6IrLowerEmit(ctx, XL6_IR_INSTR_STORE, id, type, node->symbol, &value, 1, NULL))
        xl6IrLowerDiag(ctx, id, "XLIR cannot initialize local native owner storage");
    return 1;
}

static XL6_IrValueId xl6IrLowerLocalPodOperand(XL6_IrLowerContext* ctx, XL6_IrNodeId id, XL6_IrTypeKind kind)
{
    const XL6_IrNode* node = xl6IrNodeGet(ctx->module, id);
    if (!node) return 0;
    if (node->kind == XL6_IR_NODE_NAME) {
        const XL6_IrStorage* slot = xl6IrStorageGet(ctx->module, node->targetSymbol);
        return xl6IrLowerLocalOwnerStorageBorrow(ctx, id, slot, kind);
    }
    XL6_IrLocalStreamCall factory;
    return xl6IrLocalTemporaryFactory(ctx->module, id, &factory) && xl6IrLocalFactoryStorageKind(&factory) == kind ?
        xl6IrLowerLocalOwnerTemporary(ctx, id, &factory) : 0;
}

static XL6_IrValueId xl6IrLowerLocalXidCoalesce(XL6_IrLowerContext* ctx, XL6_IrNodeId id)
{
    XL6_IrNodeId inputs[2];
    const XL6_IrTypeKind kind = xl6IrLocalXidCoalesceKind(ctx->module, id, inputs);
    const XL6_IrTypeId type = kind ? xl6IrTypeInternLocalStream(ctx->module, kind) : 0;
    if (!type) return 0;
    const XL6_IrNode* leftNode = xl6IrNodeGet(ctx->module, inputs[0]);
    const XL6_IrNode* rightNode = xl6IrNodeGet(ctx->module, inputs[1]);
    const bool leftNull = leftNode->sourceKind == XL6_AST_NULL;
    const bool rightNull = rightNode->sourceKind == XL6_AST_NULL;
    if (leftNull || rightNull) {
        const XL6_IrValueId selected = xl6IrLowerLocalPodOperand(ctx, inputs[leftNull ? 1 : 0], kind);
        const XL6_SymbolId result = selected ? xl6IrLowerNewTempStorage(ctx, type, id) : 0;
        return result && xl6IrLowerEmit(ctx, XL6_IR_INSTR_STORE, id, type, result, &selected, 1, NULL) ?
            xl6IrLowerReadJoinStorage(ctx, id, type, result) : 0;
    }
    const XL6_IrValueId left = xl6IrLowerLocalPodOperand(ctx, inputs[0], XL6_IR_TYPE_LOCAL_XID_OPTIONAL);
    const XL6_IrTypeId boolType = xl6IrLowerFindTypeByCAbi(ctx->module, XL6_IR_C_ABI_BOOL);
    const XL6_IrValueId absent = left && boolType ? xl6IrLowerEmitRuntimeCall(
        ctx, id, boolType, XL6_IR_RUNTIME_LOCAL_XID_SYNTAX, &left, 1) : 0;
    if (!absent) return 0;
    const XL6_SymbolId result = xl6IrLowerNewTempStorage(ctx, type, id);
    XL6_IrBlockId presentBlock, fallbackBlock, mergeBlock;
    if (!result || !xl6IrLowerNewBlock(ctx, &presentBlock) ||
        !xl6IrLowerNewBlock(ctx, &fallbackBlock) || !xl6IrLowerNewBlock(ctx, &mergeBlock) ||
        !xl6IrLowerEmit(ctx, XL6_IR_INSTR_BRANCH, id, XL6_IR_TYPE_INVALID, 0, &absent, 1, NULL)) return 0;
    XL6_IrInstruction* branch = &ctx->module->instructions[ctx->module->instructionCount - 1];
    branch->trueTarget = fallbackBlock;
    branch->falseTarget = presentBlock;

    xl6IrLowerEnterBlock(ctx, presentBlock);
    const XL6_IrValueId present = kind == XL6_IR_TYPE_LOCAL_XID ?
        xl6IrLowerEmitRuntimeCall(ctx, id, type, XL6_IR_RUNTIME_LOCAL_XID_SYNTAX, &left, 1) : left;
    if (!present || !xl6IrLowerEmit(ctx, XL6_IR_INSTR_STORE, id, type, result, &present, 1, NULL) ||
        !xl6IrLowerEmitJump(ctx, id, mergeBlock)) return 0;

    xl6IrLowerEnterBlock(ctx, fallbackBlock);
    const XL6_IrValueId fallback = xl6IrLowerLocalPodOperand(ctx, inputs[1], kind);
    if (!fallback || !xl6IrLowerEmit(ctx, XL6_IR_INSTR_STORE, id, type, result, &fallback, 1, NULL) ||
        !xl6IrLowerEmitJump(ctx, id, mergeBlock)) return 0;

    xl6IrLowerEnterBlock(ctx, mergeBlock);
    return xl6IrLowerReadJoinStorage(ctx, id, type, result);
}

static int xl6IrLowerLocalXidSyntax(XL6_IrLowerContext* ctx, XL6_IrNodeId id,
    const XL6_IrNode* node, XL6_IrValueId* result)
{
    XL6_IrNodeId inputs[2];
    const XL6_IrLocalXidSyntax syntax = xl6IrLocalXidSyntaxGet(ctx->module, id, inputs);
    if (!syntax || syntax == XL6_IR_LOCAL_XID_SYNTAX_UNWRAP) return 0;
    const size_t count = xl6IrLocalXidSyntaxOperandCount(syntax);
    const XL6_IrTypeKind kind = xl6IrLocalXidSyntaxInputKind(syntax);
    XL6_IrLocalStreamCall factories[2];
    XL6_SymbolId symbols[2] = {0};
    for (size_t p = 0; p < count; ++p) {
        const XL6_IrNode* value = xl6IrNodeGet(ctx->module, inputs[p]);
        const XL6_IrStorage* slot = value->kind == XL6_IR_NODE_NAME ?
            xl6IrStorageGet(ctx->module, value->targetSymbol) : NULL;
        if (slot) {
            if (!xl6IrLowerLocalOwnerStorageMatches(ctx->module, inputs[p], slot, kind)) return 0;
            symbols[p] = slot->symbol;
        } else if (!xl6IrLocalTemporaryFactory(ctx->module, inputs[p], &factories[p]) ||
            factories[p].ownerKind != kind) return 0;
    }
    const size_t evaluation = ctx->evaluationOwnerCount;
    XL6_IrValueId operands[2] = {0};
    for (size_t p = 0; p < count; ++p) {
        if (symbols[p]) {
            const XL6_IrStorage* slot = xl6IrStorageGet(ctx->module, symbols[p]);
            operands[p] = xl6IrLowerLocalOwnerStorageBorrow(ctx, inputs[p], slot, kind);
        } else operands[p] = xl6IrLowerLocalOwnerTemporary(ctx, inputs[p], &factories[p]);
        if (!operands[p]) {
            xl6IrLowerDiag(ctx, id, "XLIR cannot lower the private Xid operand");
            return 1;
        }
    }
    *result = xl6IrLowerEmitRuntimeCall(ctx, id, node->storageType, XL6_IR_RUNTIME_LOCAL_XID_SYNTAX,
        operands, count);
    const XL6_IrLowerCallCleanup cleanup = {0};
    if (!*result || (syntax == XL6_IR_LOCAL_XID_SYNTAX_TEXT &&
        !xl6IrLowerCompleteCall(ctx, id, node, NULL, result, NULL, &cleanup)) ||
        !xl6IrLowerCompleteEvaluationBorrows(ctx, id, evaluation, result)) {
        *result = XL6_IR_VALUE_INVALID;
        xl6IrLowerDiag(ctx, id, "XLIR cannot lower the private Xid operation");
    }
    return 1;
}

static int xl6IrLowerLocalReadSpanProducer(const XL6_IrModule* module, XL6_IrNodeId origin,
    XL6_IrLocalStreamCall* call, const XL6_IrStorage** storage, XL6_IrLocalStreamCall* factory)
{
    return xl6IrLocalStreamCallGet(module, origin, call) && xl6IrLocalStreamReadSpanSymbol(call) &&
        xl6IrLocalReadSpanReceiver(module, call, storage, factory);
}

static XL6_IrValueId xl6IrLowerLocalBytesConcat(XL6_IrLowerContext* ctx, XL6_IrNodeId origin)
{
    const XL6_IrNode* node = xl6IrNodeGet(ctx->module, origin);
    size_t first = ctx->evaluationOwnerCount;
    XL6_IrValueId operands[2];
    for (size_t p = 0; p < 2; ++p) {
        XL6_IrNodeId child = ctx->module->children[node->firstChild + p];
        XL6_IrValueId bytes;
        if (xl6IrLowerLocalStreamReadSpan(ctx, child, &bytes)) {
            operands[p] = xl6IrLowerProtectOwnedBorrow(ctx, child, bytes);
        } else {
            const XL6_IrNode* source = xl6IrNodeGet(ctx->module, child);
            bytes = xl6IrLowerNode(ctx, child);
            XL6_IrTypeId type = xl6IrLowerValueType(ctx, bytes);
            bytes = xl6IrLowerOwnedStorageValue(ctx, child, type, source, bytes);
            operands[p] = xl6IrLowerAnchorEvaluationBorrow(ctx, child, type, bytes);
        }
        if (!operands[p]) return 0;
    }
    XL6_IrTypeId type = xl6IrTypeInternCOwnedBytes(ctx->module);
    XL6_IrValueId result = type ? xl6IrLowerEmitRuntimeCall(ctx, origin, type,
        XL6_IR_RUNTIME_CBYTES_CONCAT, operands, 2) : XL6_IR_VALUE_INVALID;
    return result && xl6IrLowerCompleteEvaluationBorrows(ctx, origin, first, &result) ? result : 0;
}

static int xl6IrLowerLocalStreamReadSpan(XL6_IrLowerContext* ctx, XL6_IrNodeId origin, XL6_IrValueId* result)
{
    const XL6_IrStorage* named = xl6IrLocalReadSpanStorage(ctx->module, origin);
    if (named) {
        if (!xl6IrLowerEmit(ctx, XL6_IR_INSTR_LOAD, origin, named->type, named->symbol, NULL, 0, result))
            xl6IrLowerDiag(ctx, origin, "XLIR cannot borrow local byte span");
        return 1;
    }
    const unsigned char* data;
    size_t size;
    if (xl6IrLocalStaticBytesData(ctx->module, origin, &data, &size)) {
        XL6_IrTypeId type = xl6IrTypeInternStaticBytesView(ctx->module);
        *result = type ? xl6IrLowerEmitRuntimeDataCall(ctx, origin, type, XL6_IR_RUNTIME_STATIC_BYTES_VIEW,
            data, size) : XL6_IR_VALUE_INVALID;
        if (!*result) xl6IrLowerDiag(ctx, origin, "XLIR cannot lower static byte view");
        return 1;
    }
    if (xl6IrLocalBytesConcat(ctx->module, origin)) {
        *result = xl6IrLowerLocalBytesConcat(ctx, origin);
        if (!*result) xl6IrLowerDiag(ctx, origin, "XLIR cannot lower private byte concatenation");
        return 1;
    }
    XL6_IrLocalStreamCall call, factory;
    const XL6_IrStorage* storage;
    if (!xl6IrLowerLocalReadSpanProducer(ctx->module, origin, &call, &storage, &factory)) return 0;
    XL6_IrTypeId bytes = xl6IrTypeInternCOwnedBytes(ctx->module);
    *result = bytes ? xl6IrLowerLocalStreamCall(ctx, origin, xl6IrNodeGet(ctx->module, origin),
        &call, storage, bytes, XL6_IR_RUNTIME_LOCAL_STREAM_READ_SPAN,
        !storage && call.site->receiver ? &factory : NULL) :
        XL6_IR_VALUE_INVALID;
    if (!*result) xl6IrLowerDiag(ctx, origin, "XLIR cannot lower local byte span");
    return 1;
}

static int xl6IrLowerLocalReadSpanDeclaration(
    XL6_IrLowerContext* ctx, XL6_IrNodeId id, const XL6_IrNode* node)
{
    const XL6_IrFunction* function = &ctx->module->functions[ctx->functionIndex];
    if (function->kind != XL6_IR_FUNCTION_USER && function->kind != XL6_IR_FUNCTION_MODULE_INIT) return 0;
    if (xl6IrLocalReadSpanAlias(ctx->module, id)) {
        if (!xl6IrLowerRemoveUnmaterializedLocalCleanup(ctx, id, node->symbol))
            xl6IrLowerDiag(ctx, id, "XLIR cannot remove read-only byte alias cleanup");
        return 1;
    }
    XL6_IrNodeId init = xl6IrLocalReadSpanInitializer(ctx->module, id);
    XL6_IrLocalStreamCall call, factory;
    const XL6_IrStorage* storage;
    bool staticView = xl6IrLocalStaticBytesData(ctx->module, init, NULL, NULL);
    if (!init || (!staticView && !xl6IrLocalBytesConcat(ctx->module, init) &&
        !xl6IrLowerLocalReadSpanProducer(ctx->module, init, &call, &storage, &factory))) return 0;

    XL6_IrTypeId type = staticView ? xl6IrTypeInternStaticBytesView(ctx->module) :
        xl6IrTypeInternCOwnedBytes(ctx->module);
    XL6_IrValueId value = XL6_IR_VALUE_INVALID;
    XL6_IrStorageKind kind = ctx->moduleTopLevel ? XL6_IR_STORAGE_GLOBAL : XL6_IR_STORAGE_LOCAL;
    if (!type || !xl6IrLowerRegisterStorage(ctx, kind, node->symbol, type, id, function->declaration)) {
        xl6IrLowerDiag(ctx, id, "XLIR cannot register local byte span storage");
        return 1;
    }
    for (size_t i = 0; i < ctx->module->cleanupActionCount; ++i) {
        XL6_IrCleanupAction* action = &ctx->module->cleanupActions[i];
        if (action->kind == XL6_IR_CLEANUP_RELEASE && action->targetSymbol == node->symbol) {
            action->type = type;
            if (staticView) action->kind = XL6_IR_CLEANUP_END_STORAGE;
        }
    }
    if (!xl6IrLowerLocalStreamReadSpan(ctx, init, &value) || !value ||
        !xl6IrLowerEmit(ctx, XL6_IR_INSTR_STORE, id, type, node->symbol, &value, 1, NULL))
        xl6IrLowerDiag(ctx, id, "XLIR cannot initialize local byte span storage");
    return 1;
}

static int xl6IrLowerLocalScalarCall(XL6_IrLowerContext* ctx, XL6_IrNodeId id, const XL6_IrNode* node,
    const XL6_IrCallSite* site, XL6_IrValueId* result)
{
    XL6_IrLocalStreamCall call, producer, factory;
    const XL6_IrStorage* storage;
    if (!site || site->receiver || !xl6IrLocalStreamCallGet(ctx->module, id, &call) || call.ownerKind)
        return 0;
    if (call.hash.symbol || call.secondSpanArgument) {
        if (!xl6IrLocalOwnerArgumentAvailable(ctx->module, &call)) return 0;
        bool nativeInput = call.ownerArguments[0].origin || xl6IrLocalChaCha20Buffer(&call);
        for (size_t p = 0; !nativeInput && p < (call.thirdSpanArgument ? 3u : 2u); ++p) {
            XL6_IrNodeId span = call.hash.symbol ? xl6IrLocalHashSpan(&call, p) : xl6IrLocalSpanInput(&call, p);
            nativeInput = span && (xl6IrLocalReadSpanStorage(ctx->module, span) ||
                xl6IrLocalStaticBytesData(ctx->module, span, NULL, NULL) || xl6IrLocalBytesConcat(ctx->module, span) ||
                xl6IrLowerLocalReadSpanProducer(ctx->module, span, &producer, &storage, &factory));
        }
        if (!nativeInput) return 0;
        *result = xl6IrLowerLocalStreamCall(ctx, id, node, &call, NULL,
            site->resultType, call.hash.symbol ? XL6_IR_RUNTIME_LOCAL_HASH : XL6_IR_RUNTIME_LOCAL_LEAF_READ, NULL);
        if (!*result) xl6IrLowerDiag(ctx, id, "XLIR cannot lower verified byte inputs");
        return 1;
    }
    if (xl6IrLocalRandomText(&call)) {
        *result = xl6IrLowerLocalStreamCall(ctx, id, node, &call, NULL,
            site->resultType, XL6_IR_RUNTIME_LOCAL_LEAF_READ, NULL);
        if (!*result) xl6IrLowerDiag(ctx, id, "XLIR cannot lower guarded random text");
        return 1;
    }
    if (xl6IrLocalReceiverlessOwnerCall(&call)) {
        if (!xl6IrLocalOwnerArgumentAvailable(ctx->module, &call)) return 0;
    } else if (!call.spanArgument ||
               (!xl6IrLocalReadSpanStorage(ctx->module, call.spanArgument) &&
                !xl6IrLocalStaticBytesData(ctx->module, call.spanArgument, NULL, NULL) &&
                !xl6IrLocalBytesConcat(ctx->module, call.spanArgument) &&
                !xl6IrLowerLocalReadSpanProducer(ctx->module, call.spanArgument, &producer, &storage, &factory))) return 0;
    XL6_IrTypeId output = call.failure ? call.native->returnType : site->resultType;
    *result = xl6IrLowerLocalStreamCall(ctx, id, node, &call, NULL,
        output, XL6_IR_RUNTIME_LOCAL_LEAF_READ, NULL);
    if (!*result) xl6IrLowerDiag(ctx, id, "XLIR cannot lower a private scalar call");
    if (call.failure) *result = XL6_IR_VALUE_INVALID;
    return 1;
}

static bool xl6IrLowerLocalStreamReceiver(XL6_IrLowerContext* ctx, const XL6_IrCallSite* site,
    const XL6_IrStorage** local, XL6_IrLocalStreamCall* factory, bool privateWorker)
{
    if (!site || !site->receiver) return false;
    const XL6_IrNode* receiver = xl6IrNodeGet(ctx->module, site->receiver);
    const XL6_IrStorage* storage = receiver && receiver->kind == XL6_IR_NODE_NAME
        ? xl6IrStorageGet(ctx->module, receiver->targetSymbol)
        : xl6IrLocalFsDirCastReceiver(ctx->module, site->receiver);
    const XL6_IrType* type = storage ? xl6IrTypeGet(&ctx->module->types, storage->type) : NULL;
    const bool named = type && (xl6IrLocalOwnerIsStream(type->kind) || xl6IrLocalOwnerIsLeaf(type->kind));
    *local = named ? storage : NULL;
    if (!named) {
        if (!xl6IrLocalTemporaryFactory(ctx->module, site->receiver, factory)) return false;
        const XL6_IrFunction* function = &ctx->module->functions[ctx->functionIndex];
        const XL6_IrNode* decl = xl6IrNodeGet(ctx->module, function->declaration);
        if (!privateWorker && function->kind != XL6_IR_FUNCTION_MODULE_INIT &&
            (function->kind != XL6_IR_FUNCTION_USER || !decl || decl->sourceKind != XL6_AST_FUNC ||
             (decl->flags & XL6_AST_FLAG_ASYNC))) return false;
    }
    return true;
}

static bool xl6IrLowerLocalRegexWrapperReceiver(XL6_IrLowerContext* ctx, const XL6_IrLocalStreamCall* call,
    const XL6_IrStorage** storage, XL6_IrLocalStreamCall* factory)
{
    XL6_IrFunctionKind kind = ctx->module->functions[ctx->functionIndex].kind;
    const bool worker = kind == XL6_IR_FUNCTION_ASYNC_WORKER || kind == XL6_IR_FUNCTION_GENERATOR_WORKER;
    if (worker && !xl6IrLocalRegexPresenceWorkerCall(ctx->module, call)) return false;
    if (!xl6IrLowerLocalStreamReceiver(ctx, call->site, storage, factory, worker)) return false;
    if (!*storage) return factory->ownerKind == XL6_IR_TYPE_LOCAL_REGEX;
    const XL6_IrType* receiver = xl6IrTypeGet(&ctx->module->types, (*storage)->type);
    return receiver && receiver->kind == XL6_IR_TYPE_LOCAL_REGEX;
}

static int xl6IrLowerLocalRegexPresence(XL6_IrLowerContext* ctx, XL6_IrNodeId id, XL6_IrTypeId type,
    XL6_IrValueId* result)
{
    XL6_IrLocalStreamCall call, factory;
    const XL6_IrStorage* storage;
    if (!xl6IrLocalRegexPresenceCall(ctx->module, id, &call) ||
        !xl6IrLowerLocalRegexWrapperReceiver(ctx, &call, &storage, &factory)) return 0;
    *result = xl6IrLowerLocalStreamCall(ctx, id, xl6IrNodeGet(ctx->module, id), &call, storage,
        type, XL6_IR_RUNTIME_LOCAL_REGEX_PRESENCE, storage ? NULL : &factory);
    if (!*result) xl6IrLowerDiag(ctx, id, "XLIR cannot lower private regex presence");
    return 1;
}

static int xl6IrLowerLocalRegexDeclaration(XL6_IrLowerContext* ctx, XL6_IrNodeId id,
    const XL6_IrNode* node)
{
    const XL6_IrFunction* function = &ctx->module->functions[ctx->functionIndex];
    if (function->kind != XL6_IR_FUNCTION_USER && function->kind != XL6_IR_FUNCTION_MODULE_INIT) return 0;
    XL6_IrNodeId init = xl6IrLocalRegexPresenceInitializer(ctx->module, id);
    const bool presence = init != 0;
    if (!presence) init = xl6IrLocalRegexOffsetsInitializer(ctx->module, id);
    XL6_IrLocalStreamCall call, factory;
    const XL6_IrStorage* storage;
    if (!init || (presence ? !xl6IrLocalRegexPresenceCall(ctx->module, init, &call) :
                             !xl6IrLocalRegexOffsetsCall(ctx->module, init, &call)) ||
        !xl6IrLowerLocalRegexWrapperReceiver(ctx, &call, &storage, &factory)) return 0;
    XL6_SymbolId receiver = storage ? storage->symbol : 0;
    XL6_IrTypeId type = presence ? xl6IrLowerFindTypeByCAbi(ctx->module, XL6_IR_C_ABI_BOOL) :
        xl6IrTypeInternLocalStream(ctx->module, xl6IrLocalRegexStorageKind(call.regexUse));
    XL6_IrStorageKind kind = ctx->moduleTopLevel ? XL6_IR_STORAGE_GLOBAL : XL6_IR_STORAGE_LOCAL;
    if (!type || !xl6IrLowerRegisterStorage(ctx, kind, node->symbol, type, id, function->declaration)) {
        xl6IrLowerDiag(ctx, id, "XLIR cannot register private regex result storage");
        return 1;
    }
    for (size_t i = 0; i < ctx->module->cleanupActionCount; ++i) {
        XL6_IrCleanupAction* action = &ctx->module->cleanupActions[i];
        if (action->kind == XL6_IR_CLEANUP_RELEASE && action->targetSymbol == node->symbol) {
            action->type = type;
            if (presence) action->kind = XL6_IR_CLEANUP_END_STORAGE;
        }
    }
    storage = receiver ? xl6IrStorageGet(ctx->module, receiver) : NULL;
    if (receiver && !storage) {
        xl6IrLowerDiag(ctx, id, "XLIR cannot recover the private regex receiver");
        return 1;
    }
    XL6_IrValueId value = xl6IrLowerLocalStreamCall(ctx, init, xl6IrNodeGet(ctx->module, init), &call, storage,
        type, presence ? XL6_IR_RUNTIME_LOCAL_REGEX_PRESENCE : XL6_IR_RUNTIME_LOCAL_REGEX_OFFSETS,
        storage ? NULL : &factory);
    if (!value || !xl6IrLowerEmit(ctx, XL6_IR_INSTR_STORE, id, type, node->symbol, &value, 1, NULL))
        xl6IrLowerDiag(ctx, id, "XLIR cannot initialize private regex result storage");
    return 1;
}

static bool xl6IrLowerLocalLinesNext(XL6_IrLowerContext* ctx, XL6_IrNodeId source,
    XL6_IrTypeId* productType, XL6_IrValueId* result)
{
    XL6_IrLocalStreamCall call, factory;
    const XL6_IrStorage* storage;
    if (!xl6IrLocalLinesNextCall(ctx->module, source, &call) ||
        !xl6IrLowerLocalStreamReceiver(ctx, call.site, &storage, &factory, false)) return false;
    const XL6_IrType* physical = storage ? xl6IrTypeGet(&ctx->module->types, storage->type) : NULL;
    if (storage ? !physical || physical->kind != XL6_IR_TYPE_LOCAL_LINES :
        factory.ownerKind != XL6_IR_TYPE_LOCAL_LINES) return false;
    const XL6_IrType* logical = xl6IrTypeGet(&ctx->module->types, call.site->resultType);
    XL6_IrTypeId fields[] = {logical->params[0], 0, logical->params[2]};
    fields[1] = xl6IrTypeInternCOwnedBytes(ctx->module);
    *productType = fields[1] ? xl6IrTypeInternTuple(ctx->module, fields, 3) : 0;
    *result = *productType ? xl6IrLowerLocalStreamCall(ctx, source, xl6IrNodeGet(ctx->module, source),
        &call, storage, *productType, XL6_IR_RUNTIME_LOCAL_LINES_NEXT, storage ? NULL : &factory) : 0;
    return true;
}

static int xl6IrLowerLocalStreamMethod(XL6_IrLowerContext* ctx, XL6_IrNodeId id,
    const XL6_IrNode* node, const XL6_IrCallSite* site, XL6_IrValueId* result)
{
    XL6_IrLocalStreamCall call, factory;
    const XL6_IrStorage* storage;
    if (!xl6IrLowerLocalStreamReceiver(ctx, site, &storage, &factory, false)) return 0;
    const bool safe = site->receiverGate == XL6_IR_CALL_RECEIVER_NULLABLE_GETTER;
    if (safe && !xl6IrLocalFsDirLoopItemStorage(ctx->module, storage)) return 0;
    if (!xl6IrLocalStreamCallGet(ctx->module, id, &call) || call.site != site ||
        (!storage && call.ownerKind != xl6IrLocalOwnerResultKind(&factory))) {
        if (!storage) return 0;
        xl6IrLowerDiag(ctx, id, "XLIR private native method has no exact target");
        return 1;
    }
    const bool sip = call.ownerKind == XL6_IR_TYPE_LOCAL_SIPHASHER;
    const bool pod = xl6IrLocalOwnerIsPod(call.ownerKind);
    if ((pod || sip || xl6IrLocalDigestKind(call.ownerKind)) &&
        !storage && !xl6IrLocalOwnerArgumentAvailable(ctx->module, &call)) return 0;
    if (xl6IrLocalOwnerTransform(&call) || xl6IrLocalRandomByteSpan(&call) || xl6IrLocalFsInfoNameBytes(&call) ||
        ((call.ownerKind == XL6_IR_TYPE_LOCAL_BUFFER || call.ownerKind == XL6_IR_TYPE_LOCAL_LINES || pod) &&
         xl6IrLocalStreamReadSpanSymbol(&call))) return 0;
    XL6_IrRuntimeOp op = xl6IrLocalOwnerIsLeaf(call.ownerKind)
        ? XL6_IR_RUNTIME_LOCAL_LEAF_READ : XL6_IR_RUNTIME_LOCAL_STREAM_CALL;
    const bool randomText = xl6IrLocalRandomText(&call);
    XL6_IrTypeId output = (randomText || sip) && site->resultType ? site->resultType :
        !sip && call.native->returnType ? call.native->returnType :
        xl6IrLowerFindTypeByCAbi(ctx->module, XL6_IR_C_ABI_BOOL);
    *result = xl6IrLowerLocalStreamCall(ctx, id, node, &call, storage,
        output, op, storage ? NULL : &factory);
    if (*result && safe && !xl6IrLowerEmit(ctx, XL6_IR_INSTR_NULLABLE_WRAP, id, site->resultType,
            0, result, 1, result)) return 1;
    if (*result && call.ownerKind == XL6_IR_TYPE_LOCAL_RANDOM && site->resultType && output != site->resultType)
        *result = xl6IrLowerEmitScalarConvert(ctx, id, output, site->resultType, *result);
    if (!*result) xl6IrLowerDiag(ctx, id, "XLIR cannot lower private native method");
    if ((call.failure && !randomText && !xl6IrLocalFsFileWrite(&call)) || !site->resultType)
        *result = XL6_IR_VALUE_INVALID;
    return 1;
}
