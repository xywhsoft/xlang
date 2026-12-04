/* Null options take the first return before any option fields are read.
 * Verify the caller's literal null and use the wrapper's own scalar defaults. */
static const XL6_IrCallTarget* xl6IrLocalCompressionForwarder(const XL6_IrModule* module,
    XL6_IrLocalStreamCall* call, const XL6_IrNode* decl)
{
    const XL6_IrCallTarget* wrapper = call->target;
    if (wrapper->parameterCount != 3 || !wrapper->parameterTypes || !wrapper->parameterAbis ||
        wrapper->parameterAbis[1] != XL6_IR_PARAMETER_ABI_BORROW ||
        wrapper->parameterAbis[2] != XL6_IR_PARAMETER_ABI_VALUE || decl->sourceKind != XL6_AST_FUNC)
        return NULL;
    const XL6_IrType* optional = xl6IrTypeGet(&module->types, wrapper->parameterTypes[1]);
    const XL6_IrType* size = xl6IrTypeGet(&module->types, wrapper->parameterTypes[2]);
    if (!optional || optional->kind != XL6_IR_TYPE_NULLABLE ||
        !size || size->kind != XL6_IR_TYPE_BUILTIN || size->cAbi != XL6_IR_C_ABI_I64) return NULL;
    unsigned seen = 0;
    for (size_t i = 0; i < call->site->argumentCount; ++i) {
        const XL6_IrCallArgument* argument = xl6IrCallSiteEvaluationArgument(module, call->site, i);
        if (!argument || argument->parameter >= 3 || (seen & (1u << argument->parameter))) return NULL;
        seen |= 1u << argument->parameter;
        const XL6_IrNode* expression = xl6IrNodeGet(module, argument->expression);
        if (!expression || (argument->source != XL6_IR_CALL_ARGUMENT_EXPLICIT &&
            argument->source != XL6_IR_CALL_ARGUMENT_DEFAULT)) return NULL;
        if (argument->parameter == 0 && argument->source != XL6_IR_CALL_ARGUMENT_EXPLICIT) return NULL;
        if (argument->parameter == 1 && (expression->sourceKind != XL6_AST_NULL || expression->childCount))
            return NULL;
        if (argument->parameter == 2 && argument->source == XL6_IR_CALL_ARGUMENT_DEFAULT) {
            uint64_t magnitude;
            int negative;
            if ((expression->kind == XL6_IR_NODE_UNARY && (expression->compoundOperatorSymbol ||
                 expression->operatorErrorAbi != XL6_IR_ERROR_ABI_NO_RAISE)) ||
                !xl6IrContextualIntegerLiteralValue(module, argument->expression, wrapper->parameterTypes[2],
                    &magnitude, &negative)) return NULL;
        }
    }
    if (seen != 7) return NULL;

    const XL6_IrNode* parameters = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, decl, 1));
    const XL6_IrNode* options = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, parameters, 1));
    const XL6_IrNode* body = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, decl, 3));
    const XL6_IrNode* branch = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, body, 0));
    const XL6_IrNode* test = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, branch, 0));
    const XL6_IrNode* receiver = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, test, 0));
    const XL6_IrNode* null = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, test, 1));
    const XL6_IrNode* block = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, branch, 1));
    const XL6_IrNode* ret = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, block, 0));
    if (!options || !options->symbol || !body || body->kind != XL6_IR_NODE_BLOCK || !branch ||
        branch->sourceKind != XL6_AST_IF || branch->childCount != 4 || !test ||
        test->kind != XL6_IR_NODE_BINARY || test->opcode != XL6_IR_OPCODE_EQ || test->childCount != 2 ||
        test->compoundOperatorSymbol || test->storageType != xl6IrFindCanonicalBoolType(module) ||
        !receiver || receiver->kind != XL6_IR_NODE_NAME || receiver->targetSymbol != options->symbol ||
        receiver->storageType != wrapper->parameterTypes[1] || !null || null->sourceKind != XL6_AST_NULL ||
        null->childCount || !block || block->kind != XL6_IR_NODE_BLOCK || block->childCount != 1 ||
        !ret || ret->sourceKind != XL6_AST_RETURN || ret->childCount != 1) return NULL;

    XL6_IrNodeId origin = xl6IrLocalStreamChild(module, ret, 0);
    const XL6_IrCallSite* site = xl6IrCallSiteGet(module, origin);
    const XL6_IrCallTarget* native = site ? xl6IrCallTargetGet(module, site->targetSymbol) : NULL;
    if (!native || !native->cName || (native->parameterCount != 6 && native->parameterCount != 7)) return NULL;
    call->omittedArgumentPlusOne = 2;
    return xl6IrLocalScalarForwardedCall(module, call, native->cName, origin);
}

static bool xl6IrLocalCompressionBufferArgument(const XL6_IrModule* module,
    XL6_IrLocalStreamCall* call, const XL6_IrCallTarget* native)
{
    const XL6_IrClassField* field = native->parameterTypes ?
        xl6IrResidentNativeResourceField(module, native->parameterTypes[0], "xl6BufferDestroyV1") : NULL;
    return field && native->kind == XL6_IR_CALL_TARGET_EXTERN_C &&
        native->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_TEXT_VALUE &&
        native->resultPhysicalAbi == XL6_IR_CALL_RESULT_PHYSICAL_DIRECT &&
        native->resultConversionAbi == XL6_IR_CALL_RESULT_CONVERSION_DIRECT &&
        native->producerErrorPhysicalAbi == XL6_IR_CALL_ERROR_PHYSICAL_XRT_THREAD_ERROR &&
        native->errorPhysicalAbi == XL6_IR_CALL_ERROR_PHYSICAL_FOREIGN_SCOPE &&
        native->executionBoundaryAbi == XL6_IR_CALL_EXECUTION_FOREIGN_NONBLOCKING &&
        native->variadicAbi == XL6_IR_CALL_VARIADIC_NONE && native->parameterAbis &&
        native->parameterAbis[0] == XL6_IR_PARAMETER_ABI_BORROW &&
        xl6IrCallTargetNativeAccessField(module, native, 0) == field &&
        xl6IrLocalLeafArguments(module, native, 1) &&
        xl6IrLocalBindOwnerArgument(module, call, 0, XL6_IR_TYPE_LOCAL_BUFFER);
}
