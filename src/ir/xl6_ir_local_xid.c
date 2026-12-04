/* The private form only admits values produced by the verified XRT
 * bridges. Match the exact observers before removing nominal boxing. */
static const XL6_IrCallTarget* xl6IrLocalXidMethodTarget(const XL6_IrModule* module,
    const XL6_IrCallTarget* method, XL6_IrTypeId owner)
{
    if (!method || method->kind != XL6_IR_CALL_TARGET_INTERNAL ||
        (method->parameterCount != 1 && method->parameterCount != 2) || !method->parameterTypes ||
        method->parameterTypes[0] != owner) return NULL;
    const XL6_IrNode* decl = xl6IrNodeGet(module, method->declaration);
    const XL6_IrNode* params = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, decl, 1));
    const XL6_IrNode* body = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, decl, 3));
    const XL6_IrNode* ret = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, body, 0));
    if (!decl || decl->declarationOwnerType != owner || !params ||
        params->childCount + 1 != method->parameterCount ||
        !body || body->kind != XL6_IR_NODE_BLOCK || body->childCount != 1 ||
        !ret || ret->sourceKind != XL6_AST_RETURN || ret->childCount != 1) return NULL;
    XL6_IrLocalStreamCall native;
    if (!xl6IrLocalDirectCall(module, xl6IrLocalStreamChild(module, ret, 0), &native) || native.site->receiver ||
        native.target->runtimeBridge < XL6_IR_RUNTIME_BRIDGE_XID_TO_STRING ||
        native.target->runtimeBridge > XL6_IR_RUNTIME_BRIDGE_XID_IS_ZERO ||
        !xl6IrRuntimeXidBridgeTargetMatches(module, native.target) ||
        native.target->parameterCount != method->parameterCount ||
        native.site->argumentCount != method->parameterCount ||
        native.target->returnType != method->returnType || native.site->resultType != method->returnType)
        return NULL;
    const XL6_IrNode* self = xl6IrNodeGet(module, xl6IrLocalPositionalArgument(module, native.site, 0));
    if (!self || self->kind != XL6_IR_NODE_NAME || self->storageType != owner ||
        !self->text || strcmp(self->text, "self") || native.target->parameterTypes[0] != owner) return NULL;
    if (params->childCount) {
        const XL6_IrNode* other = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, params, 0));
        if (method->parameterTypes[1] != owner || native.target->parameterTypes[1] != owner ||
            !xl6IrLocalHashParameter(module, xl6IrLocalPositionalArgument(module, native.site, 1), other)) return NULL;
    }
    return native.target;
}

static bool xl6IrLocalXidCall(const XL6_IrModule* module, XL6_IrLocalStreamCall* call, XL6_IrTypeId owner)
{
    const XL6_IrCallTarget* target = call->target;
    const size_t receiver = call->site->receiver != 0;
    if (call->site->resultType != target->returnType ||
        call->site->argumentCount + receiver != target->parameterCount ||
        !xl6IrLocalReadSpanSyncContext(module, call->site->origin)) return false;
    if (receiver) {
        call->native = xl6IrLocalXidMethodTarget(module, target, owner);
        return call->native && (target->parameterCount == 1 ||
            xl6IrLocalBindOwnerArgument(module, call, 1, XL6_IR_TYPE_LOCAL_XID));
    }
    if ((target->runtimeBridge != XL6_IR_RUNTIME_BRIDGE_XID_MAKE &&
         target->runtimeBridge != XL6_IR_RUNTIME_BRIDGE_XID_PARSE &&
         target->runtimeBridge != XL6_IR_RUNTIME_BRIDGE_XID_FROM_BYTES) ||
        !xl6IrRuntimeXidBridgeTargetMatches(module, target)) return false;
    call->native = target;
    return target->runtimeBridge != XL6_IR_RUNTIME_BRIDGE_XID_FROM_BYTES ||
        xl6IrLocalSpanArgument(module, call, 0);
}

XL6_IrLocalXidSyntax xl6IrLocalXidSyntaxGet(const XL6_IrModule* module, XL6_IrNodeId origin,
    XL6_IrNodeId operands[2])
{
    const XL6_IrNode* node = xl6IrNodeGet(module, origin);
    if (!node || !xl6IrLocalReadSpanSyncContext(module, origin)) return XL6_IR_LOCAL_XID_SYNTAX_NONE;
    if (node->kind == XL6_IR_NODE_BINARY && node->sourceKind == XL6_AST_BINARY &&
        node->opcode == XL6_IR_OPCODE_NE && node->operatorErrorAbi == XL6_IR_ERROR_ABI_NO_RAISE &&
        node->callKind == XL6_SEM_CALL_NONE && !node->compoundOperatorSymbol && node->childCount == 2 &&
        xl6IrFindCanonicalBoolType(module) == node->storageType) {
        operands[0] = xl6IrLocalStreamChild(module, node, 0);
        operands[1] = xl6IrLocalStreamChild(module, node, 1);
        const XL6_IrNode* left = xl6IrNodeGet(module, operands[0]);
        const XL6_IrNode* right = xl6IrNodeGet(module, operands[1]);
        if (left && right && left->storageType == right->storageType &&
            xl6IrLocalStreamClass(module, left->storageType) == XL6_IR_TYPE_LOCAL_XID)
            return XL6_IR_LOCAL_XID_SYNTAX_NOT_EQUAL;
    }
    const XL6_IrIntrinsicCall* intrinsic = xl6IrIntrinsicCallGet(module, origin);
    if (!intrinsic || intrinsic->kind != XL6_IR_INTRINSIC_STRING_CONVERT ||
        intrinsic->admission != XL6_IR_INTRINSIC_ADMISSION_VERIFIED ||
        intrinsic->stringConversionAbi != XL6_IR_STRING_CONVERSION_CLASS_PROTOCOL_CALL ||
        intrinsic->operandCount != 1 || intrinsic->firstOperand >= module->intrinsicOperandCount ||
        intrinsic->resultType != node->storageType) return XL6_IR_LOCAL_XID_SYNTAX_NONE;
    const XL6_IrIntrinsicOperand* binding = &module->intrinsicOperands[intrinsic->firstOperand];
    const XL6_IrNode* value = xl6IrNodeGet(module, binding->expression);
    if (!value || value->storageType != intrinsic->stringClassType ||
        xl6IrLocalStreamClass(module, value->storageType) != XL6_IR_TYPE_LOCAL_XID) return XL6_IR_LOCAL_XID_SYNTAX_NONE;
    const XL6_IrClassLayout* layout = xl6IrBuildClassLayoutByType(module, value->storageType);
    const XL6_IrCallTarget* method = layout ? xl6IrCallTargetGet(module, layout->stringTarget) : NULL;
    const XL6_IrCallTarget* target = xl6IrLocalXidMethodTarget(module, method, value->storageType);
    if (!target || target->runtimeBridge != XL6_IR_RUNTIME_BRIDGE_XID_TO_STRING ||
        target->returnType != intrinsic->resultType) return XL6_IR_LOCAL_XID_SYNTAX_NONE;
    operands[0] = binding->expression;
    return XL6_IR_LOCAL_XID_SYNTAX_TEXT;
}
