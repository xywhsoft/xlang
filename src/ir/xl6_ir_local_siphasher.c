/* Match the existing class wrappers before replacing the class handle with
 * private native storage. The native declarations remain the boxed ABI. */
static bool xl6IrLocalSipHasherTarget(const XL6_IrModule* module, const XL6_IrCallTarget* target,
    XL6_IrTypeId owner, bool receiver)
{
    const XL6_IrClassField* field = xl6IrResidentNativeResourceField(module, owner,
        xl6IrLocalLeafDestroy(XL6_IR_TYPE_LOCAL_SIPHASHER));
    if (!field || !xl6IrLocalRandomBridgeTargetMatches(module, target)) return false;
    return receiver ? xl6IrCallTargetNativeClassPhysicalField(module, target, 0) == field :
        target->returnType == owner && xl6IrCallTargetNativeClassResultField(module, target) == field;
}

static bool xl6IrLocalSipHasherForward(const XL6_IrModule* module, XL6_IrNodeId origin,
    XL6_IrTypeId owner, XL6_IrLocalStreamCall* forward)
{
    if (!xl6IrLocalDirectCall(module, origin, forward) || !forward->site->receiver ||
        !xl6IrLocalSipHasherTarget(module, forward->target, owner, true)) return false;
    const XL6_IrNode* self = xl6IrNodeGet(module, forward->site->receiver);
    return self && self->kind == XL6_IR_NODE_NAME && self->text && !strcmp(self->text, "self") &&
        self->storageType == owner;
}

static bool xl6IrLocalSipHasherFactory(const XL6_IrModule* module, XL6_IrLocalStreamCall* call,
    XL6_IrTypeId owner, const XL6_IrNode* decl, const XL6_IrNode* params, const XL6_IrNode* body)
{
    const XL6_IrCallTarget* target = call->target;
    if (target->parameterCount != 1) return false;
    if (target->kind == XL6_IR_CALL_TARGET_NATIVE_FACTORY) {
        if (target->runtimeBridgeOperation != XL6_IR_RUNTIME_BRIDGE_OPERATION_SIPHASHER_CREATE ||
            !xl6IrLocalSipHasherTarget(module, target, owner, false)) return false;
        call->native = target;
    } else {
        if (!decl || !(decl->flags & XL6_AST_FLAG_STDLIB_LOCAL_OWNER) ||
            !params || params->childCount != 1 || !body || body->kind != XL6_IR_NODE_BLOCK ||
            body->childCount != 2) return false;
        const XL6_IrNode* key = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, params, 0));
        const XL6_IrNode* condition;
        if (!xl6IrLocalThrowGuard(module, xl6IrNodeGet(module, xl6IrLocalStreamChild(module, body, 0)),
            "ValueError", &condition, &call->failure, &call->message)) return false;
        const XL6_IrNode* length = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, condition, 0));
        const XL6_IrType* lengthType = length ? xl6IrTypeGet(&module->types, length->storageType) : NULL;
        if (!lengthType || lengthType->cAbi != XL6_IR_C_ABI_I64 ||
            !xl6IrLocalSipHashKeyCheck(module, condition, key, length->storageType)) return false;
        const XL6_IrNode* returned = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, body, 1));
        XL6_IrLocalStreamCall native;
        if (!returned || returned->sourceKind != XL6_AST_RETURN || returned->childCount != 1 ||
            !xl6IrLocalDirectCall(module, xl6IrLocalStreamChild(module, returned, 0), &native) ||
            native.site->receiver || native.site->argumentCount != 1 ||
            native.target->runtimeBridgeOperation != XL6_IR_RUNTIME_BRIDGE_OPERATION_SIPHASHER_CREATE ||
            !xl6IrLocalSipHasherTarget(module, native.target, owner, false) ||
            !xl6IrLocalHashParameter(module, xl6IrLocalPositionalArgument(module, native.site, 0), key)) return false;
        call->native = native.target;
    }
    return xl6IrLocalSpanArgument(module, call, 0);
}

static XL6_IrNodeId xl6IrLocalSipHasherUpdate(const XL6_IrModule* module, XL6_IrLocalStreamCall* call,
    const XL6_IrNode* params, const XL6_IrNode* body)
{
    if (body->childCount != 2 || params->childCount != 2 || call->site->resultType ||
        call->target->parameterCount != 3) return 0;
    const XL6_IrNode* limit = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, params, 1));
    const XL6_IrNode* condition;
    if (!xl6IrLocalThrowGuard(module, xl6IrNodeGet(module, xl6IrLocalStreamChild(module, body, 0)),
        "RangeError", &condition, &call->failure, &call->message) ||
        !xl6IrLocalRangeBelow(module, condition, limit, call->target->parameterTypes[2], 1, 1) ||
        !xl6IrLocalThrowGuard(module, xl6IrNodeGet(module, xl6IrLocalStreamChild(module, body, 1)),
        "RangeError", &condition, &call->sipUpdateFailure, &call->sipUpdateMessage) ||
        !condition || condition->kind != XL6_IR_NODE_UNARY || condition->opcode != XL6_IR_OPCODE_NOT ||
        condition->childCount != 1 || condition->compoundOperatorSymbol ||
        condition->operatorErrorAbi != XL6_IR_ERROR_ABI_NO_RAISE) return 0;
    return xl6IrLocalStreamChild(module, condition, 0);
}

static bool xl6IrLocalSipHasherUpdateArguments(const XL6_IrModule* module, XL6_IrLocalStreamCall* call,
    const XL6_IrLocalStreamCall* forward, const XL6_IrNode* params)
{
    const XL6_IrRuntimeBridgeOperation op = forward->target->runtimeBridgeOperation;
    const XL6_IrNode* data = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, params, 0));
    const XL6_IrNode* limit = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, params, 1));
    const bool raw = op == XL6_IR_RUNTIME_BRIDGE_OPERATION_SIPHASHER_UPDATE_RAW;
    const bool text = op == XL6_IR_RUNTIME_BRIDGE_OPERATION_SIPHASHER_UPDATE_STRING;
    const size_t last = (raw || text) ? 2 : 1;
    XL6_IrNodeId source = xl6IrLocalPositionalArgument(module, forward->site, 0);
    if (op < XL6_IR_RUNTIME_BRIDGE_OPERATION_SIPHASHER_UPDATE_STRING ||
        op > XL6_IR_RUNTIME_BRIDGE_OPERATION_SIPHASHER_UPDATE_RAW ||
        forward->site->argumentCount != last + 1 ||
        !xl6IrLocalHashParameter(module, xl6IrLocalPositionalArgument(module, forward->site, last), limit)) return false;
    if (!raw && !xl6IrLocalHashParameter(module, source, data)) return false;
    if (text) {
        XL6_IrLocalStreamCall length;
        if (!xl6IrLocalDirectCall(module, xl6IrLocalPositionalArgument(module, forward->site, 1), &length) ||
            length.site->receiver || length.site->argumentCount != 1 ||
            length.target->runtimeBridge != XL6_IR_RUNTIME_BRIDGE_STRING_BYTE_LEN ||
            !xl6IrRuntimeStringBridgeTargetMatches(module, length.target) ||
            !xl6IrLocalHashParameter(module, xl6IrLocalPositionalArgument(module, length.site, 0), data)) return false;
    }
    if (raw) {
        XL6_IrNodeId size = xl6IrLocalHashCast(module, xl6IrLocalPositionalArgument(module, forward->site, 1), "c_size");
        return xl6IrLocalHashBufferObserver(module, source, data, "xl6BufferDataV1") &&
            xl6IrLocalHashBufferObserver(module, size, data, "xl6BufferLengthV1") &&
            xl6IrLocalBindOwnerArgument(module, call, 1, XL6_IR_TYPE_LOCAL_BUFFER);
    }
    return text || xl6IrLocalSpanArgument(module, call, 1);
}

static bool xl6IrLocalSipHasherCall(const XL6_IrModule* module, XL6_IrLocalStreamCall* call, XL6_IrTypeId owner)
{
    const XL6_IrCallTarget* target = call->target;
    const bool receiver = call->site->receiver != 0;
    if (call->site->resultType != target->returnType || !target->parameterTypes || !target->parameterAbis ||
        target->parameterCount != call->site->argumentCount + receiver ||
        !xl6IrLocalReadSpanSyncContext(module, call->site->origin)) return false;
    const XL6_IrNode* decl = xl6IrNodeGet(module, target->declaration);
    const XL6_IrNode* params = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, decl, 1));
    const XL6_IrNode* body = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, decl, 3));
    if (!receiver) return xl6IrLocalSipHasherFactory(module, call, owner, decl, params, body);
    if (target->kind != XL6_IR_CALL_TARGET_INTERNAL || !decl || decl->declarationOwnerType != owner ||
        !params || !body || body->kind != XL6_IR_NODE_BLOCK) return false;

    XL6_IrLocalStreamCall forward;
    if (body->childCount == 2) {
        XL6_IrNodeId origin = xl6IrLocalSipHasherUpdate(module, call, params, body);
        if (!origin || !xl6IrLocalSipHasherForward(module, origin, owner, &forward)) return false;
        call->native = forward.target;
        if (!xl6IrLocalSipHasherUpdateArguments(module, call, &forward, params)) return false;
    } else {
        const XL6_IrNode* stmt = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, body, 0));
        if (body->childCount != 1 || params->childCount || target->parameterCount != 1 ||
            !stmt || stmt->childCount != 1) return false;
        XL6_IrNodeId origin = xl6IrLocalStreamChild(module, stmt, 0);
        XL6_IrRuntimeBridgeOperation expected = XL6_IR_RUNTIME_BRIDGE_OPERATION_NONE;
        if (!target->returnType) {
            if (stmt->sourceKind != XL6_AST_EXPR_STMT) return false;
            expected = XL6_IR_RUNTIME_BRIDGE_OPERATION_SIPHASHER_RESET;
        } else if (stmt->sourceKind != XL6_AST_RETURN) return false;
        else if (target->returnType == owner) {
            XL6_IrLocalStreamCall adoption;
            if (!xl6IrLocalDirectCall(module, origin, &adoption) || adoption.site->receiver ||
                adoption.site->argumentCount != 1 ||
                adoption.target->runtimeBridgeOperation != XL6_IR_RUNTIME_BRIDGE_OPERATION_SIPHASHER_ADOPT ||
                !xl6IrLocalSipHasherTarget(module, adoption.target, owner, false)) return false;
            origin = xl6IrLocalHashCast(module, xl6IrLocalPositionalArgument(module, adoption.site, 0), "point");
            expected = XL6_IR_RUNTIME_BRIDGE_OPERATION_SIPHASHER_CLONE;
        } else {
            const XL6_IrType* output = xl6IrTypeGet(&module->types, target->returnType);
            if (!output || output->cAbi != XL6_IR_C_ABI_U64) return false;
            origin = xl6IrLocalHashCast(module, origin, "uint64");
        }
        if (!origin || !xl6IrLocalSipHasherForward(module, origin, owner, &forward) ||
            forward.site->argumentCount) return false;
        const XL6_IrRuntimeBridgeOperation op = forward.target->runtimeBridgeOperation;
        if (expected == XL6_IR_RUNTIME_BRIDGE_OPERATION_NONE ?
            (op != XL6_IR_RUNTIME_BRIDGE_OPERATION_SIPHASHER_DIGEST &&
             op != XL6_IR_RUNTIME_BRIDGE_OPERATION_SIPHASHER_INPUT_BYTES) : op != expected) return false;
    }
    call->native = forward.target;
    return true;
}
