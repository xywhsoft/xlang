/* Lowering keeps the nominal stream class on the typed syntax and replaces only
 * a proven private lexical owner. Runtime sites still check the exact
 * injected factory and the declaration behind every receiver use. */
static XL6_IrNodeId xl6IrLocalStreamChild(
    const XL6_IrModule* module, const XL6_IrNode* node, size_t index)
{
    return node && index < node->childCount ? module->children[node->firstChild + index] : 0;
}

static XL6_IrTypeKind xl6IrLocalStreamClass(const XL6_IrModule* module, XL6_IrTypeId id)
{
    const XL6_IrType* type = xl6IrTypeGet(&module->types, id);
    const XL6_IrNode* decl = type ? xl6IrSymbolNodeGet(module, type->nominalSymbol) : NULL;
    if (!type || type->kind != XL6_IR_TYPE_CLASS || type->cAbi != XL6_IR_C_ABI_RUNTIME_XVALUE_PTR ||
        !decl || decl->sourceKind != XL6_AST_CLASS || !(decl->flags & XL6_AST_FLAG_STDLIB_LOCAL_STREAM) ||
        !decl->text) return 0;
    if (strcmp(decl->text, "IoReader") == 0) return XL6_IR_TYPE_LOCAL_READER;
    if (strcmp(decl->text, "IoWriter") == 0) return XL6_IR_TYPE_LOCAL_WRITER;
    return 0;
}

static int xl6IrLocalStreamBridge(XL6_IrTypeKind kind, XL6_IrRuntimeBridgeKind bridge)
{
    switch (bridge) {
    case XL6_IR_RUNTIME_BRIDGE_IO_READER_CLOSE:
    case XL6_IR_RUNTIME_BRIDGE_IO_READER_SEEK:
    case XL6_IR_RUNTIME_BRIDGE_IO_READER_TELL:
    case XL6_IR_RUNTIME_BRIDGE_IO_READER_SIZE:
    case XL6_IR_RUNTIME_BRIDGE_IO_READER_EOF:
    case XL6_IR_RUNTIME_BRIDGE_IO_READER_CAN_SEEK:
    case XL6_IR_RUNTIME_BRIDGE_IO_READER_CAN_SIZE:
    case XL6_IR_RUNTIME_BRIDGE_IO_READER_CLOSED:
    case XL6_IR_RUNTIME_BRIDGE_IO_READER_READ:
    case XL6_IR_RUNTIME_BRIDGE_IO_READER_EXACT:
    case XL6_IR_RUNTIME_BRIDGE_IO_READER_ALL:
        return kind == XL6_IR_TYPE_LOCAL_READER;
    case XL6_IR_RUNTIME_BRIDGE_IO_WRITER_CLOSE:
    case XL6_IR_RUNTIME_BRIDGE_IO_WRITER_FLUSH:
    case XL6_IR_RUNTIME_BRIDGE_IO_WRITER_SEEK:
    case XL6_IR_RUNTIME_BRIDGE_IO_WRITER_TELL:
    case XL6_IR_RUNTIME_BRIDGE_IO_WRITER_SIZE:
    case XL6_IR_RUNTIME_BRIDGE_IO_WRITER_CAN_SEEK:
    case XL6_IR_RUNTIME_BRIDGE_IO_WRITER_CAN_SIZE:
    case XL6_IR_RUNTIME_BRIDGE_IO_WRITER_CLOSED:
    case XL6_IR_RUNTIME_BRIDGE_IO_WRITER_BYTES:
    case XL6_IR_RUNTIME_BRIDGE_IO_WRITER_TEXT:
    case XL6_IR_RUNTIME_BRIDGE_IO_WRITER_ALL_BYTES:
    case XL6_IR_RUNTIME_BRIDGE_IO_WRITER_ALL_TEXT:
        return kind == XL6_IR_TYPE_LOCAL_WRITER;
    default:
        return 0;
    }
}

static const XL6_IrCallTarget* xl6IrLocalStreamFactory(
    const XL6_IrModule* module, const XL6_IrCallTarget* target, XL6_IrTypeKind kind)
{
    XL6_IrRuntimeBridgeKind open = kind == XL6_IR_TYPE_LOCAL_READER ?
        XL6_IR_RUNTIME_BRIDGE_IO_READER_OPEN : XL6_IR_RUNTIME_BRIDGE_IO_WRITER_OPEN;
    if (target->kind == XL6_IR_CALL_TARGET_NATIVE_FACTORY)
        return target->runtimeBridge == open ? target : NULL;

    const XL6_IrNode* decl = xl6IrNodeGet(module, target->declaration);
    if (target->kind != XL6_IR_CALL_TARGET_INTERNAL || !decl ||
        !(decl->flags & XL6_AST_FLAG_STDLIB_LOCAL_STREAM)) return NULL;
    const XL6_IrNode* body = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, decl, 3));
    const XL6_IrNode* ret = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, body, 0));
    XL6_IrNodeId call = xl6IrLocalStreamChild(module, ret, 0);
    const XL6_IrCallSite* site = xl6IrCallSiteGet(module, call);
    const XL6_IrCallTarget* native = site ? xl6IrCallTargetGet(module, site->targetSymbol) : NULL;
    if (!body || body->kind != XL6_IR_NODE_BLOCK || body->childCount != 1 || !ret ||
        ret->sourceKind != XL6_AST_RETURN || ret->childCount != 1 ||
        !native || native->kind != XL6_IR_CALL_TARGET_NATIVE_FACTORY || site->receiver || native->runtimeBridge != open ||
        native->returnType != target->returnType || native->parameterCount != target->parameterCount)
        return NULL;
    const XL6_IrNode* params = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, decl, 1));
    if (!params || params->childCount != target->parameterCount || site->argumentCount != target->parameterCount)
        return NULL;
    for (size_t i = 0; i < target->parameterCount; ++i) {
        const XL6_IrNode* param = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, params, i));
        const XL6_IrCallArgument* binding = xl6IrCallSiteEvaluationArgument(module, site, i);
        const XL6_IrNode* expression = binding ? xl6IrNodeGet(module, binding->expression) : NULL;
        if (!param || !binding || binding->source != XL6_IR_CALL_ARGUMENT_EXPLICIT ||
            binding->parameter != i || !expression || expression->kind != XL6_IR_NODE_NAME ||
            expression->targetSymbol != param->symbol ||
            native->parameterTypes[i] != target->parameterTypes[i]) return NULL;
    }
    return native;
}

static const XL6_IrCallTarget* xl6IrLocalStreamMethod(
    const XL6_IrModule* module, const XL6_IrCallTarget* target, XL6_IrTypeKind kind,
    const XL6_IrNode** failure, const XL6_IrNode** message)
{
    if (target->kind == XL6_IR_CALL_TARGET_EXTERN_C)
        return xl6IrLocalStreamBridge(kind, target->runtimeBridge) ? target : NULL;
    if (target->kind != XL6_IR_CALL_TARGET_INTERNAL) return NULL;
    const XL6_IrNode* decl = xl6IrNodeGet(module, target->declaration);
    const XL6_IrNode* owner = xl6IrNodeGet(module, xl6IrBuildEnclosingClass(module, target->declaration));
    if (!decl || !owner || !(owner->flags & XL6_AST_FLAG_STDLIB_LOCAL_STREAM)) return NULL;
    const XL6_IrNode* body = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, decl, 3));
    if (!body || body->kind != XL6_IR_NODE_BLOCK || body->childCount != 1) return NULL;
    const XL6_IrNode* stmt = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, body, 0));
    if (!stmt) return NULL;
    XL6_IrNodeId call = xl6IrLocalStreamChild(module, stmt, 0);
    if (stmt->sourceKind == XL6_AST_IF && !target->returnType) {
        const XL6_IrNode* condition = xl6IrNodeGet(module, call);
        const XL6_IrNode* onFalse = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, stmt, 1));
        const XL6_IrNode* elseIfs = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, stmt, 2));
        const XL6_IrNode* onTrue = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, stmt, 3));
        if (!condition || condition->sourceKind != XL6_AST_UNARY || condition->childCount != 1 ||
            !condition->text || strcmp(condition->text, "not") ||
            !onFalse || onFalse->childCount != 1 || !elseIfs || elseIfs->childCount ||
            !onTrue || onTrue->childCount) return NULL;
        call = xl6IrLocalStreamChild(module, condition, 0);
        *failure = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, onFalse, 0));
        const XL6_IrNode* kind = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, *failure, 0));
        *message = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, *failure, 1));
        if (!*failure || (*failure)->sourceKind != XL6_AST_THROW || (*failure)->childCount != 2 ||
            !kind || !kind->text || strcmp(kind->text, "IOError") ||
            !*message || (*message)->sourceKind != XL6_AST_STRING || !(*message)->literalDecoded ||
            !(*message)->literalSize) return NULL;
    } else if (stmt->sourceKind != XL6_AST_RETURN || stmt->childCount != 1) return NULL;
    const XL6_IrCallSite* site = xl6IrCallSiteGet(module, call);
    const XL6_IrCallTarget* native = site ? xl6IrCallTargetGet(module, site->targetSymbol) : NULL;
    const XL6_IrNode* self = site ? xl6IrNodeGet(module, site->receiver) : NULL;
    if (!native || native->kind != XL6_IR_CALL_TARGET_EXTERN_C || !xl6IrLocalStreamBridge(kind, native->runtimeBridge) ||
        !self || self->kind != XL6_IR_NODE_NAME || !self->text || strcmp(self->text, "self") ||
        native->parameterCount != target->parameterCount || site->argumentCount + 1 != target->parameterCount ||
        native->parameterTypes[0] != target->parameterTypes[0] || self->storageType != target->parameterTypes[0] ||
        (*failure ? !xl6IrFindCanonicalBoolType(module) ||
            native->returnType != xl6IrFindCanonicalBoolType(module) : native->returnType != target->returnType))
        return NULL;
    const XL6_IrNode* params = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, decl, 1));
    if (!params || params->childCount != site->argumentCount) return NULL;
    for (size_t i = 0; i < site->argumentCount; ++i) {
        const XL6_IrNode* param = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, params, i));
        const XL6_IrCallArgument* binding = xl6IrCallSiteEvaluationArgument(module, site, i);
        const XL6_IrNode* expression = binding ? xl6IrNodeGet(module, binding->expression) : NULL;
        if (!param || !binding || binding->source != XL6_IR_CALL_ARGUMENT_EXPLICIT ||
            binding->parameter != i || !expression || expression->kind != XL6_IR_NODE_NAME ||
            expression->targetSymbol != param->symbol ||
            native->parameterTypes[i + 1] != target->parameterTypes[i + 1]) return NULL;
    }
    return native;
}

int xl6IrLocalStreamCallGet(
    const XL6_IrModule* module, XL6_IrNodeId origin, XL6_IrLocalStreamCall* call)
{
    memset(call, 0, sizeof(*call));
    call->site = xl6IrCallSiteGet(module, origin);
    call->target = call->site ? xl6IrCallTargetGet(module, call->site->targetSymbol) : NULL;
    if (!call->target || call->site->dispatchKind != XL6_IR_CALL_DISPATCH_DIRECT ||
        call->site->resultType != call->target->returnType ||
        call->site->argumentCount != call->site->fixedParameterCount ||
        call->site->argumentCount > 2 || call->site->variadicAbi != XL6_IR_CALL_VARIADIC_NONE)
        return 0;
    size_t offset = call->site->receiver ? 1 : 0;
    if (call->target->parameterCount != call->site->argumentCount + offset) return 0;
    call->ownerKind = xl6IrLocalStreamClass(module,
        offset ? call->target->parameterTypes[0] : call->target->returnType);
    if (!call->ownerKind) return 0;
    call->native = offset ?
        xl6IrLocalStreamMethod(module, call->target, call->ownerKind, &call->failure, &call->message) :
        xl6IrLocalStreamFactory(module, call->target, call->ownerKind);
    return call->native != NULL;
}

static int xl6IrLocalReadSpanScalarUse(const XL6_IrModule* module, XL6_IrNodeId id)
{
    const XL6_IrNode* node = xl6IrNodeGet(module, id);
    const XL6_IrNode* parent = node ? xl6IrNodeGet(module, node->parent) : NULL;
    if (!parent || xl6IrLocalStreamChild(module, parent, 0) != id) return 0;
    return (parent->kind == XL6_IR_NODE_INDEX && parent->sourceKind == XL6_AST_INDEX &&
            parent->indexWriteAbi == XL6_IR_INDEX_WRITE_NONE &&
            parent->projectionErrorAbi == XL6_IR_ERROR_ABI_MAY_RAISE) ||
           (parent->kind == XL6_IR_NODE_MEMBER && parent->memberAbi == XL6_IR_MEMBER_ABI_BYTES_LENGTH);
}

static int xl6IrLocalReadSpanLoopUse(const XL6_IrModule* module, const XL6_IrNode* loop, XL6_IrNodeId source)
{
    return loop && loop->kind == XL6_IR_NODE_LOOP && loop->sourceKind == XL6_AST_FOR &&
        xl6IrLocalStreamChild(module, loop, 1) == source &&
        (loop->loopAbi == XL6_IR_LOOP_ABI_BYTES_VALUE || loop->loopAbi == XL6_IR_LOOP_ABI_BYTES_INDEX_VALUE);
}

static int xl6IrLocalStreamUses(const XL6_IrModule* module, XL6_IrNodeId id, XL6_IrNodeId declaration,
    XL6_IrNodeId owner, XL6_SymbolId symbol, bool bytes)
{
    const XL6_IrNode* node = xl6IrNodeGet(module, id);
    if (!node) return 0;
    if (id != declaration && (node->symbol == symbol || node->targetSymbol == symbol)) {
        const XL6_IrNode* parent = xl6IrNodeGet(module, node->parent);
        if (node->kind != XL6_IR_NODE_NAME || node->targetSymbol != symbol ||
            xl6IrCleanupEnclosingCallable(module, id) != owner) return 0;
        if (bytes) {
            if (!xl6IrLocalReadSpanScalarUse(module, id) && !xl6IrLocalReadSpanLoopUse(module, parent, id))
                return 0;
        } else {
            XL6_IrLocalStreamCall call;
            if (!parent || parent->kind != XL6_IR_NODE_MEMBER ||
                !xl6IrLocalStreamCallGet(module, parent->parent, &call) || call.site->receiver != id)
                return 0;
        }
    }
    for (size_t i = 0; i < node->childCount; ++i) {
        if (!xl6IrLocalStreamUses(module, xl6IrLocalStreamChild(module, node, i), declaration, owner, symbol, bytes))
            return 0;
    }
    return 1;
}

static XL6_IrNodeId xl6IrLocalStreamInitializerFor(
    const XL6_IrModule* module, XL6_IrNodeId declaration, bool bytes)
{
    const XL6_IrNode* node = xl6IrNodeGet(module, declaration);
    if (!node || node->kind != XL6_IR_NODE_VALUE_DECL || !node->symbol ||
        (node->sourceKind != XL6_AST_VAR_DECL && node->sourceKind != XL6_AST_CONST_DECL)) return 0;
    const XL6_IrType* type = xl6IrTypeGet(&module->types, node->storageType);
    if (bytes ? !type || type->cAbi != XL6_IR_C_ABI_MANAGED_BYTES
              : !xl6IrLocalStreamClass(module, node->storageType)) return 0;
    XL6_IrNodeId owner = xl6IrCleanupEnclosingCallable(module, declaration);
    const XL6_IrNode* function = xl6IrNodeGet(module, owner);
    const XL6_IrValueInitializer* init = xl6IrValueInitializerGet(module, declaration);
    XL6_IrLocalStreamCall call;
    if (!function || function->sourceKind != XL6_AST_FUNC || (function->flags & XL6_AST_FLAG_ASYNC) ||
        xl6IrGeneratorDeclaration(module, function) || !init || init->abi != XL6_IR_INITIALIZER_EXPLICIT ||
        !xl6IrLocalStreamCallGet(module, init->expression, &call) ||
        call.target->returnType != node->storageType ||
        (bytes ? !xl6IrLocalStreamReadSpanSymbol(&call) : call.site->receiver != 0)) return 0;
    for (size_t i = 0; i < module->closureCaptureCount; ++i)
        if (module->closureCaptures[i].sourceSymbol == node->symbol) return 0;
    return xl6IrLocalStreamUses(module, owner, declaration, owner, node->symbol, bytes) ? init->expression : 0;
}

XL6_IrNodeId xl6IrLocalStreamInitializer(const XL6_IrModule* module, XL6_IrNodeId declaration)
{
    return xl6IrLocalStreamInitializerFor(module, declaration, false);
}

XL6_IrNodeId xl6IrLocalReadSpanInitializer(const XL6_IrModule* module, XL6_IrNodeId declaration)
{
    return xl6IrLocalStreamInitializerFor(module, declaration, true);
}

XL6_IrTypeId xl6IrTypeInternLocalStream(XL6_IrModule* module, XL6_IrTypeKind kind)
{
    if (kind != XL6_IR_TYPE_LOCAL_READER && kind != XL6_IR_TYPE_LOCAL_WRITER) return 0;
    for (size_t i = 0; i < module->types.count; ++i)
        if (module->types.items[i].kind == kind) return (XL6_IrTypeId)(i + 1);
    if (!xl6IrGrow((void**)&module->types.items, &module->types.capacity,
            module->types.count, sizeof(*module->types.items))) return 0;
    XL6_IrType* type = &module->types.items[module->types.count];
    memset(type, 0, sizeof(*type));
    type->kind = kind;
    type->cAbi = kind == XL6_IR_TYPE_LOCAL_READER ? XL6_IR_C_ABI_LOCAL_READER_PTR : XL6_IR_C_ABI_LOCAL_WRITER_PTR;
    type->ownershipAbi = XL6_IR_OWNERSHIP_ABI_MANAGED;
    type->nullAbi = XL6_IR_NULL_ABI_POINTER_SENTINEL;
    type->name = xrtStrDup(kind == XL6_IR_TYPE_LOCAL_READER ? "local-io-reader" : "local-io-writer");
    if (!type->name || !xl6IrTypeFinalizeDisplayName(&module->types, type)) {
        xrtFree(type->name);
        memset(type, 0, sizeof(*type));
        return 0;
    }
    return (XL6_IrTypeId)++module->types.count;
}

static XL6_IrTypeKind xl6IrLocalStreamType(const XL6_IrTypePool* pool, XL6_IrTypeId id)
{
    const XL6_IrType* type = xl6IrTypeGet(pool, id);
    if (!type) return 0;
    if ((type->kind == XL6_IR_TYPE_LOCAL_READER && type->cAbi == XL6_IR_C_ABI_LOCAL_READER_PTR) ||
        (type->kind == XL6_IR_TYPE_LOCAL_WRITER && type->cAbi == XL6_IR_C_ABI_LOCAL_WRITER_PTR))
        return type->kind;
    return 0;
}

const char* xl6IrLocalStreamReadSpanSymbol(const XL6_IrLocalStreamCall* call)
{
    if (!call->native || call->ownerKind != XL6_IR_TYPE_LOCAL_READER || call->failure) return NULL;
    switch (call->native->runtimeBridge) {
    case XL6_IR_RUNTIME_BRIDGE_IO_READER_READ:
    case XL6_IR_RUNTIME_BRIDGE_IO_READER_EXACT:
        return "xl6_xrt_io_reader_read_span";
    case XL6_IR_RUNTIME_BRIDGE_IO_READER_ALL:
        return "xl6_xrt_io_reader_all_span";
    default:
        return NULL;
    }
}

XL6_IrNodeId xl6IrLocalReadSpanLoopSource(const XL6_IrModule* module, const XL6_IrNode* loop)
{
    XL6_IrNodeId source = xl6IrLocalStreamChild(module, loop, 1);
    XL6_IrLocalStreamCall call;
    if (!source || !xl6IrLocalReadSpanLoopUse(module, loop, source) ||
        loop->loopResourceAbi != XL6_IR_LOOP_RESOURCE_BYTES_SNAPSHOT_RELEASE ||
        !xl6IrLocalStreamCallGet(module, source, &call) || !xl6IrLocalStreamReadSpanSymbol(&call) ||
        call.target->returnType != loop->loopResourceType) return 0;
    const XL6_IrNode* receiver = xl6IrNodeGet(module, call.site->receiver);
    const XL6_IrStorage* storage = receiver && receiver->kind == XL6_IR_NODE_NAME ?
        xl6IrStorageGet(module, receiver->targetSymbol) : NULL;
    return storage && xl6IrLocalStreamType(&module->types, storage->type) == XL6_IR_TYPE_LOCAL_READER ? source : 0;
}

int xl6IrLoopResourceStorageTypeCompatible(const XL6_IrModule* module, const XL6_IrNode* loop, XL6_IrTypeId type)
{
    if (!loop || loop->kind != XL6_IR_NODE_LOOP || loop->loopResourceAbi == XL6_IR_LOOP_RESOURCE_NONE) return 0;
    if (type == loop->loopResourceType) return 1;
    const XL6_IrType* physical = xl6IrTypeGet(&module->types, type);
    return xl6IrTypeIsCOwned(physical) && physical->kind == XL6_IR_TYPE_BUILTIN &&
        physical->cAbi == XL6_IR_C_ABI_C_BYTES && xl6IrLocalReadSpanLoopSource(module, loop);
}

/* A logical bytes declaration or primitive byte loop can use the existing C-owned bytes carrier.
 * Source types and all public or escaping bytes keep their ordinary ABI. */
static XL6_IrNodeId xl6IrLocalReadSpanStorageInitializer(const XL6_IrModule* module, const XL6_IrStorage* storage)
{
    if (!storage || storage->kind != XL6_IR_STORAGE_LOCAL || storage->cellType) return 0;
    const XL6_IrType* physical = xl6IrTypeGet(&module->types, storage->type);
    if (!xl6IrTypeIsCOwned(physical) || physical->cAbi != XL6_IR_C_ABI_C_BYTES ||
        physical->kind != XL6_IR_TYPE_BUILTIN) return 0;
    const XL6_IrNode* decl = xl6IrNodeGet(module, storage->declaration);
    if (!decl || storage->owner != xl6IrCleanupEnclosingCallable(module, storage->declaration)) return 0;
    if (decl->kind == XL6_IR_NODE_LOOP) return xl6IrLocalReadSpanLoopSource(module, decl);

    const XL6_IrType* logical = xl6IrTypeGet(&module->types, decl->storageType);
    if (!logical || logical->cAbi != XL6_IR_C_ABI_MANAGED_BYTES || decl->symbol != storage->symbol) return 0;
    const XL6_IrValueInitializer* init = xl6IrValueInitializerGet(module, storage->declaration);
    return init && init->abi == XL6_IR_INITIALIZER_EXPLICIT ? init->expression : 0;
}

const XL6_IrStorage* xl6IrLocalReadSpanStorage(const XL6_IrModule* module, XL6_IrNodeId id)
{
    const XL6_IrNode* name = xl6IrNodeGet(module, id);
    const XL6_IrStorage* storage = name && name->kind == XL6_IR_NODE_NAME ?
        xl6IrStorageGet(module, name->targetSymbol) : NULL;
    return xl6IrLocalReadSpanStorageInitializer(module, storage) ? storage : NULL;
}

static int xl6IrLocalReadSpanDeclared(const XL6_IrModule* module, XL6_IrNodeId origin, XL6_IrTypeId type)
{
    const XL6_IrNode* call = xl6IrNodeGet(module, origin);
    const XL6_IrNode* decl = call ? xl6IrNodeGet(module, call->parent) : NULL;
    if (!decl) return 0;
    if (decl->kind == XL6_IR_NODE_LOOP) {
        for (size_t i = 0; i < module->loopOwnerCount; ++i) {
            const XL6_IrLoopOwner* owner = &module->loopOwners[i];
            if (!owner->target && owner->origin == call->parent && owner->type == type) {
                const XL6_IrStorage* slot = xl6IrStorageGet(module, owner->symbol);
                return slot && slot->declaration == call->parent &&
                    xl6IrLocalReadSpanStorageInitializer(module, slot) == origin;
            }
        }
        return 0;
    }
    const XL6_IrStorage* storage = decl->kind == XL6_IR_NODE_VALUE_DECL ?
        xl6IrStorageGet(module, decl->symbol) : NULL;
    return storage && storage->type == type && storage->declaration == call->parent &&
        xl6IrLocalReadSpanStorageInitializer(module, storage) == origin;
}

int xl6IrLocalStreamInstructionCompatible(const XL6_IrModule* module, const XL6_IrInstruction* i,
    XL6_IrLocalStreamCall* call)
{
    if (i->kind != XL6_IR_INSTR_RUNTIME_CALL || !i->result || i->targetSymbol ||
        i->firstOperand > module->operandCount || i->operandCount > module->operandCount - i->firstOperand ||
        !xl6IrLocalStreamCallGet(module, i->origin, call)) return 0;
    size_t offset = call->site->receiver ? 1 : 0;
    bool span = i->runtimeOp == XL6_IR_RUNTIME_LOCAL_STREAM_READ_SPAN;
    if (i->operandCount != offset + call->site->argumentCount ||
        i->runtimeOp != (!offset ? XL6_IR_RUNTIME_LOCAL_STREAM_OPEN :
            span ? XL6_IR_RUNTIME_LOCAL_STREAM_READ_SPAN : XL6_IR_RUNTIME_LOCAL_STREAM_CALL)) return 0;
    if (offset) {
        const XL6_IrNode* receiver = xl6IrNodeGet(module, call->site->receiver);
        const XL6_IrInstruction* load = xl6IrValueDefinition(module, module->operands[i->firstOperand], NULL);
        if (!receiver || !load || load->kind != XL6_IR_INSTR_LOAD ||
            receiver->targetSymbol != load->targetSymbol ||
            xl6IrLocalStreamType(&module->types, load->type) != call->ownerKind) return 0;
        if (span) {
            const XL6_IrType* type = xl6IrTypeGet(&module->types, i->type);
            if (!xl6IrLocalStreamReadSpanSymbol(call) ||
                (!xl6IrLocalReadSpanScalarUse(module, i->origin) &&
                 !xl6IrLocalReadSpanDeclared(module, i->origin, i->type)) ||
                !xl6IrTypeIsCOwned(type) || type->kind != XL6_IR_TYPE_BUILTIN ||
                type->cAbi != XL6_IR_C_ABI_C_BYTES) return 0;
        } else if (i->type != call->native->returnType) return 0;
    } else if (xl6IrLocalStreamType(&module->types, i->type) != call->ownerKind) return 0;
    for (size_t p = offset; p < i->operandCount; ++p) {
        const XL6_IrInstruction* arg = xl6IrValueDefinition(module, module->operands[i->firstOperand + p], NULL);
        if (!arg || arg->type != call->native->parameterTypes[p]) return 0;
    }
    return 1;
}

static int xl6IrVerifyLocalStreams(const XL6_IrModule* module, XL6_DiagList* diags)
{
    int hasLocalStream = 0;
    for (size_t n = 0; n < module->types.count && !hasLocalStream; ++n)
        hasLocalStream = xl6IrLocalStreamType(&module->types, (XL6_IrTypeId)(n + 1)) != 0;
    if (!hasLocalStream) return 1;
    for (size_t n = 0; n < module->storageCount; ++n) {
        const XL6_IrStorage* storage = &module->storages[n];
        XL6_IrNodeId init = xl6IrLocalReadSpanStorageInitializer(module, storage);
        if (init && xl6IrNodeGet(module, storage->declaration)->kind != XL6_IR_NODE_LOOP &&
            xl6IrLocalReadSpanInitializer(module, storage->declaration) != init) goto invalid;
        XL6_IrTypeKind kind = xl6IrLocalStreamType(&module->types, storage->type);
        if (!kind) continue;
        const XL6_IrNode* decl = xl6IrNodeGet(module, storage->declaration);
        if (!decl || xl6IrLocalStreamClass(module, decl->storageType) != kind ||
            decl->symbol != storage->symbol || storage->kind != XL6_IR_STORAGE_LOCAL ||
            storage->cellType || storage->owner != xl6IrCleanupEnclosingCallable(module, storage->declaration) ||
            !xl6IrLocalStreamInitializer(module, storage->declaration)) goto invalid;
    }
    for (size_t n = 0; n < module->instructionCount; ++n) {
        const XL6_IrInstruction* i = &module->instructions[n];
        if (xl6IrLocalStreamType(&module->types, i->type) && i->kind != XL6_IR_INSTR_LOAD &&
            i->kind != XL6_IR_INSTR_STORE && i->kind != XL6_IR_INSTR_RELEASE &&
            !(i->kind == XL6_IR_INSTR_RUNTIME_CALL && i->runtimeOp == XL6_IR_RUNTIME_LOCAL_STREAM_OPEN))
            goto invalid;
        if (i->firstOperand > module->operandCount || i->operandCount > module->operandCount - i->firstOperand)
            continue;
        const XL6_IrStorage* storage = xl6IrStorageGet(module, i->targetSymbol);
        XL6_IrNodeId span = xl6IrLocalReadSpanStorageInitializer(module, storage);
        if (span) {
            if (i->type != storage->type || (i->kind != XL6_IR_INSTR_STORE &&
                i->kind != XL6_IR_INSTR_LOAD && i->kind != XL6_IR_INSTR_RELEASE)) goto invalid;
            if (i->kind == XL6_IR_INSTR_STORE) {
                const XL6_IrInstruction* input = i->operandCount == 1 ?
                    xl6IrValueDefinition(module, module->operands[i->firstOperand], NULL) : NULL;
                if (!input || i->origin != storage->declaration || input->origin != span ||
                    input->kind != XL6_IR_INSTR_RUNTIME_CALL ||
                    input->runtimeOp != XL6_IR_RUNTIME_LOCAL_STREAM_READ_SPAN) goto invalid;
            }
        }
        for (size_t p = 0; p < i->operandCount; ++p) {
            const XL6_IrInstruction* input = xl6IrValueDefinition(module, module->operands[i->firstOperand + p], NULL);
            if (input && input->kind == XL6_IR_INSTR_LOAD &&
                xl6IrLocalReadSpanStorageInitializer(module, xl6IrStorageGet(module, input->targetSymbol))) {
                if (p != 0 || i->kind != XL6_IR_INSTR_RUNTIME_CALL ||
                    (i->runtimeOp != XL6_IR_RUNTIME_CBYTES_AT && i->runtimeOp != XL6_IR_RUNTIME_CBYTES_LENGTH))
                    goto invalid;
            }
            if (!input || !xl6IrLocalStreamType(&module->types, input->type)) continue;
            if (i->kind == XL6_IR_INSTR_RUNTIME_CALL && p == 0 &&
                (i->runtimeOp == XL6_IR_RUNTIME_LOCAL_STREAM_CALL ||
                 i->runtimeOp == XL6_IR_RUNTIME_LOCAL_STREAM_READ_SPAN))
                continue;
            if (input->runtimeOp != XL6_IR_RUNTIME_LOCAL_STREAM_OPEN || p != 0) goto invalid;
            if (i->kind == XL6_IR_INSTR_ERROR_TEST) continue;
            if (i->kind == XL6_IR_INSTR_STORE) {
                if (storage && storage->declaration == i->origin &&
                    xl6IrLocalStreamInitializer(module, storage->declaration) == input->origin) continue;
            }
            goto invalid;
        }
    }
    return 1;
invalid:
    return xl6IrDiag(diags, NULL, "XLIR private file stream escapes its verified lexical owner");
}
