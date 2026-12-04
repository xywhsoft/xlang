/* A PathIterator advances before constructing each non-null PathComponent.
 * Keep its text snapshot and kind in separate native slots when every
 * use of that component is an observation. */
static const XL6_IrClassLayout* xl6IrLocalPathComponent(
    const XL6_IrModule* module, const XL6_IrNode* loop)
{
    const XL6_IrType* optional = xl6IrTypeGet(&module->types, loop->loopProtocolItemType);
    if (!optional || optional->kind != XL6_IR_TYPE_NULLABLE || optional->paramCount != 1 ||
        optional->cAbi != XL6_IR_C_ABI_RUNTIME_XVALUE_PTR) return NULL;
    const XL6_IrType* item = xl6IrTypeGet(&module->types, optional->params[0]);
    const XL6_IrNode* decl = item ? xl6IrSymbolNodeGet(module, item->nominalSymbol) : NULL;
    const XL6_IrClassLayout* layout = decl ? xl6IrBuildClassLayoutByType(module, optional->params[0]) : NULL;
    if (!decl || decl->sourceKind != XL6_AST_CLASS || !(decl->flags & XL6_AST_FLAG_STDLIB_LOCAL_OWNER) ||
        !decl->text || strcmp(decl->text, "PathComponent") || !layout || layout->fieldCount != 2 ||
        layout->baseType || layout->baseDeclaration || layout->destroyStepCount) return NULL;
    const XL6_IrClassField* fields = module->classFields + layout->firstField;
    const XL6_IrType* text = xl6IrTypeGet(&module->types, fields[0].type);
    const XL6_IrType* kind = xl6IrTypeGet(&module->types, fields[1].type);
    return text && text->kind == XL6_IR_TYPE_BUILTIN && text->cAbi == XL6_IR_C_ABI_MANAGED_STRING &&
        kind && kind->kind == XL6_IR_TYPE_BUILTIN && kind->cAbi == XL6_IR_C_ABI_I64 ? layout : NULL;
}

bool xl6IrLocalPathLoopItemTypes(const XL6_IrModule* module, const XL6_IrNode* loop,
    XL6_IrTypeId* text, XL6_IrTypeId* kind)
{
    const XL6_IrClassLayout* layout = xl6IrLocalPathComponent(module, loop);
    if (!layout) return false;
    const XL6_IrClassField* fields = module->classFields + layout->firstField;
    *text = fields[0].type;
    *kind = fields[1].type;
    return true;
}

static bool xl6IrLocalPathComponentConstructor(const XL6_IrModule* module,
    const XL6_IrLocalStreamCall* construction, XL6_IrTypeId type, const XL6_IrClassLayout* layout)
{
    const XL6_IrCallTarget* target = construction->target;
    if (construction->site->callKind != XL6_SEM_CALL_CONSTRUCTOR || construction->site->receiver ||
        construction->site->argumentCount != 2 || construction->site->resultType != type ||
        target->kind != XL6_IR_CALL_TARGET_INTERNAL || target->parameterCount != 3 ||
        !target->parameterTypes || target->parameterTypes[0] != type ||
        target->lifecycleAbi != XL6_IR_CALL_TARGET_LIFECYCLE_NONE) return false;
    const XL6_IrNode* decl = xl6IrNodeGet(module, target->declaration);
    const XL6_IrNode* params = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, decl, 0));
    const XL6_IrNode* body = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, decl, 1));
    if (!decl || decl->sourceKind != XL6_AST_CREATE || decl->childCount != 2 ||
        decl->declarationOwnerType != type || !decl->constructorReceiverSymbol ||
        !params || params->childCount != 2 || !body || body->kind != XL6_IR_NODE_BLOCK || body->childCount != 2)
        return false;
    for (size_t p = 0; p < 2; ++p) {
        const XL6_IrClassField* field = &module->classFields[layout->firstField + p];
        XL6_IrNodeId initial;
        const XL6_IrNode* param = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, params, p));
        const XL6_IrNode* stmt = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, body, p));
        const XL6_IrNode* dest = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, stmt, 0));
        const XL6_IrNode* self = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, dest, 0));
        const XL6_IrNode* value = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, stmt, 1));
        if (!param || !param->symbol || !stmt || stmt->sourceKind != XL6_AST_ASSIGN ||
            stmt->opcode != XL6_IR_OPCODE_INVALID || stmt->childCount != 2 ||
            xl6IrClassFieldForMemberAbi(module, dest) != field || !self || self->kind != XL6_IR_NODE_NAME ||
            self->targetSymbol != decl->constructorReceiverSymbol || !value || value->kind != XL6_IR_NODE_NAME ||
            value->targetSymbol != param->symbol || field->type != target->parameterTypes[p + 1] ||
            field->initializer || field->nativeDestroySymbol ||
            !xl6IrFieldDeclarationInitializer(module, field->declaration, &initial) || initial) return false;
    }
    return true;
}

static bool xl6IrLocalPathLoopMethods(const XL6_IrModule* module, const XL6_IrNode* loop,
    XL6_IrLocalStreamCall calls[3])
{
    const XL6_IrCallTarget* next = xl6IrLocalLoopSelfIterator(module, loop, XL6_IR_TYPE_LOCAL_PATH_ITERATOR);
    const XL6_IrClassLayout* layout = next ? xl6IrLocalPathComponent(module, loop) : NULL;
    if (!layout) return false;
    const XL6_IrNode* decl = xl6IrNodeGet(module, next->declaration);
    const XL6_IrNode* body = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, decl, 3));
    if (!body || body->kind != XL6_IR_NODE_BLOCK || body->childCount != 2) return false;
    const XL6_IrNode* check = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, body, 0));
    const XL6_IrNode* not = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, check, 0));
    const XL6_IrNode* exhausted = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, check, 1));
    const XL6_IrNode* elseif = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, check, 2));
    const XL6_IrNode* other = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, check, 3));
    const XL6_IrNode* eof = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, exhausted, 0));
    const XL6_IrNode* found = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, body, 1));
    const XL6_IrNode* no = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, eof, 0));
    const XL6_IrNode* absent = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, eof, 1));
    const XL6_IrNode* yes = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, found, 0));
    if (!check || check->sourceKind != XL6_AST_IF || check->childCount != 4 || !not ||
        not->kind != XL6_IR_NODE_UNARY || not->opcode != XL6_IR_OPCODE_NOT || not->compoundOperatorSymbol ||
        not->childCount != 1 || !exhausted || exhausted->childCount != 1 ||
        !elseif || elseif->childCount || !other || other->childCount ||
        !eof || eof->sourceKind != XL6_AST_RETURN || eof->childCount != 2 ||
        !found || found->sourceKind != XL6_AST_RETURN || found->childCount != 2 ||
        !no || no->sourceKind != XL6_AST_BOOL || !no->text || strcmp(no->text, "false") ||
        !absent || absent->sourceKind != XL6_AST_NULL || absent->childCount ||
        !yes || yes->sourceKind != XL6_AST_BOOL || !yes->text || strcmp(yes->text, "true")) return false;
    XL6_IrLocalStreamCall construction;
    const XL6_IrTypeId item = xl6IrTypeGet(&module->types, loop->loopProtocolItemType)->params[0];
    if (!xl6IrLocalDirectCall(module, xl6IrLocalStreamChild(module, found, 1), &construction) ||
        !xl6IrLocalPathComponentConstructor(module, &construction, item, layout)) return false;

    const XL6_IrNodeId origins[] = {xl6IrLocalStreamChild(module, not, 0),
        xl6IrLocalPositionalArgument(module, construction.site, 0),
        xl6IrLocalPositionalArgument(module, construction.site, 1)};
    const XL6_IrRuntimeBridgeKind bridges[] = {XL6_IR_RUNTIME_BRIDGE_FS_PATH_ITER_ADVANCE,
        XL6_IR_RUNTIME_BRIDGE_FS_PATH_ITER_TEXT, XL6_IR_RUNTIME_BRIDGE_FS_PATH_ITER_KIND};
    const XL6_IrClassField* fields = module->classFields + layout->firstField;
    const XL6_IrTypeId results[] = {yes->storageType, fields[0].type, fields[1].type};
    XL6_SymbolId self = 0;
    for (size_t i = 0; i < 3; ++i) {
        if (!xl6IrLocalDirectCall(module, origins[i], &calls[i]) || calls[i].site->argumentCount ||
            calls[i].target->runtimeBridge != bridges[i] ||
            !xl6IrLocalPathIteratorMethod(module, calls[i].target) ||
            calls[i].target->returnType != results[i]) return false;
        const XL6_IrNode* receiver = xl6IrNodeGet(module, calls[i].site->receiver);
        if (!receiver || receiver->kind != XL6_IR_NODE_NAME || !receiver->text || strcmp(receiver->text, "self") ||
            !receiver->targetSymbol || (self && self != receiver->targetSymbol) ||
            receiver->storageType != loop->loopProtocolIteratorType ||
            calls[i].target->parameterTypes[0] != receiver->storageType) return false;
        self = receiver->targetSymbol;
        calls[i].ownerKind = XL6_IR_TYPE_LOCAL_PATH_ITERATOR;
        calls[i].native = calls[i].target;
    }
    return true;
}

/* Field reads may feed arbitrary consumers, but writes and writable
 * arguments still need the ordinary identity-bearing component. */
static bool xl6IrLocalPathReadUse(const XL6_IrModule* module, XL6_IrNodeId id)
{
    for (;;) {
        const XL6_IrNode* node = xl6IrNodeGet(module, id);
        const XL6_IrNode* parent = node ? xl6IrNodeGet(module, node->parent) : NULL;
        if (!parent) return true;
        const XL6_IrNodeId first = xl6IrLocalStreamChild(module, parent, 0);
        if (parent->kind == XL6_IR_NODE_ASSIGN || parent->sourceKind == XL6_AST_MULTI_ASSIGN) return first != id &&
            parent->sourceKind != XL6_AST_MULTI_ASSIGN;
        if ((parent->kind == XL6_IR_NODE_MEMBER || parent->kind == XL6_IR_NODE_INDEX) && first == id) {
            id = node->parent;
            continue;
        }
        if (parent->kind == XL6_IR_NODE_UNARY && parent->opcode == XL6_IR_OPCODE_INVALID) return false;
        if (parent->sourceKind != XL6_AST_ARG && parent->sourceKind != XL6_AST_NAMED_ARG) return true;
        const XL6_IrNode* args = xl6IrNodeGet(module, parent->parent);
        const XL6_IrCallSite* site = args ? xl6IrCallSiteGet(module, args->parent) : NULL;
        const XL6_IrCallTarget* target = site ? xl6IrCallTargetGet(module, site->targetSymbol) : NULL;
        if (!target || !target->parameterAbis) return true;
        for (size_t p = 0; p < site->argumentCount; ++p) {
            const XL6_IrCallArgument* argument = xl6IrCallSiteEvaluationArgument(module, site, p);
            if (!argument || argument->expression != id) continue;
            size_t parameter = argument->parameter + !!site->receiver;
            if (parameter >= target->parameterCount) return true;
            XL6_IrParameterAbi abi = target->parameterAbis[parameter];
            return abi != XL6_IR_PARAMETER_ABI_OUT && abi != XL6_IR_PARAMETER_ABI_INOUT;
        }
        return true;
    }
}

/* Return one of the two field indices or -1. A successful next never
 * produces a null component, so optional navigation only needs wrapping. */
static int xl6IrLocalPathFieldIndex(const XL6_IrModule* module, const XL6_IrNode* loop,
    const XL6_IrNode* member)
{
    if (!member || member->kind != XL6_IR_NODE_MEMBER || member->childCount != 1 || !member->text) return -1;
    const XL6_IrClassLayout* layout = xl6IrLocalPathComponent(module, loop);
    if (!layout) return -1;
    const XL6_IrClassField* fields = module->classFields + layout->firstField;
    const int p = !strcmp(member->text, "text") ? 0 : !strcmp(member->text, "kind") ? 1 : -1;
    if (p < 0) return -1;
    if (member->sourceKind == XL6_AST_MEMBER)
        return xl6IrClassFieldForMemberAbi(module, member) == &fields[p] ? p : -1;
    const XL6_IrType* result = xl6IrTypeGet(&module->types, member->storageType);
    return member->sourceKind == XL6_AST_SAFE_MEMBER &&
        member->memberAbi == XL6_IR_MEMBER_ABI_SAFE_CLASS_FIELD_NULLABLE &&
        result && result->kind == XL6_IR_TYPE_NULLABLE && result->paramCount == 1 &&
        result->params[0] == fields[p].type ? p : -1;
}

static bool xl6IrLocalPathNullComparison(const XL6_IrModule* module, const XL6_IrNode* test,
    XL6_IrNodeId item)
{
    if (!test || test->kind != XL6_IR_NODE_BINARY || test->childCount != 2 ||
        (test->opcode != XL6_IR_OPCODE_EQ && test->opcode != XL6_IR_OPCODE_NE) ||
        test->compoundOperatorSymbol) return false;
    XL6_IrNodeId left = xl6IrLocalStreamChild(module, test, 0);
    XL6_IrNodeId right = xl6IrLocalStreamChild(module, test, 1);
    const XL6_IrNode* other = xl6IrNodeGet(module, item == left ? right : item == right ? left : 0);
    return other && other->sourceKind == XL6_AST_NULL && !other->childCount;
}

static bool xl6IrLocalPathItemUses(const XL6_IrModule* module, const XL6_IrNode* loop,
    XL6_IrNodeId id, XL6_IrNodeId function, XL6_SymbolId symbol)
{
    const XL6_IrNode* node = xl6IrNodeGet(module, id);
    if (!node) return false;
    if (node->targetSymbol == symbol || node->symbol == symbol) {
        const XL6_IrNode* parent = xl6IrNodeGet(module, node->parent);
        if (node->kind != XL6_IR_NODE_NAME || node->targetSymbol != symbol ||
            !xl6IrLocalOwnerUseScope(module, id, function) ||
            (!xl6IrLocalPathNullComparison(module, parent, id) &&
             (xl6IrLocalPathFieldIndex(module, loop, parent) < 0 ||
              !xl6IrLocalPathReadUse(module, node->parent)))) return false;
    }
    for (size_t i = 0; i < node->childCount; ++i)
        if (!xl6IrLocalPathItemUses(module, loop, xl6IrLocalStreamChild(module, node, i), function, symbol))
            return false;
    return true;
}

XL6_IrNodeId xl6IrLocalPathLoopItem(const XL6_IrModule* module, const XL6_IrNode* loop)
{
    XL6_IrNodeId item = xl6IrLocalLoopBinding(module, loop, XL6_IR_TYPE_LOCAL_PATH_ITERATOR);
    XL6_IrLocalStreamCall calls[3];
    if (!item || !xl6IrLocalPathLoopMethods(module, loop, calls)) return 0;
    const XL6_IrNode* binding = xl6IrNodeGet(module, item);
    for (size_t i = 0; i < module->closureCaptureCount; ++i)
        if (module->closureCaptures[i].sourceSymbol == binding->symbol) return 0;
    return xl6IrLocalPathItemUses(module, loop, xl6IrLocalStreamChild(module, loop, 2),
        xl6IrCleanupEnclosingCallable(module, item), binding->symbol) ? item : 0;
}

XL6_IrNodeId xl6IrLocalPathLoopItemStorage(const XL6_IrModule* module, const XL6_IrStorage* storage)
{
    if (!storage || storage->kind != XL6_IR_STORAGE_LOCAL || storage->cellType) return 0;
    const XL6_IrType* type = xl6IrTypeGet(&module->types, storage->type);
    if (!type || type->cAbi != XL6_IR_C_ABI_MANAGED_STRING) return 0;
    const XL6_IrNode* name = xl6IrNodeGet(module, storage->declaration);
    const XL6_IrNode* targets = name ? xl6IrNodeGet(module, name->parent) : NULL;
    const XL6_IrNode* loop = targets ? xl6IrNodeGet(module, targets->parent) : NULL;
    XL6_IrTypeId text, kind;
    return name && name->symbol == storage->symbol &&
        xl6IrLocalLoopBinding(module, loop, XL6_IR_TYPE_LOCAL_PATH_ITERATOR) == storage->declaration &&
        xl6IrLocalPathLoopItemTypes(module, loop, &text, &kind) && storage->type == text
        ? targets->parent : 0;
}

static const XL6_IrStorage* xl6IrLocalPathItem(const XL6_IrModule* module, XL6_IrNodeId id)
{
    const XL6_IrNode* name = xl6IrNodeGet(module, id);
    return name && name->kind == XL6_IR_NODE_NAME ? xl6IrStorageGet(module, name->targetSymbol) : NULL;
}

const XL6_IrStorage* xl6IrLocalPathLoopKindStorage(const XL6_IrModule* module, XL6_IrNodeId loopId)
{
    const XL6_IrNode* loop = xl6IrNodeGet(module, loopId);
    XL6_IrTypeId text, kind;
    if (!xl6IrLocalLoopBinding(module, loop, XL6_IR_TYPE_LOCAL_PATH_ITERATOR) ||
        !xl6IrLocalPathLoopItemTypes(module, loop, &text, &kind)) return NULL;
    const XL6_IrNodeId owner = xl6IrCleanupEnclosingCallable(module, loopId);
    const XL6_IrStorage* result = NULL;
    for (size_t i = 0; i < module->storageCount; ++i) {
        const XL6_IrStorage* s = &module->storages[i];
        if (s->declaration != loopId || s->kind != XL6_IR_STORAGE_LOCAL ||
            s->owner != owner || s->type != kind || s->cellType) continue;
        if (result) return NULL;
        result = s;
    }
    return result;
}

const XL6_IrStorage* xl6IrLocalPathLoopProjection(const XL6_IrModule* module, XL6_IrNodeId memberId)
{
    const XL6_IrNode* member = xl6IrNodeGet(module, memberId);
    const XL6_IrStorage* text = xl6IrLocalPathItem(module, xl6IrLocalStreamChild(module, member, 0));
    XL6_IrNodeId loop = xl6IrLocalPathLoopItemStorage(module, text);
    if (!loop) return NULL;
    int p = xl6IrLocalPathFieldIndex(module, xl6IrNodeGet(module, loop), member);
    if (p < 0 || !xl6IrLocalPathReadUse(module, memberId)) return NULL;
    return p == 0 ? text : xl6IrLocalPathLoopKindStorage(module, loop);
}

bool xl6IrLocalPathLoopNonNullTest(const XL6_IrModule* module, const XL6_IrNode* test)
{
    for (size_t i = 0; i < 2; ++i) {
        XL6_IrNodeId id = xl6IrLocalStreamChild(module, test, i);
        if (xl6IrLocalPathLoopItemStorage(module, xl6IrLocalPathItem(module, id)) &&
            xl6IrLocalPathNullComparison(module, test, id)) return true;
    }
    return false;
}
