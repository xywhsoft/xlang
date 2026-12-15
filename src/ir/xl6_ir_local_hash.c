/* Check the scalar cast around native results or seeds. The conversion is
 * allowed only at the explicitly matched unsigned width. */
static XL6_IrNodeId xl6IrLocalHashCast(const XL6_IrModule* module, XL6_IrNodeId id, const char* name)
{
    const XL6_IrNode* call = xl6IrNodeGet(module, id);
    const XL6_IrNode* callee = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, call, 0));
    const XL6_IrNode* args = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, call, 1));
    const XL6_IrNode* argument = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, args, 0));
    return call && call->kind == XL6_IR_NODE_CALL && call->callKind == XL6_SEM_CALL_BUILTIN &&
        call->childCount == 2 && callee && callee->kind == XL6_IR_NODE_NAME && callee->text &&
        !strcmp(callee->text, name) && args && args->childCount == 1 && argument &&
        argument->sourceKind == XL6_AST_ARG && argument->childCount == 1
        ? xl6IrLocalStreamChild(module, argument, 0) : 0;
}

static bool xl6IrLocalHashParameter(const XL6_IrModule* module, XL6_IrNodeId origin, const XL6_IrNode* parameter)
{
    const XL6_IrNode* node = xl6IrNodeGet(module, origin);
    return parameter && parameter->symbol && node && node->kind == XL6_IR_NODE_NAME &&
        node->targetSymbol == parameter->symbol && node->storageType == parameter->storageType;
}

/* The checksum and update wrappers differ only by uint64(0) versus
 * uint64(previous). Verify the entire return expression before omitting the
 * wrapper. The native entry still checks the prefix and owns CRC semantics. */
static bool xl6IrLocalCrc32Call(const XL6_IrModule* module, XL6_IrLocalStreamCall* call)
{
    const XL6_IrCallTarget* wrapper = call->target;
    const XL6_IrNode* decl = xl6IrNodeGet(module, wrapper->declaration);
    if (wrapper->kind != XL6_IR_CALL_TARGET_INTERNAL || !decl || !(decl->flags & XL6_AST_FLAG_STDLIB_LOCAL_OWNER) ||
        !wrapper->parameterTypes || !wrapper->parameterAbis ||
        (wrapper->parameterCount != 2 && wrapper->parameterCount != 3) ||
        !xl6IrLocalReadSpanSyncContext(module, call->site->origin)) return false;
    const size_t data = wrapper->parameterCount - 2;
    const XL6_IrNode* params = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, decl, 1));
    XL6_IrLocalStreamCall forward;
    if (!params || params->childCount != wrapper->parameterCount ||
        !xl6IrLocalDirectCall(module, xl6IrLocalSingleReturn(module, decl), &forward) ||
        forward.site->receiver || forward.site->argumentCount != 3) return false;
    const XL6_IrCallTarget* native = forward.target;
    if (!native->cName || native->parameterCount != 3 || native->returnType != wrapper->returnType ||
        forward.site->resultType != native->returnType || native->errorAbi != wrapper->errorAbi) return false;
    const bool buffer = !strcmp(native->cName, "xl6Crc32BufferV1");
    if ((!buffer && strcmp(native->cName, "xl6Crc32BytesV1")) ||
        !xl6IrRuntimeDirectBridgeTargetMatches(module, native)) return false;
    for (size_t p = 1; p < 3; ++p) {
        const size_t input = data + p - 1;
        const XL6_IrNode* parameter = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, params, input));
        if (wrapper->parameterTypes[input] != native->parameterTypes[p] ||
            wrapper->parameterAbis[input] != native->parameterAbis[p] ||
            !xl6IrLocalHashParameter(module, xl6IrLocalPositionalArgument(module, forward.site, p), parameter))
            return false;
    }
    const XL6_IrNodeId seed = xl6IrLocalHashCast(module, xl6IrLocalPositionalArgument(module, forward.site, 0), "uint64");
    if (data) {
        const XL6_IrNode* previous = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, params, 0));
        if (wrapper->parameterTypes[0] != wrapper->returnType || wrapper->parameterAbis[0] != XL6_IR_PARAMETER_ABI_VALUE ||
            !xl6IrLocalHashParameter(module, seed, previous)) return false;
    } else {
        const XL6_IrNode* zero = xl6IrNodeGet(module, seed);
        uint64_t magnitude;
        int negative;
        if (!zero || zero->sourceKind != XL6_AST_INT ||
            !xl6IrContextualIntegerLiteralValue(module, seed, zero->storageType, &magnitude, &negative) ||
            magnitude || negative) return false;
    }
    if (buffer) {
        if (!xl6IrLocalBindOwnerArgument(module, call, data, XL6_IR_TYPE_LOCAL_BUFFER)) return false;
        call->native = native;
    } else {
        call->native = NULL;
        for (size_t n = 0; n < module->callTargetCount; ++n) {
            const XL6_IrCallTarget* span = &module->callTargets[n];
            if (!span->cName || strcmp(span->cName, "xl6Crc32BytesSpanV1") ||
                span->parameterCount != 3 || span->returnType != native->returnType ||
                span->errorAbi != native->errorAbi || !xl6IrRuntimeDirectBridgeTargetMatches(module, span) ||
                span->parameterTypes[0] != native->parameterTypes[0] ||
                span->parameterTypes[2] != native->parameterTypes[2]) continue;
            call->native = span;
            break;
        }
        if (!xl6IrLocalSpanArgument(module, call, data)) return false;
    }
    call->crc32 = true;
    return true;
}

static bool xl6IrLocalHashBufferObserver(const XL6_IrModule* module, XL6_IrNodeId origin,
    const XL6_IrNode* data, const char* symbol)
{
    if (!data) return false;
    XL6_IrLocalStreamCall observer;
    const XL6_IrClassField* field = xl6IrResidentNativeResourceField(module, data->storageType, "xl6BufferDestroyV1");
    return field && xl6IrLocalDirectCall(module, origin, &observer) &&
        observer.target->cName && !strcmp(observer.target->cName, symbol) &&
        observer.target->parameterCount == 1 && !observer.site->argumentCount &&
        xl6IrCallTargetNativeAccessField(module, observer.target, 0) == field &&
        xl6IrLocalHashParameter(module, observer.site->receiver, data);
}

static bool xl6IrLocalSipHashKeyCheck(const XL6_IrModule* module, const XL6_IrNode* condition,
    const XL6_IrNode* parameter, XL6_IrTypeId lengthType)
{
    if (!condition || condition->kind != XL6_IR_NODE_BINARY || condition->opcode != XL6_IR_OPCODE_NE ||
        condition->childCount != 2 || condition->compoundOperatorSymbol ||
        condition->operatorErrorAbi != XL6_IR_ERROR_ABI_NO_RAISE || condition->operatorExecutionType != lengthType ||
        condition->operatorOperandAbis[0] != XL6_IR_OPERATOR_OPERAND_EXACT ||
        condition->operatorOperandAbis[1] != XL6_IR_OPERATOR_OPERAND_EXACT) return false;
    const XL6_IrNode* length = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, condition, 0));
    uint64_t width;
    int negative;
    return length && length->kind == XL6_IR_NODE_MEMBER && length->memberAbi == XL6_IR_MEMBER_ABI_BYTES_LENGTH &&
        length->childCount == 1 && length->storageType == lengthType &&
        xl6IrLocalHashParameter(module, xl6IrLocalStreamChild(module, length, 0), parameter) &&
        xl6IrContextualIntegerLiteralValue(module, xl6IrLocalStreamChild(module, condition, 1), lengthType,
            &width, &negative) && width == 16 && !negative;
}

/* Prune the wrapper only when its complete body resolves to the public
 * validation sequence and the exact resident hash bridge. */
static bool xl6IrLocalHashCall(const XL6_IrModule* module, XL6_IrLocalStreamCall* call)
{
    const XL6_IrCallTarget* wrapper = call->target;
    const XL6_IrNode* decl = xl6IrNodeGet(module, wrapper->declaration);
    if (wrapper->kind != XL6_IR_CALL_TARGET_INTERNAL || !decl || !(decl->flags & XL6_AST_FLAG_STDLIB_LOCAL_OWNER) ||
        !wrapper->parameterTypes || !wrapper->parameterAbis || (wrapper->parameterCount != 2 && wrapper->parameterCount != 3) ||
        call->site->receiver || call->site->argumentCount != wrapper->parameterCount ||
        call->site->resultType != wrapper->returnType || !xl6IrLocalReadSpanSyncContext(module, call->site->origin)) return false;
    const XL6_IrNode* params = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, decl, 1));
    const XL6_IrNode* body = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, decl, 3));
    if (!params || params->childCount != wrapper->parameterCount || !body || body->kind != XL6_IR_NODE_BLOCK ||
        (body->childCount != 2 && body->childCount != 3)) return false;
    const bool keyed = body->childCount == 3;
    const size_t last = wrapper->parameterCount - 1;
    if (keyed && last != 2) return false;
    const XL6_IrNode* returned = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, body, body->childCount - 1));
    if (!returned || returned->sourceKind != XL6_AST_RETURN || returned->childCount != 1) return false;
    XL6_IrNodeId nativeId = xl6IrLocalStreamChild(module, returned, 0);
    if (keyed) nativeId = xl6IrLocalHashCast(module, nativeId, "uint64");
    XL6_IrLocalStreamCall native;
    if (!xl6IrLocalDirectCall(module, nativeId, &native) || native.site->receiver || !native.target->cName ||
        native.target->kind != XL6_IR_CALL_TARGET_EXTERN_C || !xl6IrRuntimeDirectBridgeTargetMatches(module, native.target))
        return false;

    const XL6_IrRuntimeBridgeKind bridge = native.target->runtimeBridge;
    const bool buffer = bridge == XL6_IR_RUNTIME_BRIDGE_SIPHASH_RAW || bridge == XL6_IR_RUNTIME_BRIDGE_HASH_RAW;
    const bool bytes = bridge == XL6_IR_RUNTIME_BRIDGE_SIPHASH_BYTES || bridge == XL6_IR_RUNTIME_BRIDGE_HASH_BYTES;
    if (keyed ? !(bridge == XL6_IR_RUNTIME_BRIDGE_SIPHASH_STRING || bridge == XL6_IR_RUNTIME_BRIDGE_SIPHASH_BYTES ||
            bridge == XL6_IR_RUNTIME_BRIDGE_SIPHASH_RAW) : !(bytes || buffer)) return false;
    if (native.target->parameterCount != wrapper->parameterCount + buffer ||
        native.site->argumentCount != native.target->parameterCount) return false;
    const XL6_IrType* result = xl6IrTypeGet(&module->types, wrapper->returnType);
    const XL6_IrType* nativeResult = xl6IrTypeGet(&module->types, native.target->returnType);
    const XL6_IrType* size = xl6IrTypeGet(&module->types, wrapper->parameterTypes[last]);
    if (!size || size->cAbi != XL6_IR_C_ABI_I64 || wrapper->parameterAbis[last] != XL6_IR_PARAMETER_ABI_VALUE ||
        !result || result->kind != XL6_IR_TYPE_BUILTIN || !nativeResult ||
        (keyed ? result->integerTarget != XL6_IR_INTEGER_TARGET_UNSIGNED_64 || nativeResult->cAbi != XL6_IR_C_ABI_C_ULONGLONG :
         !((result->integerTarget == XL6_IR_INTEGER_TARGET_UNSIGNED_32 && nativeResult->cAbi == XL6_IR_C_ABI_C_UINT) ||
           (result->integerTarget == XL6_IR_INTEGER_TARGET_UNSIGNED_64 && nativeResult->cAbi == XL6_IR_C_ABI_C_ULONGLONG)))) return false;
    const bool wide = result->integerTarget == XL6_IR_INTEGER_TARGET_UNSIGNED_64;
    XL6_IrLocalStreamCall hash = *call;
    hash.hash.symbol = keyed ? "xrtSipHash" : wide ? (last == 2 ? "xrtHash64Seed" : "xrtHash64") :
        (last == 2 ? "xrtHash32Seed" : "xrtHash32");
    hash.hash.module = keyed ? XL6_IR_LOCAL_SIPHASH : wide ? XL6_IR_LOCAL_HASH64 : XL6_IR_LOCAL_HASH32;
    hash.native = native.target;
    const XL6_IrNode* data = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, params, 0));
    const XL6_IrNode* second = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, params, 1));
    const XL6_IrNode* limit = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, params, last));
    XL6_IrNodeId dataArg = xl6IrLocalPositionalArgument(module, native.site, 0);
    if (buffer) {
        XL6_IrNodeId length = xl6IrLocalHashCast(module, xl6IrLocalPositionalArgument(module, native.site, 1), "c_size");
        if (!data || xl6IrLocalStreamClass(module, data->storageType) != XL6_IR_TYPE_LOCAL_BUFFER ||
            !xl6IrLocalHashBufferObserver(module, dataArg, data, "xl6BufferDataV1") ||
            !xl6IrLocalHashBufferObserver(module, length, data, "xl6BufferLengthV1") ||
            !xl6IrLocalBindOwnerArgument(module, &hash, 0, XL6_IR_TYPE_LOCAL_BUFFER)) return false;
    } else if (!xl6IrLocalHashParameter(module, dataArg, data)) return false;

    const XL6_IrNode* condition;
    if (!xl6IrLocalThrowGuard(module, xl6IrNodeGet(module, xl6IrLocalStreamChild(module, body, keyed)),
        "RangeError", &condition, &hash.failure, &hash.message) ||
        !xl6IrLocalRangeBelow(module, condition, limit, wrapper->parameterTypes[last], 1, 1) ||
        !xl6IrLocalHashParameter(module, xl6IrLocalPositionalArgument(module, native.site, last + buffer), limit))
        return false;
    if (keyed) {
        if (!xl6IrLocalThrowGuard(module, xl6IrNodeGet(module, xl6IrLocalStreamChild(module, body, 0)),
            "ValueError", &condition, &hash.hash.keyFailure, &hash.hash.keyMessage) ||
            !xl6IrLocalSipHashKeyCheck(module, condition, second, wrapper->parameterTypes[last]) ||
            !xl6IrLocalHashParameter(module, xl6IrLocalPositionalArgument(module, native.site, 1 + buffer), second))
            return false;
    } else if (last == 2) {
        XL6_IrNodeId converted = xl6IrLocalHashCast(module,
            xl6IrLocalPositionalArgument(module, native.site, 1 + buffer), wide ? "c_ulonglong" : "c_uint");
        const XL6_IrType* seed = xl6IrTypeGet(&module->types, wrapper->parameterTypes[1]);
        if (!seed || seed->integerTarget != result->integerTarget || !xl6IrLocalHashParameter(module, converted, second))
            return false;
    }
    unsigned seen = 0;
    for (size_t p = 0; p < hash.site->argumentCount; ++p) {
        const XL6_IrCallArgument* binding = xl6IrCallSiteEvaluationArgument(module, hash.site, p);
        if (!binding || binding->parameter > last || !binding->expression ||
            (seen & (1u << binding->parameter))) return false;
        seen |= 1u << binding->parameter;
        if (binding->parameter == last && binding->source == XL6_IR_CALL_ARGUMENT_DEFAULT) {
            const XL6_IrNode* expression = xl6IrNodeGet(module, binding->expression);
            uint64_t magnitude;
            int negative;
            if (!expression || (expression->kind == XL6_IR_NODE_UNARY && (expression->compoundOperatorSymbol ||
                expression->operatorErrorAbi != XL6_IR_ERROR_ABI_NO_RAISE)) ||
                !xl6IrContextualIntegerLiteralValue(module, binding->expression, wrapper->parameterTypes[last],
                    &magnitude, &negative)) return false;
            continue;
        }
        if (binding->source != XL6_IR_CALL_ARGUMENT_EXPLICIT) return false;
        if ((bytes && binding->parameter == 0) || (keyed && binding->parameter == 1))
            hash.hash.spans[binding->parameter] = binding->expression;
    }
    *call = hash;
    return true;
}

static int xl6IrLocalHashInstructionCompatible(const XL6_IrModule* module, const XL6_IrInstruction* instruction,
    XL6_IrLocalStreamCall* call)
{
    if (!xl6IrLocalDirectCall(module, instruction->origin, call) || !xl6IrLocalHashCall(module, call) ||
        instruction->type != call->site->resultType || instruction->operandCount != call->target->parameterCount) return 0;
    for (size_t p = 0; p < instruction->operandCount; ++p) {
        const XL6_IrInstruction* arg = xl6IrValueDefinition(module, module->operands[instruction->firstOperand + p], NULL);
        if (!arg) return 0;
        const XL6_IrLocalOwnerArgument* owner = &call->ownerArguments[p];
        if (owner->origin) {
            const XL6_IrNode* source = xl6IrNodeGet(module, owner->origin);
            const XL6_IrStorage* storage = xl6IrStorageGet(module, arg->targetSymbol);
            if (arg->kind != XL6_IR_INSTR_LOAD || arg->origin != owner->origin || !source || !storage ||
                storage->type != arg->type || xl6IrLocalStreamType(&module->types, arg->type) != owner->kind ||
                (source->kind == XL6_IR_NODE_NAME ? storage->symbol != source->targetSymbol :
                   storage->kind != XL6_IR_STORAGE_TEMPORARY || storage->declaration != owner->origin)) return 0;
        } else if (arg->type != call->target->parameterTypes[p]) {
            const XL6_IrNodeId span = xl6IrLocalHashSpan(call, p);
            const XL6_IrType* physical = xl6IrTypeGet(&module->types, arg->type);
            if (!span || arg->origin != span || !physical) return 0;
            if (physical->cAbi == XL6_IR_C_ABI_STATIC_BYTES_VIEW) {
                if (arg->kind == XL6_IR_INSTR_LOAD ?
                    xl6IrLocalReadSpanStorage(module, span) != xl6IrStorageGet(module, arg->targetSymbol) || !arg->targetSymbol :
                    !xl6IrStaticBytesViewInstructionCompatible(module, arg)) return 0;
            } else if (physical->cAbi != XL6_IR_C_ABI_C_BYTES || !xl6IrTypeIsCOwned(physical) ||
                arg->kind != XL6_IR_INSTR_LOAD) return 0;
        }
    }
    return 1;
}
