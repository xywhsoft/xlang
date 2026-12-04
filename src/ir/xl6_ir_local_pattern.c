/* Pattern composes a native program with managed tags. The private owner
 * substitutes the program only when the wrapper's other fields are inert. */
static const XL6_IrClassField* xl6IrLocalPatternCode(const XL6_IrModule* module, XL6_IrTypeId type)
{
    const XL6_IrClassLayout* layout = xl6IrBuildClassLayoutByType(module, type);
    if (!layout || layout->fieldCount != 3 || layout->baseDeclaration ||
        layout->baseType || layout->destroyStepCount) return NULL;
    const XL6_IrClassField* fields = module->classFields + layout->firstField;
    const char* const names[] = {"code", "payload", "table"};
    for (size_t p = 0; p < 3; ++p) {
        const XL6_IrClassField* field = &fields[p];
        const XL6_IrNode* decl = xl6IrNodeGet(module, field->declaration);
        if (!decl || !(decl->flags & XL6_AST_FLAG_PRIVATE) || !field->name ||
            strcmp(field->name, names[p]) || field->initializer || field->nativeDestroySymbol ||
            field->initializerAbi != (p ? XL6_IR_INITIALIZER_XVALUE_NULL :
                                               XL6_IR_INITIALIZER_CONSTRUCTOR_REQUIRED)) return NULL;
    }
    const XL6_IrClassLayout* code = xl6IrBuildClassLayoutByType(module, fields[0].type);
    return code && code->fieldCount == 1 && !code->baseDeclaration &&
        xl6IrResidentNativeResourceField(module, fields[0].type, "xl6PatternDestroyV1") ? fields : NULL;
}

static XL6_IrNodeId xl6IrLocalSingleReturn(
    const XL6_IrModule* module, const XL6_IrNode* declaration)
{
    const XL6_IrNode* body = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, declaration, 3));
    const XL6_IrNode* ret = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, body, 0));
    return body && body->kind == XL6_IR_NODE_BLOCK && body->childCount == 1 &&
        ret && ret->sourceKind == XL6_AST_RETURN && ret->childCount == 1
        ? xl6IrLocalStreamChild(module, ret, 0) : 0;
}

static bool xl6IrLocalForwardArguments(const XL6_IrModule* module, const XL6_IrCallSite* site,
    const XL6_IrNode* params, const XL6_IrCallTarget* native, size_t offset, size_t omitPlusOne)
{
    if (!site || !params || !native || !native->parameterTypes ||
        site->dispatchKind != XL6_IR_CALL_DISPATCH_DIRECT ||
        site->receiverGate != XL6_IR_CALL_RECEIVER_UNCONDITIONAL ||
        site->variadicAbi != XL6_IR_CALL_VARIADIC_NONE || site->argumentCount != site->fixedParameterCount ||
        site->argumentCount + (omitPlusOne != 0) != params->childCount ||
        site->argumentCount + offset != native->parameterCount) return false;
    for (size_t p = 0; p < site->argumentCount; ++p) {
        const XL6_IrNode* param = xl6IrNodeGet(module,
            xl6IrLocalStreamChild(module, params, p + (omitPlusOne && p + 1 >= omitPlusOne)));
        const XL6_IrCallArgument* binding = xl6IrCallSiteEvaluationArgument(module, site, p);
        const XL6_IrNode* value = binding ? xl6IrNodeGet(module, binding->expression) : NULL;
        if (!param || !binding || binding->parameter != p || binding->source != XL6_IR_CALL_ARGUMENT_EXPLICIT ||
            !value || value->kind != XL6_IR_NODE_NAME || value->targetSymbol != param->symbol ||
            native->parameterTypes[p + offset] != param->storageType) return false;
    }
    return true;
}

static bool xl6IrLocalPatternReceiver(const XL6_IrModule* module,
    const XL6_IrNode* member, const XL6_IrClassField* field, XL6_SymbolId self)
{
    const XL6_IrNode* receiver = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, member, 0));
    return self && receiver && receiver->kind == XL6_IR_NODE_NAME && receiver->targetSymbol == self &&
        xl6IrClassFieldForMemberAbi(module, member) == field;
}

static bool xl6IrLocalPatternArguments(const XL6_IrModule* module, const XL6_IrCallSite* site, size_t omitPlusOne)
{
    bool nullTag = false;
    for (size_t p = 0; p < site->argumentCount; ++p) {
        const XL6_IrCallArgument* binding = xl6IrCallSiteEvaluationArgument(module, site, p);
        const XL6_IrNode* value = binding ? xl6IrNodeGet(module, binding->expression) : NULL;
        if (!value || binding->parameter >= site->argumentCount) return false;
        if (binding->parameter + 1 == omitPlusOne) {
            if (value->sourceKind != XL6_AST_NULL || value->childCount) return false;
            nullTag = true;
        } else if (binding->source == XL6_IR_CALL_ARGUMENT_DEFAULT) {
            /* Lower these defaults without a managed receiver or the null tag. */
            if (value->kind == XL6_IR_NODE_UNARY && value->opcode == XL6_IR_OPCODE_NEG && value->childCount == 1)
                value = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, value, 0));
            if (!value || value->sourceKind != XL6_AST_INT || value->childCount) return false;
        }
    }
    return !omitPlusOne || nullTag;
}

static const XL6_IrCallTarget* xl6IrLocalPatternFactory(const XL6_IrModule* module,
    XL6_IrLocalStreamCall* call, const XL6_IrClassField* code)
{
    const XL6_IrCallSite* site = call->site;
    const XL6_IrCallTarget* target = call->target;
    if (site->argumentCount != 3 && site->argumentCount != 4) return NULL;
    const bool hasOptions = site->argumentCount == 4;
    const size_t tagIndex = hasOptions ? 2 : 1;
    if (!xl6IrLocalPatternArguments(module, site, tagIndex + 1)) return NULL;
    const XL6_IrCallTarget* ctor = target;
    if (site->callKind != XL6_SEM_CALL_CONSTRUCTOR) {
        const XL6_IrNode* wrap = xl6IrNodeGet(module, target->declaration);
        if (!wrap || !(wrap->flags & XL6_AST_FLAG_STDLIB_LOCAL_OWNER) ||
            target->kind != XL6_IR_CALL_TARGET_INTERNAL || target->returnType != site->resultType ||
            target->parameterCount != site->argumentCount) return NULL;
        const XL6_IrCallSite* forwarded = xl6IrCallSiteGet(module, xl6IrLocalSingleReturn(module, wrap));
        if (!forwarded || forwarded->callKind != XL6_SEM_CALL_CONSTRUCTOR || forwarded->receiver ||
            forwarded->resultType != site->resultType) return NULL;
        ctor = xl6IrCallTargetGet(module, forwarded->targetSymbol);
        if (!xl6IrLocalForwardArguments(module, forwarded,
                xl6IrNodeGet(module, xl6IrLocalStreamChild(module, wrap, 1)), ctor, 1, 0)) return NULL;
    }
    if (!ctor || ctor->kind != XL6_IR_CALL_TARGET_INTERNAL || ctor->parameterCount != site->argumentCount + 1 ||
        !ctor->parameterTypes || ctor->parameterTypes[0] != site->resultType) return NULL;

    const XL6_IrNode* decl = xl6IrNodeGet(module, ctor->declaration);
    const XL6_IrNode* params = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, decl, 0));
    const XL6_IrNode* body = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, decl, 1));
    if (!decl || decl->sourceKind != XL6_AST_CREATE || decl->childCount != 2 ||
        !params || params->childCount != site->argumentCount || !body || body->kind != XL6_IR_NODE_BLOCK || body->childCount != 2)
        return NULL;
    const XL6_IrNode* init = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, body, 0));
    const XL6_IrNode* tagSet = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, body, 1));
    const XL6_IrNode* tagParam = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, params, tagIndex));
    const XL6_IrNode* tag = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, tagSet, 1));
    if (!init || init->sourceKind != XL6_AST_ASSIGN || init->childCount != 2 ||
        !tagSet || tagSet->sourceKind != XL6_AST_ASSIGN || tagSet->childCount != 2 ||
        !xl6IrLocalPatternReceiver(module, xl6IrNodeGet(module, xl6IrLocalStreamChild(module, init, 0)),
            code, decl->constructorReceiverSymbol) ||
        !xl6IrLocalPatternReceiver(module, xl6IrNodeGet(module, xl6IrLocalStreamChild(module, tagSet, 0)),
            code + 1, decl->constructorReceiverSymbol) ||
        !tagParam || tagParam->storageType != code[1].type || !tag ||
        tag->kind != XL6_IR_NODE_NAME || tag->targetSymbol != tagParam->symbol) return NULL;
    const XL6_IrCallSite* creation = xl6IrCallSiteGet(module, xl6IrLocalStreamChild(module, init, 1));
    const XL6_IrCallTarget* native = creation ? xl6IrCallTargetGet(module, creation->targetSymbol) : NULL;
    if (!creation || creation->receiver || creation->resultType != code->type ||
        !xl6IrLocalOwnerNativeFactory(module, native, XL6_IR_TYPE_LOCAL_PATTERN, hasOptions ? 1 : 0) ||
        native->returnType != code->type ||
        !xl6IrLocalForwardArguments(module, creation, params, native, 0, tagIndex + 1)) return NULL;
    if (hasOptions) {
        const XL6_IrTypeId optionsType = native->parameterTypes[0];
        const XL6_IrClassField* field = xl6IrResidentNativeResourceField(
            module, optionsType, "xl6PatternOptionsDestroyV1");
        if (!field || xl6IrLocalStreamClass(module, optionsType) != XL6_IR_TYPE_LOCAL_PATTERN_OPTIONS ||
            xl6IrCallTargetNativeClassPhysicalField(module, native, 0) != field) return NULL;
        for (size_t p = 0; p < site->argumentCount; ++p) {
            const XL6_IrCallArgument* arg = xl6IrCallSiteEvaluationArgument(module, site, p);
            if (arg && arg->parameter == 0 && arg->source == XL6_IR_CALL_ARGUMENT_EXPLICIT)
                call->ownerArgument = arg->expression;
        }
        if (!call->ownerArgument) return NULL;
        call->ownerArgumentKind = XL6_IR_TYPE_LOCAL_PATTERN_OPTIONS;
    }
    call->omittedArgumentPlusOne = tagIndex + 1;
    return native;
}

static const XL6_IrCallTarget* xl6IrLocalPatternMethod(const XL6_IrModule* module,
    const XL6_IrCallSite* site, const XL6_IrCallTarget* target, const XL6_IrClassField* code)
{
    if (target->kind != XL6_IR_CALL_TARGET_INTERNAL || !target->parameterLifetimes ||
        !xl6IrLocalPatternArguments(module, site, 0)) return NULL;
    const XL6_IrNode* decl = xl6IrNodeGet(module, target->declaration);
    const XL6_IrCallSite* forwarded = xl6IrCallSiteGet(module, xl6IrLocalSingleReturn(module, decl));
    const XL6_IrCallTarget* native = forwarded ? xl6IrCallTargetGet(module, forwarded->targetSymbol) : NULL;
    if (!forwarded || !native || !native->parameterTypes || !native->parameterCount ||
        native->parameterTypes[0] != code->type || native->returnType != target->returnType ||
        !xl6IrLocalPatternReceiver(module, xl6IrNodeGet(module, forwarded->receiver), code,
            target->parameterLifetimes[0].sourceSymbol) ||
        !xl6IrLocalForwardArguments(module, forwarded,
            xl6IrNodeGet(module, xl6IrLocalStreamChild(module, decl, 1)), native, 1, 0)) return NULL;
    return xl6IrLocalLeafMethod(module, native, XL6_IR_TYPE_LOCAL_PATTERN);
}
