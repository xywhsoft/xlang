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

/* Verify the wrapper, including the exact catch predicate and rethrow.
 * The local carrier keeps errors outside the nullable result. */
static bool xl6IrLocalXidFormatCatch(const XL6_IrModule* module, const XL6_IrNode* clause)
{
    const XL6_IrNode* binding = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, clause, 0));
    const XL6_IrNode* body = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, clause, 1));
    const XL6_IrNode* branch = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, body, 0));
    const XL6_IrNode* rethrow = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, body, 1));
    if (!clause || clause->sourceKind != XL6_AST_CATCH || clause->childCount != 2 ||
        !binding || !binding->symbol || !body || body->kind != XL6_IR_NODE_BLOCK || body->childCount != 2 ||
        !branch || branch->sourceKind != XL6_AST_IF || branch->childCount != 4 ||
        !rethrow || rethrow->sourceKind != XL6_AST_THROW || rethrow->childCount) return false;
    const XL6_IrNode* other = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, branch, 2));
    const XL6_IrNode* otherwise = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, branch, 3));
    const XL6_IrNode* check = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, branch, 0));
    const XL6_IrNode* onMatch = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, branch, 1));
    const XL6_IrNode* ret = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, onMatch, 0));
    const XL6_IrNode* absent = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, ret, 0));
    if (!other || other->childCount || !otherwise || otherwise->childCount ||
        !onMatch || onMatch->kind != XL6_IR_NODE_BLOCK || onMatch->childCount != 1 ||
        !ret || ret->sourceKind != XL6_AST_RETURN || ret->childCount != 1 ||
        !absent || absent->sourceKind != XL6_AST_NULL || absent->childCount ||
        !check || check->kind != XL6_IR_NODE_BINARY || check->opcode != XL6_IR_OPCODE_EQ ||
        check->callKind != XL6_SEM_CALL_NONE || check->compoundOperatorSymbol || check->childCount != 2) return false;
    const XL6_IrNode* member = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, check, 0));
    const XL6_IrNode* error = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, member, 0));
    const XL6_IrNode* kind = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, check, 1));
    return member && member->kind == XL6_IR_NODE_MEMBER && member->memberAbi == XL6_IR_MEMBER_ABI_ERROR_KIND_COPY &&
        member->childCount == 1 && error && error->kind == XL6_IR_NODE_NAME && error->targetSymbol == binding->symbol &&
        kind && kind->sourceKind == XL6_AST_STRING && kind->literalDecoded && kind->literalSize == 10 &&
        !memcmp(kind->literalData, "ValueError", 10);
}

static bool xl6IrLocalXidTryParseCall(const XL6_IrModule* module, XL6_IrLocalStreamCall* call, XL6_IrTypeId owner)
{
    const XL6_IrType* result = xl6IrTypeGet(&module->types, owner);
    const XL6_IrCallTarget* target = call->target;
    const XL6_IrNode* decl = xl6IrNodeGet(module, target->declaration);
    if (call->site->receiver || call->site->argumentCount != 1 || target->parameterCount != 1 ||
        target->kind != XL6_IR_CALL_TARGET_INTERNAL || target->returnType != owner || !target->parameterTypes ||
        !decl || !(decl->flags & XL6_AST_FLAG_STDLIB_LOCAL_OWNER) ||
        !xl6IrLocalReadSpanSyncContext(module, call->site->origin)) return false;
    const XL6_IrNode* params = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, decl, 1));
    const XL6_IrNode* param = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, params, 0));
    const XL6_IrNode* body = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, decl, 3));
    const XL6_IrNode* attempt = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, body, 0));
    if (!params || params->childCount != 1 || !param || param->storageType != target->parameterTypes[0] ||
        !body || body->kind != XL6_IR_NODE_BLOCK || body->childCount != 1 ||
        !attempt || attempt->sourceKind != XL6_AST_TRY || attempt->childCount != 3) return false;
    const XL6_IrNode* first = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, attempt, 0));
    const XL6_IrNode* ret = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, first, 0));
    const XL6_IrNode* handlers = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, attempt, 1));
    const XL6_IrNode* last = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, attempt, 2));
    if (!first || first->kind != XL6_IR_NODE_BLOCK || first->childCount != 1 ||
        !ret || ret->sourceKind != XL6_AST_RETURN || ret->childCount != 1 ||
        !handlers || handlers->childCount != 1 || !last || last->childCount ||
        !xl6IrLocalXidFormatCatch(module, xl6IrNodeGet(module, xl6IrLocalStreamChild(module, handlers, 0))))
        return false;
    XL6_IrLocalStreamCall parse;
    if (!xl6IrLocalDirectCall(module, xl6IrLocalStreamChild(module, ret, 0), &parse) || parse.site->receiver ||
        parse.site->argumentCount != 1 || parse.site->resultType != result->params[0] ||
        parse.target->runtimeBridge != XL6_IR_RUNTIME_BRIDGE_XID_PARSE ||
        !xl6IrRuntimeXidBridgeTargetMatches(module, parse.target) ||
        !xl6IrLocalHashParameter(module, xl6IrLocalPositionalArgument(module, parse.site, 0), param)) return false;
    call->native = parse.target;
    return true;
}

bool xl6IrLocalXidRefinedName(const XL6_IrModule* module, XL6_IrNodeId origin)
{
    const XL6_IrNode* name = xl6IrNodeGet(module, origin);
    if (!name || name->kind != XL6_IR_NODE_NAME || name->implicitNameAbi != XL6_IR_IMPLICIT_NAME_NONE ||
        !name->targetSymbol || xl6IrLocalStreamClass(module, name->storageType) != XL6_IR_TYPE_LOCAL_XID_OPTIONAL)
        return false;
    const XL6_IrType* type = xl6IrTypeGet(&module->types, name->storageType);
    return name->type == type->params[0];
}

/* Exact nominal coalescing requires an optional left and a right which
 * supplies the resolved result directly, including a literal absence. */
XL6_IrTypeKind xl6IrLocalXidCoalesceKind(const XL6_IrModule* module, XL6_IrNodeId origin,
    XL6_IrNodeId inputs[2])
{
    const XL6_IrNode* node = xl6IrNodeGet(module, origin);
    if (!node || node->kind != XL6_IR_NODE_BINARY || node->sourceKind != XL6_AST_BINARY ||
        node->opcode != XL6_IR_OPCODE_NULL_COALESCE || node->childCount != 2 ||
        node->callKind != XL6_SEM_CALL_NONE || node->compoundOperatorSymbol ||
        !xl6IrLocalReadSpanSyncContext(module, origin)) return XL6_IR_TYPE_INVALID;
    inputs[0] = xl6IrLocalStreamChild(module, node, 0);
    inputs[1] = xl6IrLocalStreamChild(module, node, 1);
    const XL6_IrNode* left = xl6IrNodeGet(module, inputs[0]);
    const XL6_IrNode* right = xl6IrNodeGet(module, inputs[1]);
    if (!left || !right) return XL6_IR_TYPE_INVALID;
    if (left->sourceKind == XL6_AST_NULL && !left->childCount && right->type == node->storageType) {
        const XL6_IrTypeKind kind = xl6IrLocalStreamClass(module, node->storageType);
        return kind == XL6_IR_TYPE_LOCAL_XID || kind == XL6_IR_TYPE_LOCAL_XID_OPTIONAL ? kind : XL6_IR_TYPE_INVALID;
    }
    if (left->type != left->storageType ||
        xl6IrLocalStreamClass(module, left->storageType) != XL6_IR_TYPE_LOCAL_XID_OPTIONAL)
        return XL6_IR_TYPE_INVALID;
    if (node->storageType == left->storageType &&
        (right->type == left->storageType || (right->sourceKind == XL6_AST_NULL && !right->childCount)))
        return XL6_IR_TYPE_LOCAL_XID_OPTIONAL;
    const XL6_IrType* optional = xl6IrTypeGet(&module->types, left->storageType);
    return node->storageType == optional->params[0] && right->type == node->storageType ?
        XL6_IR_TYPE_LOCAL_XID : XL6_IR_TYPE_INVALID;
}

XL6_IrNodeId xl6IrLocalXidCheckedCastOperand(const XL6_IrModule* module, XL6_IrNodeId origin)
{
    const XL6_IrNode* node = xl6IrNodeGet(module, origin);
    if (!node || node->kind != XL6_IR_NODE_BINARY || node->sourceKind != XL6_AST_TYPE_AS ||
        node->childCount != 2 || node->castAbi != XL6_IR_CAST_NULLABLE_NOMINAL_TO_NOMINAL_CHECKED ||
        node->castErrorAbi != XL6_IR_ERROR_ABI_MAY_RAISE || !xl6IrLocalReadSpanSyncContext(module, origin))
        return 0;
    const XL6_IrNodeId operand = xl6IrLocalStreamChild(module, node, 0);
    const XL6_IrNode* source = xl6IrNodeGet(module, operand);
    const XL6_IrNode* target = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, node, 1));
    if (!source || !target || target->storageType != node->storageType ||
        xl6IrLocalStreamClass(module, source->storageType) != XL6_IR_TYPE_LOCAL_XID_OPTIONAL) return 0;
    const XL6_IrType* optional = xl6IrTypeGet(&module->types, source->storageType);
    return optional->params[0] == node->storageType ? operand : 0;
}

/* Only an exact Xid is known to pass the nominal try-cast. For a
 * declaration, use the canonical initialization record and its exact TypeId. */
XL6_IrLocalXidSyntax xl6IrLocalXidOptionalSyntaxGet(const XL6_IrModule* module, XL6_IrNodeId origin,
    XL6_IrNodeId* operand)
{
    const XL6_IrNode* node = xl6IrNodeGet(module, origin);
    if (!node || xl6IrLocalStreamClass(module, node->storageType) != XL6_IR_TYPE_LOCAL_XID_OPTIONAL ||
        !xl6IrLocalReadSpanSyncContext(module, origin)) return XL6_IR_LOCAL_XID_SYNTAX_NONE;

    const XL6_IrType* nullable = xl6IrTypeGet(&module->types, node->storageType);
    XL6_IrNodeId input;
    if (node->kind == XL6_IR_NODE_VALUE_DECL) {
        const XL6_IrValueInitializer* init = xl6IrValueInitializerGet(module, origin);
        if (!init || init->type != node->storageType || init->errorAbi != XL6_IR_ERROR_ABI_NO_RAISE ||
            init->runtimeOp != XL6_IR_RUNTIME_NONE || init->scalarConversionAbi != XL6_IR_SCALAR_CONVERSION_INVALID)
            return XL6_IR_LOCAL_XID_SYNTAX_NONE;
        if (init->abi == XL6_IR_INITIALIZER_XVALUE_NULL && !init->expression) {
            *operand = 0;
            return XL6_IR_LOCAL_XID_SYNTAX_EMPTY;
        }
        if (init->abi != XL6_IR_INITIALIZER_EXPLICIT) return XL6_IR_LOCAL_XID_SYNTAX_NONE;
        input = init->expression;
    } else {
        if (node->kind != XL6_IR_NODE_BINARY || node->sourceKind != XL6_AST_TYPE_AS || node->childCount != 2 ||
            node->castErrorAbi != XL6_IR_ERROR_ABI_NO_RAISE ||
            (node->castAbi != XL6_IR_CAST_XVALUE_TO_NULLABLE_NOMINAL_TRY &&
             node->castAbi != XL6_IR_CAST_NULL_TO_NULLABLE)) return XL6_IR_LOCAL_XID_SYNTAX_NONE;
        const XL6_IrNode* target = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, node, 1));
        if (!target || target->storageType != node->storageType) return XL6_IR_LOCAL_XID_SYNTAX_NONE;
        input = xl6IrLocalStreamChild(module, node, 0);
    }

    const XL6_IrNode* value = xl6IrNodeGet(module, input);
    if (!value) return XL6_IR_LOCAL_XID_SYNTAX_NONE;
    if (value->sourceKind == XL6_AST_NULL && !value->childCount &&
        (node->kind == XL6_IR_NODE_VALUE_DECL || node->castAbi == XL6_IR_CAST_NULL_TO_NULLABLE)) {
        *operand = 0;
        return XL6_IR_LOCAL_XID_SYNTAX_EMPTY;
    }
    if (xl6IrNodeMaterializedValueType(module, value) != nullable->params[0] ||
        (node->kind != XL6_IR_NODE_VALUE_DECL && node->castAbi != XL6_IR_CAST_XVALUE_TO_NULLABLE_NOMINAL_TRY))
        return XL6_IR_LOCAL_XID_SYNTAX_NONE;
    *operand = input;
    return XL6_IR_LOCAL_XID_SYNTAX_WRAP;
}

static bool xl6IrLocalXidLiteralNull(const XL6_IrNode* node)
{
    return node && node->sourceKind == XL6_AST_NULL && !node->childCount;
}

XL6_IrNodeId xl6IrLocalXidAliasOperand(const XL6_IrModule* module, XL6_IrNodeId origin)
{
    const XL6_IrNode* node = xl6IrNodeGet(module, origin);
    if (!node || node->kind != XL6_IR_NODE_VALUE_DECL) return 0;
    const XL6_IrTypeKind kind = xl6IrLocalStreamClass(module, node->storageType);
    if (kind != XL6_IR_TYPE_LOCAL_XID && kind != XL6_IR_TYPE_LOCAL_XID_OPTIONAL) return 0;
    const XL6_IrValueInitializer* init = xl6IrValueInitializerGet(module, origin);
    if (!init || init->type != node->storageType || init->abi != XL6_IR_INITIALIZER_EXPLICIT ||
        init->errorAbi != XL6_IR_ERROR_ABI_NO_RAISE || init->runtimeOp != XL6_IR_RUNTIME_NONE ||
        init->scalarConversionAbi != XL6_IR_SCALAR_CONVERSION_INVALID) return 0;
    const XL6_IrNode* value = xl6IrNodeGet(module, init->expression);
    return value && value->kind == XL6_IR_NODE_NAME &&
        xl6IrNodeMaterializedValueType(module, value) == init->type ? init->expression : 0;
}

XL6_IrTypeKind xl6IrLocalXidConditionalKind(const XL6_IrModule* module, XL6_IrNodeId origin,
    XL6_IrNodeId arms[2], XL6_IrTypeKind kinds[2])
{
    const XL6_IrNode* node = xl6IrNodeGet(module, origin);
    if (!node || node->kind != XL6_IR_NODE_CONDITIONAL || node->sourceKind != XL6_AST_CONDITIONAL ||
        node->childCount != 3 || !xl6IrLocalReadSpanSyncContext(module, origin)) return XL6_IR_TYPE_INVALID;
    arms[0] = xl6IrLocalStreamChild(module, node, 1);
    arms[1] = xl6IrLocalStreamChild(module, node, 2);
    const XL6_IrNode* values[2] = {xl6IrNodeGet(module, arms[0]), xl6IrNodeGet(module, arms[1])};
    if (!values[0] || !values[1]) return XL6_IR_TYPE_INVALID;
    XL6_IrTypeId result = node->storageType;
    XL6_IrTypeKind kind = xl6IrLocalStreamClass(module, result);
    if (kind != XL6_IR_TYPE_LOCAL_XID && kind != XL6_IR_TYPE_LOCAL_XID_OPTIONAL) {
        /* A conditional of two null literals receives its nullable type
         * from its exact variable initializer. It still evaluates the condition. */
        const XL6_IrValueInitializer* init = xl6IrValueInitializerGet(module, node->parent);
        if (!init || init->expression != origin || init->abi != XL6_IR_INITIALIZER_EXPLICIT ||
            init->runtimeOp != XL6_IR_RUNTIME_NONE || init->errorAbi != XL6_IR_ERROR_ABI_NO_RAISE ||
            init->scalarConversionAbi != XL6_IR_SCALAR_CONVERSION_INVALID || !xl6IrLocalXidLiteralNull(values[0]) || !xl6IrLocalXidLiteralNull(values[1]) ||
            xl6IrLocalStreamClass(module, init->type) != XL6_IR_TYPE_LOCAL_XID_OPTIONAL)
            return XL6_IR_TYPE_INVALID;
        result = init->type;
        kind = XL6_IR_TYPE_LOCAL_XID_OPTIONAL;
    }
    const XL6_IrTypeId element = kind == XL6_IR_TYPE_LOCAL_XID_OPTIONAL ?
        xl6IrTypeGet(&module->types, result)->params[0] : result;
    for (size_t i = 0; i < 2; ++i) {
        const XL6_IrTypeId observed = xl6IrNodeMaterializedValueType(module, values[i]);
        if (observed == result) kinds[i] = kind;
        else if (observed == element) kinds[i] = XL6_IR_TYPE_LOCAL_XID;
        else if (kind == XL6_IR_TYPE_LOCAL_XID_OPTIONAL && xl6IrLocalXidLiteralNull(values[i]))
            kinds[i] = XL6_IR_TYPE_INVALID;
        else return XL6_IR_TYPE_INVALID;
    }
    return kind;
}

static XL6_IrLocalXidSyntax xl6IrLocalXidConditionalArmSyntax(const XL6_IrModule* module, XL6_IrNodeId origin)
{
    const XL6_IrNode* node = xl6IrNodeGet(module, origin);
    XL6_IrNodeId arms[2];
    XL6_IrTypeKind kinds[2];
    if (!node || xl6IrLocalXidConditionalKind(module, node->parent, arms, kinds) != XL6_IR_TYPE_LOCAL_XID_OPTIONAL)
        return XL6_IR_LOCAL_XID_SYNTAX_NONE;
    for (size_t i = 0; i < 2; ++i) {
        if (arms[i] != origin) continue;
        if (kinds[i] == XL6_IR_TYPE_LOCAL_XID) return XL6_IR_LOCAL_XID_SYNTAX_WRAP;
        if (!kinds[i]) return XL6_IR_LOCAL_XID_SYNTAX_EMPTY;
    }
    return XL6_IR_LOCAL_XID_SYNTAX_NONE;
}

XL6_IrLocalXidSyntax xl6IrLocalXidSyntaxGet(const XL6_IrModule* module, XL6_IrNodeId origin,
    XL6_IrNodeId operands[2])
{
    const XL6_IrNode* node = xl6IrNodeGet(module, origin);
    if (!node || !xl6IrLocalReadSpanSyncContext(module, origin)) return XL6_IR_LOCAL_XID_SYNTAX_NONE;
    if (xl6IrLocalXidRefinedName(module, origin)) {
        operands[0] = origin;
        return XL6_IR_LOCAL_XID_SYNTAX_UNWRAP;
    }
    if (node->kind == XL6_IR_NODE_BINARY && node->callKind == XL6_SEM_CALL_NONE &&
        !node->compoundOperatorSymbol && node->childCount == 2 && xl6IrFindCanonicalBoolType(module) == node->storageType) {
        operands[0] = xl6IrLocalStreamChild(module, node, 0);
        operands[1] = xl6IrLocalStreamChild(module, node, 1);
        const XL6_IrNode* left = xl6IrNodeGet(module, operands[0]);
        const XL6_IrNode* right = xl6IrNodeGet(module, operands[1]);
        if (left && right && node->sourceKind == XL6_AST_TYPE_IS &&
            xl6IrLocalStreamClass(module, left->storageType) == XL6_IR_TYPE_LOCAL_XID_OPTIONAL) {
            const XL6_IrType* optional = xl6IrTypeGet(&module->types, left->storageType);
            if (right->sourceKind == XL6_AST_TYPE && right->storageType == optional->params[0])
                return XL6_IR_LOCAL_XID_SYNTAX_IS_PRESENT;
        }
        if (left && right && node->sourceKind == XL6_AST_BINARY &&
            (node->opcode == XL6_IR_OPCODE_EQ || node->opcode == XL6_IR_OPCODE_NE) &&
            node->operatorErrorAbi == XL6_IR_ERROR_ABI_NO_RAISE) {
            const bool leftNull = left->sourceKind == XL6_AST_NULL && !left->childCount;
            const bool rightNull = right->sourceKind == XL6_AST_NULL && !right->childCount;
            if (leftNull != rightNull &&
                xl6IrLocalStreamClass(module, (leftNull ? right : left)->storageType) == XL6_IR_TYPE_LOCAL_XID_OPTIONAL) {
                if (leftNull) operands[0] = operands[1];
                return node->opcode == XL6_IR_OPCODE_EQ ? XL6_IR_LOCAL_XID_SYNTAX_IS_NULL : XL6_IR_LOCAL_XID_SYNTAX_IS_PRESENT;
            }
            if (left->type == left->storageType && left->type == right->type && right->type == right->storageType &&
                xl6IrLocalStreamClass(module, left->type) == XL6_IR_TYPE_LOCAL_XID_OPTIONAL)
                return node->opcode == XL6_IR_OPCODE_EQ ?
                    XL6_IR_LOCAL_XID_SYNTAX_OPTIONAL_EQUAL : XL6_IR_LOCAL_XID_SYNTAX_OPTIONAL_NOT_EQUAL;
            if (node->opcode == XL6_IR_OPCODE_NE && left->type == right->type &&
                xl6IrLocalStreamClass(module, left->type) == XL6_IR_TYPE_LOCAL_XID)
                return XL6_IR_LOCAL_XID_SYNTAX_NOT_EQUAL;
        }
    }
    const XL6_IrIntrinsicCall* intrinsic = xl6IrIntrinsicCallGet(module, origin);
    if (!intrinsic || intrinsic->kind != XL6_IR_INTRINSIC_STRING_CONVERT ||
        intrinsic->admission != XL6_IR_INTRINSIC_ADMISSION_VERIFIED ||
        intrinsic->stringConversionAbi != XL6_IR_STRING_CONVERSION_CLASS_PROTOCOL_CALL ||
        intrinsic->operandCount != 1 || intrinsic->firstOperand >= module->intrinsicOperandCount ||
        intrinsic->resultType != node->storageType) return XL6_IR_LOCAL_XID_SYNTAX_NONE;
    const XL6_IrIntrinsicOperand* binding = &module->intrinsicOperands[intrinsic->firstOperand];
    const XL6_IrNode* value = xl6IrNodeGet(module, binding->expression);
    if (!value || value->type != intrinsic->stringClassType ||
        xl6IrLocalStreamClass(module, value->type) != XL6_IR_TYPE_LOCAL_XID) return XL6_IR_LOCAL_XID_SYNTAX_NONE;
    const XL6_IrClassLayout* layout = xl6IrBuildClassLayoutByType(module, value->type);
    const XL6_IrCallTarget* method = layout ? xl6IrCallTargetGet(module, layout->stringTarget) : NULL;
    const XL6_IrCallTarget* target = xl6IrLocalXidMethodTarget(module, method, value->type);
    if (!target || target->runtimeBridge != XL6_IR_RUNTIME_BRIDGE_XID_TO_STRING ||
        target->returnType != intrinsic->resultType) return XL6_IR_LOCAL_XID_SYNTAX_NONE;
    operands[0] = binding->expression;
    return XL6_IR_LOCAL_XID_SYNTAX_TEXT;
}
