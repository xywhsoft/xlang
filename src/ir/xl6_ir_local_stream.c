/* Lowering preserves the nominal class on the typed syntax. A private native
 * owner is valid only for a verified factory and verified receiver uses. */
static XL6_IrNodeId xl6IrLocalStreamChild(
    const XL6_IrModule* module, const XL6_IrNode* node, size_t index)
{
    return node && index < node->childCount ? module->children[node->firstChild + index] : 0;
}

static const char* xl6IrLocalLeafDestroy(XL6_IrTypeKind kind)
{
    if (xl6IrLocalDigestKind(kind)) return xl6IrLocalDigestStream(kind)->destroy;
    switch (kind) {
    case XL6_IR_TYPE_LOCAL_DATETIME: return "xl6DateTimeDestroyV1";
    case XL6_IR_TYPE_LOCAL_REGEX: return "xl6RegexDestroyV1";
    case XL6_IR_TYPE_LOCAL_REGEX_OFFSETS: return "xl6RegexMatchDestroyV1";
    case XL6_IR_TYPE_LOCAL_PATTERN: return "xl6PatternDestroyV1";
    case XL6_IR_TYPE_LOCAL_PATTERN_OPTIONS: return "xl6PatternOptionsDestroyV1";
    case XL6_IR_TYPE_LOCAL_BUFFER: return "xl6BufferDestroyV1";
    case XL6_IR_TYPE_LOCAL_RANDOM: return "xl6_xrt_rng_destroy";
    case XL6_IR_TYPE_LOCAL_SIPHASHER: return "xl6_xrt_siphasher64_destroy";
    case XL6_IR_TYPE_LOCAL_PATH_PARTS: return "xl6_xrt_fs_path_parts_destroy";
    case XL6_IR_TYPE_LOCAL_PATH_ITERATOR: return "xl6_xrt_fs_path_iter_destroy";
    case XL6_IR_TYPE_LOCAL_NET_ADDRESS: return "xl6NetAddressDestroyV1";
    case XL6_IR_TYPE_LOCAL_NET_ADDRESS_LIST: return "xl6NetAddressListDestroyV1";
    case XL6_IR_TYPE_LOCAL_FS_ROOT:
    case XL6_IR_TYPE_LOCAL_FS_FILE:
    case XL6_IR_TYPE_LOCAL_FS_INFO:
    case XL6_IR_TYPE_LOCAL_FS_DIR: return xl6IrLocalFsOwnerDestroy(kind);
    case XL6_IR_TYPE_LOCAL_UTF8_VALIDATOR: return "xl6UnicodeValidatorDestroyV1";
    default: return xl6IrLocalNetInterfaceDestroy(kind);
    }
}

static const XL6_IrClassField* xl6IrLocalPatternCode(const XL6_IrModule*, XL6_IrTypeId);

static XL6_IrTypeKind xl6IrLocalStreamClass(const XL6_IrModule* module, XL6_IrTypeId id)
{
    const XL6_IrType* type = xl6IrTypeGet(&module->types, id);
    if (type && type->kind == XL6_IR_TYPE_NULLABLE && type->cAbi == XL6_IR_C_ABI_RUNTIME_XVALUE_PTR &&
        type->nullAbi == XL6_IR_NULL_ABI_XVALUE_SENTINEL && type->paramCount == 1 && type->params) {
        const XL6_IrType* element = xl6IrTypeGet(&module->types, type->params[0]);
        if (element && element->kind == XL6_IR_TYPE_CLASS &&
            xl6IrLocalStreamClass(module, type->params[0]) == XL6_IR_TYPE_LOCAL_XID)
            return XL6_IR_TYPE_LOCAL_XID_OPTIONAL;
    }
    const XL6_IrNode* decl = type ? xl6IrSymbolNodeGet(module, type->nominalSymbol) : NULL;
    if (!type || type->kind != XL6_IR_TYPE_CLASS || type->cAbi != XL6_IR_C_ABI_RUNTIME_XVALUE_PTR ||
        !decl || decl->sourceKind != XL6_AST_CLASS || !(decl->flags & XL6_AST_FLAG_STDLIB_LOCAL_OWNER) ||
        !decl->text) return 0;
    if (strcmp(decl->text, "IoReader") == 0) return XL6_IR_TYPE_LOCAL_READER;
    if (strcmp(decl->text, "IoWriter") == 0) return XL6_IR_TYPE_LOCAL_WRITER;
    if (strcmp(decl->text, "IoLineReader") == 0 &&
        xl6IrResidentNativeResourceField(module, id, "xl6_xrt_io_lines_destroy")) return XL6_IR_TYPE_LOCAL_LINES;
    if (strcmp(decl->text, "Xid") == 0) {
        const XL6_IrClassLayout* layout = xl6IrBuildClassLayoutByType(module, id);
        return layout && !layout->baseType && !layout->fieldCount ? XL6_IR_TYPE_LOCAL_XID : 0;
    }
    if (strcmp(decl->text, "Pattern") == 0)
        return xl6IrLocalPatternCode(module, id) ? XL6_IR_TYPE_LOCAL_PATTERN : 0;
    XL6_IrTypeKind kind;
    if (strcmp(decl->text, "DateTime") == 0) kind = XL6_IR_TYPE_LOCAL_DATETIME;
    else if (strcmp(decl->text, "Regex") == 0) kind = XL6_IR_TYPE_LOCAL_REGEX;
    else if (strcmp(decl->text, "RegexMatch") == 0) kind = XL6_IR_TYPE_LOCAL_REGEX_OFFSETS;
    else if (strcmp(decl->text, "PatternOptions") == 0) kind = XL6_IR_TYPE_LOCAL_PATTERN_OPTIONS;
    else if (strcmp(decl->text, "Buffer") == 0) kind = XL6_IR_TYPE_LOCAL_BUFFER;
    else if (strcmp(decl->text, "Random") == 0) kind = XL6_IR_TYPE_LOCAL_RANDOM;
    else if (strcmp(decl->text, "SipHasher64") == 0) kind = XL6_IR_TYPE_LOCAL_SIPHASHER;
    else if (strcmp(decl->text, "PathParts") == 0) kind = XL6_IR_TYPE_LOCAL_PATH_PARTS;
    else if (strcmp(decl->text, "PathIterator") == 0) kind = XL6_IR_TYPE_LOCAL_PATH_ITERATOR;
    else if (strcmp(decl->text, "FileRoot") == 0) kind = XL6_IR_TYPE_LOCAL_FS_ROOT;
    else if (strcmp(decl->text, "File") == 0) kind = XL6_IR_TYPE_LOCAL_FS_FILE;
    else if (strcmp(decl->text, "FileStat") == 0) kind = XL6_IR_TYPE_LOCAL_FS_INFO;
    else if (strcmp(decl->text, "DirectoryIterator") == 0) kind = XL6_IR_TYPE_LOCAL_FS_DIR;
    else if (strcmp(decl->text, "NetAddress") == 0) kind = XL6_IR_TYPE_LOCAL_NET_ADDRESS;
    else if (strcmp(decl->text, "NetAddressList") == 0) kind = XL6_IR_TYPE_LOCAL_NET_ADDRESS_LIST;
    else if (strcmp(decl->text, "NetInterfaceList") == 0) kind = XL6_IR_TYPE_LOCAL_NET_INTERFACE_LIST;
    else if (strcmp(decl->text, "NetInterface") == 0) kind = XL6_IR_TYPE_LOCAL_NET_INTERFACE;
    else if (strcmp(decl->text, "NetInterfaceAddress") == 0) kind = XL6_IR_TYPE_LOCAL_NET_INTERFACE_ADDRESS;
    else if (strcmp(decl->text, "Utf8Validator") == 0) kind = XL6_IR_TYPE_LOCAL_UTF8_VALIDATOR;
    else {
        size_t i = 0;
        while (i < XL6_IR_LOCAL_DIGEST_COUNT && strcmp(decl->text, xl6IrLocalDigestGet(i)->streamClass)) ++i;
        if (i == XL6_IR_LOCAL_DIGEST_COUNT) return 0;
        kind = (XL6_IrTypeKind)(XL6_IR_TYPE_LOCAL_DIGEST_Md5 + i);
    }
    const XL6_IrClassLayout* layout = xl6IrBuildClassLayoutByType(module, id);
    return layout && layout->fieldCount == 1 && !layout->baseType &&
        xl6IrResidentNativeResourceField(module, id, xl6IrLocalLeafDestroy(kind)) ? kind : 0;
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
    case XL6_IR_RUNTIME_BRIDGE_IO_READER_INTO:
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
    case XL6_IR_RUNTIME_BRIDGE_IO_WRITER_TO_BYTES:
    case XL6_IR_RUNTIME_BRIDGE_IO_WRITER_WRITE_BUFFER:
    case XL6_IR_RUNTIME_BRIDGE_IO_WRITER_ALL_BUFFER:
        return kind == XL6_IR_TYPE_LOCAL_WRITER;
    case XL6_IR_RUNTIME_BRIDGE_IO_LINES_CLOSE:
    case XL6_IR_RUNTIME_BRIDGE_IO_LINES_ADVANCE:
    case XL6_IR_RUNTIME_BRIDGE_IO_LINES_BYTES:
    case XL6_IR_RUNTIME_BRIDGE_IO_LINES_ENDING:
        return kind == XL6_IR_TYPE_LOCAL_LINES;
    default:
        return 0;
    }
}

static bool xl6IrLocalLeafAbi(const XL6_IrType* type)
{
    if (!type) return false;
    switch (type->cAbi) {
    case XL6_IR_C_ABI_BOOL:
    case XL6_IR_C_ABI_I64:
    case XL6_IR_C_ABI_U64:
    case XL6_IR_C_ABI_F64:
    case XL6_IR_C_ABI_TIME_I64:
    case XL6_IR_C_ABI_MANAGED_STRING:
        return true;
    default:
        return false;
    }
}

typedef struct XL6_IrLocalBufferBytesOverload {
    const char* boxed;
    const char* span;
    size_t operand;
    size_t count;
} XL6_IrLocalBufferBytesOverload;

static const XL6_IrLocalBufferBytesOverload* xl6IrLocalBufferBytesOverload(const XL6_IrCallTarget* target)
{
    static const XL6_IrLocalBufferBytesOverload overloads[] = {
        {"xl6BufferFromBytesV1", "xl6BufferFromBytesSpanV1", 0, 2},
        {"xl6BufferAssignBytesV1", "xl6BufferAssignBytesSpanV1", 1, 3},
        {"xl6BufferAppendBytesV1", "xl6BufferAppendBytesSpanV1", 1, 3},
        {"xl6BufferInsertBytesV1", "xl6BufferInsertBytesSpanV1", 2, 4}
    };
    if (!target->cName) return NULL;
    for (size_t i = 0; i < sizeof(overloads) / sizeof(overloads[0]); ++i) {
        const XL6_IrLocalBufferBytesOverload* overload = &overloads[i];
        if (target->parameterCount == overload->count &&
            (!strcmp(target->cName, overload->boxed) || !strcmp(target->cName, overload->span))) return overload;
    }
    return NULL;
}

static bool xl6IrLocalBufferBytesParameter(const XL6_IrCallTarget* target, size_t p, const XL6_IrType* type)
{
    if (!type || type->kind != XL6_IR_TYPE_BUILTIN || !target->parameterAbis ||
        target->parameterAbis[p] != XL6_IR_PARAMETER_ABI_BORROW) return false;
    const XL6_IrLocalBufferBytesOverload* overload = xl6IrLocalBufferBytesOverload(target);
    if (!overload || p != overload->operand) return false;
    if (!strcmp(target->cName, overload->boxed))
        return type->cAbi == XL6_IR_C_ABI_MANAGED_BYTES &&
            target->parameterPhysicalAbis[p] == XL6_IR_CALL_PARAMETER_PHYSICAL_DIRECT;
    return type->cAbi == XL6_IR_C_ABI_C_BYTES && xl6IrTypeIsCOwned(type) &&
        target->parameterPhysicalAbis[p] == XL6_IR_CALL_PARAMETER_PHYSICAL_C_SPAN_BORROW;
}

/* Only the proven owner field is substituted. Every other value still uses
 * its direct native ABI, including strings and all evaluated defaults. */
static bool xl6IrLocalLeafArguments(
    const XL6_IrModule* module, const XL6_IrCallTarget* target, size_t first)
{
    for (size_t p = first; p < target->parameterCount; ++p) {
        if (!target->parameterPhysicalAbis || !target->parameterTypes) return false;
        const XL6_IrType* type = xl6IrTypeGet(&module->types, target->parameterTypes[p]);
        if ((!xl6IrLocalLeafAbi(type) || target->parameterPhysicalAbis[p] != XL6_IR_CALL_PARAMETER_PHYSICAL_DIRECT) &&
            !xl6IrLocalBufferBytesParameter(target, p, type)) return false;
    }
    return true;
}

static bool xl6IrLocalRandomBridgeTargetMatches(const XL6_IrModule*, const XL6_IrCallTarget*);

typedef struct XL6_IrLocalFsFactory {
    XL6_IrRuntimeBridgeKind bridge;
    XL6_IrTypeKind result;
    XL6_IrTypeKind borrowed;
} XL6_IrLocalFsFactory;

static const XL6_IrLocalFsFactory* xl6IrLocalFsFactoryGet(XL6_IrRuntimeBridgeKind bridge)
{
    static const XL6_IrLocalFsFactory factories[] = {
        {XL6_IR_RUNTIME_BRIDGE_FS_ROOT_CREATE, XL6_IR_TYPE_LOCAL_FS_ROOT, XL6_IR_TYPE_INVALID},
        {XL6_IR_RUNTIME_BRIDGE_FS_ROOT_OPEN_ROOT, XL6_IR_TYPE_LOCAL_FS_ROOT, XL6_IR_TYPE_LOCAL_FS_ROOT},
        {XL6_IR_RUNTIME_BRIDGE_FS_ROOT_OPEN_FILE, XL6_IR_TYPE_LOCAL_FS_FILE, XL6_IR_TYPE_LOCAL_FS_ROOT},
        {XL6_IR_RUNTIME_BRIDGE_FS_FILE_OPEN, XL6_IR_TYPE_LOCAL_FS_FILE, XL6_IR_TYPE_INVALID},
        {XL6_IR_RUNTIME_BRIDGE_FS_FILE_TEMP, XL6_IR_TYPE_LOCAL_FS_FILE, XL6_IR_TYPE_INVALID},
        {XL6_IR_RUNTIME_BRIDGE_FS_INFO_PATH, XL6_IR_TYPE_LOCAL_FS_INFO, XL6_IR_TYPE_INVALID},
        {XL6_IR_RUNTIME_BRIDGE_FS_INFO_FILE, XL6_IR_TYPE_LOCAL_FS_INFO, XL6_IR_TYPE_LOCAL_FS_FILE},
        {XL6_IR_RUNTIME_BRIDGE_FS_ROOT_STAT, XL6_IR_TYPE_LOCAL_FS_INFO, XL6_IR_TYPE_LOCAL_FS_ROOT},
        {XL6_IR_RUNTIME_BRIDGE_FS_DIR_OPEN, XL6_IR_TYPE_LOCAL_FS_DIR, XL6_IR_TYPE_INVALID},
        {XL6_IR_RUNTIME_BRIDGE_FS_ROOT_OPEN_DIR, XL6_IR_TYPE_LOCAL_FS_DIR, XL6_IR_TYPE_LOCAL_FS_ROOT},
        {XL6_IR_RUNTIME_BRIDGE_FS_INFO_DIRECTORY, XL6_IR_TYPE_LOCAL_FS_INFO, XL6_IR_TYPE_LOCAL_FS_DIR},
    };
    for (size_t i = 0; i < sizeof(factories) / sizeof(factories[0]); ++i)
        if (factories[i].bridge == bridge) return &factories[i];
    return NULL;
}

static bool xl6IrLocalOwnerNativeFactory(
    const XL6_IrModule* module, const XL6_IrCallTarget* target, XL6_IrTypeKind kind, size_t firstDirect)
{
    if (!target || target->kind != XL6_IR_CALL_TARGET_NATIVE_FACTORY) return false;
    if (xl6IrLocalOwnerIsLeaf(kind)) {
        const XL6_IrClassField* field = xl6IrResidentNativeResourceField(
            module, target->returnType, xl6IrLocalLeafDestroy(kind));
        if (xl6IrLocalDigestKind(kind)) {
            const XL6_IrLocalDigest* digest = xl6IrLocalDigestStream(kind);
            return field && !firstDirect && target->cName &&
                (!strcmp(target->cName, digest->create) ||
                 (digest->createSpan && !strcmp(target->cName, digest->createSpan))) &&
                xl6IrCallTargetNativeClassResultField(module, target) == field &&
                target->errorPhysicalAbi == XL6_IR_CALL_ERROR_PHYSICAL_XRT_THREAD_ERROR &&
                xl6IrRuntimeDirectBridgeTargetMatches(module, target);
        }
        if (kind == XL6_IR_TYPE_LOCAL_NET_ADDRESS_LIST)
            return field && xl6IrCallTargetNativeClassResultField(module, target) == field &&
                target->cName && !strcmp(target->cName, "xl6NetAddressListResolveV1") &&
                target->parameterCount == 3 && target->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_TEXT_VALUE &&
                target->errorPhysicalAbi == XL6_IR_CALL_ERROR_PHYSICAL_FOREIGN_SCOPE &&
                xl6IrLocalLeafArguments(module, target, firstDirect);
        if (kind == XL6_IR_TYPE_LOCAL_RANDOM)
            return field && xl6IrCallTargetNativeClassResultField(module, target) == field &&
                (target->runtimeBridgeOperation == XL6_IR_RUNTIME_BRIDGE_OPERATION_RNG_CREATE ||
                 target->runtimeBridgeOperation == XL6_IR_RUNTIME_BRIDGE_OPERATION_RNG_CREATE_DEFAULT) &&
                xl6IrLocalRandomBridgeTargetMatches(module, target);
        if (xl6IrLocalFsOwnerKind(kind)) {
            const XL6_IrLocalFsFactory* fs = xl6IrLocalFsFactoryGet(target->runtimeBridge);
            if (!fs || fs->result != kind || (fs->borrowed != XL6_IR_TYPE_INVALID) != firstDirect ||
                !field || xl6IrCallTargetNativeClassResultField(module, target) != field ||
                target->errorPhysicalAbi != XL6_IR_CALL_ERROR_PHYSICAL_XRT_THREAD_ERROR ||
                !xl6IrRuntimeVfsBridgeTargetMatches(module, target)) return false;
            if (!firstDirect) return true;
            const XL6_IrTypeId ownerType = target->parameterTypes[0];
            const XL6_IrClassField* owner = xl6IrResidentNativeResourceField(module, ownerType,
                xl6IrLocalFsOwnerDestroy(fs->borrowed));
            return owner && xl6IrLocalStreamClass(module, ownerType) == fs->borrowed &&
                xl6IrCallTargetNativeClassPhysicalField(module, target, 0) == owner;
        }
        if (kind == XL6_IR_TYPE_LOCAL_PATH_PARTS || kind == XL6_IR_TYPE_LOCAL_PATH_ITERATOR)
            return field && xl6IrCallTargetNativeClassResultField(module, target) == field &&
                target->runtimeBridge == (kind == XL6_IR_TYPE_LOCAL_PATH_PARTS
                    ? XL6_IR_RUNTIME_BRIDGE_FS_PATH_PARTS_CREATE : XL6_IR_RUNTIME_BRIDGE_FS_PATH_ITER_CREATE) &&
                target->errorPhysicalAbi == XL6_IR_CALL_ERROR_PHYSICAL_XRT_THREAD_ERROR &&
                xl6IrRuntimeVfsBridgeTargetMatches(module, target);
        return field && xl6IrCallTargetNativeClassResultField(module, target) == field &&
            target->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_TEXT_VALUE &&
            target->errorPhysicalAbi == XL6_IR_CALL_ERROR_PHYSICAL_XRT_THREAD_ERROR &&
            xl6IrLocalLeafArguments(module, target, firstDirect);
    }
    if (kind == XL6_IR_TYPE_LOCAL_READER)
        return target->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_IO_READER_OPEN ||
            target->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_IO_READER_BYTES ||
            target->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_IO_READER_STDIN;
    return kind == XL6_IR_TYPE_LOCAL_WRITER &&
        (target->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_IO_WRITER_OPEN ||
         target->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_IO_WRITER_STANDARD ||
         target->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_IO_WRITER_BUFFER);
}

static bool xl6IrLocalDirectCall(const XL6_IrModule*, XL6_IrNodeId, XL6_IrLocalStreamCall*);
static bool xl6IrLocalReadSpanSyncContext(const XL6_IrModule*, XL6_IrNodeId);
static XL6_IrNodeId xl6IrLocalSingleReturn(const XL6_IrModule*, const XL6_IrNode*);

static bool xl6IrLocalBindOwnerArgument(const XL6_IrModule* module,
    XL6_IrLocalStreamCall* call, size_t operand, XL6_IrTypeKind kind)
{
    size_t parameter = operand - (call->site->receiver ? 1 : 0);
    for (size_t p = 0; p < call->site->argumentCount; ++p) {
        const XL6_IrCallArgument* binding = xl6IrCallSiteEvaluationArgument(module, call->site, p);
        if (!binding || binding->parameter != parameter) continue;
        if (binding->source != XL6_IR_CALL_ARGUMENT_EXPLICIT || !binding->expression) return false;
        call->ownerArguments[operand] = (XL6_IrLocalOwnerArgument){binding->expression, kind};
        return true;
    }
    return false;
}

/* Reader and writer accessors preserve the native descriptor itself. */
static const XL6_IrNode* xl6IrLocalStreamHandleSource(const XL6_IrModule* module,
    XL6_IrLocalStreamCall* call, XL6_IrNodeId origin, XL6_IrTypeId pointerType, size_t operand, XL6_IrTypeKind kind)
{
    XL6_IrTypeId type = call->target->parameterTypes[operand];
    const XL6_IrRuntimeBridgeKind bridge = kind == XL6_IR_TYPE_LOCAL_WRITER ?
        XL6_IR_RUNTIME_BRIDGE_IO_WRITER_HANDLE : XL6_IR_RUNTIME_BRIDGE_IO_READER_HANDLE;
    XL6_IrLocalStreamCall getter;
    if (xl6IrLocalStreamClass(module, type) != kind || !xl6IrLocalDirectCall(module, origin, &getter) ||
        !getter.site->receiver || getter.site->argumentCount || getter.target->runtimeBridge != bridge ||
        !xl6IrRuntimeIoBridgeTargetMatches(module, getter.target) || getter.target->parameterTypes[0] != type ||
        getter.site->resultType != pointerType || getter.target->returnType != pointerType ||
        !xl6IrLocalBindOwnerArgument(module, call, operand, kind)) return NULL;
    return xl6IrNodeGet(module, getter.site->receiver);
}

/* Match Buffer.nativeHandle() in the standard forwarding body. Borrow
 * the verified Buffer owner until the native call and its cleanup complete. */
static const XL6_IrNode* xl6IrLocalBufferHandleSource(const XL6_IrModule* module,
    XL6_IrLocalStreamCall* result, XL6_IrNodeId origin, XL6_IrTypeId pointerType, size_t operand)
{
    XL6_IrTypeId type = result->target->parameterTypes[operand];
    if (xl6IrLocalStreamClass(module, type) != XL6_IR_TYPE_LOCAL_BUFFER) return NULL;
    XL6_IrLocalStreamCall getter;
    if (!xl6IrLocalDirectCall(module, origin, &getter) || getter.site->argumentCount || !getter.site->receiver ||
        getter.site->resultType != pointerType || getter.target->returnType != pointerType ||
        getter.target->kind != XL6_IR_CALL_TARGET_EXTERN_C || !getter.target->cName ||
        strcmp(getter.target->cName, "xl6BufferHandleV1") ||
        getter.target->runtimeBridge != XL6_IR_RUNTIME_BRIDGE_TEXT_VALUE || getter.target->parameterCount != 1 ||
        getter.target->parameterTypes[0] != type ||
        getter.target->producerErrorPhysicalAbi != XL6_IR_CALL_ERROR_PHYSICAL_XRT_THREAD_ERROR ||
        getter.target->errorPhysicalAbi != XL6_IR_CALL_ERROR_PHYSICAL_FOREIGN_SCOPE ||
        xl6IrCallTargetNativeAccessField(module, getter.target, 0) !=
            xl6IrResidentNativeResourceField(module, type, "xl6BufferDestroyV1")) return NULL;
    return xl6IrLocalBindOwnerArgument(module, result, operand, XL6_IR_TYPE_LOCAL_BUFFER) ?
        xl6IrNodeGet(module, getter.site->receiver) : NULL;
}

static const XL6_IrCallTarget* xl6IrLocalStreamFactory(
    const XL6_IrModule* module, XL6_IrLocalStreamCall* result)
{
    const XL6_IrCallTarget* target = result->target;
    const XL6_IrTypeKind kind = result->ownerKind;
    if (target->kind == XL6_IR_CALL_TARGET_NATIVE_FACTORY) {
        const XL6_IrLocalFsFactory* fs = xl6IrLocalFsOwnerKind(kind) ?
            xl6IrLocalFsFactoryGet(target->runtimeBridge) : NULL;
        const bool borrowed = fs && fs->borrowed != XL6_IR_TYPE_INVALID;
        if (!xl6IrLocalOwnerNativeFactory(module, target, kind, borrowed) ||
            (borrowed && !xl6IrLocalBindOwnerArgument(module, result, 0, fs->borrowed))) return NULL;
        return target;
    }

    const XL6_IrNode* decl = xl6IrNodeGet(module, target->declaration);
    if (target->kind != XL6_IR_CALL_TARGET_INTERNAL || !decl ||
        !(decl->flags & XL6_AST_FLAG_STDLIB_LOCAL_OWNER)) return NULL;
    const XL6_IrNode* body = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, decl, 3));
    const XL6_IrNode* ret = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, body, 0));
    XL6_IrNodeId call = xl6IrLocalStreamChild(module, ret, 0);
    const XL6_IrCallSite* site = xl6IrCallSiteGet(module, call);
    const XL6_IrCallTarget* native = site ? xl6IrCallTargetGet(module, site->targetSymbol) : NULL;
    /* Line construction takes the underlying stream from a certified reader.
     * Only the forwarding wrapper can prove provenance of the point argument. */
    const bool lines = kind == XL6_IR_TYPE_LOCAL_LINES && native &&
        native->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_IO_LINES_CREATE &&
        xl6IrRuntimeIoBridgeTargetMatches(module, native) &&
        native->errorPhysicalAbi == XL6_IR_CALL_ERROR_PHYSICAL_XRT_THREAD_ERROR &&
        xl6IrLocalReadSpanSyncContext(module, result->site->origin);
    const bool bufferReader = kind == XL6_IR_TYPE_LOCAL_READER && native &&
        native->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_IO_READER_BUFFER &&
        xl6IrRuntimeIoBridgeTargetMatches(module, native);
    if (!body || body->kind != XL6_IR_NODE_BLOCK || body->childCount != 1 || !ret ||
        ret->sourceKind != XL6_AST_RETURN || ret->childCount != 1 ||
        (!lines && !bufferReader && !xl6IrLocalOwnerNativeFactory(module, native, kind, 0)) || site->receiver ||
        ((lines || kind == XL6_IR_TYPE_LOCAL_PATH_PARTS || kind == XL6_IR_TYPE_LOCAL_PATH_ITERATOR ||
          xl6IrLocalFsOwnerKind(kind)) &&
         (site->callKind != XL6_SEM_CALL_CONSTRUCTOR ||
          site->dispatchKind != XL6_IR_CALL_DISPATCH_DIRECT || !target->parameterTypes)) ||
        native->returnType != target->returnType || site->argumentCount != native->parameterCount ||
        native->parameterCount > XL6_IR_LOCAL_OWNER_PARAMETER_LIMIT)
        return NULL;
    const bool nativeLocal = kind == XL6_IR_TYPE_LOCAL_DATETIME && target->parameterCount == 1 &&
        native->parameterCount == 2 && native->cName && strcmp(native->cName, "xl6DateTimeLocalV1") == 0;
    const bool standardWriter = native->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_IO_WRITER_STANDARD &&
        target->parameterCount == 0 && native->parameterCount == 1;
    const bool addsLiteral = nativeLocal || standardWriter;
    const XL6_IrNode* params = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, decl, 1));
    if (!params || params->childCount != target->parameterCount ||
        native->parameterCount != target->parameterCount + addsLiteral) return NULL;
    if (addsLiteral) {
        size_t p = target->parameterCount;
        const XL6_IrCallArgument* binding = xl6IrCallSiteEvaluationArgument(module, site, p);
        const XL6_IrNode* value = binding ? xl6IrNodeGet(module, binding->expression) : NULL;
        if (!binding || binding->parameter != p || binding->source != XL6_IR_CALL_ARGUMENT_EXPLICIT ||
            !value || value->childCount ||
            (nativeLocal ? value->sourceKind != XL6_AST_BOOL || !value->text || strcmp(value->text, "true") :
                value->sourceKind != XL6_AST_INT || value->storageType != native->parameterTypes[p]))
            return NULL;
        result->forwardLiterals[p] = binding->expression;
    }
    for (size_t i = 0; i < target->parameterCount; ++i) {
        const XL6_IrNode* param = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, params, i));
        const XL6_IrCallArgument* binding = xl6IrCallSiteEvaluationArgument(module, site, i);
        if (!param || !binding || binding->source != XL6_IR_CALL_ARGUMENT_EXPLICIT || binding->parameter != i)
            return NULL;
        const bool buffer = bufferReader && i == 0;
        const bool reader = lines && i == 0;
        const XL6_IrNode* expression = buffer ?
            xl6IrLocalBufferHandleSource(module, result, binding->expression, native->parameterTypes[i], i) : reader ?
            xl6IrLocalStreamHandleSource(module, result, binding->expression, native->parameterTypes[i], i,
                XL6_IR_TYPE_LOCAL_READER) : xl6IrNodeGet(module, binding->expression);
        if (!expression || expression->kind != XL6_IR_NODE_NAME || expression->targetSymbol != param->symbol ||
            (!buffer && !reader && native->parameterTypes[i] != target->parameterTypes[i])) return NULL;
    }
    return native;
}

static bool xl6IrLocalBufferSnapshot(const XL6_IrCallTarget* target)
{
    return target->parameterCount == 2 && target->cName &&
        strcmp(target->cName, "xl6BufferBytesV1") == 0;
}

static bool xl6IrLocalOwnerSnapshot(const XL6_IrLocalStreamCall* call)
{
    return (call->netAddress && call->netAddress->result == XL6_IR_LOCAL_NET_ADDRESS_BYTES) ||
        xl6IrLocalFsFileRead(call) ||
        xl6IrLocalFsInfoNameBytes(call) ||
        (call->ownerKind == XL6_IR_TYPE_LOCAL_XID && call->native->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_XID_TO_BYTES) ||
        (call->ownerKind == XL6_IR_TYPE_LOCAL_RANDOM && xl6IrLocalRandomByteSpan(call)) ||
        (call->ownerKind == XL6_IR_TYPE_LOCAL_BUFFER && xl6IrLocalBufferSnapshot(call->native)) ||
        (call->ownerKind == XL6_IR_TYPE_LOCAL_LINES &&
         call->native->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_IO_LINES_BYTES);
}

static bool xl6IrLocalValidatorFeed(const XL6_IrModule* module, const XL6_IrCallTarget* target)
{
    if (target->parameterCount != 4 || !target->cName || !target->parameterTypes ||
        !target->parameterAbis || !target->parameterPhysicalAbis ||
        target->parameterAbis[1] != XL6_IR_PARAMETER_ABI_BORROW) return false;
    const XL6_IrType* data = xl6IrTypeGet(&module->types, target->parameterTypes[1]);
    const XL6_IrType* final = xl6IrTypeGet(&module->types, target->parameterTypes[2]);
    const XL6_IrType* limit = xl6IrTypeGet(&module->types, target->parameterTypes[3]);
    const XL6_IrType* result = xl6IrTypeGet(&module->types, target->returnType);
    if (!data || data->kind != XL6_IR_TYPE_BUILTIN || !final || final->cAbi != XL6_IR_C_ABI_BOOL ||
        !limit || limit->cAbi != XL6_IR_C_ABI_I64 || !result || result->cAbi != XL6_IR_C_ABI_I64)
        return false;
    return (data->cAbi == XL6_IR_C_ABI_MANAGED_BYTES &&
            target->parameterPhysicalAbis[1] == XL6_IR_CALL_PARAMETER_PHYSICAL_DIRECT &&
            !strcmp(target->cName, "xl6UnicodeValidatorFeedV1")) ||
           (data->cAbi == XL6_IR_C_ABI_C_BYTES && xl6IrTypeIsCOwned(data) &&
            target->parameterPhysicalAbis[1] == XL6_IR_CALL_PARAMETER_PHYSICAL_C_SPAN_BORROW &&
            !strcmp(target->cName, "xl6UnicodeValidatorFeedSpanV1"));
}

static const XL6_IrCallTarget* xl6IrLocalLeafMethod(
    const XL6_IrModule* module, const XL6_IrCallTarget* target, XL6_IrTypeKind kind)
{
    const XL6_IrClassField* field = xl6IrResidentNativeResourceField(
        module, target->parameterTypes[0], xl6IrLocalLeafDestroy(kind));
    const XL6_IrNodeId owner = xl6IrBuildEnclosingClass(module, target->declaration);
    const XL6_IrType* type = xl6IrTypeGet(&module->types, target->parameterTypes[0]);
    const XL6_IrNode* decl = xl6IrNodeGet(module, owner);
    const XL6_IrType* result = xl6IrTypeGet(&module->types, target->returnType);
    const XL6_IrType* size = kind == XL6_IR_TYPE_LOCAL_BUFFER && xl6IrLocalBufferSnapshot(target) ?
        xl6IrTypeGet(&module->types, target->parameterTypes[1]) : NULL;
    bool snapshot = size && size->cAbi == XL6_IR_C_ABI_I64 &&
        result && result->cAbi == XL6_IR_C_ABI_MANAGED_BYTES;
    const bool validator = kind == XL6_IR_TYPE_LOCAL_UTF8_VALIDATOR;
    const bool feed = validator && xl6IrLocalValidatorFeed(module, target);
    const bool reset = validator && !target->returnType && target->parameterCount == 1 &&
        target->cName && !strcmp(target->cName, "xl6UnicodeValidatorResetV1");
    if (!field || !type || !decl || decl->symbol != type->nominalSymbol ||
        target->kind != XL6_IR_CALL_TARGET_EXTERN_C || target->runtimeBridge != XL6_IR_RUNTIME_BRIDGE_TEXT_VALUE ||
        target->resultPhysicalAbi != XL6_IR_CALL_RESULT_PHYSICAL_DIRECT ||
        (!snapshot && !reset && !xl6IrLocalLeafAbi(result)) ||
        !xl6IrLocalLeafArguments(module, target, feed ? 2 : 1)) return NULL;
    if (kind == XL6_IR_TYPE_LOCAL_BUFFER) {
        /* The receiver proof excludes aliasing and native span access. The
         * producer still uses the original foreign error scope and safe point. */
        return xl6IrCallTargetNativeAccessField(module, target, 0) == field &&
            target->producerErrorPhysicalAbi == XL6_IR_CALL_ERROR_PHYSICAL_XRT_THREAD_ERROR &&
            target->errorPhysicalAbi == XL6_IR_CALL_ERROR_PHYSICAL_FOREIGN_SCOPE ? target : NULL;
    }
    return xl6IrCallTargetNativeClassPhysicalField(module, target, 0) == field &&
        (target->errorPhysicalAbi == XL6_IR_CALL_ERROR_PHYSICAL_XRT_THREAD_ERROR ||
         target->errorPhysicalAbi == XL6_IR_CALL_ERROR_PHYSICAL_NONE) ? target : NULL;
}

static XL6_IrNodeId xl6IrLocalIoFailureCall(
    const XL6_IrModule* module, const XL6_IrNode* stmt,
    const XL6_IrNode** failure, const XL6_IrNode** message)
{
    if (!stmt || stmt->sourceKind != XL6_AST_IF) return 0;
    XL6_IrNodeId call;
    const XL6_IrNode* condition = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, stmt, 0));
    const XL6_IrNode* onFalse = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, stmt, 1));
    const XL6_IrNode* elseIfs = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, stmt, 2));
    const XL6_IrNode* onTrue = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, stmt, 3));
    if (!condition || condition->sourceKind != XL6_AST_UNARY || condition->childCount != 1 ||
        !condition->text || strcmp(condition->text, "not") ||
        !onFalse || onFalse->childCount != 1 || !elseIfs || elseIfs->childCount ||
        !onTrue || onTrue->childCount) return 0;
    call = xl6IrLocalStreamChild(module, condition, 0);
    *failure = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, onFalse, 0));
    const XL6_IrNode* kind = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, *failure, 0));
    *message = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, *failure, 1));
    if (!*failure || (*failure)->sourceKind != XL6_AST_THROW || (*failure)->childCount != 2 ||
        !kind || !kind->text || strcmp(kind->text, "IOError") ||
        !*message || (*message)->sourceKind != XL6_AST_STRING || !(*message)->literalDecoded ||
        !(*message)->literalSize) return 0;
    return call;
}

static bool xl6IrLocalRandomHandleArgument(const XL6_IrModule* module, const XL6_IrCallTarget* target)
{
    const XL6_IrClassField* field = xl6IrResidentNativeResourceField(module, target->parameterTypes[0],
        "xl6_xrt_rng_destroy");
    return field && xl6IrCallTargetNativeClassPhysicalField(module, target, 0) == field;
}

static bool xl6IrLocalRandomNativeMethod(const XL6_IrModule* module, const XL6_IrCallTarget* target)
{
    return target->runtimeBridgeOperation >= XL6_IR_RUNTIME_BRIDGE_OPERATION_RNG_SEED &&
        target->runtimeBridgeOperation <= XL6_IR_RUNTIME_BRIDGE_OPERATION_RNG_BYTES &&
        xl6IrLocalRandomBridgeTargetMatches(module, target) &&
        xl6IrLocalRandomHandleArgument(module, target);
}

static bool xl6IrLocalRandomTextCall(const XL6_IrModule*, XL6_IrLocalStreamCall*);

static const XL6_IrCallTarget* xl6IrLocalRandomMethod(const XL6_IrModule* module, XL6_IrLocalStreamCall* call)
{
    const XL6_IrCallTarget* target = call->target;
    if (xl6IrLocalRandomNativeMethod(module, target)) return target;
    if (xl6IrLocalRandomTextCall(module, call)) return call->native;
    if (target->kind != XL6_IR_CALL_TARGET_INTERNAL || !target->parameterCount || !target->parameterTypes)
        return NULL;
    /* The public seed and u32 methods forward to the exact native method.
     * Admit only those forwarding bodies and the u32 storage conversion. */
    const XL6_IrNode* decl = xl6IrNodeGet(module, target->declaration);
    const XL6_IrNode* body = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, decl, 3));
    const XL6_IrNode* stmt = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, body, 0));
    if (!decl || decl->declarationOwnerType != target->parameterTypes[0] ||
        !body || body->kind != XL6_IR_NODE_BLOCK || body->childCount != 1 || !stmt || stmt->childCount != 1) return NULL;

    XL6_IrNodeId origin = xl6IrLocalStreamChild(module, stmt, 0);
    const bool convert = target->returnType != XL6_IR_TYPE_INVALID;
    if (convert) {
        const XL6_IrType* out = xl6IrTypeGet(&module->types, target->returnType);
        const XL6_IrNode* cast = xl6IrNodeGet(module, origin);
        const XL6_IrNode* callee = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, cast, 0));
        const XL6_IrNode* args = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, cast, 1));
        const XL6_IrNode* argument = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, args, 0));
        if (stmt->sourceKind != XL6_AST_RETURN || target->parameterCount != 1 || !out ||
            out->kind != XL6_IR_TYPE_BUILTIN || out->integerTarget != XL6_IR_INTEGER_TARGET_UNSIGNED_32 ||
            !cast || cast->kind != XL6_IR_NODE_CALL || cast->callKind != XL6_SEM_CALL_BUILTIN ||
            cast->storageType != target->returnType || !callee || !callee->text || strcmp(callee->text, "uint32") ||
            !args || args->childCount != 1 || !argument || argument->sourceKind != XL6_AST_ARG ||
            argument->childCount != 1) return NULL;
        origin = xl6IrLocalStreamChild(module, argument, 0);
    } else if (stmt->sourceKind != XL6_AST_EXPR_STMT) return NULL;

    XL6_IrLocalStreamCall forward;
    if (!xl6IrLocalDirectCall(module, origin, &forward) || !forward.site->receiver ||
        !xl6IrLocalRandomNativeMethod(module, forward.target) ||
        forward.target->runtimeBridgeOperation != (convert ? XL6_IR_RUNTIME_BRIDGE_OPERATION_RNG_U32 :
                                                            XL6_IR_RUNTIME_BRIDGE_OPERATION_RNG_SEED) ||
        forward.target->parameterCount != target->parameterCount) return NULL;
    const XL6_IrNode* self = xl6IrNodeGet(module, forward.site->receiver);
    const XL6_IrNode* params = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, decl, 1));
    if (!self || self->kind != XL6_IR_NODE_NAME || !self->text || strcmp(self->text, "self") ||
        self->storageType != target->parameterTypes[0] || !params || params->childCount != forward.site->argumentCount)
        return NULL;
    for (size_t i = 0; i < params->childCount; ++i) {
        const XL6_IrNode* param = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, params, i));
        const XL6_IrCallArgument* binding = xl6IrCallSiteEvaluationArgument(module, forward.site, i);
        const XL6_IrNode* value = binding ? xl6IrNodeGet(module, binding->expression) : NULL;
        if (!param || !value || value->kind != XL6_IR_NODE_NAME || value->targetSymbol != param->symbol ||
            binding->parameter != i || binding->source != XL6_IR_CALL_ARGUMENT_EXPLICIT ||
            forward.target->parameterTypes[i + 1] != target->parameterTypes[i + 1]) return NULL;
    }
    return forward.target;
}

static bool xl6IrLocalPathPartsAccessor(const XL6_IrModule* module, const XL6_IrCallTarget* target)
{
    if ((target->runtimeBridge != XL6_IR_RUNTIME_BRIDGE_FS_PATH_PARTS_TEXT &&
         target->runtimeBridge != XL6_IR_RUNTIME_BRIDGE_FS_PATH_PARTS_NUMBER) ||
        target->errorPhysicalAbi != XL6_IR_CALL_ERROR_PHYSICAL_XRT_THREAD_ERROR ||
        !xl6IrRuntimeVfsBridgeTargetMatches(module, target)) return false;
    const XL6_IrClassField* field = xl6IrResidentNativeResourceField(module, target->parameterTypes[0],
        xl6IrLocalLeafDestroy(XL6_IR_TYPE_LOCAL_PATH_PARTS));
    return field && xl6IrCallTargetNativeClassPhysicalField(module, target, 0) == field;
}

/* Each PathParts getter returns an observer of its own native field. Admit
 * direct observers and the exact single-return wrapper with a field index. */
static const XL6_IrCallTarget* xl6IrLocalPathPartsMethod(
    const XL6_IrModule* module, XL6_IrLocalStreamCall* call)
{
    const XL6_IrCallTarget* target = call->target;
    if (xl6IrLocalPathPartsAccessor(module, target)) return target;
    const XL6_IrNode* decl = xl6IrNodeGet(module, target->declaration);
    if (target->kind != XL6_IR_CALL_TARGET_INTERNAL || target->parameterCount != 1 ||
        !decl || decl->sourceKind != XL6_AST_GET || decl->declarationOwnerType != target->parameterTypes[0])
        return NULL;
    const XL6_IrNode* body = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, decl, 3));
    const XL6_IrNode* ret = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, body, 0));
    if (!body || body->kind != XL6_IR_NODE_BLOCK || body->childCount != 1 ||
        !ret || ret->sourceKind != XL6_AST_RETURN || ret->childCount != 1) return NULL;

    XL6_IrLocalStreamCall forward;
    if (!xl6IrLocalDirectCall(module, xl6IrLocalStreamChild(module, ret, 0), &forward) ||
        !forward.site->receiver || forward.site->argumentCount != 1 ||
        forward.site->resultType != target->returnType ||
        !xl6IrLocalPathPartsAccessor(module, forward.target) ||
        forward.target->parameterTypes[0] != target->parameterTypes[0]) return NULL;
    const XL6_IrNode* self = xl6IrNodeGet(module, forward.site->receiver);
    const XL6_IrCallArgument* binding = xl6IrCallSiteEvaluationArgument(module, forward.site, 0);
    const XL6_IrNode* index = binding ? xl6IrNodeGet(module, binding->expression) : NULL;
    if (!self || self->kind != XL6_IR_NODE_NAME || !self->text || strcmp(self->text, "self") ||
        self->storageType != target->parameterTypes[0] || !index || index->sourceKind != XL6_AST_INT ||
        index->childCount || index->storageType != forward.target->parameterTypes[1] ||
        binding->parameter != 0 || binding->source != XL6_IR_CALL_ARGUMENT_EXPLICIT) return NULL;
    call->forwardLiterals[1] = binding->expression;
    return forward.target;
}

static bool xl6IrLocalPathIteratorMethod(const XL6_IrModule* module, const XL6_IrCallTarget* target)
{
    if ((target->runtimeBridge != XL6_IR_RUNTIME_BRIDGE_FS_PATH_ITER_ADVANCE &&
         target->runtimeBridge != XL6_IR_RUNTIME_BRIDGE_FS_PATH_ITER_TEXT &&
         target->runtimeBridge != XL6_IR_RUNTIME_BRIDGE_FS_PATH_ITER_KIND) ||
        target->errorPhysicalAbi != XL6_IR_CALL_ERROR_PHYSICAL_XRT_THREAD_ERROR ||
        !xl6IrRuntimeVfsBridgeTargetMatches(module, target)) return false;
    const XL6_IrClassField* field = xl6IrResidentNativeResourceField(module, target->parameterTypes[0],
        xl6IrLocalLeafDestroy(XL6_IR_TYPE_LOCAL_PATH_ITERATOR));
    return field && xl6IrCallTargetNativeClassPhysicalField(module, target, 0) == field;
}

static const XL6_IrCallTarget* xl6IrLocalNetAddressListMethod(const XL6_IrModule* module,
    const XL6_IrCallTarget* target)
{
    if (!target->parameterCount || !target->parameterTypes) return NULL;
    const XL6_IrTypeId listType = target->parameterTypes[0];
    if (target->kind == XL6_IR_CALL_TARGET_INTERNAL) {
        /* Only the standard length getter may forward a private list to count. */
        const XL6_IrNode* decl = xl6IrNodeGet(module, target->declaration);
        const XL6_IrNode* owner = xl6IrNodeGet(module, xl6IrBuildEnclosingClass(module, target->declaration));
        XL6_IrLocalStreamCall forward;
        if (target->parameterCount != 1 || !owner || !(owner->flags & XL6_AST_FLAG_STDLIB_LOCAL_OWNER) ||
            !xl6IrLocalDirectCall(module, xl6IrLocalSingleReturn(module, decl), &forward) ||
            forward.site->argumentCount || forward.site->resultType != target->returnType ||
            !forward.target->cName || strcmp(forward.target->cName, "xl6NetAddressListCountV1")) return NULL;
        const XL6_IrNode* self = xl6IrNodeGet(module, forward.site->receiver);
        if (!self || self->kind != XL6_IR_NODE_NAME || !self->text || strcmp(self->text, "self") ||
            self->storageType != listType) return NULL;
        target = forward.target;
    }
    if (target->runtimeBridge != XL6_IR_RUNTIME_BRIDGE_TEXT_VALUE ||
        !target->cName || !target->parameterCount || !target->parameterTypes || !target->parameterAbis ||
        target->parameterTypes[0] != listType || target->parameterAbis[0] != XL6_IR_PARAMETER_ABI_BORROW) return NULL;
    const XL6_IrClassField* field = xl6IrResidentNativeResourceField(module, listType, "xl6NetAddressListDestroyV1");
    if (!field || xl6IrCallTargetNativeClassPhysicalField(module, target, 0) != field) return NULL;
    if (target->kind == XL6_IR_CALL_TARGET_NATIVE_FACTORY) {
        const bool clone = target->parameterCount == 1 && !strcmp(target->cName, "xl6NetAddressListCloneV1");
        const bool withPort = target->parameterCount == 2 && !strcmp(target->cName, "xl6NetAddressListWithPortV1");
        /* The original and result own separate references even when XRT
         * shares the same immutable list. Preserve the checked C call. */
        return (clone || withPort) && target->returnType == listType &&
            xl6IrCallTargetNativeClassResultField(module, target) == field &&
            target->resultPhysicalAbi == XL6_IR_CALL_RESULT_PHYSICAL_NATIVE_CLASS_FIELD_TAKE &&
            target->errorPhysicalAbi == XL6_IR_CALL_ERROR_PHYSICAL_FOREIGN_SCOPE &&
            xl6IrRuntimeDirectBridgeTargetMatches(module, target) ? target : NULL;
    }
    if (target->kind != XL6_IR_CALL_TARGET_EXTERN_C || target->resultPhysicalAbi != XL6_IR_CALL_RESULT_PHYSICAL_DIRECT ||
        target->resultConversionAbi != XL6_IR_CALL_RESULT_CONVERSION_DIRECT) return NULL;
    const bool count = !strcmp(target->cName, "xl6NetAddressListCountV1");
    const bool text = !strcmp(target->cName, "xl6NetAddressListTextV1");
    const XL6_IrType* result = xl6IrTypeGet(&module->types, target->returnType);
    if (!result || result->kind != XL6_IR_TYPE_BUILTIN ||
        result->cAbi != (text ? XL6_IR_C_ABI_MANAGED_STRING : XL6_IR_C_ABI_I64)) return NULL;
    if (count) return target->parameterCount == 1 && target->errorAbi == XL6_IR_ERROR_ABI_NO_RAISE &&
        target->errorPhysicalAbi == XL6_IR_CALL_ERROR_PHYSICAL_NONE ? target : NULL;
    if (!text && strcmp(target->cName, "xl6NetAddressListFamilyV1") &&
        strcmp(target->cName, "xl6NetAddressListPortV1")) return NULL;
    if (target->parameterCount != 2 || target->parameterAbis[1] != XL6_IR_PARAMETER_ABI_VALUE ||
        !xl6IrLocalLeafArguments(module, target, 1) || target->errorAbi != XL6_IR_ERROR_ABI_MAY_RAISE ||
        target->errorPhysicalAbi != XL6_IR_CALL_ERROR_PHYSICAL_FOREIGN_SCOPE) return NULL;
    const XL6_IrType* index = xl6IrTypeGet(&module->types, target->parameterTypes[1]);
    return index && index->kind == XL6_IR_TYPE_BUILTIN && index->cAbi == XL6_IR_C_ABI_I64 ? target : NULL;
}

static const XL6_IrCallTarget* xl6IrLocalFsFileByteMethod(
    const XL6_IrModule*, XL6_IrLocalStreamCall*);

/* Check the same anchored operation and handle borrow on both the direct
 * method and its single-return standard wrapper. */
static const XL6_IrCallTarget* xl6IrLocalFsOwnerMethod(
    const XL6_IrModule* module, XL6_IrLocalStreamCall* result)
{
    const XL6_IrCallTarget* target = result->target;
    const XL6_IrTypeId ownerType = target->parameterTypes[0];
    if (!target->parameterAbis || target->parameterAbis[0] != XL6_IR_PARAMETER_ABI_BORROW ||
        !xl6IrLocalReadSpanSyncContext(module, result->site->origin)) return NULL;
    if (result->ownerKind == XL6_IR_TYPE_LOCAL_FS_FILE) {
        const XL6_IrCallTarget* io = xl6IrLocalFsFileByteMethod(module, result);
        if (io) return io;
    }
    const XL6_IrCallTarget* native = target;
    if (target->kind == XL6_IR_CALL_TARGET_INTERNAL) {
        const XL6_IrNode* decl = xl6IrNodeGet(module, target->declaration);
        const XL6_IrNode* owner = xl6IrNodeGet(module, xl6IrBuildEnclosingClass(module, target->declaration));
        const XL6_IrNode* params = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, decl, 1));
        XL6_IrLocalStreamCall forward;
        if (!owner || !(owner->flags & XL6_AST_FLAG_STDLIB_LOCAL_OWNER) ||
            !params || params->childCount != target->parameterCount - 1 ||
            !xl6IrLocalDirectCall(module, xl6IrLocalSingleReturn(module, decl), &forward) ||
            forward.site->resultType != target->returnType)
            return NULL;
        native = forward.target;
        if (native->returnType != target->returnType || native->parameterCount != target->parameterCount ||
            !native->parameterTypes || !native->parameterAbis) return NULL;
        const XL6_IrCallSite* site = forward.site;
        const size_t first = site->receiver ? 0 : 1;
        if (site->argumentCount != params->childCount + first) return NULL;
        XL6_IrNodeId receiver = site->receiver;
        if (first) {
            const XL6_IrCallArgument* arg = xl6IrCallSiteEvaluationArgument(module, site, 0);
            const XL6_IrLocalFsFactory* fs = xl6IrLocalFsFactoryGet(native->runtimeBridge);
            if (!fs || fs->borrowed != result->ownerKind || site->callKind != XL6_SEM_CALL_CONSTRUCTOR || !arg ||
                arg->source != XL6_IR_CALL_ARGUMENT_EXPLICIT || arg->parameter != 0) return NULL;
            receiver = arg->expression;
        }
        const XL6_IrNode* self = xl6IrNodeGet(module, receiver);
        if (!self || self->kind != XL6_IR_NODE_NAME || !self->text || strcmp(self->text, "self") ||
            self->storageType != ownerType || native->parameterTypes[0] != ownerType) return NULL;
        for (size_t p = 0; p < params->childCount; ++p) {
            const XL6_IrCallArgument* arg = xl6IrCallSiteEvaluationArgument(module, site, p + first);
            const XL6_IrNode* parameter = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, params, p));
            const XL6_IrNode* value = arg ? xl6IrNodeGet(module, arg->expression) : NULL;
            if (!arg || arg->source != XL6_IR_CALL_ARGUMENT_EXPLICIT || arg->parameter != p + first ||
                !parameter || !value || value->kind != XL6_IR_NODE_NAME || value->targetSymbol != parameter->symbol ||
                value->storageType != target->parameterTypes[p + 1] ||
                value->storageType != native->parameterTypes[p + 1] ||
                target->parameterAbis[p + 1] != native->parameterAbis[p + 1]) return NULL;
        }
    }
    const XL6_IrRuntimeBridgeKind bridge = native->runtimeBridge;
    const XL6_IrLocalFsFactory* fs = xl6IrLocalFsFactoryGet(bridge);
    if (fs && fs->borrowed == result->ownerKind) {
        if (!xl6IrLocalOwnerNativeFactory(module, native, fs->result, 1)) return NULL;
        result->resultOwnerKind = fs->result;
        return native;
    }
    bool allowed;
    switch (result->ownerKind) {
    case XL6_IR_TYPE_LOCAL_FS_ROOT:
        allowed = bridge >= XL6_IR_RUNTIME_BRIDGE_FS_ROOT_CLOSE && bridge <= XL6_IR_RUNTIME_BRIDGE_FS_ROOT_MODE;
        break;
    case XL6_IR_TYPE_LOCAL_FS_INFO:
        allowed = bridge >= XL6_IR_RUNTIME_BRIDGE_FS_INFO_TYPE && bridge <= XL6_IR_RUNTIME_BRIDGE_FS_INFO_UTF8;
        break;
    case XL6_IR_TYPE_LOCAL_FS_DIR:
        allowed = bridge == XL6_IR_RUNTIME_BRIDGE_FS_DIR_CLOSE ||
            bridge == XL6_IR_RUNTIME_BRIDGE_FS_DIR_ADVANCE || bridge == XL6_IR_RUNTIME_BRIDGE_FS_DIR_PATH;
        break;
    case XL6_IR_TYPE_LOCAL_FS_FILE:
        allowed = (bridge >= XL6_IR_RUNTIME_BRIDGE_FS_FILE_CLOSE && bridge <= XL6_IR_RUNTIME_BRIDGE_FS_FILE_NATIVE &&
            bridge != XL6_IR_RUNTIME_BRIDGE_FS_FILE_READ && bridge != XL6_IR_RUNTIME_BRIDGE_FS_FILE_WRITE) ||
            bridge == XL6_IR_RUNTIME_BRIDGE_FS_FILE_READ_TEXT || bridge == XL6_IR_RUNTIME_BRIDGE_FS_FILE_CAPABILITIES ||
            bridge == XL6_IR_RUNTIME_BRIDGE_FS_FILE_TEMP_PATH || bridge == XL6_IR_RUNTIME_BRIDGE_FS_FILE_TEMP_KEEP;
        break;
    default: return NULL;
    }
    if (!allowed || native->kind != XL6_IR_CALL_TARGET_EXTERN_C ||
        native->errorPhysicalAbi != XL6_IR_CALL_ERROR_PHYSICAL_XRT_THREAD_ERROR ||
        !xl6IrRuntimeVfsBridgeTargetMatches(module, native)) return NULL;
    const XL6_IrClassField* owner = xl6IrResidentNativeResourceField(module, ownerType,
        xl6IrLocalFsOwnerDestroy(result->ownerKind));
    return owner && xl6IrCallTargetNativeClassPhysicalField(module, native, 0) == owner ? native : NULL;
}

/* The direct bridge contract fixes the exact resource owner and all other
 * physical ABIs. Only clone may transfer a new owner to a private slot. */
static const XL6_IrCallTarget* xl6IrLocalDigestMethod(const XL6_IrModule* module, XL6_IrLocalStreamCall* call)
{
    const XL6_IrCallTarget* target = call->target;
    const XL6_IrTypeId owner = target->parameterTypes[0];
    const XL6_IrClassField* field = xl6IrResidentNativeResourceField(module, owner, xl6IrLocalLeafDestroy(call->ownerKind));
    if (!field || !xl6IrRuntimeDirectBridgeTargetMatches(module, target) ||
        xl6IrCallTargetNativeClassPhysicalField(module, target, 0) != field) return NULL;
    if (target->errorPhysicalAbi == XL6_IR_CALL_ERROR_PHYSICAL_FOREIGN_SCOPE) {
        /* updateBuffer borrows an independently proven private Buffer. Keep
         * the original foreign scope and the producer's thread checks. */
        if (target->parameterCount != 3 || target->returnType ||
            target->producerErrorPhysicalAbi != XL6_IR_CALL_ERROR_PHYSICAL_XRT_THREAD_ERROR ||
            xl6IrLocalStreamClass(module, target->parameterTypes[1]) != XL6_IR_TYPE_LOCAL_BUFFER ||
            xl6IrCallTargetNativeAccessField(module, target, 1) !=
                xl6IrResidentNativeResourceField(module, target->parameterTypes[1], "xl6BufferDestroyV1") ||
            !xl6IrLocalBindOwnerArgument(module, call, 1, XL6_IR_TYPE_LOCAL_BUFFER)) return NULL;
        return target;
    }
    if (target->errorPhysicalAbi != XL6_IR_CALL_ERROR_PHYSICAL_XRT_THREAD_ERROR) return NULL;
    if (target->kind == XL6_IR_CALL_TARGET_NATIVE_FACTORY) {
        if (target->returnType != owner || target->parameterCount != 1 ||
            xl6IrCallTargetNativeClassResultField(module, target) != field) return NULL;
        call->resultOwnerKind = call->ownerKind;
    }
    return target;
}

static const XL6_IrCallTarget* xl6IrLocalStreamMethod(
    const XL6_IrModule* module, XL6_IrLocalStreamCall* result)
{
    const XL6_IrCallTarget* target = result->target;
    const XL6_IrTypeKind kind = result->ownerKind;
    if (kind == XL6_IR_TYPE_LOCAL_RANDOM) return xl6IrLocalRandomMethod(module, result);
    if (kind == XL6_IR_TYPE_LOCAL_PATH_PARTS) return xl6IrLocalPathPartsMethod(module, result);
    if (kind == XL6_IR_TYPE_LOCAL_PATH_ITERATOR) return xl6IrLocalPathIteratorMethod(module, target) ? target : NULL;
    if (kind == XL6_IR_TYPE_LOCAL_NET_ADDRESS_LIST) return xl6IrLocalNetAddressListMethod(module, target);
    if (xl6IrLocalDigestKind(kind)) return xl6IrLocalDigestMethod(module, result);
    if (xl6IrLocalFsOwnerKind(kind)) return xl6IrLocalFsOwnerMethod(module, result);
    if (xl6IrLocalOwnerIsLeaf(kind)) return xl6IrLocalLeafMethod(module, target, kind);
    if (target->kind == XL6_IR_CALL_TARGET_EXTERN_C)
        return xl6IrLocalStreamBridge(kind, target->runtimeBridge) ? target : NULL;
    if (target->kind != XL6_IR_CALL_TARGET_INTERNAL) return NULL;
    const XL6_IrNode* decl = xl6IrNodeGet(module, target->declaration);
    const XL6_IrNode* owner = xl6IrNodeGet(module, xl6IrBuildEnclosingClass(module, target->declaration));
    if (!decl || !owner || !(owner->flags & XL6_AST_FLAG_STDLIB_LOCAL_OWNER)) return NULL;
    const XL6_IrNode* body = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, decl, 3));
    if (!body || body->kind != XL6_IR_NODE_BLOCK || body->childCount != 1) return NULL;
    const XL6_IrNode* stmt = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, body, 0));
    if (!stmt) return NULL;
    XL6_IrNodeId call = xl6IrLocalStreamChild(module, stmt, 0);
    if (stmt->sourceKind == XL6_AST_IF && !target->returnType) {
        call = xl6IrLocalIoFailureCall(module, stmt, &result->failure, &result->message);
        if (!call) return NULL;
    } else if (stmt->sourceKind != XL6_AST_RETURN || stmt->childCount != 1) return NULL;
    const XL6_IrCallSite* site = xl6IrCallSiteGet(module, call);
    const XL6_IrCallTarget* native = site ? xl6IrCallTargetGet(module, site->targetSymbol) : NULL;
    const XL6_IrNode* self = site ? xl6IrNodeGet(module, site->receiver) : NULL;
    if (!native || native->kind != XL6_IR_CALL_TARGET_EXTERN_C || !xl6IrLocalStreamBridge(kind, native->runtimeBridge) ||
        !self || self->kind != XL6_IR_NODE_NAME || !self->text || strcmp(self->text, "self") ||
        native->parameterCount != target->parameterCount || site->argumentCount + 1 != target->parameterCount ||
        native->parameterTypes[0] != target->parameterTypes[0] || self->storageType != target->parameterTypes[0] ||
        (result->failure ? !xl6IrFindCanonicalBoolType(module) ||
            native->returnType != xl6IrFindCanonicalBoolType(module) : native->returnType != target->returnType))
        return NULL;
    const XL6_IrNode* params = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, decl, 1));
    if (!params || params->childCount != site->argumentCount) return NULL;
    for (size_t i = 0; i < site->argumentCount; ++i) {
        const XL6_IrNode* param = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, params, i));
        const XL6_IrCallArgument* binding = xl6IrCallSiteEvaluationArgument(module, site, i);
        if (!param || !binding || binding->source != XL6_IR_CALL_ARGUMENT_EXPLICIT || binding->parameter != i)
            return NULL;
        const bool buffer = i == 0 &&
            (native->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_IO_READER_INTO ||
             native->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_IO_WRITER_WRITE_BUFFER ||
             native->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_IO_WRITER_ALL_BUFFER);
        const XL6_IrNode* expression = buffer ?
            xl6IrLocalBufferHandleSource(module, result, binding->expression, native->parameterTypes[i + 1], i + 1) :
            xl6IrNodeGet(module, binding->expression);
        if (!expression || expression->kind != XL6_IR_NODE_NAME || expression->targetSymbol != param->symbol ||
            (!buffer && native->parameterTypes[i + 1] != target->parameterTypes[i + 1])) return NULL;
    }
    return native;
}

#include "src/ir/xl6_ir_local_pattern.c"

static const XL6_IrCallTarget* xl6IrLocalBufferForwardingMethod(
    const XL6_IrModule* module, const XL6_IrCallTarget* target)
{
    const XL6_IrNode* decl = xl6IrNodeGet(module, target->declaration);
    const XL6_IrNode* body = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, decl, 3));
    const XL6_IrNode* statement = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, body, 0));
    const XL6_IrType* owner = xl6IrTypeGet(&module->types, target->parameterTypes[0]);
    const XL6_IrNode* classDecl = xl6IrNodeGet(module, xl6IrBuildEnclosingClass(module, target->declaration));
    if (!owner || !classDecl || classDecl->symbol != owner->nominalSymbol ||
        !target->parameterAbis || target->parameterAbis[0] != XL6_IR_PARAMETER_ABI_BORROW ||
        !decl || decl->sourceKind != XL6_AST_FUNC || !body || body->kind != XL6_IR_NODE_BLOCK ||
        body->childCount != 1 || !statement || statement->childCount != 1 || !target->parameterLifetimes ||
        statement->sourceKind != (target->returnType ? XL6_AST_RETURN : XL6_AST_EXPR_STMT)) return NULL;
    const XL6_IrCallSite* site = xl6IrCallSiteGet(module, xl6IrLocalStreamChild(module, statement, 0));
    const XL6_IrCallTarget* native = site ? xl6IrCallTargetGet(module, site->targetSymbol) : NULL;
    const XL6_IrNode* self = site ? xl6IrNodeGet(module, site->receiver) : NULL;
    if (!self || self->kind != XL6_IR_NODE_NAME ||
        self->targetSymbol != target->parameterLifetimes[0].sourceSymbol ||
        self->storageType != target->parameterTypes[0] ||
        !native || !native->parameterCount || !native->parameterTypes ||
        native->parameterTypes[0] != target->parameterTypes[0] ||
        site->resultType != native->returnType ||
        native->returnType != (target->returnType ? target->returnType : xl6IrFindCanonicalBoolType(module)) ||
        !xl6IrLocalForwardArguments(module, site,
            xl6IrNodeGet(module, xl6IrLocalStreamChild(module, decl, 1)), native, 1, 0)) return NULL;
    return xl6IrLocalLeafMethod(module, native, XL6_IR_TYPE_LOCAL_BUFFER);
}

static const XL6_IrCallTarget* xl6IrLocalFileReadTarget(const XL6_IrModule* module,
    const XL6_IrCallTarget* target)
{
    const XL6_IrNode* decl = xl6IrNodeGet(module, target->declaration);
    if (target->kind != XL6_IR_CALL_TARGET_INTERNAL || target->parameterCount != 2 ||
        !decl || !(decl->flags & XL6_AST_FLAG_STDLIB_LOCAL_OWNER)) return NULL;
    const XL6_IrCallSite* source = xl6IrCallSiteGet(module, xl6IrLocalSingleReturn(module, decl));
    const XL6_IrCallTarget* native = source ? xl6IrCallTargetGet(module, source->targetSymbol) : NULL;
    return native && native->kind == XL6_IR_CALL_TARGET_EXTERN_C &&
        native->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_FS_WHOLE_READ &&
        native->errorPhysicalAbi == XL6_IR_CALL_ERROR_PHYSICAL_XRT_THREAD_ERROR &&
        !source->receiver && source->resultType == target->returnType &&
        native->returnType == target->returnType &&
        xl6IrLocalForwardArguments(module, source,
            xl6IrNodeGet(module, xl6IrLocalStreamChild(module, decl, 1)), native, 0, 0) ? native : NULL;
}

static bool xl6IrLocalSpanBridgeAbi(const XL6_IrModule* module, const XL6_IrCallTarget* target,
    size_t inputs, XL6_IrCAbi inputAbi, XL6_IrCallParameterPhysicalAbi physicalAbi)
{
    if (target->kind != XL6_IR_CALL_TARGET_EXTERN_C || target->runtimeBridge != XL6_IR_RUNTIME_BRIDGE_TEXT_VALUE ||
        target->resultPhysicalAbi != XL6_IR_CALL_RESULT_PHYSICAL_DIRECT ||
        target->resultConversionAbi != XL6_IR_CALL_RESULT_CONVERSION_DIRECT ||
        target->errorPhysicalAbi != XL6_IR_CALL_ERROR_PHYSICAL_XRT_THREAD_ERROR ||
        target->variadicAbi != XL6_IR_CALL_VARIADIC_NONE || !inputs || target->parameterCount < inputs ||
        !target->parameterTypes || !target->parameterPhysicalAbis || !target->parameterAbis ||
        target->parameterAbis[0] != (inputAbi == XL6_IR_C_ABI_I64 ? XL6_IR_PARAMETER_ABI_VALUE : XL6_IR_PARAMETER_ABI_BORROW))
        return false;
    for (size_t p = 0; p < inputs; ++p)
        if (target->parameterPhysicalAbis[p] != physicalAbi || target->parameterTypes[p] != target->parameterTypes[0] ||
            target->parameterAbis[p] != target->parameterAbis[0]) return false;
    const XL6_IrType* input = xl6IrTypeGet(&module->types, target->parameterTypes[0]);
    return input && input->kind == XL6_IR_TYPE_BUILTIN && input->cAbi == inputAbi &&
        xl6IrLocalLeafArguments(module, target, inputs);
}

const XL6_IrLocalDigest* xl6IrLocalDigestGet(size_t index)
{
#define XL6_DIGEST(Bit, Class, Factory, Name, Module, Size, Keyed) \
    {1u << (Bit), "xl6Crypto" #Name "TextV1", "xl6Crypto" #Name "TextHexV1", "xl6Crypto" #Name "BytesV1", \
     "xl6Crypto" #Name "BytesSpanV1", "xl6Crypto" #Name "BufferV1", "xl6Crypto" #Name "BufferHexV1", \
     "xrt" #Name, "XRT_MODULE_CRYPTO_" #Module, "xlir_" #Name "_digest_span", Size, \
     Keyed ? "xl6Crypto" #Name "TextSpanV1" : NULL, Keyed ? "xl6Crypto" #Name "TextHexSpanV1" : NULL, \
     Keyed ? "xl6Crypto" #Name "BufferSpanV1" : NULL, Keyed ? "xl6Crypto" #Name "BufferHexSpanV1" : NULL, \
     #Class, "local-digest-" #Name, "xl6Crypto" #Name "DestroyV1", "xl6Crypto" #Name "CreateV1", \
     Keyed ? "xl6Crypto" #Name "CreateSpanV1" : NULL, "xl6Crypto" #Name "UpdateBytesV1", \
     "xl6Crypto" #Name "UpdateBytesSpanV1", "xl6Crypto" #Name "FinalV1", \
     "xlir_" #Name "_final_span", "XL6_" #Name "StreamState"},
    static const XL6_IrLocalDigest digests[] = {
#include "src/stdlib/xl6_digest_streams.inc"
    };
#undef XL6_DIGEST
    _Static_assert(XL6_IR_TYPE_LOCAL_DIGEST_HmacSha512 - XL6_IR_TYPE_LOCAL_DIGEST_Md5 + 1 ==
        XL6_IR_LOCAL_DIGEST_COUNT, "Each stream requires a distinct private owner type");
    _Static_assert(sizeof(digests) / sizeof(digests[0]) == XL6_IR_LOCAL_DIGEST_COUNT,
        "Local digest table must match its feature mask");
    return index < XL6_IR_LOCAL_DIGEST_COUNT ? &digests[index] : NULL;
}

/* These one-shot entries consume counted text synchronously and return
 * independent storage. A borrowed literal has no managed allocation header. */
bool xl6IrLocalDigestTextBorrow(const XL6_IrModule* module, XL6_IrNodeId origin,
    const XL6_IrCallTarget* target, size_t parameter)
{
    if (!target || !target->cName || target->runtimeBridge != XL6_IR_RUNTIME_BRIDGE_TEXT_VALUE ||
        target->effectAbi != XL6_IR_CALL_EFFECT_PURE ||
        target->executionBoundaryAbi != XL6_IR_CALL_EXECUTION_FOREIGN_NONBLOCKING ||
        parameter > 1 || target->parameterCount != parameter + 2 ||
        !target->parameterAbis || !target->parameterPhysicalAbis ||
        target->parameterAbis[parameter] != XL6_IR_PARAMETER_ABI_BORROW ||
        target->parameterPhysicalAbis[parameter] != XL6_IR_CALL_PARAMETER_PHYSICAL_DIRECT) return false;
    for (size_t n = 0; n < XL6_IR_LOCAL_DIGEST_COUNT; ++n) {
        const XL6_IrLocalDigest* digest = xl6IrLocalDigestGet(n);
        if (parameter != (digest->textSpan ? 1u : 0u)) continue;
        if (strcmp(target->cName, digest->text) && strcmp(target->cName, digest->textHex) &&
            (!parameter || (strcmp(target->cName, digest->textSpan) && strcmp(target->cName, digest->textHexSpan))))
            continue;
        const XL6_IrCallSite* site = xl6IrCallSiteGet(module, origin);
        return site && site->dispatchKind == XL6_IR_CALL_DISPATCH_DIRECT && !site->receiver &&
            xl6IrCallTargetGet(module, site->targetSymbol) == target &&
            xl6IrLocalReadSpanSyncContext(module, origin) && xl6IrRuntimeDirectBridgeTargetMatches(module, target);
    }
    return false;
}

static const XL6_IrCallTarget* xl6IrLocalSpanOverload(const XL6_IrModule* module,
    const XL6_IrCallTarget* boxed, const char* symbol, size_t inputs)
{
    for (size_t n = 0; n < module->callTargetCount; ++n) {
        const XL6_IrCallTarget* span = &module->callTargets[n];
        if (!span->cName || strcmp(span->cName, symbol) || span->returnType != boxed->returnType ||
            span->parameterCount != boxed->parameterCount ||
            span->effectAbi != boxed->effectAbi || span->executionBoundaryAbi != boxed->executionBoundaryAbi ||
            span->errorAbi != boxed->errorAbi ||
            !xl6IrLocalSpanBridgeAbi(module, span, inputs, XL6_IR_C_ABI_C_BYTES,
                XL6_IR_CALL_PARAMETER_PHYSICAL_C_SPAN_BORROW)) continue;
        bool same = true;
        for (size_t p = inputs; p < boxed->parameterCount; ++p) {
            if (span->parameterTypes[p] == boxed->parameterTypes[p] &&
                span->parameterAbis[p] == boxed->parameterAbis[p]) continue;
            same = false;
            break;
        }
        if (same) return span;
    }
    return NULL;
}

/* Each pair is an existing resident overload with the same operation and
 * ownership, except that the native entry borrows a length-bearing view. */
static const XL6_IrCallTarget* xl6IrLocalSpanConsumer(const XL6_IrModule* module,
    const XL6_IrCallTarget* boxed)
{
    static const struct { const char* boxed; const char* span; } pairs[] = {
#define HASH(Name) {"xl6Crypto" #Name "BytesHexV1", "xl6Crypto" #Name "BytesHexSpanV1"}
        HASH(Md5), HASH(Sha1), HASH(Sha224), HASH(Sha256), HASH(Sha384), HASH(Sha512), HASH(Sha512_256),
#undef HASH
        {"xl6CodecHexBytesV1", "xl6CodecHexBytesSpanV1"},
        {"xl6CodecBase64BytesV1", "xl6CodecBase64BytesSpanV1"},
        {"xl6CodecPercentBytesV1", "xl6CodecPercentBytesSpanV1"},
        {"xl6EncodingDecodeV1", "xl6EncodingDecodeSpanV1"},
        {"xl6EncodingBomV1", "xl6EncodingBomSpanV1"},
        {"xl6EncodingBomSizeV1", "xl6EncodingBomSizeSpanV1"},
        {"xl6EncodingGuessBytesV1", "xl6EncodingGuessBytesSpanV1"},
        {"xl6UnicodeInvalidBytesV1", "xl6UnicodeInvalidBytesSpanV1"}
    };
    if (!boxed->cName || !xl6IrLocalSpanBridgeAbi(module, boxed, 1, XL6_IR_C_ABI_MANAGED_BYTES,
            XL6_IR_CALL_PARAMETER_PHYSICAL_DIRECT)) return NULL;
    for (size_t n = 0; n < sizeof(pairs) / sizeof(pairs[0]); ++n)
        if (!strcmp(pairs[n].boxed, boxed->cName))
            return xl6IrLocalSpanOverload(module, boxed, pairs[n].span, 1);
    for (size_t n = 0; n < XL6_IR_LOCAL_DIGEST_COUNT; ++n) {
        const XL6_IrLocalDigest* digest = xl6IrLocalDigestGet(n);
        if (digest->textHexSpan && !strcmp(digest->textHex, boxed->cName))
            return xl6IrLocalSpanOverload(module, boxed, digest->textHexSpan, 1);
    }
    return NULL;
}

/* The byte-facing Unicode wrappers interpret the same scalar offset. Prove
 * the comparison, the optional offset binding and its return order before
 * replacing that wrapper with the resident span call. */
static const XL6_IrCallTarget* xl6IrLocalUtf8CheckTarget(const XL6_IrModule* module,
    XL6_IrLocalStreamCall* call, bool withOffset)
{
    const XL6_IrCallTarget* target = call->target;
    if (target->kind != XL6_IR_CALL_TARGET_INTERNAL ||
        target->lifecycleAbi != XL6_IR_CALL_TARGET_LIFECYCLE_NONE ||
        target->parameterCount != 2 || !target->parameterTypes || !target->parameterAbis) return NULL;
    const XL6_IrNode* declaration = xl6IrNodeGet(module, target->declaration);
    const XL6_IrNode* params = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, declaration, 1));
    XL6_IrNodeId comparison = 0, input = 0;
    const XL6_IrNode* binding = NULL;
    if (withOffset) {
        const XL6_IrNode* body = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, declaration, 3));
        if (!body || body->kind != XL6_IR_NODE_BLOCK || body->childCount != 2) return NULL;
        XL6_IrNodeId bindingId = xl6IrLocalStreamChild(module, body, 0);
        binding = xl6IrNodeGet(module, bindingId);
        const XL6_IrNode* ret = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, body, 1));
        const XL6_IrNode* offset = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, ret, 1));
        if (!binding || binding->sourceKind != XL6_AST_VAR_DECL || !binding->symbol ||
            !ret || ret->sourceKind != XL6_AST_RETURN || ret->childCount != 2 ||
            !offset || offset->kind != XL6_IR_NODE_NAME || offset->targetSymbol != binding->symbol ||
            offset->storageType != binding->storageType) return NULL;
        const XL6_IrValueInitializer* init = xl6IrValueInitializerGet(module, bindingId);
        if (!init || init->abi != XL6_IR_INITIALIZER_EXPLICIT) return NULL;
        input = init->expression;
        comparison = xl6IrLocalStreamChild(module, ret, 0);
    } else {
        comparison = xl6IrLocalSingleReturn(module, declaration);
    }
    const XL6_IrNode* cmp = xl6IrNodeGet(module, comparison);
    if (!cmp || cmp->kind != XL6_IR_NODE_BINARY || cmp->opcode != XL6_IR_OPCODE_EQ ||
        cmp->childCount != 2 || cmp->compoundOperatorSymbol || cmp->operatorErrorAbi != XL6_IR_ERROR_ABI_NO_RAISE ||
        cmp->operatorOperandAbis[0] != XL6_IR_OPERATOR_OPERAND_EXACT ||
        cmp->operatorOperandAbis[1] != XL6_IR_OPERATOR_OPERAND_EXACT ||
        cmp->storageType != xl6IrFindCanonicalBoolType(module)) return NULL;
    XL6_IrNodeId lhs = xl6IrLocalStreamChild(module, cmp, 0);
    const XL6_IrNode* left = xl6IrNodeGet(module, lhs);
    if (!left || left->storageType != cmp->operatorExecutionType) return NULL;
    if (withOffset) {
        if (left->kind != XL6_IR_NODE_NAME || left->targetSymbol != binding->symbol ||
            left->storageType != binding->storageType) return NULL;
    } else input = lhs;
    uint64_t magnitude;
    int negative;
    if (!xl6IrContextualIntegerLiteralValue(module, xl6IrLocalStreamChild(module, cmp, 1),
            left->storageType, &magnitude, &negative) || magnitude != 1 || !negative) return NULL;
    const XL6_IrCallSite* forward = xl6IrCallSiteGet(module, input);
    const XL6_IrCallTarget* boxed = forward ? xl6IrCallTargetGet(module, forward->targetSymbol) : NULL;
    if (!boxed || !boxed->cName || strcmp(boxed->cName, "xl6UnicodeInvalidBytesV1") ||
        boxed->returnType != left->storageType || forward->resultType != boxed->returnType ||
        boxed->errorAbi != target->errorAbi || forward->receiver || forward->preparedGetter ||
        !xl6IrLocalForwardArguments(module, forward, params, boxed, 0, 0)) return NULL;
    for (size_t i = 0; i < target->parameterCount; ++i)
        if (!boxed->parameterAbis || target->parameterAbis[i] != boxed->parameterAbis[i] ||
            target->parameterTypes[i] != boxed->parameterTypes[i]) return NULL;
    const XL6_IrCallTarget* span = xl6IrLocalSpanConsumer(module, boxed);
    if (!span) return NULL;
    call->spanResult = withOffset ? XL6_IR_LOCAL_SPAN_RESULT_UTF8_VALID_AND_OFFSET : XL6_IR_LOCAL_SPAN_RESULT_UTF8_VALID;
    return span;
}

/* Recover the forwarded arguments in physical order. The caller proves what
 * the wrapper does with the result of that call. */
static const XL6_IrCallTarget* xl6IrLocalScalarForwardedCall(const XL6_IrModule* module,
    XL6_IrLocalStreamCall* call, const char* symbol, XL6_IrNodeId origin)
{
    const XL6_IrCallTarget* target = call->target;
    if (target->kind != XL6_IR_CALL_TARGET_INTERNAL ||
        target->lifecycleAbi != XL6_IR_CALL_TARGET_LIFECYCLE_NONE ||
        (target->parameterCount && (!target->parameterTypes || !target->parameterAbis))) return NULL;
    const XL6_IrNode* declaration = xl6IrNodeGet(module, target->declaration);
    const XL6_IrNode* parameters = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, declaration, 1));
    const XL6_IrCallSite* forward = xl6IrCallSiteGet(module, origin);
    const XL6_IrCallTarget* boxed = forward ? xl6IrCallTargetGet(module, forward->targetSymbol) : NULL;
    const bool records = boxed && boxed->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_FS_DIR_ENTRIES;
    if (!parameters || parameters->childCount != target->parameterCount ||
        !boxed || !boxed->cName || strcmp(boxed->cName, symbol) ||
        (boxed->parameterCount && (!boxed->parameterTypes || !boxed->parameterAbis)) ||
        (!records && boxed->returnType != (call->failure ? xl6IrFindCanonicalBoolType(module) : target->returnType)) ||
        forward->resultType != boxed->returnType ||
        boxed->errorAbi != target->errorAbi ||
        forward->dispatchKind != XL6_IR_CALL_DISPATCH_DIRECT || forward->receiver ||
        forward->receiverGate != XL6_IR_CALL_RECEIVER_UNCONDITIONAL || forward->preparedGetter ||
        forward->variadicAbi != XL6_IR_CALL_VARIADIC_NONE ||
        forward->fixedParameterCount != boxed->parameterCount ||
        forward->argumentCount != boxed->parameterCount ||
        boxed->parameterCount > XL6_IR_LOCAL_OWNER_PARAMETER_LIMIT) return NULL;
    size_t forwarded = 0;
    for (size_t p = 0; p < forward->argumentCount; ++p) {
        const XL6_IrCallArgument* binding = xl6IrCallSiteEvaluationArgument(module, forward, p);
        const XL6_IrNode* value = binding ? xl6IrNodeGet(module, binding->expression) : NULL;
        if (!value || binding->parameter != p || binding->source != XL6_IR_CALL_ARGUMENT_EXPLICIT) return NULL;
        const XL6_IrType* type = xl6IrTypeGet(&module->types, boxed->parameterTypes[p]);
        if (p && !value->childCount && type && value->storageType == boxed->parameterTypes[p] &&
            ((value->sourceKind == XL6_AST_INT && type->cAbi == XL6_IR_C_ABI_I64) ||
             (records && ((value->sourceKind == XL6_AST_BOOL && type->cAbi == XL6_IR_C_ABI_BOOL) ||
                          (value->sourceKind == XL6_AST_STRING && type->cAbi == XL6_IR_C_ABI_MANAGED_STRING &&
                           value->literalDecoded && value->literalSize == 0))))) {
            call->forwardLiterals[p] = binding->expression;
            continue;
        }
        if (forwarded + 1 == call->omittedArgumentPlusOne) ++forwarded;
        const XL6_IrNode* parameter = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, parameters, forwarded));
        if (!parameter) return NULL;
        if (p == 1 && boxed->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_IO_WRITE_BUFFER_FILE) {
            if (forwarded != p || target->parameterAbis[p] != XL6_IR_PARAMETER_ABI_BORROW) return NULL;
            value = xl6IrLocalBufferHandleSource(module, call, binding->expression, boxed->parameterTypes[p], p);
        } else if (boxed->parameterTypes[p] != target->parameterTypes[forwarded] ||
                   boxed->parameterAbis[p] != target->parameterAbis[forwarded]) return NULL;
        if (!value || value->kind != XL6_IR_NODE_NAME || value->targetSymbol != parameter->symbol) return NULL;
        forwarded++;
    }
    return forwarded == target->parameterCount ? boxed : NULL;
}

static const XL6_IrCallTarget* xl6IrLocalScalarForwarder(const XL6_IrModule* module,
    XL6_IrLocalStreamCall* call, const char* symbol)
{
    const XL6_IrNode* declaration = xl6IrNodeGet(module, call->target->declaration);
    return xl6IrLocalScalarForwardedCall(module, call, symbol, xl6IrLocalSingleReturn(module, declaration));
}

static bool xl6IrLocalRangeBelow(const XL6_IrModule* module, const XL6_IrNode* condition,
    const XL6_IrNode* parameter, XL6_IrTypeId type, unsigned bound, int isNegative)
{
    if (!parameter || !parameter->symbol || !condition || condition->kind != XL6_IR_NODE_BINARY ||
        condition->opcode != XL6_IR_OPCODE_LT || condition->childCount != 2 ||
        condition->compoundOperatorSymbol || condition->operatorErrorAbi != XL6_IR_ERROR_ABI_NO_RAISE ||
        condition->operatorExecutionType != type ||
        condition->operatorOperandAbis[0] != XL6_IR_OPERATOR_OPERAND_EXACT ||
        condition->operatorOperandAbis[1] != XL6_IR_OPERATOR_OPERAND_EXACT) return false;
    const XL6_IrNode* left = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, condition, 0));
    const XL6_IrNodeId rightId = xl6IrLocalStreamChild(module, condition, 1);
    const XL6_IrNode* right = xl6IrNodeGet(module, rightId);
    uint64_t magnitude;
    int negative;
    return left && left->kind == XL6_IR_NODE_NAME && left->targetSymbol == parameter->symbol &&
        right && (right->kind != XL6_IR_NODE_UNARY ||
            (!right->compoundOperatorSymbol && right->operatorErrorAbi == XL6_IR_ERROR_ABI_NO_RAISE)) &&
        xl6IrContextualIntegerLiteralValue(module, rightId, type, &magnitude, &negative) &&
        magnitude == bound && negative == isNegative;
}

static bool xl6IrLocalThrowGuard(const XL6_IrModule* module, const XL6_IrNode* guard, const char* errorType,
    const XL6_IrNode** condition, const XL6_IrNode** error, const XL6_IrNode** diagnostic)
{
    if (!guard || guard->sourceKind != XL6_AST_IF || guard->childCount != 4) return 0;
    const XL6_IrNode* rejected = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, guard, 1));
    const XL6_IrNode* elseIfs = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, guard, 2));
    const XL6_IrNode* otherwise = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, guard, 3));
    if (!rejected || rejected->kind != XL6_IR_NODE_BLOCK || rejected->childCount != 1 ||
        !elseIfs || elseIfs->childCount || !otherwise || otherwise->childCount) return 0;
    const XL6_IrNode* failure = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, rejected, 0));
    if (!failure || failure->sourceKind != XL6_AST_THROW || failure->childCount != 2) return 0;
    const XL6_IrNode* kind = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, failure, 0));
    const XL6_IrNode* message = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, failure, 1));
    if (!kind || !kind->text || strcmp(kind->text, errorType) || !message ||
        message->sourceKind != XL6_AST_STRING || !message->literalDecoded || !message->literalSize) return false;
    *condition = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, guard, 0));
    *error = failure;
    *diagnostic = message;
    return true;
}

static XL6_IrNodeId xl6IrLocalRangeGuardedReturn(const XL6_IrModule* module, const XL6_IrCallTarget* target,
    const XL6_IrNode** condition, const XL6_IrNode** error, const XL6_IrNode** diagnostic)
{
    if (target->kind != XL6_IR_CALL_TARGET_INTERNAL || !target->parameterTypes) return 0;
    const XL6_IrNode* declaration = xl6IrNodeGet(module, target->declaration);
    const XL6_IrNode* body = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, declaration, 3));
    if (!body || body->kind != XL6_IR_NODE_BLOCK || body->childCount != 2 ||
        !xl6IrLocalThrowGuard(module, xl6IrNodeGet(module, xl6IrLocalStreamChild(module, body, 0)),
            "RangeError", condition, error, diagnostic)) return 0;
    const XL6_IrNode* returned = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, body, 1));
    return returned && returned->sourceKind == XL6_AST_RETURN && returned->childCount == 1 ?
        xl6IrLocalStreamChild(module, returned, 0) : 0;
}

static XL6_IrNodeId xl6IrLocalNegativeRangeGuard(const XL6_IrModule* module,
    const XL6_IrCallTarget* target, size_t parameter,
    const XL6_IrNode** error, const XL6_IrNode** diagnostic)
{
    const XL6_IrNode* condition;
    XL6_IrNodeId result = xl6IrLocalRangeGuardedReturn(module, target, &condition, error, diagnostic);
    if (!result || parameter >= target->parameterCount) return 0;
    const XL6_IrNode* declaration = xl6IrNodeGet(module, target->declaration);
    const XL6_IrNode* params = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, declaration, 1));
    const XL6_IrNode* limit = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, params, parameter));
    return xl6IrLocalRangeBelow(module, condition, limit, target->parameterTypes[parameter], 0, 0) ? result : 0;
}

/* Binary file wrappers either supply a constant sequential offset or forward the
 * original positioned offset after their checked negative-offset guard. */
static const XL6_IrCallTarget* xl6IrLocalFsFileByteTarget(const XL6_IrModule* module,
    const XL6_IrCallTarget* target, XL6_IrTypeId fileType)
{
    if ((target->runtimeBridge != XL6_IR_RUNTIME_BRIDGE_FS_FILE_READ &&
         target->runtimeBridge != XL6_IR_RUNTIME_BRIDGE_FS_FILE_WRITE) ||
        target->errorPhysicalAbi != XL6_IR_CALL_ERROR_PHYSICAL_XRT_THREAD_ERROR ||
        !xl6IrRuntimeVfsBridgeTargetMatches(module, target)) return NULL;
    const XL6_IrClassField* field = xl6IrResidentNativeResourceField(module, fileType, "xl6_xrt_fs_file_destroy");
    return field && xl6IrCallTargetNativeClassPhysicalField(module, target, 0) == field ? target : NULL;
}

static const XL6_IrCallTarget* xl6IrLocalFsFileByteMethod(
    const XL6_IrModule* module, XL6_IrLocalStreamCall* call)
{
    const XL6_IrCallTarget* target = call->target;
    const XL6_IrTypeId fileType = target->parameterTypes[0];
    if (target->kind == XL6_IR_CALL_TARGET_EXTERN_C)
        return xl6IrLocalFsFileByteTarget(module, target, fileType);
    const XL6_IrType* result = xl6IrTypeGet(&module->types, target->returnType);
    if (target->kind != XL6_IR_CALL_TARGET_INTERNAL || !result ||
        (result->cAbi != XL6_IR_C_ABI_MANAGED_BYTES && result->cAbi != XL6_IR_C_ABI_I64)) return NULL;
    const bool write = result->cAbi == XL6_IR_C_ABI_I64;
    const size_t inputCount = write ? 2 : 1;
    const bool positioned = target->parameterCount == inputCount + 2;
    if (target->parameterCount != inputCount + 1 && !positioned) return NULL;
    const XL6_IrNode* decl = xl6IrNodeGet(module, target->declaration);
    const XL6_IrNode* owner = xl6IrNodeGet(module, xl6IrBuildEnclosingClass(module, target->declaration));
    const XL6_IrNode* params = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, decl, 1));
    if (!owner || !(owner->flags & XL6_AST_FLAG_STDLIB_LOCAL_OWNER) ||
        !params || params->childCount != target->parameterCount - 1) return NULL;
    const XL6_IrNode *condition, *failure = NULL, *message = NULL;
    const XL6_IrNode* offset = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, params, 0));
    const XL6_IrNodeId inner = positioned ?
        xl6IrLocalRangeGuardedReturn(module, target, &condition, &failure, &message) :
        xl6IrLocalSingleReturn(module, decl);
    if (!inner || (positioned &&
        !xl6IrLocalRangeBelow(module, condition, offset, target->parameterTypes[1], 0, 0))) return NULL;

    XL6_IrLocalStreamCall forwarded;
    if (!xl6IrLocalDirectCall(module, inner, &forwarded) || forwarded.site->argumentCount != inputCount + 2 ||
        forwarded.site->resultType != target->returnType ||
        forwarded.target->runtimeBridge != (write ? XL6_IR_RUNTIME_BRIDGE_FS_FILE_WRITE :
                                                   XL6_IR_RUNTIME_BRIDGE_FS_FILE_READ) ||
        !xl6IrLocalFsFileByteTarget(module, forwarded.target, fileType)) return NULL;
    const XL6_IrNode* self = xl6IrNodeGet(module, forwarded.site->receiver);
    if (!self || self->kind != XL6_IR_NODE_NAME || !self->text || strcmp(self->text, "self") ||
        self->storageType != fileType) return NULL;
    const XL6_IrCallArgument* bindings[4];
    const XL6_IrNode* values[4];
    for (size_t p = 0; p < inputCount + 2; ++p) {
        bindings[p] = xl6IrCallSiteEvaluationArgument(module, forwarded.site, p);
        if (!bindings[p] || bindings[p]->source != XL6_IR_CALL_ARGUMENT_EXPLICIT || bindings[p]->parameter != p)
            return NULL;
        values[p] = xl6IrNodeGet(module, bindings[p]->expression);
        if (!values[p] || values[p]->storageType != forwarded.target->parameterTypes[p + 1]) return NULL;
    }
    for (size_t p = 0; p < inputCount; ++p) {
        const XL6_IrNode* parameter = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, params, p + positioned));
        if (!parameter || values[p]->kind != XL6_IR_NODE_NAME || values[p]->targetSymbol != parameter->symbol ||
            target->parameterTypes[p + 1 + positioned] != forwarded.target->parameterTypes[p + 1] ||
            target->parameterAbis[p + 1 + positioned] != forwarded.target->parameterAbis[p + 1]) return NULL;
    }
    if (values[inputCount]->sourceKind != XL6_AST_BOOL || values[inputCount]->childCount) return NULL;
    const size_t offsetIndex = inputCount + 1;
    const XL6_IrNode* actualOffset = values[offsetIndex];
    if (positioned) {
        if (!offset || actualOffset->kind != XL6_IR_NODE_NAME || actualOffset->targetSymbol != offset->symbol ||
            target->parameterTypes[1] != forwarded.target->parameterTypes[offsetIndex + 1] ||
            target->parameterAbis[1] != XL6_IR_PARAMETER_ABI_VALUE) return NULL;
    } else {
        uint64_t magnitude;
        int negative;
        if (actualOffset->kind != XL6_IR_NODE_UNARY || actualOffset->opcode != XL6_IR_OPCODE_NEG ||
            actualOffset->compoundOperatorSymbol || actualOffset->operatorErrorAbi != XL6_IR_ERROR_ABI_NO_RAISE ||
            !xl6IrContextualIntegerLiteralValue(module, bindings[offsetIndex]->expression,
                forwarded.target->parameterTypes[offsetIndex + 1], &magnitude, &negative) || magnitude != 1 || !negative)
            return NULL;
        call->forwardLiterals[offsetIndex + 1] = bindings[offsetIndex]->expression;
    }
    call->forwardLiterals[inputCount + 1] = bindings[inputCount]->expression;
    call->failure = failure;
    call->message = message;
    return forwarded.target;
}

static bool xl6IrLocalIoReadFileCall(const XL6_IrModule* module, XL6_IrLocalStreamCall* call)
{
    if (call->target->parameterCount != 2) return false;
    XL6_IrLocalStreamCall read = *call;
    const XL6_IrNode* failure;
    const XL6_IrNode* message;
    const XL6_IrNodeId origin = xl6IrLocalNegativeRangeGuard(module, read.target, 1, &failure, &message);
    if (!origin) return false;
    read.native = xl6IrLocalScalarForwardedCall(module, &read, "xl6_xrt_io_read_file", origin);
    if (!read.native || read.native->kind != XL6_IR_CALL_TARGET_EXTERN_C ||
        read.native->runtimeBridge != XL6_IR_RUNTIME_BRIDGE_IO_READ_FILE ||
        read.native->errorPhysicalAbi != XL6_IR_CALL_ERROR_PHYSICAL_XRT_THREAD_ERROR ||
        read.native->parameterCount != 2 || read.forwardLiterals[1]) return false;
    read.failure = failure;
    read.message = message;
    *call = read;
    return true;
}

static bool xl6IrLocalRandomBytesCall(const XL6_IrModule* module, XL6_IrLocalStreamCall* call)
{
    XL6_IrLocalStreamCall bytes = *call;
    const XL6_IrCallTarget* target = bytes.target;
    if (target->kind == XL6_IR_CALL_TARGET_INTERNAL) {
        if (target->parameterCount != 1) return false;
        const XL6_IrNode* failure;
        const XL6_IrNode* message;
        const XL6_IrNodeId origin = xl6IrLocalNegativeRangeGuard(module, target, 0, &failure, &message);
        const XL6_IrCallSite* forward = origin ? xl6IrCallSiteGet(module, origin) : NULL;
        const XL6_IrCallTarget* boxed = forward ? xl6IrCallTargetGet(module, forward->targetSymbol) : NULL;
        if (!boxed || !boxed->cName) return false;
        target = xl6IrLocalScalarForwardedCall(module, &bytes, boxed->cName, origin);
        if (!target) return false;
        bytes.failure = failure;
        bytes.message = message;
    }
    bytes.native = target;
    if (!xl6IrLocalRandomByteSpan(&bytes) || !xl6IrLocalRandomBridgeTargetMatches(module, target) ||
        target->parameterCount != 1 || bytes.forwardLiterals[0]) return false;
    *call = bytes;
    return true;
}

static XL6_IrNodeId xl6IrLocalPositionalArgument(const XL6_IrModule* module, const XL6_IrCallSite* site, size_t p)
{
    const XL6_IrCallArgument* argument = xl6IrCallSiteEvaluationArgument(module, site, p);
    return argument && argument->parameter == p && argument->source == XL6_IR_CALL_ARGUMENT_EXPLICIT
        ? argument->expression : 0;
}

static bool xl6IrLocalRandomTextParameter(const XL6_IrModule* module, XL6_IrNodeId id,
    const XL6_IrNode* parameter)
{
    const XL6_IrNode* value = xl6IrNodeGet(module, id);
    return parameter && parameter->symbol && value && value->kind == XL6_IR_NODE_NAME &&
        value->targetSymbol == parameter->symbol && value->storageType == parameter->storageType;
}

static bool xl6IrLocalRandomAlphabetSize(const XL6_IrModule* module, XL6_IrNodeId id,
    const XL6_IrNode* alphabet, XL6_IrTypeId size)
{
    /* Random.string spells the identity c_size conversion explicitly. */
    const XL6_IrNode* conversion = xl6IrNodeGet(module, id);
    if (conversion && conversion->kind == XL6_IR_NODE_CALL &&
        conversion->callKind == XL6_SEM_CALL_BUILTIN && conversion->storageType == size) {
        const XL6_IrNode* callee = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, conversion, 0));
        const XL6_IrNode* args = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, conversion, 1));
        const XL6_IrNode* arg = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, args, 0));
        if (!callee || !callee->text || strcmp(callee->text, "c_size") ||
            !args || args->childCount != 1 || !arg || arg->sourceKind != XL6_AST_ARG ||
            arg->childCount != 1) return false;
        id = xl6IrLocalStreamChild(module, arg, 0);
    }
    XL6_IrLocalStreamCall length;
    return xl6IrLocalDirectCall(module, id, &length) && !length.site->receiver &&
        length.site->resultType == size && length.site->argumentCount == 1 &&
        length.target->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_STRING_BYTE_LEN &&
        xl6IrRuntimeStringBridgeTargetMatches(module, length.target) &&
        xl6IrLocalRandomTextParameter(module, xl6IrLocalPositionalArgument(module, length.site, 0), alphabet);
}

/* XRT writes exactly the requested byte count from a validated ASCII
 * alphabet. Resolve the checked wrapper and consume the original allocation
 * as a managed string without calling the generic NUL-scanning adopter. */
static bool xl6IrLocalRandomTextCall(const XL6_IrModule* module, XL6_IrLocalStreamCall* call)
{
    const XL6_IrCallTarget* target = call->target;
    const size_t offset = call->site->receiver ? 1 : 0;
    if ((offset && call->ownerKind != XL6_IR_TYPE_LOCAL_RANDOM) ||
        target->parameterCount != offset + 3 || call->site->argumentCount != 3 ||
        call->site->resultType != target->returnType) return false;
    const XL6_IrNode* condition;
    const XL6_IrNode* error;
    const XL6_IrNode* diagnostic;
    const XL6_IrNodeId result = xl6IrLocalRangeGuardedReturn(module, target, &condition, &error, &diagnostic);
    if (!result || !condition || condition->kind != XL6_IR_NODE_BINARY ||
        condition->opcode != XL6_IR_OPCODE_LOGICAL_OR || condition->childCount != 2 ||
        condition->compoundOperatorSymbol || condition->operatorErrorAbi != XL6_IR_ERROR_ABI_NO_RAISE)
        return false;
    const XL6_IrNode* decl = xl6IrNodeGet(module, target->declaration);
    const XL6_IrNode* params = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, decl, 1));
    const XL6_IrNode* count = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, params, 0));
    const XL6_IrNode* alphabet = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, params, 1));
    const XL6_IrNode* limit = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, params, 2));
    if (!params || params->childCount != 3 ||
        !xl6IrLocalRangeBelow(module, xl6IrNodeGet(module, xl6IrLocalStreamChild(module, condition, 0)),
            count, target->parameterTypes[offset], 0, 0) ||
        !xl6IrLocalRangeBelow(module, xl6IrNodeGet(module, xl6IrLocalStreamChild(module, condition, 1)),
            limit, target->parameterTypes[offset + 2], 1, 1)) return false;

    XL6_IrLocalStreamCall take, draw;
    if (!xl6IrLocalDirectCall(module, result, &take) || take.site->receiver ||
        take.site->argumentCount != 1 || take.site->resultType != target->returnType ||
        take.target->runtimeBridge != XL6_IR_RUNTIME_BRIDGE_TAKE_CSTR ||
        !xl6IrRuntimeStringBridgeTargetMatches(module, take.target) ||
        !xl6IrLocalDirectCall(module, xl6IrLocalPositionalArgument(module, take.site, 0), &draw) ||
        !!draw.site->receiver != !!offset || draw.site->argumentCount != 4 ||
        draw.site->resultType != take.target->parameterTypes[0] ||
        !xl6IrLocalRandomBridgeTargetMatches(module, draw.target)) return false;
    XL6_IrRuntimeBridgeOperation op = draw.target->runtimeBridgeOperation;
    if (offset) {
        const XL6_IrNode* self = xl6IrNodeGet(module, draw.site->receiver);
        if (op != XL6_IR_RUNTIME_BRIDGE_OPERATION_RNG_STRING ||
            !self || self->kind != XL6_IR_NODE_NAME || !self->text || strcmp(self->text, "self") ||
            self->storageType != target->parameterTypes[0] ||
            draw.target->parameterTypes[0] != target->parameterTypes[0] ||
            !xl6IrLocalRandomHandleArgument(module, draw.target)) return false;
    } else if (op != XL6_IR_RUNTIME_BRIDGE_OPERATION_RAND_STRING &&
               op != XL6_IR_RUNTIME_BRIDGE_OPERATION_SECURE_STRING) return false;
    const XL6_IrTypeId* types = draw.target->parameterTypes + offset;
    if (types[0] != target->parameterTypes[offset + 1] || types[2] != target->parameterTypes[offset + 2] ||
        types[3] != target->parameterTypes[offset] ||
        !xl6IrLocalRandomTextParameter(module, xl6IrLocalPositionalArgument(module, draw.site, 0), alphabet) ||
        !xl6IrLocalRandomAlphabetSize(module, xl6IrLocalPositionalArgument(module, draw.site, 1), alphabet, types[1]) ||
        !xl6IrLocalRandomTextParameter(module, xl6IrLocalPositionalArgument(module, draw.site, 2), limit) ||
        !xl6IrLocalRandomTextParameter(module, xl6IrLocalPositionalArgument(module, draw.site, 3), count)) return false;
    call->native = draw.target;
    call->failure = error;
    call->message = diagnostic;
    return true;
}

/* A directory record's construction may only retain the event in its sole
 * field. Field conversions, initializers and lifecycle hooks can run code. */
static bool xl6IrLocalDirectoryRecordConstructor(const XL6_IrModule* module,
    const XL6_IrCallSite* site, XL6_IrTypeId recordType, const XL6_IrNode* event)
{
    const XL6_IrClassLayout* layout = xl6IrBuildClassLayoutByType(module, recordType);
    if (!layout || layout->fieldCount != 1 || layout->baseDeclaration || layout->baseType ||
        layout->destroyStepCount || !site || site->resultType != recordType || site->receiver ||
        site->callKind != XL6_SEM_CALL_CONSTRUCTOR || site->dispatchKind != XL6_IR_CALL_DISPATCH_DIRECT ||
        site->argumentCount != 1 || site->fixedParameterCount != 1 || site->variadicAbi != XL6_IR_CALL_VARIADIC_NONE)
        return false;
    const XL6_IrClassField* field = &module->classFields[layout->firstField];
    XL6_IrNodeId fieldInitializer;
    if (!xl6IrFieldDeclarationInitializer(module, field->declaration, &fieldInitializer) || fieldInitializer) return false;
    const XL6_IrCallTarget* constructor = xl6IrCallTargetGet(module, site->targetSymbol);
    const XL6_IrCallArgument* argument = xl6IrCallSiteEvaluationArgument(module, site, 0);
    const XL6_IrNode* value = argument ? xl6IrNodeGet(module, argument->expression) : NULL;
    if (!constructor || constructor->kind != XL6_IR_CALL_TARGET_INTERNAL || constructor->parameterCount != 2 ||
        constructor->lifecycleAbi != XL6_IR_CALL_TARGET_LIFECYCLE_NONE || !constructor->parameterTypes ||
        constructor->parameterTypes[0] != recordType || constructor->parameterTypes[1] != event->storageType ||
        field->type != event->storageType || field->initializer || field->nativeDestroySymbol ||
        field->initializerAbi != XL6_IR_INITIALIZER_XVALUE_NULL || !argument || argument->parameter != 0 ||
        argument->source != XL6_IR_CALL_ARGUMENT_EXPLICIT || !value || value->kind != XL6_IR_NODE_NAME ||
        value->targetSymbol != event->symbol) return false;
    const XL6_IrNode* decl = xl6IrNodeGet(module, constructor->declaration);
    const XL6_IrNode* params = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, decl, 0));
    const XL6_IrNode* param = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, params, 0));
    const XL6_IrNode* body = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, decl, 1));
    const XL6_IrNode* assign = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, body, 0));
    const XL6_IrNode* dest = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, assign, 0));
    const XL6_IrNode* self = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, dest, 0));
    const XL6_IrNode* source = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, assign, 1));
    return decl && decl->sourceKind == XL6_AST_CREATE && decl->childCount == 2 &&
        param && params->childCount == 1 && body && body->kind == XL6_IR_NODE_BLOCK && body->childCount == 1 &&
        assign && assign->sourceKind == XL6_AST_ASSIGN && assign->childCount == 2 &&
        dest && dest->memberAbi == XL6_IR_MEMBER_ABI_CLASS_FIELD_XVALUE_BORROW &&
        xl6IrClassFieldForMemberAbi(module, dest) == field && self && self->kind == XL6_IR_NODE_NAME &&
        self->targetSymbol == decl->constructorReceiverSymbol && decl->constructorReceiverSymbol &&
        source && source->kind == XL6_IR_NODE_NAME && source->targetSymbol == param->symbol && param->symbol;
}

/* Prove a one-to-one projection from the native event array. None of the
 * contents is observable when callers only inspect the resulting length. */
static const XL6_IrCallTarget* xl6IrLocalDirectoryRecordsForwarder(const XL6_IrModule* module,
    XL6_IrLocalStreamCall* call, XL6_IrTypeId recordType)
{
    const XL6_IrNode* decl = xl6IrNodeGet(module, call->target->declaration);
    const XL6_IrNode* body = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, decl, 3));
    if (!decl || decl->sourceKind != XL6_AST_FUNC || !body ||
        body->kind != XL6_IR_NODE_BLOCK || body->childCount != 3) return NULL;
    XL6_IrNodeId resultId = xl6IrLocalStreamChild(module, body, 0);
    const XL6_IrNode* result = xl6IrNodeGet(module, resultId);
    const XL6_IrValueInitializer* initializer = xl6IrValueInitializerGet(module, resultId);
    const XL6_IrNode* empty = initializer ? xl6IrNodeGet(module, initializer->expression) : NULL;
    const XL6_IrNode* loop = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, body, 1));
    const XL6_IrNode* ret = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, body, 2));
    const XL6_IrNode* returned = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, ret, 0));
    if (!result || !result->symbol || result->sourceKind != XL6_AST_VAR_DECL || result->childCount != 2 ||
        result->storageType != call->target->returnType || !empty || initializer->abi != XL6_IR_INITIALIZER_EXPLICIT ||
        initializer->type != result->storageType || empty->sourceKind != XL6_AST_ARRAY_LITERAL || empty->childCount ||
        !loop || loop->sourceKind != XL6_AST_FOR || loop->childCount != 3 ||
        loop->loopAbi != XL6_IR_LOOP_ABI_XVALUE_ITERATOR_VALUE ||
        !ret || ret->sourceKind != XL6_AST_RETURN || ret->childCount != 1 ||
        !returned || returned->kind != XL6_IR_NODE_NAME || returned->targetSymbol != result->symbol) return NULL;
    const XL6_IrNode* targets = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, loop, 0));
    const XL6_IrNode* event = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, targets, 0));
    const XL6_IrNode* items = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, loop, 2));
    const XL6_IrNode* statement = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, items, 0));
    const XL6_IrIntrinsicCall* append = xl6IrIntrinsicCallGet(module, xl6IrLocalStreamChild(module, statement, 0));
    const XL6_IrNode* receiver = append ? xl6IrNodeGet(module, append->receiver) : NULL;
    if (!event || event->kind != XL6_IR_NODE_NAME || !event->symbol || targets->childCount != 1 || !items ||
        items->kind != XL6_IR_NODE_BLOCK || items->childCount != 1 || !statement ||
        statement->sourceKind != XL6_AST_EXPR_STMT || statement->childCount != 1 ||
        !append || append->kind != XL6_IR_INTRINSIC_ARRAY_APPEND || append->admission != XL6_IR_INTRINSIC_ADMISSION_VERIFIED ||
        append->operandCount != 1 || append->firstOperand >= module->intrinsicOperandCount ||
        !receiver || receiver->kind != XL6_IR_NODE_NAME || receiver->targetSymbol != result->symbol ||
        !xl6IrLocalDirectoryRecordConstructor(module,
            xl6IrCallSiteGet(module, module->intrinsicOperands[append->firstOperand].expression), recordType, event)) return NULL;
    const XL6_IrCallTarget* native = xl6IrLocalScalarForwardedCall(module, call,
        "xl6_xrt_fs_dir_entries", xl6IrLocalStreamChild(module, loop, 1));
    const XL6_IrType* events = native ? xl6IrTypeGet(&module->types, native->returnType) : NULL;
    return events && events->collectionAbi == XL6_IR_COLLECTION_ARRAY && events->paramCount == 1 &&
        events->params && events->params[0] == event->storageType ? native : NULL;
}

static XL6_IrNodeId xl6IrLocalSpanExpression(const XL6_IrModule* module,
    const XL6_IrLocalStreamCall* call, size_t operand)
{
    if (!call->native) return 0;
    const size_t receiver = call->site->receiver ? 1 : 0;
    for (size_t p = 0; p < call->site->argumentCount; ++p) {
        const XL6_IrCallArgument* binding = xl6IrCallSiteEvaluationArgument(module, call->site, p);
        if (!binding || binding->parameter + receiver != operand) continue;
        return binding->source == XL6_IR_CALL_ARGUMENT_EXPLICIT ? binding->expression : 0;
    }
    return 0;
}

static int xl6IrLocalSpanArgument(const XL6_IrModule* module, XL6_IrLocalStreamCall* call, size_t operand)
{
    XL6_IrNodeId input = xl6IrLocalSpanExpression(module, call, operand);
    if (!input) return 0;
    call->spanArgument = input;
    call->spanOperand = operand;
    return 1;
}

/* Both inputs are borrowed for exactly one synchronous native call. A
 * managed operand keeps its owner and is viewed only after evaluation. */
static bool xl6IrLocalSpanPairCall(const XL6_IrModule* module, XL6_IrLocalStreamCall* call, XL6_IrCAbi result)
{
    static const struct { const char* boxed; const char* span; XL6_IrCAbi result; } pairs[] = {
        {"xl6CryptoTimingSafeEqualV1", "xl6CryptoTimingSafeEqualSpanV1", XL6_IR_C_ABI_BOOL},
        {"xl6CryptoHmacSha256BytesHexV1", "xl6CryptoHmacSha256BytesHexSpanV1", XL6_IR_C_ABI_MANAGED_STRING},
        {"xl6CryptoHmacSha384BytesHexV1", "xl6CryptoHmacSha384BytesHexSpanV1", XL6_IR_C_ABI_MANAGED_STRING},
        {"xl6CryptoHmacSha512BytesHexV1", "xl6CryptoHmacSha512BytesHexSpanV1", XL6_IR_C_ABI_MANAGED_STRING}
    };
    const XL6_IrCallTarget* boxed = call->target;
    if (!boxed->cName || boxed->parameterCount != (result == XL6_IR_C_ABI_BOOL ? 2u : 3u) ||
        !xl6IrLocalSpanBridgeAbi(module, boxed, 2, XL6_IR_C_ABI_MANAGED_BYTES,
            XL6_IR_CALL_PARAMETER_PHYSICAL_DIRECT)) return false;
    for (size_t n = 0; n < sizeof(pairs) / sizeof(pairs[0]); ++n) {
        if (pairs[n].result != result || strcmp(pairs[n].boxed, boxed->cName)) continue;
        const XL6_IrCallTarget* span = xl6IrLocalSpanOverload(module, boxed, pairs[n].span, 2);
        if (!span || !xl6IrRuntimeDirectBridgeTargetMatches(module, boxed) ||
            !xl6IrRuntimeDirectBridgeTargetMatches(module, span)) return false;
        call->native = span;
        call->secondSpanArgument = xl6IrLocalSpanExpression(module, call, 1);
        return call->secondSpanArgument && xl6IrLocalSpanArgument(module, call, 0);
    }
    return false;
}

/* io.writeFile forwards the native failure or throws its explicit IOError. */
static bool xl6IrLocalIoWriteFileCall(const XL6_IrModule* module, XL6_IrLocalStreamCall* call)
{
    if (call->site->receiver || call->site->resultType || call->target->returnType ||
        call->target->kind != XL6_IR_CALL_TARGET_INTERNAL || call->target->parameterCount != 4 ||
        call->site->argumentCount != 4) return false;
    const XL6_IrNode* decl = xl6IrNodeGet(module, call->target->declaration);
    const XL6_IrNode* body = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, decl, 3));
    if (!body || body->kind != XL6_IR_NODE_BLOCK || body->childCount != 1 ||
        !call->target->parameterTypes) return false;
    const bool buffer = xl6IrLocalStreamClass(module, call->target->parameterTypes[1]) == XL6_IR_TYPE_LOCAL_BUFFER;
    if (buffer && (!(decl->flags & XL6_AST_FLAG_STDLIB_LOCAL_OWNER) ||
        !xl6IrLocalReadSpanSyncContext(module, call->site->origin))) return false;

    XL6_IrLocalStreamCall write = *call;
    const XL6_IrNode* stmt = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, body, 0));
    XL6_IrNodeId source = xl6IrLocalIoFailureCall(module, stmt, &write.failure, &write.message);
    if (!source) return false;
    write.native = xl6IrLocalScalarForwardedCall(module, &write,
        buffer ? "xl6_xrt_io_write_buffer_file" : "xl6_xrt_io_write_file", source);
    if (!write.native || !xl6IrRuntimeIoBridgeTargetMatches(module, write.native) ||
        write.native->runtimeBridge != (buffer ? XL6_IR_RUNTIME_BRIDGE_IO_WRITE_BUFFER_FILE : XL6_IR_RUNTIME_BRIDGE_IO_WRITE_FILE) ||
        write.native->errorPhysicalAbi != XL6_IR_CALL_ERROR_PHYSICAL_XRT_THREAD_ERROR ||
        write.native->parameterCount != 4 || (buffer ? !write.ownerArguments[1].origin :
            !xl6IrLocalSpanArgument(module, &write, 1))) return false;
    *call = write;
    return true;
}

/* The file wrappers forward path, bytes and the prefix limit unchanged.
 * Their only extra operand selects truncate, append or atomic replacement. */
static bool xl6IrLocalFileWriteCall(const XL6_IrModule* module, XL6_IrLocalStreamCall* call)
{
    if (call->target->kind != XL6_IR_CALL_TARGET_INTERNAL || call->target->parameterCount != 3)
        return false;
    XL6_IrLocalStreamCall write = *call;
    write.native = xl6IrLocalScalarForwarder(module, &write, "xl6_xrt_fs_whole_write");
    if (!write.native || write.native->kind != XL6_IR_CALL_TARGET_EXTERN_C ||
        write.native->runtimeBridge != XL6_IR_RUNTIME_BRIDGE_FS_WHOLE_WRITE ||
        write.native->errorPhysicalAbi != XL6_IR_CALL_ERROR_PHYSICAL_XRT_THREAD_ERROR ||
        write.native->parameterCount != 4 || !write.forwardLiterals[3] ||
        !xl6IrLocalSpanArgument(module, &write, 1)) return false;
    *call = write;
    return true;
}

static void xl6IrLocalBufferSelectSpan(const XL6_IrModule* module, XL6_IrLocalStreamCall* call,
    const XL6_IrLocalBufferBytesOverload* overload)
{
    const XL6_IrCallTarget* boxed = call->native;
    if (!overload || strcmp(boxed->cName, overload->boxed) ||
        !xl6IrLocalSpanArgument(module, call, overload->operand)) return;
    /* Lowering selects this overload only for a verified byte span.
     * A Buffer snapshot owns independent bytes even when written back
     * to its source. Managed arguments keep the original target. */
    for (size_t i = 0; i < module->callTargetCount; ++i) {
        const XL6_IrCallTarget* span = &module->callTargets[i];
        if (!span->cName || strcmp(span->cName, overload->span) ||
            span->returnType != boxed->returnType || span->parameterCount != boxed->parameterCount ||
            span->effectAbi != boxed->effectAbi || span->executionBoundaryAbi != boxed->executionBoundaryAbi ||
            span->errorAbi != boxed->errorAbi || span->errorPhysicalAbi != boxed->errorPhysicalAbi ||
            span->producerErrorPhysicalAbi != boxed->producerErrorPhysicalAbi ||
            span->resultPhysicalAbi != boxed->resultPhysicalAbi ||
            span->resultConversionAbi != boxed->resultConversionAbi ||
            ((call->digestBuffer || xl6IrLocalDigestKind(call->ownerKind)) ? !xl6IrRuntimeDirectBridgeTargetMatches(module, span) :
             call->site->receiver ? !xl6IrLocalLeafMethod(module, span, XL6_IR_TYPE_LOCAL_BUFFER) :
                !xl6IrLocalOwnerNativeFactory(module, span, XL6_IR_TYPE_LOCAL_BUFFER, 0))) continue;
        bool equivalent = true;
        for (size_t p = 0; p < span->parameterCount; ++p) {
            if (span->parameterAbis[p] != boxed->parameterAbis[p] ||
                (p != overload->operand && (span->parameterTypes[p] != boxed->parameterTypes[p] ||
                 span->parameterPhysicalAbis[p] != boxed->parameterPhysicalAbis[p]))) {
                equivalent = false;
                break;
            }
        }
        if (equivalent) {
            call->alternateSpan = span;
            return;
        }
    }
    call->spanArgument = 0;
}

/* A synchronous digest borrows the private Buffer even when its result
 * escapes. Key and result storage are selected independently at lowering. */
static bool xl6IrLocalBufferDigestCall(const XL6_IrModule* module, XL6_IrLocalStreamCall* call, bool hex)
{
    const XL6_IrCallTarget* target = call->target;
    if (!target->cName || target->runtimeBridge != XL6_IR_RUNTIME_BRIDGE_TEXT_VALUE ||
        target->errorPhysicalAbi != XL6_IR_CALL_ERROR_PHYSICAL_FOREIGN_SCOPE) return false;
    for (size_t n = 0; n < XL6_IR_LOCAL_DIGEST_COUNT; ++n) {
        const XL6_IrLocalDigest* digest = xl6IrLocalDigestGet(n);
        const char* name = hex ? digest->bufferHex : digest->buffer;
        const char* span = hex ? digest->bufferHexSpan : digest->bufferSpan;
        const size_t buffer = span ? 1 : 0;
        if (target->parameterCount != buffer + 2 ||
            (strcmp(target->cName, name) && (!span || strcmp(target->cName, span)))) continue;
        if (!xl6IrRuntimeDirectBridgeTargetMatches(module, target) ||
            xl6IrLocalStreamClass(module, target->parameterTypes[buffer]) != XL6_IR_TYPE_LOCAL_BUFFER ||
            !xl6IrLocalReadSpanSyncContext(module, call->site->origin) ||
            !xl6IrLocalBindOwnerArgument(module, call, buffer, XL6_IR_TYPE_LOCAL_BUFFER)) return false;
        call->native = target;
        call->digestBuffer = true;
        if (!hex) call->digest = digest;
        if (span) {
            const XL6_IrLocalBufferBytesOverload key = {name, span, 0, 3};
            xl6IrLocalBufferSelectSpan(module, call, &key);
        }
        return true;
    }
    return false;
}

/* Both IO adapters pass a counted span to xl6IoWriteSpan. A verified
 * byte span can take the counted-string ABI without text conversion. */
static const XL6_IrCallTarget* xl6IrLocalWriterSpanTarget(const XL6_IrModule* module,
    const XL6_IrCallTarget* boxed)
{
    XL6_IrRuntimeBridgeKind bridge;
    if (boxed->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_IO_WRITER_BYTES)
        bridge = XL6_IR_RUNTIME_BRIDGE_IO_WRITER_TEXT;
    else if (boxed->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_IO_WRITER_ALL_BYTES)
        bridge = XL6_IR_RUNTIME_BRIDGE_IO_WRITER_ALL_TEXT;
    else
        return NULL;
    if (!xl6IrRuntimeIoBridgeTargetMatches(module, boxed)) return NULL;
    for (size_t i = 0; i < module->callTargetCount; ++i) {
        const XL6_IrCallTarget* span = &module->callTargets[i];
        if (span->runtimeBridge != bridge || !xl6IrRuntimeIoBridgeTargetMatches(module, span)) continue;
        if (span->parameterTypes[0] == boxed->parameterTypes[0] &&
            span->parameterTypes[2] == boxed->parameterTypes[2] &&
            span->returnType == boxed->returnType && span->errorAbi == boxed->errorAbi &&
            span->effectAbi == boxed->effectAbi && span->executionBoundaryAbi == boxed->executionBoundaryAbi)
            return span;
    }
    return NULL;
}

static const XL6_IrCallTarget* xl6IrLocalValidatorSpanTarget(const XL6_IrModule* module,
    const XL6_IrCallTarget* boxed)
{
    for (size_t i = 0; i < module->callTargetCount; ++i) {
        const XL6_IrCallTarget* span = &module->callTargets[i];
        if (!span->cName || strcmp(span->cName, "xl6UnicodeValidatorFeedSpanV1") ||
            !xl6IrLocalValidatorFeed(module, span) ||
            !xl6IrLocalLeafMethod(module, span, XL6_IR_TYPE_LOCAL_UTF8_VALIDATOR) ||
            span->parameterTypes[0] != boxed->parameterTypes[0] ||
            span->parameterTypes[2] != boxed->parameterTypes[2] ||
            span->parameterTypes[3] != boxed->parameterTypes[3] ||
            span->returnType != boxed->returnType || span->errorAbi != boxed->errorAbi ||
            span->errorPhysicalAbi != boxed->errorPhysicalAbi || span->effectAbi != boxed->effectAbi ||
            span->executionBoundaryAbi != boxed->executionBoundaryAbi ||
            memcmp(span->parameterAbis, boxed->parameterAbis, 4 * sizeof(*span->parameterAbis)))
            continue;
        return span;
    }
    return NULL;
}

/* Match the two resident overloads before substituting either byte argument.
 * The limit belongs to the message only. An escaping result still uses the
 * normal managed return ABI, with a span overload when an input is private. */
static bool xl6IrLocalHmacCall(const XL6_IrModule* module, XL6_IrLocalStreamCall* call,
    const XL6_IrLocalDigest* digest)
{
    const XL6_IrCallTarget* target = call->target;
    const bool text = !strcmp(target->cName, digest->text) || !strcmp(target->cName, digest->textSpan);
    const char* span = text ? digest->textSpan : digest->span;
    const bool boxed = !strcmp(target->cName, text ? digest->text : digest->boxed);
    const size_t inputs = text ? 1 : 2;
    if ((!boxed && strcmp(target->cName, span)) ||
        target->effectAbi != XL6_IR_CALL_EFFECT_PURE ||
        target->executionBoundaryAbi != XL6_IR_CALL_EXECUTION_FOREIGN_NONBLOCKING ||
        !xl6IrLocalReadSpanSyncContext(module, call->site->origin) ||
        !xl6IrLocalSpanBridgeAbi(module, target, inputs,
            boxed ? XL6_IR_C_ABI_MANAGED_BYTES : XL6_IR_C_ABI_C_BYTES,
            boxed ? XL6_IR_CALL_PARAMETER_PHYSICAL_DIRECT : XL6_IR_CALL_PARAMETER_PHYSICAL_C_SPAN_BORROW) ||
        !xl6IrRuntimeDirectBridgeTargetMatches(module, target)) return false;
    const XL6_IrCallTarget* native = boxed ? xl6IrLocalSpanOverload(module, target, span, inputs) : target;
    if (!native || (boxed && !xl6IrRuntimeDirectBridgeTargetMatches(module, native))) return false;
    call->native = native;
    call->digest = digest;
    if (!boxed) return true;
    if (!text) call->secondSpanArgument = xl6IrLocalSpanExpression(module, call, 1);
    return (text || call->secondSpanArgument) && xl6IrLocalSpanArgument(module, call, 0);
}

static int xl6IrLocalDigestCall(const XL6_IrModule* module, XL6_IrLocalStreamCall* call)
{
    const XL6_IrCallTarget* target = call->target;
    if (!target->cName || (target->parameterCount != 2 && target->parameterCount != 3) ||
        !target->parameterTypes || !target->parameterAbis) return 0;
    const size_t last = target->parameterCount - 1;
    if (target->parameterAbis[last] != XL6_IR_PARAMETER_ABI_VALUE) return 0;
    const XL6_IrType* limit = xl6IrTypeGet(&module->types, target->parameterTypes[last]);
    if (!limit || limit->cAbi != XL6_IR_C_ABI_I64) return 0;
    for (size_t n = 0; n < XL6_IR_LOCAL_DIGEST_COUNT; ++n) {
        const XL6_IrLocalDigest* digest = xl6IrLocalDigestGet(n);
        if (last == 2) {
            if (digest->textSpan && xl6IrLocalHmacCall(module, call, digest)) return 1;
            continue;
        }
        if (digest->textSpan) continue;
        const bool boxed = !strcmp(target->cName, digest->boxed);
        const bool span = !strcmp(target->cName, digest->span);
        if (!boxed && !span && strcmp(target->cName, digest->text)) continue;
        XL6_IrCAbi input = boxed ? XL6_IR_C_ABI_MANAGED_BYTES :
            span ? XL6_IR_C_ABI_C_BYTES : XL6_IR_C_ABI_MANAGED_STRING;
        if (target->effectAbi != XL6_IR_CALL_EFFECT_PURE ||
            target->executionBoundaryAbi != XL6_IR_CALL_EXECUTION_FOREIGN_NONBLOCKING ||
            !xl6IrLocalSpanBridgeAbi(module, target, 1, input, span ?
                XL6_IR_CALL_PARAMETER_PHYSICAL_C_SPAN_BORROW : XL6_IR_CALL_PARAMETER_PHYSICAL_DIRECT))
            return 0;
        call->digest = digest;
        call->native = boxed ? xl6IrLocalSpanOverload(module, target, digest->span, 1) : target;
        return !boxed || xl6IrLocalSpanArgument(module, call, 0);
    }
    return 0;
}

const XL6_IrLocalBinaryOutput* xl6IrLocalBinaryOutputGet(size_t index)
{
    static const XL6_IrLocalBinaryOutput outputs[] = {
        {1u << 0, XL6_IR_C_ABI_MANAGED_STRING, 3,
            "xl6CodecHexDecodeV1", NULL, "xl6CodecHexDecodeRaw", "XRT_MODULE_CODEC_HEX"},
        {1u << 1, XL6_IR_C_ABI_MANAGED_STRING, 5,
            "xl6CodecBase64DecodeV1", NULL, "xl6CodecBase64DecodeRaw", "XRT_MODULE_CODEC_BASE64"},
        {1u << 2, XL6_IR_C_ABI_MANAGED_STRING, 3,
            "xl6CodecPercentDecodeV1", NULL, "xl6CodecPercentDecodeRaw", "XRT_MODULE_CODEC_PERCENT"},
        {1u << 3, XL6_IR_C_ABI_MANAGED_STRING, 5,
            "xl6EncodingEncodeV1", NULL, "xl6EncodingEncodeRaw", "XRT_MODULE_CHARSET"},
        {1u << 4, XL6_IR_C_ABI_MANAGED_BYTES, 6,
            "xl6EncodingTranscodeV1", "xl6EncodingTranscodeSpanV1", "xl6EncodingTranscodeRaw", "XRT_MODULE_CHARSET"},
        {1u << 5, XL6_IR_C_ABI_I64, 1,
            "xl6EncodingBomBytesV1", NULL, "xl6EncodingBomBytesRaw", "XRT_MODULE_CHARSET"},
        {XL6_IR_LOCAL_TEXT_OUTPUT_MASK, XL6_IR_C_ABI_MANAGED_STRING, 2,
            "xl6TextBytesV1", NULL, "xl6TextBytesRaw", "XRT_MODULE_MEMORY"},
        {1u << 7, XL6_IR_C_ABI_MANAGED_STRING, 7,
            "xl6DeflateTextV1", NULL, "xl6DeflateTextRaw", "XRT_MODULE_DEFLATE"},
        {1u << 8, XL6_IR_C_ABI_MANAGED_BYTES, 7,
            "xl6DeflateBytesV1", "xl6DeflateBytesSpanV1", "xl6DeflateBytesRaw", "XRT_MODULE_DEFLATE"},
        {1u << 9, XL6_IR_C_ABI_RUNTIME_XVALUE_PTR, 7,
            "xl6DeflateBufferV1", NULL, "xl6DeflateBufferRaw", "XRT_MODULE_DEFLATE"},
        {1u << 10, XL6_IR_C_ABI_MANAGED_BYTES, 6,
            "xl6InflateBytesV1", "xl6InflateBytesSpanV1", "xl6InflateBytesRaw", "XRT_MODULE_INFLATE"},
        {1u << 11, XL6_IR_C_ABI_RUNTIME_XVALUE_PTR, 6,
            "xl6InflateBufferV1", NULL, "xl6InflateBufferRaw", "XRT_MODULE_INFLATE"},
        /* The input ABI describes the message after the key and nonce. */
        {1u << 12, XL6_IR_C_ABI_MANAGED_STRING, 5, "xl6CryptoChaCha20TextV1",
            "xl6CryptoChaCha20TextSpanV1", "xl6CryptoChaCha20Raw", "XRT_MODULE_CRYPTO_CHACHA20"},
        {1u << 13, XL6_IR_C_ABI_MANAGED_BYTES, 5, "xl6CryptoChaCha20BytesV1",
            "xl6CryptoChaCha20BytesSpanV1", "xl6CryptoChaCha20Raw", "XRT_MODULE_CRYPTO_CHACHA20"},
        {1u << 14, XL6_IR_C_ABI_RUNTIME_XVALUE_PTR, 5, "xl6CryptoChaCha20BufferV1",
            "xl6CryptoChaCha20BufferSpanV1", "xl6CryptoChaCha20Raw", "XRT_MODULE_CRYPTO_CHACHA20"}
    };
    _Static_assert(sizeof(outputs) / sizeof(outputs[0]) == XL6_IR_LOCAL_BINARY_OUTPUT_COUNT,
        "Local binary output table must match its feature mask");
    return index < XL6_IR_LOCAL_BINARY_OUTPUT_COUNT ? &outputs[index] : NULL;
}

#include "src/ir/xl6_ir_local_compress.c"

/* The registered contracts verify every operand, including the Buffer access
 * field. Preserve the resident overload for a writable or escaping result. */
static bool xl6IrLocalChaCha20Call(const XL6_IrModule* module, XL6_IrLocalStreamCall* call,
    const XL6_IrLocalBinaryOutput* output, bool span)
{
    const XL6_IrCallTarget* target = call->target;
    if (!xl6IrLocalReadSpanSyncContext(module, call->site->origin) ||
        !xl6IrRuntimeDirectBridgeTargetMatches(module, target)) return false;
    const size_t inputs = output->inputAbi == XL6_IR_C_ABI_MANAGED_BYTES ? 3 : 2;
    const XL6_IrCallTarget* native = span ? target : NULL;
    for (size_t i = 0; !native && i < module->callTargetCount; ++i) {
        const XL6_IrCallTarget* candidate = &module->callTargets[i];
        if (candidate->parameterCount != target->parameterCount ||
            !candidate->cName || strcmp(candidate->cName, output->span) ||
            candidate->returnType != target->returnType || candidate->errorPhysicalAbi != target->errorPhysicalAbi ||
            !xl6IrRuntimeDirectBridgeTargetMatches(module, candidate)) continue;
        if (memcmp(candidate->parameterTypes + inputs, target->parameterTypes + inputs,
                   (target->parameterCount - inputs) * sizeof(*target->parameterTypes))) continue;
        native = candidate;
    }
    if (!native) return false;
    if (output->inputAbi == XL6_IR_C_ABI_RUNTIME_XVALUE_PTR &&
        (xl6IrLocalStreamClass(module, target->parameterTypes[2]) != XL6_IR_TYPE_LOCAL_BUFFER ||
         !xl6IrLocalBindOwnerArgument(module, call, 2, XL6_IR_TYPE_LOCAL_BUFFER))) return false;
    call->native = native;
    call->binaryOutput = output;
    if (span) return true;
    call->secondSpanArgument = xl6IrLocalSpanExpression(module, call, 1);
    if (inputs == 3) call->thirdSpanArgument = xl6IrLocalSpanExpression(module, call, 2);
    return call->secondSpanArgument && (inputs != 3 || call->thirdSpanArgument) &&
        xl6IrLocalSpanArgument(module, call, 0);
}

static int xl6IrLocalBinaryOutputCall(const XL6_IrModule* module, XL6_IrLocalStreamCall* call)
{
    const XL6_IrCallTarget* target = call->target;
    if (target->kind == XL6_IR_CALL_TARGET_INTERNAL) {
        const XL6_IrNode* decl = xl6IrNodeGet(module, target->declaration);
        target = decl && decl->flags & XL6_AST_FLAG_STDLIB_LOCAL_OWNER
            ? xl6IrLocalCompressionForwarder(module, call, decl)
            : xl6IrLocalScalarForwarder(module, call, "xl6EncodingEncodeV1");
    }
    if (!target || !target->cName) return 0;
    for (size_t n = 0; n < XL6_IR_LOCAL_BINARY_OUTPUT_COUNT; ++n) {
        const XL6_IrLocalBinaryOutput* output = xl6IrLocalBinaryOutputGet(n);
        bool span = output->span && !strcmp(target->cName, output->span);
        if (!span && strcmp(target->cName, output->boxed)) continue;
        XL6_IrCAbi input = span ? XL6_IR_C_ABI_C_BYTES : output->inputAbi;
        if (target->parameterCount != output->parameterCount) return 0;
        if (output->bit & XL6_IR_LOCAL_CHACHA20_OUTPUT_MASK)
            return target == call->target && xl6IrLocalChaCha20Call(module, call, output, span);
        if (input == XL6_IR_C_ABI_RUNTIME_XVALUE_PTR) {
            if (!xl6IrLocalCompressionBufferArgument(module, call, target)) return 0;
        } else if (!xl6IrLocalSpanBridgeAbi(module, target, 1, input, span ?
            XL6_IR_CALL_PARAMETER_PHYSICAL_C_SPAN_BORROW : XL6_IR_CALL_PARAMETER_PHYSICAL_DIRECT)) return 0;
        if (output->bit == XL6_IR_LOCAL_TEXT_OUTPUT_MASK) {
            const XL6_IrType* size = xl6IrTypeGet(&module->types, target->parameterTypes[1]);
            if (!size || size->integerTarget != XL6_IR_INTEGER_TARGET_SIGNED_64 ||
                size->cAbi != XL6_IR_C_ABI_I64 || target->parameterAbis[1] != XL6_IR_PARAMETER_ABI_VALUE)
                return 0;
        }
        if ((output->bit & (XL6_IR_LOCAL_CODEC_OUTPUT_MASK | XL6_IR_LOCAL_COMPRESS_OUTPUT_MASK)) &&
            input != XL6_IR_C_ABI_RUNTIME_XVALUE_PTR &&
            (target->effectAbi != XL6_IR_CALL_EFFECT_PURE ||
             target->executionBoundaryAbi != XL6_IR_CALL_EXECUTION_FOREIGN_NONBLOCKING)) return 0;
        call->binaryOutput = output;
        call->native = output->span && !span ? xl6IrLocalSpanOverload(module, target, output->span, 1) : target;
        return !output->span || span || xl6IrLocalSpanArgument(module, call, 0);
    }
    return 0;
}

static bool xl6IrLocalCallWithGate(const XL6_IrModule* module, XL6_IrNodeId origin,
    XL6_IrCallReceiverGate gate, XL6_IrLocalStreamCall* call)
{
    memset(call, 0, sizeof(*call));
    call->site = xl6IrCallSiteGet(module, origin);
    call->target = call->site ? xl6IrCallTargetGet(module, call->site->targetSymbol) : NULL;
    return call->target && call->site->dispatchKind == XL6_IR_CALL_DISPATCH_DIRECT &&
        call->site->argumentCount == call->site->fixedParameterCount &&
        call->site->argumentCount <= XL6_IR_LOCAL_OWNER_PARAMETER_LIMIT &&
        call->site->receiverGate == gate && !call->site->preparedGetter &&
        (!call->site->receiver || call->site->receiverEvaluationIndex <= call->site->argumentCount) &&
        call->site->variadicAbi == XL6_IR_CALL_VARIADIC_NONE;
}

static bool xl6IrLocalDirectCall(
    const XL6_IrModule* module, XL6_IrNodeId origin, XL6_IrLocalStreamCall* call)
{
    return xl6IrLocalCallWithGate(module, origin, XL6_IR_CALL_RECEIVER_UNCONDITIONAL, call);
}

/* Match the standard library wrapper's construction and nullable return. */
static const XL6_IrValueInitializer* xl6IrLocalRegexMatchInitializer(
    const XL6_IrModule* module, const XL6_IrNode* body, XL6_IrTypeId type, const XL6_IrClassField* field)
{
    if (!body || body->kind != XL6_IR_NODE_BLOCK || body->childCount != 3) return NULL;
    XL6_IrNodeId snapshotId = xl6IrLocalStreamChild(module, body, 0);
    const XL6_IrNode* snapshot = xl6IrNodeGet(module, snapshotId);
    const XL6_IrValueInitializer* init = xl6IrValueInitializerGet(module, snapshotId);
    if (!snapshot || snapshot->sourceKind != XL6_AST_VAR_DECL || snapshot->childCount != 2 ||
        !snapshot->symbol || snapshot->storageType != type || !init ||
        init->abi != XL6_IR_INITIALIZER_EXPLICIT || init->type != type) return NULL;
    const XL6_IrNode* branch = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, body, 1));
    const XL6_IrNode* condition = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, branch, 0));
    const XL6_IrNode* noMatch = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, branch, 1));
    const XL6_IrNode* alternatives = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, branch, 2));
    const XL6_IrNode* otherwise = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, branch, 3));
    const XL6_IrNode* absent = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, noMatch, 0));
    const XL6_IrNode* null = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, absent, 0));
    const XL6_IrNode* present = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, body, 2));
    const XL6_IrNode* returned = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, present, 0));
    if (!branch || branch->sourceKind != XL6_AST_IF || branch->childCount != 4 ||
        !noMatch || noMatch->kind != XL6_IR_NODE_BLOCK || noMatch->childCount != 1 ||
        !alternatives || alternatives->childCount || !otherwise || otherwise->childCount ||
        !absent || absent->sourceKind != XL6_AST_RETURN || absent->childCount != 1 ||
        !null || null->sourceKind != XL6_AST_NULL || null->childCount ||
        !present || present->sourceKind != XL6_AST_RETURN || present->childCount != 1 ||
        !returned || returned->kind != XL6_IR_NODE_NAME || returned->targetSymbol != snapshot->symbol ||
        !condition || condition->kind != XL6_IR_NODE_UNARY || condition->opcode != XL6_IR_OPCODE_NOT ||
        condition->childCount != 1 || condition->compoundOperatorSymbol) return NULL;
    XL6_IrLocalStreamCall matched;
    if (!xl6IrLocalDirectCall(module, xl6IrLocalStreamChild(module, condition, 0), &matched)) return NULL;
    const XL6_IrNode* receiver = xl6IrNodeGet(module, matched.site->receiver);
    const XL6_IrCallTarget* getter = matched.target;
    return receiver && receiver->kind == XL6_IR_NODE_NAME && receiver->targetSymbol == snapshot->symbol &&
        !matched.site->argumentCount && matched.site->resultType == xl6IrFindCanonicalBoolType(module) &&
        getter->kind == XL6_IR_CALL_TARGET_EXTERN_C && getter->parameterCount == 1 &&
        getter->cName && !strcmp(getter->cName, "xl6RegexMatchMatchedV1") &&
        xl6IrCallTargetNativeClassPhysicalField(module, getter, 0) == field ? init : NULL;
}

static const XL6_IrClassField* xl6IrLocalRegexMatchField(const XL6_IrModule* module, XL6_IrTypeId id)
{
    const XL6_IrType* type = xl6IrTypeGet(&module->types, id);
    return type && type->kind == XL6_IR_TYPE_NULLABLE && type->paramCount == 1 && type->params
        ? xl6IrResidentNativeResourceField(module, type->params[0], "xl6RegexMatchDestroyV1") : NULL;
}

static bool xl6IrLocalRegexNullComparison(const XL6_IrModule* module, XL6_IrNodeId origin)
{
    const XL6_IrNode* expression = xl6IrNodeGet(module, origin);
    const XL6_IrNode* comparison = expression ? xl6IrNodeGet(module, expression->parent) : NULL;
    if (!comparison || comparison->kind != XL6_IR_NODE_BINARY || comparison->childCount != 2 ||
        comparison->compoundOperatorSymbol || (comparison->opcode != XL6_IR_OPCODE_EQ && comparison->opcode != XL6_IR_OPCODE_NE))
        return false;
    XL6_IrNodeId left = xl6IrLocalStreamChild(module, comparison, 0);
    XL6_IrNodeId right = xl6IrLocalStreamChild(module, comparison, 1);
    const XL6_IrNode* null = xl6IrNodeGet(module, left == origin ? right : right == origin ? left : 0);
    return null && null->sourceKind == XL6_AST_NULL && !null->childCount &&
        comparison->storageType == xl6IrFindCanonicalBoolType(module);
}

static XL6_IrLocalRegexUse xl6IrLocalRegexReadUse(XL6_IrLocalRegexRead read)
{
    switch (read) {
    case XL6_IR_LOCAL_REGEX_READ_MATCHED:
    case XL6_IR_LOCAL_REGEX_READ_COUNT: return XL6_IR_LOCAL_REGEX_USE_HEADER;
    case XL6_IR_LOCAL_REGEX_READ_GROUP: return XL6_IR_LOCAL_REGEX_USE_GROUPS;
    case XL6_IR_LOCAL_REGEX_READ_START:
    case XL6_IR_LOCAL_REGEX_READ_END: return XL6_IR_LOCAL_REGEX_USE_SPANS;
    case XL6_IR_LOCAL_REGEX_READ_INPUT: return XL6_IR_LOCAL_REGEX_USE_HEADER | XL6_IR_LOCAL_REGEX_USE_TEXT;
    case XL6_IR_LOCAL_REGEX_READ_TEXT: return XL6_IR_LOCAL_REGEX_USE_SPANS | XL6_IR_LOCAL_REGEX_USE_TEXT;
    case XL6_IR_LOCAL_REGEX_READ_NAME:
    case XL6_IR_LOCAL_REGEX_READ_INDEX: return XL6_IR_LOCAL_REGEX_USE_HEADER | XL6_IR_LOCAL_REGEX_USE_NAMES;
    default: return XL6_IR_LOCAL_REGEX_USE_INVALID;
    }
}

static XL6_IrLocalRegexUse xl6IrLocalRegexObserverUse(const XL6_IrModule* module, XL6_IrNodeId receiver)
{
    const XL6_IrNode* node = xl6IrNodeGet(module, receiver);
    const XL6_IrNode* member = node ? xl6IrNodeGet(module, node->parent) : NULL;
    if (!member || member->kind != XL6_IR_NODE_MEMBER ||
        xl6IrLocalStreamChild(module, member, 0) != receiver ||
        xl6IrLocalStreamClass(module, node->type) != XL6_IR_TYPE_LOCAL_REGEX_OFFSETS)
        return XL6_IR_LOCAL_REGEX_USE_INVALID;
    XL6_IrLocalStreamCall call;
    if ((!xl6IrLocalStreamCallGet(module, node->parent, &call) || call.site->receiver != receiver || !call.regexRead) &&
        (!xl6IrLocalStreamCallGet(module, member->parent, &call) || call.site->receiver != receiver || !call.regexRead))
        return XL6_IR_LOCAL_REGEX_USE_INVALID;
    return xl6IrLocalRegexReadUse(call.regexRead);
}

static bool xl6IrLocalOwnerUseScope(const XL6_IrModule* module, XL6_IrNodeId origin, XL6_IrNodeId owner)
{
    if (xl6IrCleanupEnclosingCallable(module, origin) != owner) return false;
    if (owner != module->root) return true;

    /* Class field initializers can run before the module body or in an
     * implicit constructor, even when their syntax has no enclosing func. */
    for (XL6_IrNodeId id = origin; id != owner; ) {
        const XL6_IrNode* node = xl6IrNodeGet(module, id);
        if (!node || node->kind == XL6_IR_NODE_TYPE_DECL || node->kind == XL6_IR_NODE_ENUM_DECL)
            return false;
        id = node->parent;
    }
    return true;
}

static bool xl6IrLocalOwnerBindingAccess(const XL6_IrModule* module, XL6_IrNodeId origin,
    XL6_IrNodeId declaration, XL6_IrNodeId owner)
{
    if (!xl6IrLocalOwnerUseScope(module, origin, owner)) return false;
    if (owner != module->root) return true;

    /* Module symbols can be resolved before their initializer runs. Prove
     * execution order from the enclosing statement list, not node IDs. */
    const XL6_IrNodeId scopeId = xl6IrNodeGet(module, declaration)->parent;
    const XL6_IrNode* scope = xl6IrNodeGet(module, scopeId);
    if (!scope || (scope->kind != XL6_IR_NODE_BLOCK && scope->kind != XL6_IR_NODE_MODULE)) return false;
    XL6_IrNodeId statement = origin;
    while (statement && statement != owner) {
        const XL6_IrNode* node = xl6IrNodeGet(module, statement);
        if (!node) return false;
        if (node->parent == scopeId) break;
        statement = node->parent;
    }
    bool initialized = false;
    for (size_t slot = 0; slot < scope->childCount; ++slot) {
        XL6_IrNodeId child = xl6IrLocalStreamChild(module, scope, slot);
        if (child == statement) return initialized;
        if (child == declaration) initialized = true;
    }
    return false;
}

static bool xl6IrLocalRegexBindingUses(const XL6_IrModule* module, XL6_IrNodeId id,
    XL6_IrNodeId owner, XL6_IrNodeId declaration, XL6_SymbolId symbol, XL6_IrLocalRegexUse* use)
{
    const XL6_IrNode* node = xl6IrNodeGet(module, id);
    if (!node) return false;
    if (id != declaration && (node->symbol == symbol || node->targetSymbol == symbol)) {
        if (node->kind != XL6_IR_NODE_NAME || node->targetSymbol != symbol ||
            !xl6IrLocalOwnerBindingAccess(module, id, declaration, owner)) return false;
        XL6_IrLocalRegexUse observer = xl6IrLocalRegexNullComparison(module, id)
            ? XL6_IR_LOCAL_REGEX_USE_PRESENCE : xl6IrLocalRegexObserverUse(module, id);
        if (!observer) return false;
        XL6_IrLocalRegexUse retained = *use & XL6_IR_LOCAL_REGEX_USE_CAPTURE_MASK;
        XL6_IrLocalRegexUse needed = observer & XL6_IR_LOCAL_REGEX_USE_CAPTURE_MASK;
        const XL6_IrLocalRegexUse ownership = XL6_IR_LOCAL_REGEX_USE_TEXT | XL6_IR_LOCAL_REGEX_USE_NAMES;
        *use = (needed > retained ? needed : retained) | ((*use | observer) & ownership);
    }
    for (size_t i = 0; i < node->childCount; ++i)
        if (!xl6IrLocalRegexBindingUses(module, xl6IrLocalStreamChild(module, node, i),
                owner, declaration, symbol, use)) return false;
    return true;
}

/* These declarations keep their module lifetime. The existing use walk
 * must see all their references in the initializer, including nested blocks. */
static bool xl6IrLocalOwnerModuleBinding(const XL6_IrModule* module, const XL6_IrNode* declaration,
    XL6_IrNodeId owner)
{
    return owner == module->root && declaration && !declaration->compiledPackageLink &&
        !(declaration->flags & XL6_AST_FLAG_PUBLIC) &&
        (declaration->sourceKind == XL6_AST_VAR_DECL || declaration->sourceKind == XL6_AST_CONST_DECL) &&
        xl6IrLocalOwnerUseScope(module, (XL6_IrNodeId)(declaration - module->nodes + 1), owner);
}

static bool xl6IrLocalOwnerBindingScope(const XL6_IrModule* module, const XL6_IrNode* declaration,
    XL6_IrNodeId owner, bool allowModule)
{
    if (allowModule && xl6IrLocalOwnerModuleBinding(module, declaration, owner)) return true;
    const XL6_IrNode* function = xl6IrNodeGet(module, owner);
    return function && function->sourceKind == XL6_AST_FUNC && !(function->flags & XL6_AST_FLAG_ASYNC) &&
        !xl6IrGeneratorDeclaration(module, function);
}

/* These exact producers own native storage without ownership-graph
 * edges. Pattern's factory admits only the program with NULL Value metadata,
 * the validator's native policy does not trace its creator identity,
 * DateTime contains scalar fields, and Buffer owns its raw bytes.
 * File, standard and memory streams own their contexts without edges, as
 * do line readers that take one of those streams. Random owns inline state
 * and records only a thread ID. A resolved address list owns only native address values. */
static bool xl6IrLocalOwnerModuleKind(XL6_IrTypeKind kind)
{
    return kind == XL6_IR_TYPE_LOCAL_REGEX || xl6IrLocalRegexMatchKind(kind) ||
        kind == XL6_IR_TYPE_LOCAL_PATTERN || kind == XL6_IR_TYPE_LOCAL_PATTERN_OPTIONS ||
        kind == XL6_IR_TYPE_LOCAL_UTF8_VALIDATOR || kind == XL6_IR_TYPE_LOCAL_DATETIME ||
        kind == XL6_IR_TYPE_LOCAL_BUFFER || kind == XL6_IR_TYPE_LOCAL_RANDOM ||
        kind == XL6_IR_TYPE_LOCAL_PATH_PARTS || kind == XL6_IR_TYPE_LOCAL_PATH_ITERATOR ||
        kind == XL6_IR_TYPE_LOCAL_NET_ADDRESS_LIST || xl6IrLocalNetInterfaceKind(kind) || xl6IrLocalOwnerIsPod(kind) ||
        kind == XL6_IR_TYPE_LOCAL_SIPHASHER || xl6IrLocalDigestKind(kind) || xl6IrLocalFsOwnerKind(kind) || xl6IrLocalOwnerIsStream(kind);
}

static const XL6_IrNode* xl6IrLocalPrivateGlobalDeclaration(
    const XL6_IrModule* module, const XL6_IrStorage* storage)
{
    const XL6_IrNode* declaration = storage ? xl6IrNodeGet(module, storage->declaration) : NULL;
    if (!declaration || storage->kind != XL6_IR_STORAGE_GLOBAL || storage->cellType ||
        declaration->parent != module->root || declaration->symbol != storage->symbol ||
        !xl6IrLocalOwnerModuleBinding(module, declaration, storage->owner)) return NULL;
    return declaration;
}

static bool xl6IrLocalOwnerGlobalStorage(const XL6_IrModule* module, const XL6_IrStorage* storage)
{
    const XL6_IrNode* declaration = xl6IrLocalPrivateGlobalDeclaration(module, storage);
    if (!declaration) return false;
    XL6_IrTypeKind kind = xl6IrLocalStreamClass(module, declaration->storageType);
    return xl6IrLocalOwnerModuleKind(kind) || xl6IrLocalRegexMatchField(module, declaration->storageType);
}

bool xl6IrLocalOwnerIsStableGlobal(const XL6_IrModule* module, const XL6_IrStorage* storage)
{
    if (!storage || storage->kind != XL6_IR_STORAGE_GLOBAL) return false;
    if (xl6IrLocalReadSpanStorageInitializer(module, storage) || xl6IrLocalLinesNextItemStorage(module, storage)) return true;
    return xl6IrLocalOwnerGlobalStorage(module, storage) &&
        xl6IrLocalOwnerModuleKind(xl6IrLocalStreamType(&module->types, storage->type));
}

static XL6_IrLocalRegexUse xl6IrLocalRegexBinding(
    const XL6_IrModule* module, XL6_IrNodeId origin, XL6_IrTypeId type)
{
    const XL6_IrNode* expression = xl6IrNodeGet(module, origin);
    if (!expression) return XL6_IR_LOCAL_REGEX_USE_INVALID;
    XL6_IrNodeId declaration = expression->parent;
    const XL6_IrNode* node = xl6IrNodeGet(module, declaration);
    if (!node || node->kind != XL6_IR_NODE_VALUE_DECL || !node->symbol || node->storageType != type ||
        (node->sourceKind != XL6_AST_VAR_DECL && node->sourceKind != XL6_AST_CONST_DECL))
        return XL6_IR_LOCAL_REGEX_USE_INVALID;
    const XL6_IrValueInitializer* init = xl6IrValueInitializerGet(module, declaration);
    if (!init || init->abi != XL6_IR_INITIALIZER_EXPLICIT || init->expression != origin)
        return XL6_IR_LOCAL_REGEX_USE_INVALID;
    XL6_IrNodeId owner = xl6IrCleanupEnclosingCallable(module, declaration);
    if (!xl6IrLocalOwnerBindingScope(module, node, owner, true)) return XL6_IR_LOCAL_REGEX_USE_INVALID;
    for (size_t i = 0; i < module->closureCaptureCount; ++i)
        if (module->closureCaptures[i].sourceSymbol == node->symbol) return XL6_IR_LOCAL_REGEX_USE_INVALID;
    XL6_IrLocalRegexUse use = XL6_IR_LOCAL_REGEX_USE_UNUSED;
    return xl6IrLocalRegexBindingUses(module, owner, owner, declaration, node->symbol, &use)
        ? use : XL6_IR_LOCAL_REGEX_USE_INVALID;
}

static XL6_IrLocalRegexUse xl6IrLocalRegexResultUse(
    const XL6_IrModule* module, XL6_IrNodeId origin, XL6_IrTypeId type)
{
    XL6_IrLocalRegexUse use = xl6IrLocalRegexObserverUse(module, origin);
    return use ? use : xl6IrLocalRegexBinding(module, origin, type);
}

static bool xl6IrLocalRegexWrapperCall(const XL6_IrModule* module, XL6_IrNodeId origin, XL6_IrLocalStreamCall* call)
{
    if (!xl6IrLocalDirectCall(module, origin, call) || !call->site->receiver ||
        call->target->kind != XL6_IR_CALL_TARGET_INTERNAL || !call->target->parameterTypes ||
        !call->target->parameterAbis || call->site->resultType != call->target->returnType ||
        call->target->parameterCount != call->site->argumentCount + 1 ||
        (call->site->argumentCount != 2 && call->site->argumentCount != 3)) return false;
    const XL6_IrClassField* field = xl6IrLocalRegexMatchField(module, call->site->resultType);
    XL6_IrTypeId receiverType = call->target->parameterTypes[0];
    if (!field || xl6IrLocalStreamClass(module, receiverType) != XL6_IR_TYPE_LOCAL_REGEX) return false;
    const XL6_IrType* result = xl6IrTypeGet(&module->types, call->site->resultType);
    const XL6_IrNode* decl = xl6IrNodeGet(module, call->target->declaration);
    if (!decl || decl->sourceKind != XL6_AST_FUNC || decl->declarationOwnerType != receiverType) return false;
    const XL6_IrNode* body = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, decl, 3));
    const XL6_IrValueInitializer* init = xl6IrLocalRegexMatchInitializer(module, body, result->params[0], field);
    XL6_IrLocalStreamCall factory;
    if (!init || !xl6IrLocalDirectCall(module, init->expression, &factory) || factory.site->receiver ||
        factory.site->callKind != XL6_SEM_CALL_CONSTRUCTOR || factory.site->argumentCount != 5 ||
        factory.target->parameterCount != 5 || factory.site->resultType != result->params[0] ||
        factory.target->returnType != result->params[0] || factory.target->kind != XL6_IR_CALL_TARGET_NATIVE_FACTORY ||
        factory.target->errorPhysicalAbi != XL6_IR_CALL_ERROR_PHYSICAL_XRT_THREAD_ERROR ||
        factory.target->resultPhysicalAbi != XL6_IR_CALL_RESULT_PHYSICAL_NATIVE_CLASS_FIELD_TAKE ||
        !factory.target->cName || strcmp(factory.target->cName, "xl6RegexMatchCreateV1") ||
        !factory.target->parameterTypes || !factory.target->parameterAbis ||
        xl6IrCallTargetNativeClassPhysicalField(module, factory.target, 0) !=
            xl6IrResidentNativeResourceField(module, receiverType, "xl6RegexDestroyV1")) return false;
    const XL6_IrNode* parameters = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, decl, 1));
    if (!parameters || parameters->childCount != call->site->argumentCount) return false;
    size_t forwarded = 0;
    for (size_t p = 0; p < 5; ++p) {
        const XL6_IrCallArgument* binding = xl6IrCallSiteEvaluationArgument(module, factory.site, p);
        const XL6_IrNode* value = binding ? xl6IrNodeGet(module, binding->expression) : NULL;
        if (!value || binding->parameter != p || binding->source != XL6_IR_CALL_ARGUMENT_EXPLICIT) return false;
        if (p == 2 || (p == 3 && call->site->argumentCount == 2)) {
            if (value->sourceKind != XL6_AST_INT || value->childCount || value->storageType != factory.target->parameterTypes[p])
                return false;
            call->forwardLiterals[p] = binding->expression;
            continue;
        }
        if (value->kind != XL6_IR_NODE_NAME || factory.target->parameterTypes[p] != call->target->parameterTypes[forwarded] ||
            factory.target->parameterAbis[p] != call->target->parameterAbis[forwarded]) return false;
        if (!forwarded) {
            if (!value->text || strcmp(value->text, "self") || value->storageType != receiverType) return false;
        } else {
            const XL6_IrNode* parameter = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, parameters, forwarded - 1));
            if (!parameter || value->targetSymbol != parameter->symbol) return false;
        }
        ++forwarded;
    }
    call->native = factory.target;
    call->ownerKind = XL6_IR_TYPE_LOCAL_REGEX;
    return true;
}

bool xl6IrLocalRegexPresenceCall(const XL6_IrModule* module, XL6_IrNodeId origin, XL6_IrLocalStreamCall* call)
{
    return xl6IrLocalRegexWrapperCall(module, origin, call) &&
        (xl6IrLocalRegexNullComparison(module, origin) ||
         xl6IrLocalRegexBinding(module, origin, call->site->resultType) == XL6_IR_LOCAL_REGEX_USE_PRESENCE);
}

bool xl6IrLocalRegexOffsetsCall(const XL6_IrModule* module, XL6_IrNodeId origin, XL6_IrLocalStreamCall* call)
{
    if (!xl6IrLocalRegexWrapperCall(module, origin, call)) return false;
    call->regexUse = xl6IrLocalRegexBinding(module, origin, call->site->resultType);
    return call->regexUse >= XL6_IR_LOCAL_REGEX_USE_HEADER;
}

XL6_IrNodeId xl6IrLocalRegexOffsetsInitializer(const XL6_IrModule* module, XL6_IrNodeId declaration)
{
    const XL6_IrValueInitializer* init = xl6IrValueInitializerGet(module, declaration);
    const XL6_IrNode* source = init ? xl6IrNodeGet(module, init->expression) : NULL;
    XL6_IrLocalStreamCall call;
    return source && source->parent == declaration && init->abi == XL6_IR_INITIALIZER_EXPLICIT &&
        xl6IrLocalRegexOffsetsCall(module, init->expression, &call) ? init->expression : 0;
}

static bool xl6IrLocalRegexEvaluationWithinState(const XL6_IrModule* module, XL6_IrNodeId id)
{
    const XL6_IrNode* node = xl6IrNodeGet(module, id);
    if (!node || node->kind == XL6_IR_NODE_AWAIT || node->kind == XL6_IR_NODE_YIELD) return false;
    const XL6_IrCallSite* site = xl6IrCallSiteGet(module, id);
    if (site) {
        /* Default expressions belong to the callee's tree but are evaluated
         * here. Literal defaults cannot suspend or reach another default. */
        for (size_t i = 0; i < site->argumentCount; ++i) {
            const XL6_IrCallArgument* arg = xl6IrCallSiteEvaluationArgument(module, site, i);
            if (!arg) return false;
            if (arg->source != XL6_IR_CALL_ARGUMENT_DEFAULT) continue;
            const XL6_IrNode* value = xl6IrNodeGet(module, arg->expression);
            if (value && value->kind == XL6_IR_NODE_UNARY && value->opcode == XL6_IR_OPCODE_NEG &&
                value->childCount == 1 && !value->compoundOperatorSymbol)
                value = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, value, 0));
            if (!value || value->kind != XL6_IR_NODE_LITERAL || value->childCount) return false;
        }
    }
    for (size_t i = 0; i < node->childCount; ++i)
        if (!xl6IrLocalRegexEvaluationWithinState(module, xl6IrLocalStreamChild(module, node, i))) return false;
    return true;
}

bool xl6IrLocalRegexPresenceWorkerCall(const XL6_IrModule* module, const XL6_IrLocalStreamCall* call)
{
    const XL6_IrNode* receiver = xl6IrNodeGet(module, call->site->receiver);
    return receiver && receiver->kind == XL6_IR_NODE_CALL &&
        xl6IrLocalRegexEvaluationWithinState(module, call->site->origin);
}

bool xl6IrLocalDirListCountCall(
    const XL6_IrModule* module, XL6_IrNodeId origin, XL6_IrLocalStreamCall* call)
{
    if (!xl6IrLocalDirectCall(module, origin, call) || call->site->receiver ||
        call->site->resultType != call->target->returnType ||
        call->site->argumentCount != call->target->parameterCount) return false;
    const XL6_IrType* result = xl6IrTypeGet(&module->types, call->site->resultType);
    if (!result || result->collectionAbi != XL6_IR_COLLECTION_ARRAY ||
        result->paramCount != 1 || !result->params) return false;
    if (!xl6IrTypeIsManagedString(module, result->params[0])) {
        const XL6_IrCallTarget* records = xl6IrLocalDirectoryRecordsForwarder(module, call, result->params[0]);
        if (!records || records->kind != XL6_IR_CALL_TARGET_EXTERN_C ||
            records->runtimeBridge != XL6_IR_RUNTIME_BRIDGE_FS_DIR_ENTRIES || records->parameterCount != 5) return false;
        call->native = records;
        return true;
    }
    const XL6_IrCallTarget* native = call->target;
    if (native->kind == XL6_IR_CALL_TARGET_INTERNAL) {
        if (!native->parameterCount) {
            native = xl6IrLocalScalarForwarder(module, call, "xl6_xrt_fs_dir_roots");
        } else {
            native = xl6IrLocalScalarForwarder(module, call, "xl6_xrt_fs_dir_list");
            if (!native) native = xl6IrLocalScalarForwarder(module, call, "xl6_xrt_fs_dir_glob");
        }
    }
    if (!native || native->kind != XL6_IR_CALL_TARGET_EXTERN_C) return false;
    if (native->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_FS_DIR_ROOTS) {
        if (native->parameterCount) return false;
    } else if ((native->runtimeBridge != XL6_IR_RUNTIME_BRIDGE_FS_DIR_LIST &&
                native->runtimeBridge != XL6_IR_RUNTIME_BRIDGE_FS_DIR_GLOB) ||
               native->parameterCount != 4 || !native->parameterTypes) return false;
    call->native = native;
    return true;
}

bool xl6IrLocalDirectoryCountOmitsPattern(const XL6_IrModule* module, const XL6_IrLocalStreamCall* call)
{
    if (call->native->runtimeBridge != XL6_IR_RUNTIME_BRIDGE_FS_DIR_ENTRIES) return false;
    if (call->forwardLiterals[1]) return true;
    /* When the first two arguments are forwarded, later default expressions
     * could read the pattern. Omit a literal only when those defaults are inert. */
    const XL6_IrNode* pattern = NULL;
    for (size_t i = 0; i < call->site->argumentCount; ++i) {
        const XL6_IrCallArgument* argument = xl6IrCallSiteEvaluationArgument(module, call->site, i);
        if (!argument) return false;
        const XL6_IrNode* value = xl6IrNodeGet(module, argument->expression);
        if (argument->parameter == 1) pattern = value;
        else if (argument->source == XL6_IR_CALL_ARGUMENT_DEFAULT &&
                 (!value || value->kind != XL6_IR_NODE_LITERAL || value->childCount)) return false;
    }
    return pattern && pattern->sourceKind == XL6_AST_STRING && pattern->literalDecoded && pattern->literalSize == 0;
}

static XL6_IrLocalRegexRead xl6IrLocalRegexReadTarget(const XL6_IrCallTarget* target)
{
    if (!target->cName) return XL6_IR_LOCAL_REGEX_READ_NONE;
    if (target->parameterCount == 1) {
        if (!strcmp(target->cName, "xl6RegexMatchMatchedV1")) return XL6_IR_LOCAL_REGEX_READ_MATCHED;
        if (!strcmp(target->cName, "xl6RegexMatchCountV1")) return XL6_IR_LOCAL_REGEX_READ_COUNT;
        if (!strcmp(target->cName, "xl6RegexMatchInputV1")) return XL6_IR_LOCAL_REGEX_READ_INPUT;
    } else if (target->parameterCount == 2) {
        if (!strcmp(target->cName, "xl6RegexMatchGroupMatchedV1")) return XL6_IR_LOCAL_REGEX_READ_GROUP;
        if (!strcmp(target->cName, "xl6RegexMatchStartV1")) return XL6_IR_LOCAL_REGEX_READ_START;
        if (!strcmp(target->cName, "xl6RegexMatchEndV1")) return XL6_IR_LOCAL_REGEX_READ_END;
        if (!strcmp(target->cName, "xl6RegexMatchTextV1")) return XL6_IR_LOCAL_REGEX_READ_TEXT;
        if (!strcmp(target->cName, "xl6RegexMatchNameV1")) return XL6_IR_LOCAL_REGEX_READ_NAME;
    } else if (target->parameterCount == 3) {
        if (!strcmp(target->cName, "xl6RegexMatchIndexV1")) return XL6_IR_LOCAL_REGEX_READ_INDEX;
    }
    return XL6_IR_LOCAL_REGEX_READ_NONE;
}

/* The standard copy wrappers pass each stream's identity handle getter
 * to the native transfer. The protocol overloads keep their language bodies. */
static bool xl6IrLocalIoCopyCall(const XL6_IrModule* module, XL6_IrLocalStreamCall* call)
{
    const XL6_IrCallTarget* target = call->target;
    const XL6_IrNode* decl = xl6IrNodeGet(module, target->declaration);
    if (call->site->receiver || target->kind != XL6_IR_CALL_TARGET_INTERNAL ||
        !xl6IrLocalReadSpanSyncContext(module, call->site->origin) ||
        !decl || !(decl->flags & XL6_AST_FLAG_STDLIB_LOCAL_OWNER) ||
        (target->parameterCount != 2 && target->parameterCount != 3) ||
        !target->parameterTypes || call->site->argumentCount != target->parameterCount ||
        call->site->resultType != target->returnType) return false;

    XL6_IrLocalStreamCall forward;
    if (!xl6IrLocalDirectCall(module, xl6IrLocalSingleReturn(module, decl), &forward) ||
        forward.site->receiver || forward.target->runtimeBridge != XL6_IR_RUNTIME_BRIDGE_IO_COPY ||
        !xl6IrRuntimeIoBridgeTargetMatches(module, forward.target) ||
        forward.target->parameterCount != 4 || forward.site->argumentCount != 4 ||
        forward.target->returnType != target->returnType) return false;

    XL6_IrLocalStreamCall projected = *call;
    const XL6_IrNode* params = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, decl, 1));
    if (!params || params->childCount != target->parameterCount) return false;
    for (size_t p = 0; p < 4; ++p) {
        const XL6_IrCallArgument* binding = xl6IrCallSiteEvaluationArgument(module, forward.site, p);
        const XL6_IrNode* value = binding ? xl6IrNodeGet(module, binding->expression) : NULL;
        if (!value || binding->parameter != p || binding->source != XL6_IR_CALL_ARGUMENT_EXPLICIT) return false;
        XL6_IrTypeId nativeType = forward.target->parameterTypes[p];
        if (p >= target->parameterCount) {
            uint64_t magnitude;
            int negative;
            if (!xl6IrContextualIntegerLiteralValue(module, binding->expression, nativeType, &magnitude, &negative))
                return false;
            projected.forwardLiterals[p] = binding->expression;
            continue;
        }

        const XL6_IrNode* parameter = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, params, p));
        if (!parameter) return false;
        if (p < 2) {
            const XL6_IrTypeKind kind = p ? XL6_IR_TYPE_LOCAL_WRITER : XL6_IR_TYPE_LOCAL_READER;
            value = xl6IrLocalStreamHandleSource(module, &projected, binding->expression, nativeType, p, kind);
        } else if (target->parameterTypes[p] != nativeType) return false;
        if (!value || value->kind != XL6_IR_NODE_NAME || value->targetSymbol != parameter->symbol) return false;
    }
    projected.native = forward.target;
    *call = projected;
    return true;
}

#include "src/ir/xl6_ir_local_net_address.c"
#include "src/ir/xl6_ir_local_hash.c"
#include "src/ir/xl6_ir_local_siphasher.c"
#include "src/ir/xl6_ir_local_xid.c"

XL6_IrNodeId xl6IrLocalPodAliasOperand(const XL6_IrModule* module, XL6_IrNodeId origin)
{
    const XL6_IrNode* node = xl6IrNodeGet(module, origin);
    if (!node || node->kind != XL6_IR_NODE_VALUE_DECL) return 0;
    const XL6_IrTypeKind kind = xl6IrLocalStreamClass(module, node->storageType);
    if (!xl6IrLocalOwnerIsPod(kind)) return 0;
    const XL6_IrValueInitializer* init = xl6IrValueInitializerGet(module, origin);
    if (!init || init->type != node->storageType || init->abi != XL6_IR_INITIALIZER_EXPLICIT ||
        init->errorAbi != XL6_IR_ERROR_ABI_NO_RAISE || init->runtimeOp != XL6_IR_RUNTIME_NONE ||
        init->scalarConversionAbi != XL6_IR_SCALAR_CONVERSION_INVALID) return 0;
    const XL6_IrNode* value = xl6IrNodeGet(module, init->expression);
    return value && value->kind == XL6_IR_NODE_NAME &&
        xl6IrNodeMaterializedValueType(module, value) == init->type ? init->expression : 0;
}

XL6_IrTypeKind xl6IrLocalPodConditionalKind(const XL6_IrModule* module, XL6_IrNodeId origin,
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
    if (!xl6IrLocalOwnerIsPod(kind)) {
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
        else if (kind == XL6_IR_TYPE_LOCAL_XID_OPTIONAL && observed == element) kinds[i] = XL6_IR_TYPE_LOCAL_XID;
        else if (kind == XL6_IR_TYPE_LOCAL_XID_OPTIONAL && xl6IrLocalXidLiteralNull(values[i]))
            kinds[i] = XL6_IR_TYPE_INVALID;
        else return XL6_IR_TYPE_INVALID;
    }
    return kind;
}

/* A temporary POD enters its consumer directly. A declaration still needs
 * the ordinary verified storage origin, without a retain or destructor. */
static bool xl6IrLocalPodValue(const XL6_IrModule* module,
    const XL6_IrInstruction* value, XL6_IrNodeId origin, XL6_IrTypeKind kind)
{
    if (value->origin != origin ||
        xl6IrLocalStreamType(&module->types, value->type) != kind) return false;
    if (value->kind == XL6_IR_INSTR_RUNTIME_CALL) {
        if (value->runtimeOp == XL6_IR_RUNTIME_LOCAL_LEAF_CREATE) return true;
        if (value->runtimeOp != XL6_IR_RUNTIME_LOCAL_XID_SYNTAX) return false;
        if (kind == XL6_IR_TYPE_LOCAL_XID_OPTIONAL) {
            XL6_IrNodeId operand;
            return xl6IrLocalXidOptionalSyntaxGet(module, origin, &operand) ||
                xl6IrLocalXidConditionalArmSyntax(module, origin);
        }
        return kind == XL6_IR_TYPE_LOCAL_XID &&
            (xl6IrLocalXidRefinedName(module, origin) || xl6IrLocalXidCheckedCastOperand(module, origin));
    }
    const XL6_IrNode* source = xl6IrNodeGet(module, origin);
    const XL6_IrStorage* storage = xl6IrStorageGet(module, value->targetSymbol);
    if (source && value->kind == XL6_IR_INSTR_LOAD && storage && storage->type == value->type &&
        storage->kind == XL6_IR_STORAGE_TEMPORARY && storage->declaration == origin) {
        XL6_IrNodeId inputs[2];
        XL6_IrTypeKind kinds[2];
        return xl6IrLocalXidCoalesceKind(module, origin, inputs) == kind ||
            xl6IrLocalPodConditionalKind(module, origin, inputs, kinds) == kind;
    }
    return value->kind == XL6_IR_INSTR_LOAD && source && source->kind == XL6_IR_NODE_NAME && storage &&
        storage->symbol == source->targetSymbol && storage->type == value->type &&
        (storage->kind == XL6_IR_STORAGE_LOCAL || storage->kind == XL6_IR_STORAGE_GLOBAL);
}

/* The public pointer-based functions certify the source signatures.
 * A private DateTime can use their value-level operations directly. */
static const XL6_IrLocalDateTime* xl6IrLocalDateTimeOperation(const XL6_IrLocalStreamCall* call)
{
#define CREATE(Name, Count, Module) \
    {"xl6DateTime" #Name "V1", "xl6DateTime" #Name "Raw", XL6_IR_LOCAL_DATETIME_CREATE, Count, XL6_IR_LOCAL_DATETIME_##Module}
#define FIELD(Name, Member) \
    {"xl6DateTime" #Name "V1", #Member, XL6_IR_LOCAL_DATETIME_FIELD, 1, 0}
    static const XL6_IrLocalDateTime operations[] = {
        CREATE(Split, 2, CORE),
        CREATE(Fields, 8, CORE),
        CREATE(Parse, 4, TEXT),
        CREATE(Local, 2, LOCAL),
        FIELD(Year, Year),
        FIELD(Month, Month),
        FIELD(Day, Day),
        FIELD(Hour, Hour),
        FIELD(Minute, Minute),
        FIELD(Second, Second),
        FIELD(Millisecond, Millisecond),
        FIELD(Offset, Offset),
        FIELD(Weekday, Weekday),
        FIELD(DayOfYear, YearDay),
        FIELD(IsDST, IsDST),
        {"xl6DateTimeToTimeV1", "xl6DateTimeToTimeRaw", XL6_IR_LOCAL_DATETIME_TIME, 1, XL6_IR_LOCAL_DATETIME_CORE},
        {"xl6DateTimeFormatV1", "xl6DateTimeFormatV1", XL6_IR_LOCAL_DATETIME_FORMAT, 3, XL6_IR_LOCAL_DATETIME_TEXT},
    };
#undef FIELD
#undef CREATE
    if (!call->native || !call->native->cName) return NULL;
    for (size_t i = 0; i < sizeof(operations) / sizeof(operations[0]); ++i) {
        const XL6_IrLocalDateTime* op = &operations[i];
        if (call->native->parameterCount == op->parameterCount &&
            !!call->site->receiver == (op->result != XL6_IR_LOCAL_DATETIME_CREATE) &&
            !strcmp(call->native->cName, op->name)) return op;
    }
    return NULL;
}

static bool xl6IrLocalDateTimeFromLocalTarget(const XL6_IrModule* module,
    const XL6_IrCallTarget* target, XL6_IrTypeId dateType, XL6_IrTypeId timeType)
{
    if (target->kind != XL6_IR_CALL_TARGET_EXTERN_C || target->runtimeBridge != XL6_IR_RUNTIME_BRIDGE_TEXT_VALUE ||
        !target->cName || strcmp(target->cName, "xl6TimeFromLocalV1") ||
        target->parameterCount != 2 || !target->parameterTypes || !target->parameterAbis ||
        !target->parameterPhysicalAbis || target->parameterTypes[0] != dateType || target->returnType != timeType ||
        target->parameterAbis[0] != XL6_IR_PARAMETER_ABI_BORROW ||
        target->parameterAbis[1] != XL6_IR_PARAMETER_ABI_VALUE ||
        target->parameterPhysicalAbis[1] != XL6_IR_CALL_PARAMETER_PHYSICAL_DIRECT ||
        target->resultPhysicalAbi != XL6_IR_CALL_RESULT_PHYSICAL_DIRECT ||
        target->resultConversionAbi != XL6_IR_CALL_RESULT_CONVERSION_DIRECT ||
        target->errorAbi != XL6_IR_ERROR_ABI_MAY_RAISE ||
        target->errorPhysicalAbi != XL6_IR_CALL_ERROR_PHYSICAL_XRT_THREAD_ERROR) return false;
    const XL6_IrType* fold = xl6IrTypeGet(&module->types, target->parameterTypes[1]);
    const XL6_IrType* time = xl6IrTypeGet(&module->types, timeType);
    const XL6_IrClassField* field = xl6IrResidentNativeResourceField(module, dateType, "xl6DateTimeDestroyV1");
    return field && xl6IrCallTargetNativeClassPhysicalField(module, target, 0) == field &&
        fold && fold->kind == XL6_IR_TYPE_BUILTIN && fold->cAbi == XL6_IR_C_ABI_I64 &&
        time && time->kind == XL6_IR_TYPE_BUILTIN && time->cAbi == XL6_IR_C_ABI_TIME_I64;
}

static bool xl6IrLocalDateTimeForwardedName(const XL6_IrModule* module, const XL6_IrNode* params,
    size_t index, XL6_IrNodeId origin, XL6_IrTypeId type)
{
    const XL6_IrNode* parameter = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, params, index));
    const XL6_IrNode* value = xl6IrNodeGet(module, origin);
    return parameter && value && value->kind == XL6_IR_NODE_NAME && value->targetSymbol == parameter->symbol &&
        value->type == type && value->storageType == type;
}

/* Both standard spellings forward DateTime and int(TimeFold). The verified
 * signed 64-bit conversion preserves the value and cannot raise. */
static const XL6_IrCallTarget* xl6IrLocalDateTimeFromLocalForwarder(const XL6_IrModule* module,
    const XL6_IrCallTarget* target)
{
    const XL6_IrNode* decl = xl6IrNodeGet(module, target->declaration);
    const XL6_IrType* fold = xl6IrTypeGet(&module->types, target->parameterTypes[1]);
    if (!decl || !(decl->flags & XL6_AST_FLAG_STDLIB_LOCAL_OWNER) || !fold ||
        fold->kind != XL6_IR_TYPE_NUMERIC_ENUM || fold->cAbi != XL6_IR_C_ABI_I64 ||
        fold->ownershipAbi != XL6_IR_OWNERSHIP_ABI_TRIVIAL) return NULL;
    const XL6_IrNode* params = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, decl, 1));
    XL6_IrLocalStreamCall forward;
    if (!params || params->childCount != 2 ||
        !xl6IrLocalDirectCall(module, xl6IrLocalSingleReturn(module, decl), &forward) || forward.site->receiver ||
        forward.site->argumentCount != 2 || forward.site->resultType != target->returnType ||
        !xl6IrLocalDateTimeFromLocalTarget(module, forward.target, target->parameterTypes[0], target->returnType))
        return NULL;
    const XL6_IrCallArgument* dateArg = xl6IrCallSiteEvaluationArgument(module, forward.site, 0);
    const XL6_IrCallArgument* foldArg = xl6IrCallSiteEvaluationArgument(module, forward.site, 1);
    if (!dateArg || dateArg->parameter != 0 || dateArg->source != XL6_IR_CALL_ARGUMENT_EXPLICIT ||
        !xl6IrLocalDateTimeForwardedName(module, params, 0, dateArg->expression, target->parameterTypes[0]) ||
        !foldArg || foldArg->parameter != 1 || foldArg->source != XL6_IR_CALL_ARGUMENT_EXPLICIT) return NULL;
    const XL6_IrIntrinsicCall* cast = xl6IrIntrinsicCallGet(module, foldArg->expression);
    if (!cast || cast->kind != XL6_IR_INTRINSIC_WRAPPING_INTEGER_CONVERT ||
        cast->admission != XL6_IR_INTRINSIC_ADMISSION_VERIFIED || cast->resultType != forward.target->parameterTypes[1] ||
        cast->errorAbi != XL6_IR_ERROR_ABI_NO_RAISE || cast->integerSourceAbi != XL6_IR_INTEGER_SOURCE_I64 ||
        cast->operandCount != 1 || cast->firstOperand >= module->intrinsicOperandCount) return NULL;
    const XL6_IrIntrinsicOperand* operand = &module->intrinsicOperands[cast->firstOperand];
    return operand->abi == XL6_IR_INTRINSIC_OPERAND_VALUE && operand->type == target->parameterTypes[1] &&
        xl6IrLocalDateTimeForwardedName(module, params, 1, operand->expression, operand->type) ? forward.target : NULL;
}

static bool xl6IrLocalDateTimeFromLocalCall(const XL6_IrModule* module, XL6_IrLocalStreamCall* call)
{
    static const XL6_IrLocalDateTime operation = {
        "xl6TimeFromLocalV1", "xl6TimeFromLocalV1", XL6_IR_LOCAL_DATETIME_FROM_LOCAL, 2, XL6_IR_LOCAL_DATETIME_LOCAL
    };
    const XL6_IrCallTarget* target = call->target;
    if (call->site->receiver || call->site->argumentCount != 2 || target->parameterCount != 2 ||
        !target->parameterTypes || !target->parameterAbis ||
        target->parameterAbis[0] != XL6_IR_PARAMETER_ABI_BORROW ||
        target->parameterAbis[1] != XL6_IR_PARAMETER_ABI_VALUE ||
        call->site->resultType != target->returnType ||
        xl6IrLocalStreamClass(module, target->parameterTypes[0]) != XL6_IR_TYPE_LOCAL_DATETIME ||
        !xl6IrLocalReadSpanSyncContext(module, call->site->origin)) return false;
    const XL6_IrCallTarget* native = target->kind == XL6_IR_CALL_TARGET_INTERNAL ?
        xl6IrLocalDateTimeFromLocalForwarder(module, target) :
        xl6IrLocalDateTimeFromLocalTarget(module, target, target->parameterTypes[0], target->returnType) ? target : NULL;
    if (!native || !xl6IrLocalBindOwnerArgument(module, call, 0, XL6_IR_TYPE_LOCAL_DATETIME)) return false;
    call->native = native;
    call->dateTime = &operation;
    return true;
}

static XL6_IrTypeId xl6IrLocalFsDirItemType(const XL6_IrModule*, XL6_IrTypeId);

/* The loop proves the receiver's presence. Keep the existing nullable
 * string or tagged scalar carrier for the observable result of the getter. */
static bool xl6IrLocalFsDirSafeGetter(const XL6_IrModule* module, XL6_IrNodeId origin,
    bool bytes, XL6_IrLocalStreamCall* call)
{
    const XL6_IrNode* node = xl6IrNodeGet(module, origin);
    if (!node || node->sourceKind != XL6_AST_SAFE_MEMBER ||
        node->callKind != XL6_SEM_CALL_PROPERTY_GET ||
        !xl6IrLocalCallWithGate(module, origin, XL6_IR_CALL_RECEIVER_NULLABLE_GETTER, call) ||
        call->site->argumentCount || call->target->parameterCount != 1 ||
        !call->target->parameterTypes || call->target->kind != XL6_IR_CALL_TARGET_EXTERN_C)
        return false;
    const XL6_IrNode* receiver = xl6IrNodeGet(module, call->site->receiver);
    const XL6_IrType* result = xl6IrTypeGet(&module->types, call->site->resultType);
    if (!receiver || receiver->kind != XL6_IR_NODE_NAME ||
        xl6IrLocalFsDirItemType(module, receiver->storageType) != call->target->parameterTypes[0] ||
        !result || result->kind != XL6_IR_TYPE_NULLABLE || result->paramCount != 1 || !result->params ||
        result->params[0] != call->target->returnType ||
        (bytes ? result->cAbi != XL6_IR_C_ABI_MANAGED_BYTES :
          result->cAbi != XL6_IR_C_ABI_MANAGED_STRING && result->cAbi != XL6_IR_C_ABI_TAGGED_NULLABLE))
        return false;
    call->ownerKind = XL6_IR_TYPE_LOCAL_FS_INFO;
    call->native = xl6IrLocalFsOwnerMethod(module, call);
    return call->native && (!bytes || xl6IrLocalFsInfoNameBytes(call));
}

static bool xl6IrLocalLoopNullComparison(const XL6_IrModule*, const XL6_IrNode*, XL6_IrNodeId);

XL6_IrNodeId xl6IrLocalFsDirBytesPresence(const XL6_IrModule* module, const XL6_IrNode* node)
{
    XL6_IrLocalStreamCall call;
    for (size_t i = 0; i < 2; ++i) {
        const XL6_IrNodeId getter = xl6IrLocalStreamChild(module, node, i);
        if (xl6IrLocalLoopNullComparison(module, node, getter) &&
            xl6IrLocalFsDirSafeGetter(module, getter, true, &call)) return getter;
    }
    return 0;
}

static XL6_IrTypeId xl6IrLocalOptionalBytesElement(const XL6_IrModule* module, XL6_IrTypeId id)
{
    const XL6_IrType* type = xl6IrTypeGet(&module->types, id);
    if (!type || type->kind != XL6_IR_TYPE_NULLABLE || type->cAbi != XL6_IR_C_ABI_MANAGED_BYTES ||
        type->nullAbi != XL6_IR_NULL_ABI_XVALUE_SENTINEL || !type->params || type->paramCount != 1) return 0;
    const XL6_IrType* data = xl6IrTypeGet(&module->types, type->params[0]);
    return data && data->kind == XL6_IR_TYPE_BUILTIN && data->cAbi == XL6_IR_C_ABI_MANAGED_BYTES ?
        type->params[0] : 0;
}

static XL6_IrNodeId xl6IrLocalBytesCoalesceInput(const XL6_IrModule* module, const XL6_IrNode* node)
{
    if (!node || node->kind != XL6_IR_NODE_BINARY || node->opcode != XL6_IR_OPCODE_NULL_COALESCE ||
        node->childCount != 2 || node->callKind != XL6_SEM_CALL_NONE || node->compoundOperatorSymbol) return 0;
    const XL6_IrNodeId input = xl6IrLocalStreamChild(module, node, 0);
    const XL6_IrNode* left = xl6IrNodeGet(module, input);
    return left && node->storageType && xl6IrLocalOptionalBytesElement(module, left->storageType) ==
        node->storageType ? input : 0;
}

/* An iteration's entry is present and the name-bytes getter either fails or
 * returns present bytes, including an empty name. Thus the fallback is
 * unreachable, while the selected getter still uses the normal span path. */
static bool xl6IrLocalFsDirBytesUse(const XL6_IrModule* module, XL6_IrNodeId origin,
    XL6_IrLocalStreamCall* call)
{
    const XL6_IrNode* node = xl6IrNodeGet(module, origin);
    if (!node) return false;
    if (node->sourceKind == XL6_AST_SAFE_MEMBER) {
        const XL6_IrNode* parent = xl6IrNodeGet(module, node->parent);
        return parent && (parent->kind == XL6_IR_NODE_VALUE_DECL ||
            xl6IrLocalLoopNullComparison(module, parent, origin)) &&
            xl6IrLocalFsDirSafeGetter(module, origin, true, call);
    }
    const XL6_IrNodeId getter = xl6IrLocalBytesCoalesceInput(module, node);
    return getter && xl6IrLocalFsDirSafeGetter(module, getter, true, call) &&
        node->storageType == call->target->returnType;
}

int xl6IrLocalStreamCallGet(
    const XL6_IrModule* module, XL6_IrNodeId origin, XL6_IrLocalStreamCall* call)
{
    if (!xl6IrLocalDirectCall(module, origin, call))
        return xl6IrLocalFsDirSafeGetter(module, origin, false, call) ||
            xl6IrLocalFsDirBytesUse(module, origin, call);
    if (xl6IrLocalIoWriteFileCall(module, call) || xl6IrLocalIoCopyCall(module, call) ||
        xl6IrLocalHashCall(module, call) || xl6IrLocalDateTimeFromLocalCall(module, call)) return 1;
    size_t offset = call->site->receiver ? 1 : 0;
    if (offset && (!call->target->parameterCount || !call->target->parameterTypes)) return 0;
    XL6_IrTypeId ownerType = offset ? call->target->parameterTypes[0] : call->site->resultType;
    call->ownerKind = xl6IrLocalStreamClass(module, ownerType);
    if (call->ownerKind == XL6_IR_TYPE_LOCAL_NET_ADDRESS_LIST && xl6IrLocalNetAddressListAtCall(module, call, ownerType))
        return 1;
    if (xl6IrLocalNetInterfaceKind(call->ownerKind) && xl6IrLocalNetInterfaceTransform(module, call, ownerType))
        return 1;
    if (call->ownerKind == XL6_IR_TYPE_LOCAL_NET_ADDRESS)
        return xl6IrLocalNetAddressCall(module, call, ownerType);
    if (call->ownerKind == XL6_IR_TYPE_LOCAL_SIPHASHER)
        return xl6IrLocalSipHasherCall(module, call, ownerType);
    if (call->ownerKind == XL6_IR_TYPE_LOCAL_XID)
        return xl6IrLocalXidCall(module, call, ownerType);
    if (call->ownerKind == XL6_IR_TYPE_LOCAL_XID_OPTIONAL)
        return xl6IrLocalXidTryParseCall(module, call, ownerType);
    if (!call->ownerKind) {
        const XL6_IrType* result = xl6IrTypeGet(&module->types, call->site->resultType);
        if (offset || !result || call->site->resultType != call->target->returnType ||
            call->site->argumentCount != call->target->parameterCount) return 0;
        if (result->integerTarget == XL6_IR_INTEGER_TARGET_UNSIGNED_32 && xl6IrLocalCrc32Call(module, call)) return 1;
        if ((result->cAbi == XL6_IR_C_ABI_MANAGED_STRING || result->cAbi == XL6_IR_C_ABI_MANAGED_BYTES) &&
            xl6IrLocalBufferDigestCall(module, call, result->cAbi == XL6_IR_C_ABI_MANAGED_STRING)) return 1;
        if (result->cAbi == XL6_IR_C_ABI_MANAGED_BYTES) {
            if (xl6IrLocalIoReadFileCall(module, call) || xl6IrLocalRandomBytesCall(module, call)) return 1;
            call->native = xl6IrLocalFileReadTarget(module, call->target);
            return call->native || xl6IrLocalDigestCall(module, call) || xl6IrLocalBinaryOutputCall(module, call);
        }
        if (result->cAbi == XL6_IR_C_ABI_BOOL && xl6IrLocalFileWriteCall(module, call)) return 1;
        if ((result->cAbi == XL6_IR_C_ABI_BOOL || result->cAbi == XL6_IR_C_ABI_MANAGED_STRING) &&
            xl6IrLocalSpanPairCall(module, call, result->cAbi)) return 1;
        if (result->cAbi == XL6_IR_C_ABI_BOOL || result->nativeProductAbi == XL6_IR_NATIVE_PRODUCT_BOOLI64_V1) {
            call->native = xl6IrLocalUtf8CheckTarget(module, call, result->cAbi != XL6_IR_C_ABI_BOOL);
            return xl6IrLocalSpanArgument(module, call, 0);
        }
        if (result->cAbi != XL6_IR_C_ABI_MANAGED_STRING && result->cAbi != XL6_IR_C_ABI_I64 &&
            result->nativeProductAbi != XL6_IR_NATIVE_PRODUCT_I64X3_V1) return 0;
        if (result->cAbi == XL6_IR_C_ABI_MANAGED_STRING && xl6IrLocalRandomTextCall(module, call)) return 1;
        call->native = xl6IrLocalSpanConsumer(module, call->target);
        if (!call->native && result->cAbi == XL6_IR_C_ABI_MANAGED_STRING) {
            const XL6_IrCallTarget* boxed = xl6IrLocalScalarForwarder(module, call, "xl6EncodingDecodeV1");
            if (boxed) call->native = xl6IrLocalSpanConsumer(module, boxed);
        }
        return xl6IrLocalSpanArgument(module, call, 0);
    }
    if (call->ownerKind == XL6_IR_TYPE_LOCAL_PATTERN) {
        const XL6_IrClassField* code = xl6IrLocalPatternCode(module, ownerType);
        if (offset) {
            if (call->site->resultType != call->target->returnType ||
                call->target->parameterCount != call->site->argumentCount + 1 ||
                call->target->parameterCount > XL6_IR_LOCAL_OWNER_PARAMETER_LIMIT) return 0;
            call->native = xl6IrLocalPatternMethod(module, call->site, call->target, code);
        } else {
            call->native = xl6IrLocalPatternFactory(module, call, code);
        }
        return call->native != NULL;
    }
    if (call->site->resultType != call->target->returnType ||
        call->target->parameterCount != call->site->argumentCount + offset ||
        call->target->parameterCount > XL6_IR_LOCAL_OWNER_PARAMETER_LIMIT) return 0;
    if (call->ownerKind == XL6_IR_TYPE_LOCAL_BUFFER && offset &&
        call->target->kind == XL6_IR_CALL_TARGET_INTERNAL) {
        const XL6_IrNode* syntax = xl6IrNodeGet(module, origin);
        if (!syntax || (syntax->kind == XL6_IR_NODE_INDEX &&
                (syntax->sourceKind != XL6_AST_INDEX || syntax->indexReceiverGate != XL6_IR_INDEX_RECEIVER_UNCONDITIONAL)) ||
            (syntax->kind == XL6_IR_NODE_ASSIGN &&
                (syntax->opcode != XL6_IR_OPCODE_INVALID || syntax->lvalueKind != XL6_SEM_LVALUE_INDEX))) return 0;
        call->native = xl6IrLocalBufferForwardingMethod(module, call->target);
        return call->native != NULL;
    }
    if (call->ownerKind == XL6_IR_TYPE_LOCAL_REGEX_OFFSETS) {
        if (offset) {
            call->regexRead = xl6IrLocalRegexReadTarget(call->target);
            if (!call->regexRead) return 0;
            call->native = xl6IrLocalLeafMethod(module, call->target, call->ownerKind);
        } else {
            const XL6_IrCallTarget* target = call->target;
            if (!target->cName || strcmp(target->cName, "xl6RegexMatchCreateV1") ||
                target->parameterCount != 5 || !target->parameterTypes || !target->parameterAbis ||
                target->parameterAbis[0] != XL6_IR_PARAMETER_ABI_BORROW ||
                xl6IrLocalStreamClass(module, target->parameterTypes[0]) != XL6_IR_TYPE_LOCAL_REGEX ||
                xl6IrCallTargetNativeClassPhysicalField(module, target, 0) !=
                    xl6IrResidentNativeResourceField(module, target->parameterTypes[0], "xl6RegexDestroyV1") ||
                !xl6IrLocalOwnerNativeFactory(module, target, call->ownerKind, 1)) return 0;
            if (!xl6IrLocalBindOwnerArgument(module, call, 0, XL6_IR_TYPE_LOCAL_REGEX)) return 0;
            call->regexUse = xl6IrLocalRegexResultUse(module, origin, call->site->resultType);
            call->native = target;
        }
        return call->native != NULL;
    }
    call->native = offset ?
        xl6IrLocalStreamMethod(module, call) :
        xl6IrLocalStreamFactory(module, call);
    if (call->ownerKind == XL6_IR_TYPE_LOCAL_DATETIME) {
        if (!xl6IrLocalReadSpanSyncContext(module, origin)) return 0;
        call->dateTime = xl6IrLocalDateTimeOperation(call);
        return call->dateTime != NULL;
    }
    if (xl6IrLocalDigestKind(call->ownerKind)) {
        if (!call->native || !xl6IrLocalReadSpanSyncContext(module, origin)) return 0;
        const XL6_IrLocalDigest* digest = xl6IrLocalDigestStream(call->ownerKind);
        const XL6_IrLocalBufferBytesOverload overload = offset ?
            (XL6_IrLocalBufferBytesOverload){digest->updateBytes, digest->updateBytesSpan, 1, 3} :
            (XL6_IrLocalBufferBytesOverload){digest->create, digest->createSpan, 0, 1};
        if (overload.span && call->native->parameterCount == overload.count)
            xl6IrLocalBufferSelectSpan(module, call, &overload);
        return 1;
    }
    if (xl6IrLocalReaderBytesFactory(call) && !xl6IrLocalSpanArgument(module, call, 0)) return 0;
    if (xl6IrLocalFsFileWrite(call) && !xl6IrLocalSpanArgument(module, call, call->failure ? 2 : 1)) return 0;
    if (offset && call->ownerKind == XL6_IR_TYPE_LOCAL_WRITER && call->native) {
        const XL6_IrCallTarget* span = xl6IrLocalWriterSpanTarget(module, call->native);
        if (span && xl6IrLocalSpanArgument(module, call, 1)) call->alternateSpan = span;
    }
    if (call->ownerKind == XL6_IR_TYPE_LOCAL_BUFFER && call->native)
        xl6IrLocalBufferSelectSpan(module, call, xl6IrLocalBufferBytesOverload(call->native));
    if (call->ownerKind == XL6_IR_TYPE_LOCAL_UTF8_VALIDATOR && call->native && call->native->cName &&
        !strcmp(call->native->cName, "xl6UnicodeValidatorFeedV1")) {
        const XL6_IrCallTarget* span = xl6IrLocalValidatorSpanTarget(module, call->native);
        if (span && xl6IrLocalSpanArgument(module, call, 1)) call->alternateSpan = span;
    }
    return call->native != NULL;
}


/* A literal string with a constant valid cap already owns immutable static
 * storage. Use its exact byte prefix, including NULs and partial scalars. */
static const XL6_IrNode* xl6IrLocalTextBytesLiteral(const XL6_IrModule* module,
    XL6_IrNodeId id, size_t* length)
{
    const XL6_IrCallSite* site = xl6IrCallSiteGet(module, id);
    const XL6_IrCallTarget* target = site ? xl6IrCallTargetGet(module, site->targetSymbol) : NULL;
    XL6_IrLocalStreamCall call;
    if (!target || !target->cName || strcmp(target->cName, "xl6TextBytesV1") ||
        !xl6IrLocalStreamCallGet(module, id, &call) || !call.binaryOutput ||
        call.native != target || site->argumentCount != 2) return NULL;
    const XL6_IrCallArgument* first = xl6IrCallSiteEvaluationArgument(module, site, 0);
    const XL6_IrCallArgument* second = xl6IrCallSiteEvaluationArgument(module, site, 1);
    if (!first || !second) return NULL;
    const XL6_IrCallArgument* text = first->parameter == 0 ? first : second;
    const XL6_IrCallArgument* size = first->parameter == 1 ? first : second;
    if (text->parameter != 0 || text->source != XL6_IR_CALL_ARGUMENT_EXPLICIT || size->parameter != 1 ||
        (size->source != XL6_IR_CALL_ARGUMENT_EXPLICIT && size->source != XL6_IR_CALL_ARGUMENT_DEFAULT)) return NULL;
    const XL6_IrNode* literal = xl6IrNodeGet(module, text->expression);
    const XL6_IrNode* cap = xl6IrNodeGet(module, size->expression);
    uint64_t width;
    int negative;
    if (!literal || literal->sourceKind != XL6_AST_STRING || literal->storageType != target->parameterTypes[0] ||
        !literal->literalDecoded || !cap ||
        (cap->kind == XL6_IR_NODE_UNARY && (cap->compoundOperatorSymbol ||
            cap->operatorErrorAbi != XL6_IR_ERROR_ABI_NO_RAISE)) ||
        !xl6IrContextualIntegerLiteralValue(module, size->expression, target->parameterTypes[1], &width, &negative) ||
        (negative && width > 1)) return NULL;
    *length = (negative && width == 1) || width >= literal->literalSize ? literal->literalSize : (size_t)width;
    return literal;
}

bool xl6IrLocalStaticBytesData(const XL6_IrModule* module, XL6_IrNodeId id,
    const unsigned char** data, size_t* size)
{
    const XL6_IrNode* node = xl6IrNodeGet(module, id);
    const XL6_IrType* type = node ? xl6IrTypeGet(&module->types, node->storageType) : NULL;
    if (!type || type->kind != XL6_IR_TYPE_BUILTIN || type->cAbi != XL6_IR_C_ABI_MANAGED_BYTES ||
        !xl6IrLocalReadSpanSyncContext(module, id)) return false;
    size_t length = node->literalSize;
    const XL6_IrNode* literal = node->sourceKind == XL6_AST_BYTES ? node :
        xl6IrLocalTextBytesLiteral(module, id, &length);
    if (!literal || !literal->literalDecoded || length > INT64_MAX ||
        (length && !literal->literalData)) return false;
    if (data) *data = literal->literalData;
    if (size) *size = length;
    return true;
}

int xl6IrStaticBytesViewInstructionCompatible(const XL6_IrModule* module, const XL6_IrInstruction* ins)
{
    if (ins->kind != XL6_IR_INSTR_RUNTIME_CALL || ins->runtimeOp != XL6_IR_RUNTIME_STATIC_BYTES_VIEW ||
        !ins->result || ins->operandCount || ins->targetSymbol || ins->immediateText) return 0;
    const XL6_IrType* type = xl6IrTypeGet(&module->types, ins->type);
    const unsigned char* data;
    size_t size;
    return type && type->cAbi == XL6_IR_C_ABI_STATIC_BYTES_VIEW &&
        xl6IrLocalStaticBytesData(module, ins->origin, &data, &size) &&
        ins->immediateSize == size && (!size || (ins->immediateData && !memcmp(ins->immediateData, data, size)));
}

/* Only the normalized literal at this exact call/parameter can replace
 * a managed bytes argument. No stored view or other producer is eligible. */
static bool xl6IrDirectBytesLiteral(const XL6_IrModule* module, const XL6_IrInstruction* call,
    size_t parameter, const XL6_IrInstruction* input)
{
    if (!input || input->runtimeOp != XL6_IR_RUNTIME_STATIC_BYTES_VIEW ||
        call->kind != XL6_IR_INSTR_CALL || !xl6IrStaticBytesViewInstructionCompatible(module, input))
        return false;
    const XL6_IrCallTarget* target = xl6IrCallTargetGet(module, call->targetSymbol);
    const XL6_IrCallSite* site = xl6IrCallSiteGet(module, call->origin);
    const XL6_IrNode* literal = xl6IrNodeGet(module, input->origin);
    if (!target || target->kind != XL6_IR_CALL_TARGET_EXTERN_C || parameter >= target->parameterCount ||
        !site || site->targetSymbol != target->symbol || !literal || literal->sourceKind != XL6_AST_BYTES ||
        literal->storageType != target->parameterTypes[parameter] ||
        target->parameterAbis[parameter] != XL6_IR_PARAMETER_ABI_BORROW ||
        target->parameterPhysicalAbis[parameter] != XL6_IR_CALL_PARAMETER_PHYSICAL_BYTES_VIEW_BORROW ||
        target->parameterConstraintAbis[parameter]) return false;
    const size_t offset = site->receiver != XL6_IR_NODE_INVALID ? 1 : 0;
    for (size_t i = 0; i < site->argumentCount; ++i) {
        const XL6_IrCallArgument* arg = xl6IrCallSiteEvaluationArgument(module, site, i);
        if (arg && arg->source == XL6_IR_CALL_ARGUMENT_EXPLICIT && arg->parameter + offset == parameter)
            return arg->expression == input->origin;
    }
    return false;
}

XL6_IrTypeId xl6IrTypeInternStaticBytesView(XL6_IrModule* module)
{
    for (size_t i = 0; i < module->types.count; ++i)
        if (module->types.items[i].cAbi == XL6_IR_C_ABI_STATIC_BYTES_VIEW) return (XL6_IrTypeId)(i + 1);
    if (!xl6IrGrow((void**)&module->types.items, &module->types.capacity,
            module->types.count, sizeof(*module->types.items))) return 0;
    XL6_IrType* type = &module->types.items[module->types.count];
    memset(type, 0, sizeof(*type));
    type->kind = XL6_IR_TYPE_STATIC_BYTES_VIEW;
    type->cAbi = XL6_IR_C_ABI_STATIC_BYTES_VIEW;
    type->ownershipAbi = XL6_IR_OWNERSHIP_ABI_TRIVIAL;
    type->name = xrtStrDup("static-bytes-view");
    if (!type->name || !xl6IrTypeFinalizeErrorResultCName(&module->types, type)) {
        xrtFree(type->name);
        xrtFree(type->displayName);
        memset(type, 0, sizeof(*type));
        return 0;
    }
    return (XL6_IrTypeId)++module->types.count;
}

/* Only a direct, non-nullable call result has no consumer beyond the
 * statement's owned temporary. Never discard a borrowed slot this way. */
bool xl6IrLocalReadSpanDiscardUse(const XL6_IrModule* module, XL6_IrNodeId id)
{
    const XL6_IrNode* node = xl6IrNodeGet(module, id);
    if (!node || node->kind != XL6_IR_NODE_CALL || node->valueCategory != XL6_IR_VALUE_RVALUE) return false;
    const XL6_IrType* type = xl6IrTypeGet(&module->types, node->storageType);
    if (!type || type->kind != XL6_IR_TYPE_BUILTIN || type->cAbi != XL6_IR_C_ABI_MANAGED_BYTES) return false;
    const XL6_IrNode* parent = xl6IrNodeGet(module, node->parent);
    return parent && parent->kind == XL6_IR_NODE_OTHER && parent->sourceKind == XL6_AST_EXPR_STMT &&
        parent->childCount == 1 && xl6IrLocalStreamChild(module, parent, 0) == id &&
        xl6IrLocalReadSpanSyncContext(module, id);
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

/* A null guard narrows the read, while the declared slot stays optional.
 * Only accept the exact payload of bytes?, never a projection from var. */
static XL6_IrTypeId xl6IrLocalBytesOperand(const XL6_IrModule* module, const XL6_IrNode* value)
{
    const XL6_IrTypeId type = xl6IrNodeMaterializedValueType(module, value);
    if (!type || (type != value->storageType &&
        type != xl6IrLocalOptionalBytesElement(module, value->storageType))) return 0;
    const XL6_IrType* bytes = xl6IrTypeGet(&module->types, type);
    return bytes && bytes->kind == XL6_IR_TYPE_BUILTIN && bytes->cAbi == XL6_IR_C_ABI_MANAGED_BYTES ? type : 0;
}

bool xl6IrLocalBytesConcat(const XL6_IrModule* module, XL6_IrNodeId id)
{
    const XL6_IrNode* node = xl6IrNodeGet(module, id);
    const XL6_IrType* type = node ? xl6IrTypeGet(&module->types, node->storageType) : NULL;
    if (!type || type->kind != XL6_IR_TYPE_BUILTIN || type->cAbi != XL6_IR_C_ABI_MANAGED_BYTES ||
        node->kind != XL6_IR_NODE_BINARY || node->opcode != XL6_IR_OPCODE_ADD ||
        node->callKind != XL6_SEM_CALL_NONE || node->compoundOperatorSymbol ||
        node->operatorExecutionType || node->operatorErrorAbi != XL6_IR_ERROR_ABI_MAY_RAISE ||
        node->childCount != 2 || !xl6IrLocalReadSpanSyncContext(module, id)) return false;
    for (size_t i = 0; i < 2; ++i) {
        const XL6_IrNode* operand = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, node, i));
        if (xl6IrLocalBytesOperand(module, operand) != node->storageType) return false;
    }
    return true;
}

XL6_IrRuntimeOp xl6IrLocalReadSpanCompareOp(const XL6_IrModule* module, XL6_IrNodeId id)
{
    const XL6_IrNode* node = xl6IrNodeGet(module, id);
    if (!node || node->kind != XL6_IR_NODE_BINARY || node->childCount != 2 ||
        node->compoundOperatorSymbol || !xl6IrLocalReadSpanSyncContext(module, id)) return XL6_IR_RUNTIME_NONE;
    XL6_IrRuntimeOp op;
    switch (node->opcode) {
    case XL6_IR_OPCODE_EQ: op = XL6_IR_RUNTIME_C_COMPARE_EQ; break;
    case XL6_IR_OPCODE_NE: op = XL6_IR_RUNTIME_C_COMPARE_NE; break;
    case XL6_IR_OPCODE_LT: op = XL6_IR_RUNTIME_C_COMPARE_LT; break;
    case XL6_IR_OPCODE_LE: op = XL6_IR_RUNTIME_C_COMPARE_LE; break;
    case XL6_IR_OPCODE_GT: op = XL6_IR_RUNTIME_C_COMPARE_GT; break;
    case XL6_IR_OPCODE_GE: op = XL6_IR_RUNTIME_C_COMPARE_GE; break;
    default: return XL6_IR_RUNTIME_NONE;
    }
    for (size_t i = 0; i < 2; ++i) {
        const XL6_IrNode* child = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, node, i));
        if (!xl6IrLocalBytesOperand(module, child)) return XL6_IR_RUNTIME_NONE;
    }
    return op;
}

static int xl6IrLocalReadSpanCompareUse(const XL6_IrModule* module, XL6_IrNodeId id)
{
    const XL6_IrNode* operand = xl6IrNodeGet(module, id);
    return operand && xl6IrLocalReadSpanCompareOp(module, operand->parent) != XL6_IR_RUNTIME_NONE;
}

/* A method can require both its receiver and a separate argument to
 * remain private. Revisit a binding provisionally while proving this
 * connected set, and reject the whole proof if any binding escapes. */
typedef struct XL6_IrLocalOwnerProof {
    XL6_IrNodeId declaration;
    XL6_IrNodeId initializer;
    const struct XL6_IrLocalOwnerProof* parent;
    XL6_IrNodeId** proven;
} XL6_IrLocalOwnerProof;

static int xl6IrLocalOwnerReceiverUse(const XL6_IrModule*, XL6_IrNodeId, XL6_IrTypeKind, const XL6_IrLocalOwnerProof*);
static bool xl6IrLocalOwnerArgumentUse(const XL6_IrModule*, XL6_IrNodeId, XL6_IrTypeKind, const XL6_IrLocalOwnerProof*);
static XL6_IrNodeId xl6IrLocalStreamInitializerFor(
    const XL6_IrModule*, XL6_IrNodeId, bool, XL6_IrNodeId**, const XL6_IrLocalOwnerProof*);

static bool xl6IrLocalOwnerAvailable(const XL6_IrModule*, XL6_IrNodeId, XL6_IrTypeKind, const XL6_IrLocalOwnerProof*);

static XL6_IrTypeKind xl6IrLocalXidSyntaxProjection(const XL6_IrModule* module, XL6_IrNodeId id, XL6_IrNodeId inputs[2])
{
    const XL6_IrNodeId operand = xl6IrLocalXidCheckedCastOperand(module, id);
    if (!operand) return xl6IrLocalXidCoalesceKind(module, id, inputs);
    inputs[0] = operand;
    inputs[1] = 0;
    return XL6_IR_TYPE_LOCAL_XID;
}

static XL6_IrTypeKind xl6IrLocalPodExpressionKind(const XL6_IrModule* module, XL6_IrNodeId id,
    XL6_IrNodeId inputs[2], XL6_IrTypeKind kinds[2])
{
    const XL6_IrTypeKind conditional = xl6IrLocalPodConditionalKind(module, id, inputs, kinds);
    if (conditional) return conditional;
    if (xl6IrLocalXidOptionalSyntaxGet(module, id, &inputs[0])) {
        inputs[1] = 0;
        kinds[0] = XL6_IR_TYPE_LOCAL_XID;
        return XL6_IR_TYPE_LOCAL_XID_OPTIONAL;
    }
    const XL6_IrNodeId alias = xl6IrLocalPodAliasOperand(module, id);
    if (alias) {
        inputs[0] = alias;
        inputs[1] = 0;
        kinds[0] = xl6IrLocalStreamClass(module, xl6IrNodeGet(module, id)->storageType);
        return kinds[0];
    }
    const XL6_IrTypeKind projection = xl6IrLocalXidSyntaxProjection(module, id, inputs);
    kinds[0] = XL6_IR_TYPE_LOCAL_XID_OPTIONAL;
    kinds[1] = projection;
    return projection;
}

static XL6_IrTypeKind xl6IrLocalPodExpressionAvailable(const XL6_IrModule* module, XL6_IrNodeId id,
    const XL6_IrLocalOwnerProof* proof)
{
    XL6_IrNodeId inputs[2];
    XL6_IrTypeKind kinds[2];
    const XL6_IrTypeKind kind = xl6IrLocalPodExpressionKind(module, id, inputs, kinds);
    if (!kind) return XL6_IR_TYPE_INVALID;
    for (size_t i = 0; i < 2; ++i) {
        if (inputs[i] && !xl6IrLocalXidLiteralNull(xl6IrNodeGet(module, inputs[i])) &&
            !xl6IrLocalOwnerAvailable(module, inputs[i], kinds[i], proof)) return XL6_IR_TYPE_INVALID;
    }
    return kind;
}

static bool xl6IrLocalCallArgumentsAvailable(const XL6_IrModule* module,
    const XL6_IrLocalStreamCall* call, const XL6_IrLocalOwnerProof* proof)
{
    for (size_t p = 0; p < call->native->parameterCount && p < XL6_IR_LOCAL_OWNER_PARAMETER_LIMIT; ++p) {
        const XL6_IrLocalOwnerArgument* argument = &call->ownerArguments[p];
        if (argument->origin && !xl6IrLocalOwnerAvailable(module, argument->origin, argument->kind, proof))
            return false;
    }
    return true;
}

static bool xl6IrLocalFactorySyntax(const XL6_IrNode* node)
{
    return node && (node->kind == XL6_IR_NODE_CALL || (node->kind == XL6_IR_NODE_INDEX &&
        node->sourceKind == XL6_AST_INDEX && node->indexReceiverGate == XL6_IR_INDEX_RECEIVER_UNCONDITIONAL));
}

static bool xl6IrLocalOwnerAvailable(const XL6_IrModule* module, XL6_IrNodeId input,
    XL6_IrTypeKind kind, const XL6_IrLocalOwnerProof* proof)
{
    const XL6_IrNode* value = xl6IrNodeGet(module, input);
    if (!value || (xl6IrLocalStreamClass(module, value->storageType) != kind &&
        !(kind == XL6_IR_TYPE_LOCAL_XID && xl6IrLocalXidRefinedName(module, input)))) return false;
    if (value->kind == XL6_IR_NODE_NAME) {
        const XL6_IrNode* decl = xl6IrSymbolNodeGet(module, value->targetSymbol);
        if (!decl) return false;
        XL6_IrNodeId declaration = (XL6_IrNodeId)(decl - module->nodes + 1);
        return xl6IrCleanupEnclosingCallable(module, input) == xl6IrCleanupEnclosingCallable(module, declaration) &&
            xl6IrLocalStreamInitializerFor(module, declaration, false, NULL, proof);
    }
    if (value->kind == XL6_IR_NODE_CONDITIONAL ||
        (value->kind == XL6_IR_NODE_BINARY &&
         (value->opcode == XL6_IR_OPCODE_NULL_COALESCE || value->sourceKind == XL6_AST_TYPE_AS)))
        return xl6IrLocalPodExpressionAvailable(module, input, proof) == kind;
    XL6_IrLocalStreamCall factory;
    return xl6IrLocalFactorySyntax(value) && xl6IrLocalStreamCallGet(module, input, &factory) &&
        xl6IrLocalOwnerResultKind(&factory) == kind &&
        (!factory.site->receiver || (xl6IrLocalOwnerTransform(&factory) &&
            xl6IrLocalOwnerAvailable(module, factory.site->receiver, factory.ownerKind, proof))) &&
        xl6IrLocalCallArgumentsAvailable(module, &factory, proof);
}

static XL6_IrNodeId xl6IrLocalReadSpanInitializerFor(
    const XL6_IrModule* module, XL6_IrNodeId declaration, const XL6_IrLocalOwnerProof* proof)
{
    XL6_IrNodeId* memo = NULL;
    XL6_IrNodeId initializer = xl6IrLocalStreamInitializerFor(module, declaration, true, &memo, proof);
    xrtFree(memo);
    return initializer;
}

static int xl6IrLocalReadSpanArgumentUse(
    const XL6_IrModule* module, XL6_IrNodeId id, const XL6_IrLocalOwnerProof* proof)
{
    const XL6_IrNode* value = xl6IrNodeGet(module, id);
    const XL6_IrNode* arg = value ? xl6IrNodeGet(module, value->parent) : NULL;
    const XL6_IrNode* args = arg ? xl6IrNodeGet(module, arg->parent) : NULL;
    const XL6_IrNode* callee = args ? xl6IrNodeGet(module, args->parent) : NULL;
    XL6_IrLocalStreamCall call;
    if (!arg || (arg->sourceKind != XL6_AST_ARG && arg->sourceKind != XL6_AST_NAMED_ARG) || !args) return 0;
    if (callee && callee->callKind == XL6_SEM_CALL_C_OWNED_PRINT &&
        xl6IrLocalStreamChild(module, callee, 1) == arg->parent) return 1;
    if (!xl6IrLocalStreamCallGet(module, args->parent, &call)) return 0;
    if (call.hash.symbol)
        return (xl6IrLocalHashSpan(&call, 0) == id || xl6IrLocalHashSpan(&call, 1) == id) &&
            xl6IrLocalCallArgumentsAvailable(module, &call, proof);
    if (call.spanArgument != id && call.secondSpanArgument != id && call.thirdSpanArgument != id) return 0;
    if (call.digestBuffer || xl6IrLocalChaCha20(&call))
        return xl6IrLocalCallArgumentsAvailable(module, &call, proof);
    if (!call.alternateSpan && !xl6IrLocalReaderBytesFactory(&call) && !xl6IrLocalFsFileWrite(&call) &&
        call.ownerKind != XL6_IR_TYPE_LOCAL_SIPHASHER && call.ownerKind != XL6_IR_TYPE_LOCAL_XID) return 1;
    /* A boxed or escaping owner can still need the language bytes ABI. */
    if (!xl6IrLocalReadSpanSyncContext(module, call.site->origin)) return 0;
    XL6_IrNodeId receiver = call.site->receiver;
    if (receiver) return xl6IrLocalCallArgumentsAvailable(module, &call, proof) &&
        xl6IrLocalOwnerAvailable(module, receiver, call.ownerKind, proof);
    return xl6IrLocalOwnerReceiverUse(module, call.site->origin, call.ownerKind, proof) ||
        xl6IrLocalOwnerArgumentUse(module, call.site->origin, call.ownerKind, proof) ||
        xl6IrLocalStreamInitializerFor(module, callee->parent, false, NULL, proof) == call.site->origin;
}

static int xl6IrLocalReadSpanLoopUse(const XL6_IrModule* module, const XL6_IrNode* loop, XL6_IrNodeId source)
{
    return loop && loop->kind == XL6_IR_NODE_LOOP && loop->sourceKind == XL6_AST_FOR &&
        xl6IrLocalStreamChild(module, loop, 1) == source &&
        (loop->loopAbi == XL6_IR_LOOP_ABI_BYTES_VALUE || loop->loopAbi == XL6_IR_LOOP_ABI_BYTES_INDEX_VALUE);
}


static int xl6IrLocalReadSpanLoopProducer(const XL6_IrModule* module, const XL6_IrNode* loop,
    XL6_IrNodeId source, const XL6_IrLocalStreamCall* call)
{
    return xl6IrLocalReadSpanLoopUse(module, loop, source) &&
        loop->loopResourceAbi == XL6_IR_LOOP_RESOURCE_BYTES_SNAPSHOT_RELEASE &&
        call->target->returnType == loop->loopResourceType;
}

static bool xl6IrLocalReadSpanConcatUse(const XL6_IrModule* module, XL6_IrNodeId id,
    XL6_IrNodeId** memo, const XL6_IrLocalOwnerProof* proof)
{
    const XL6_IrNode* operand = xl6IrNodeGet(module, id);
    if (!operand || !xl6IrLocalBytesConcat(module, operand->parent)) return false;
    XL6_IrNodeId concat = operand->parent;
    const XL6_IrNode* result = xl6IrNodeGet(module, concat);
    while (xl6IrLocalBytesConcat(module, result->parent)) {
        concat = result->parent;
        result = xl6IrNodeGet(module, concat);
    }
    const XL6_IrNode* consumer = xl6IrNodeGet(module, result->parent);
    if (xl6IrLocalReadSpanScalarUse(module, concat) ||
        xl6IrLocalReadSpanCompareUse(module, concat) ||
        xl6IrLocalReadSpanArgumentUse(module, concat, proof) ||
        xl6IrLocalReadSpanLoopUse(module, consumer, concat)) return true;
    if (!consumer || consumer->kind != XL6_IR_NODE_VALUE_DECL) return false;
    if (!memo) return xl6IrLocalReadSpanInitializerFor(module, result->parent, proof) == concat;
    /* Multiple inputs may reach the same declaration. Cache each proof once
     * per walk, marking in-progress and rejected declarations with a sentinel. */
    if (!*memo) {
        *memo = xrtCalloc(module->nodeCount, sizeof(**memo));
        if (!*memo) return false;
    }
    XL6_IrNodeId* cached = &(*memo)[result->parent - 1];
    if (!*cached) {
        *cached = UINT32_MAX;
        XL6_IrNodeId initializer = xl6IrLocalStreamInitializerFor(module, result->parent, true, memo, proof);
        if (initializer) *cached = initializer;
    }
    return *cached == concat;
}

/* Match the standard reader methods before lowering a private result. */
static bool xl6IrLocalLinesNextMethods(const XL6_IrModule* module, const XL6_IrCallTarget* nextTarget,
    XL6_IrTypeId type, XL6_IrTypeId itemType, XL6_IrLocalStreamCall* advance,
    XL6_IrLocalStreamCall* snapshot, XL6_IrLocalStreamCall* ending)
{
    const XL6_IrNode* nextDecl = xl6IrNodeGet(module, nextTarget->declaration);
    const XL6_IrNode* body = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, nextDecl, 3));
    if (!body || body->kind != XL6_IR_NODE_BLOCK || body->childCount != 2) return false;
    const size_t arity = ending ? 3 : 2;
    const XL6_IrNode* check = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, body, 0));
    const XL6_IrNode* not = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, check, 0));
    const XL6_IrNode* exhausted = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, check, 1));
    const XL6_IrNode* elseif = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, check, 2));
    const XL6_IrNode* other = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, check, 3));
    const XL6_IrNode* eof = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, exhausted, 0));
    const XL6_IrNode* found = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, body, 1));
    const XL6_IrNode* no = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, eof, 0));
    const XL6_IrNode* empty = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, eof, 1));
    const XL6_IrNode* yes = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, found, 0));
    if (!check || check->sourceKind != XL6_AST_IF || check->childCount != 4 ||
        !not || not->sourceKind != XL6_AST_UNARY || not->childCount != 1 || !not->text || strcmp(not->text, "not") ||
        !exhausted || exhausted->childCount != 1 || !elseif || elseif->childCount || !other || other->childCount ||
        !eof || eof->sourceKind != XL6_AST_RETURN || eof->childCount != arity ||
        !found || found->sourceKind != XL6_AST_RETURN || found->childCount != arity ||
        !no || no->sourceKind != XL6_AST_BOOL || !no->text || strcmp(no->text, "false") ||
        !empty || empty->sourceKind != XL6_AST_BYTES || !empty->literalDecoded || empty->literalSize ||
        !yes || yes->sourceKind != XL6_AST_BOOL || !yes->text || strcmp(yes->text, "true") ||
        !xl6IrLocalDirectCall(module, xl6IrLocalStreamChild(module, not, 0), advance) ||
        !xl6IrLocalDirectCall(module, xl6IrLocalStreamChild(module, found, 1), snapshot)) return false;
    const XL6_IrNode* mover = xl6IrNodeGet(module, advance->site->receiver);
    const XL6_IrNode* current = xl6IrNodeGet(module, snapshot->site->receiver);
    if (!mover || !current || mover->kind != XL6_IR_NODE_NAME || current->kind != XL6_IR_NODE_NAME ||
        !mover->text || strcmp(mover->text, "self") || !mover->targetSymbol ||
        current->targetSymbol != mover->targetSymbol || mover->storageType != type || current->storageType != type ||
        advance->site->argumentCount || snapshot->site->argumentCount ||
        advance->target->runtimeBridge != XL6_IR_RUNTIME_BRIDGE_IO_LINES_ADVANCE ||
        snapshot->target->runtimeBridge != XL6_IR_RUNTIME_BRIDGE_IO_LINES_BYTES ||
        !xl6IrRuntimeIoBridgeTargetMatches(module, advance->target) ||
        !xl6IrRuntimeIoBridgeTargetMatches(module, snapshot->target) ||
        advance->target->parameterTypes[0] != type || snapshot->target->parameterTypes[0] != type ||
        snapshot->target->returnType != itemType) return false;
    if (ending) {
        const XL6_IrNode* zero = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, eof, 2));
        if (!zero || zero->sourceKind != XL6_AST_INT || zero->childCount || !zero->text || strcmp(zero->text, "0") ||
            !xl6IrLocalDirectCall(module, xl6IrLocalStreamChild(module, found, 2), ending)) return false;
        const XL6_IrNode* receiver = xl6IrNodeGet(module, ending->site->receiver);
        if (!receiver || receiver->kind != XL6_IR_NODE_NAME || receiver->targetSymbol != mover->targetSymbol ||
            receiver->storageType != type || ending->site->argumentCount ||
            ending->target->runtimeBridge != XL6_IR_RUNTIME_BRIDGE_IO_LINES_ENDING ||
            !xl6IrRuntimeIoBridgeTargetMatches(module, ending->target) || ending->target->parameterTypes[0] != type ||
            zero->storageType != ending->target->returnType) return false;
    }
    advance->ownerKind = snapshot->ownerKind = XL6_IR_TYPE_LOCAL_LINES;
    advance->native = advance->target;
    snapshot->native = snapshot->target;
    return true;
}

/* A loop with a private cursor can borrow its verified identity iterator. */
static const XL6_IrCallTarget* xl6IrLocalLoopSelfIterator(const XL6_IrModule* module,
    const XL6_IrNode* loop, XL6_IrTypeKind kind)
{
    const XL6_IrCallTarget* iterTarget = xl6IrCallTargetGet(module, loop->loopProtocolIterTarget);
    const XL6_IrCallTarget* nextTarget = xl6IrCallTargetGet(module, loop->loopProtocolNextTarget);
    if (!iterTarget || !nextTarget || iterTarget->kind != XL6_IR_CALL_TARGET_INTERNAL ||
        nextTarget->kind != XL6_IR_CALL_TARGET_INTERNAL || iterTarget->parameterCount != 1 ||
        nextTarget->parameterCount != 1 || !iterTarget->parameterTypes || !nextTarget->parameterTypes ||
        !iterTarget->parameterAbis || !nextTarget->parameterAbis ||
        iterTarget->parameterAbis[0] != XL6_IR_PARAMETER_ABI_BORROW ||
        nextTarget->parameterAbis[0] != XL6_IR_PARAMETER_ABI_BORROW) return NULL;
    XL6_IrTypeId type = loop->loopProtocolIteratorType;
    if (xl6IrLocalStreamClass(module, type) != kind ||
        type != loop->loopProtocolIteratorReceiverType || type != loop->loopProtocolIterableReceiverType ||
        type != iterTarget->parameterTypes[0] || type != nextTarget->parameterTypes[0] ||
        type != iterTarget->returnType || nextTarget->returnType != loop->loopProtocolNextResultType) return NULL;
    const XL6_IrNode* iterDecl = xl6IrNodeGet(module, iterTarget->declaration);
    const XL6_IrNode* self = xl6IrNodeGet(module, xl6IrLocalSingleReturn(module, iterDecl));
    return self && self->kind == XL6_IR_NODE_NAME && self->targetSymbol && self->text &&
        !strcmp(self->text, "self") && self->storageType == type &&
        xl6IrBuildEnclosingClass(module, iterTarget->declaration) ==
            xl6IrBuildEnclosingClass(module, nextTarget->declaration) ? nextTarget : NULL;
}

static bool xl6IrLocalLinesLoopMethods(const XL6_IrModule* module, const XL6_IrNode* loop,
    XL6_IrLocalStreamCall* advance, XL6_IrLocalStreamCall* snapshot)
{
    const XL6_IrCallTarget* next = xl6IrLocalLoopSelfIterator(module, loop, XL6_IR_TYPE_LOCAL_LINES);
    return next && xl6IrLocalLinesNextMethods(module, next, loop->loopProtocolIteratorType,
        loop->loopProtocolItemType, advance, snapshot, NULL);
}

static bool xl6IrLocalBindingUses(const XL6_IrModule*, XL6_IrNodeId, XL6_IrNodeId, XL6_IrNodeId,
    XL6_IrTypeKind, XL6_IrNodeId**, const XL6_IrLocalOwnerProof*);

static XL6_IrNodeId xl6IrLocalLoopBinding(const XL6_IrModule* module, const XL6_IrNode* loop,
    XL6_IrTypeKind kind)
{
    if (!loop || loop->kind != XL6_IR_NODE_LOOP || loop->sourceKind != XL6_AST_FOR || loop->childCount != 3 ||
        (loop->loopAbi != XL6_IR_LOOP_ABI_PROTOCOL_ITERATOR_VALUE &&
         loop->loopAbi != XL6_IR_LOOP_ABI_PROTOCOL_ITERATOR_INDEX_VALUE) ||
        loop->loopResourceAbi != XL6_IR_LOOP_RESOURCE_PROTOCOL_ITERATOR_RELEASE ||
        loop->loopItemAbi != XL6_IR_LOOP_ITEM_PROTOCOL_PRODUCT_TAKE ||
        loop->loopItemLifetimeAbi != XL6_IR_LOOP_TARGET_LIFETIME_OWNED_ITERATION_RELEASE) return 0;
    XL6_IrNodeId source = xl6IrLocalStreamChild(module, loop, 1);
    const XL6_IrNode* iterable = xl6IrNodeGet(module, source);
    if (!iterable || iterable->storageType != loop->loopProtocolIterableReceiverType ||
        !xl6IrLocalReadSpanSyncContext(module, source)) return 0;
    const XL6_IrNode* targets = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, loop, 0));
    const size_t ordinal = loop->loopAbi == XL6_IR_LOOP_ABI_PROTOCOL_ITERATOR_INDEX_VALUE;
    XL6_IrNodeId item = xl6IrLocalStreamChild(module, targets, ordinal);
    const XL6_IrNode* binding = xl6IrNodeGet(module, item);
    if (!targets || targets->childCount != ordinal + 1 || !binding || binding->kind != XL6_IR_NODE_NAME ||
        !binding->symbol || binding->storageType != loop->loopProtocolItemType ||
        xl6IrLocalStreamClass(module, iterable->storageType) != kind) return 0;
    return item;
}

static XL6_IrNodeId xl6IrLocalLinesLoopBinding(const XL6_IrModule* module, const XL6_IrNode* loop)
{
    return xl6IrLocalLoopBinding(module, loop, XL6_IR_TYPE_LOCAL_LINES);
}

/* The native iteration is equivalent only for this exact next protocol:
 * run one advance, return false/null at EOF, otherwise build one item. */
static bool xl6IrLocalLoopNextPair(const XL6_IrModule* module, const XL6_IrCallTarget* next,
    XL6_IrNodeId* advance, XL6_IrNodeId* snapshot)
{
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
    *advance = xl6IrLocalStreamChild(module, not, 0);
    *snapshot = xl6IrLocalStreamChild(module, found, 1);
    return true;
}

static bool xl6IrLocalLoopNullComparison(const XL6_IrModule* module, const XL6_IrNode* test,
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

#include "src/ir/xl6_ir_local_path.c"

static XL6_IrTypeId xl6IrLocalFsDirItemType(const XL6_IrModule* module, XL6_IrTypeId id)
{
    const XL6_IrType* optional = xl6IrTypeGet(&module->types, id);
    return optional && optional->kind == XL6_IR_TYPE_NULLABLE && optional->params &&
        optional->paramCount == 1 && optional->cAbi == XL6_IR_C_ABI_RUNTIME_XVALUE_PTR &&
        optional->nullAbi == XL6_IR_NULL_ABI_XVALUE_SENTINEL &&
        xl6IrLocalStreamClass(module, optional->params[0]) == XL6_IR_TYPE_LOCAL_FS_INFO ?
        optional->params[0] : XL6_IR_TYPE_INVALID;
}

static bool xl6IrLocalFsDirLoopMethods(const XL6_IrModule* module, const XL6_IrNode* loop,
    XL6_IrLocalStreamCall* advance, XL6_IrLocalStreamCall* snapshot)
{
    const XL6_IrCallTarget* next = xl6IrLocalLoopSelfIterator(module, loop, XL6_IR_TYPE_LOCAL_FS_DIR);
    const XL6_IrTypeId item = xl6IrLocalFsDirItemType(module, loop->loopProtocolItemType);
    XL6_IrNodeId advanceId, snapshotId;
    if (!next || !item || !xl6IrLocalLoopNextPair(module, next, &advanceId, &snapshotId) ||
        !xl6IrLocalStreamCallGet(module, advanceId, advance) ||
        !xl6IrLocalStreamCallGet(module, snapshotId, snapshot) ||
        advance->ownerKind != XL6_IR_TYPE_LOCAL_FS_DIR || snapshot->ownerKind != XL6_IR_TYPE_LOCAL_FS_DIR ||
        advance->native->runtimeBridge != XL6_IR_RUNTIME_BRIDGE_FS_DIR_ADVANCE ||
        snapshot->native->runtimeBridge != XL6_IR_RUNTIME_BRIDGE_FS_INFO_DIRECTORY ||
        advance->site->argumentCount || snapshot->site->argumentCount ||
        advance->native->returnType != xl6IrFindCanonicalBoolType(module) ||
        snapshot->native->returnType != item || snapshot->resultOwnerKind != XL6_IR_TYPE_LOCAL_FS_INFO)
        return false;
    const XL6_IrNode* cursor = xl6IrNodeGet(module, advance->site->receiver);
    const XL6_IrNode* current = xl6IrNodeGet(module, snapshot->site->receiver);
    return cursor && current && cursor->kind == XL6_IR_NODE_NAME && current->kind == XL6_IR_NODE_NAME &&
        cursor->targetSymbol && cursor->targetSymbol == current->targetSymbol &&
        cursor->text && !strcmp(cursor->text, "self") &&
        cursor->storageType == loop->loopProtocolIteratorType && current->storageType == cursor->storageType;
}

static bool xl6IrLocalFsDirItemUses(const XL6_IrModule*, XL6_IrNodeId, XL6_IrNodeId, XL6_SymbolId);

XL6_IrNodeId xl6IrLocalFsDirLoopItem(const XL6_IrModule* module, const XL6_IrNode* loop)
{
    const XL6_IrNodeId item = xl6IrLocalLoopBinding(module, loop, XL6_IR_TYPE_LOCAL_FS_DIR);
    XL6_IrLocalStreamCall advance, snapshot;
    if (!item || !xl6IrLocalFsDirLoopMethods(module, loop, &advance, &snapshot)) return 0;
    const XL6_IrNode* binding = xl6IrNodeGet(module, item);
    for (size_t i = 0; i < module->closureCaptureCount; ++i)
        if (module->closureCaptures[i].sourceSymbol == binding->symbol) return 0;
    return xl6IrLocalFsDirItemUses(module, xl6IrLocalStreamChild(module, loop, 2),
        xl6IrCleanupEnclosingCallable(module, item), binding->symbol) ? item : 0;
}

XL6_IrNodeId xl6IrLocalFsDirLoopItemStorage(const XL6_IrModule* module, const XL6_IrStorage* storage)
{
    if (!storage || storage->kind != XL6_IR_STORAGE_LOCAL || storage->cellType ||
        xl6IrLocalStreamType(&module->types, storage->type) != XL6_IR_TYPE_LOCAL_FS_INFO) return 0;
    const XL6_IrNode* name = xl6IrNodeGet(module, storage->declaration);
    const XL6_IrNode* targets = name ? xl6IrNodeGet(module, name->parent) : NULL;
    const XL6_IrNode* loop = targets ? xl6IrNodeGet(module, targets->parent) : NULL;
    return name && name->symbol == storage->symbol &&
        xl6IrLocalLoopBinding(module, loop, XL6_IR_TYPE_LOCAL_FS_DIR) == storage->declaration &&
        xl6IrLocalFsDirItemType(module, name->storageType) ? targets->parent : 0;
}

/* Only the selected name can alias an existing span. Never follow a
 * coalesce fallback, a conversion, or a binding visible across modules. */
static XL6_IrNodeId xl6IrLocalReadSpanAliasInput(const XL6_IrModule* module, XL6_IrNodeId id)
{
    const XL6_IrNode* decl = xl6IrNodeGet(module, id);
    if (!decl || decl->kind != XL6_IR_NODE_VALUE_DECL || !decl->symbol ||
        (decl->sourceKind != XL6_AST_VAR_DECL && decl->sourceKind != XL6_AST_CONST_DECL) ||
        decl->compiledPackageLink || (decl->flags & XL6_AST_FLAG_PUBLIC)) return 0;
    const XL6_IrType* type = xl6IrTypeGet(&module->types, decl->storageType);
    if (!type || type->cAbi != XL6_IR_C_ABI_MANAGED_BYTES) return 0;
    const XL6_IrValueInitializer* init = xl6IrValueInitializerGet(module, id);
    if (!init || init->type != decl->storageType || init->abi != XL6_IR_INITIALIZER_EXPLICIT ||
        init->errorAbi != XL6_IR_ERROR_ABI_NO_RAISE || init->runtimeOp != XL6_IR_RUNTIME_NONE ||
        init->scalarConversionAbi != XL6_IR_SCALAR_CONVERSION_INVALID) return 0;
    const XL6_IrNode* expr = xl6IrNodeGet(module, init->expression);
    const XL6_IrNodeId left = xl6IrLocalBytesCoalesceInput(module, expr);
    const XL6_IrNodeId input = left ? left : init->expression;
    const XL6_IrNode* name = xl6IrNodeGet(module, input);
    if (!name || name->kind != XL6_IR_NODE_NAME || name->sourceKind != XL6_AST_NAME ||
        !name->targetSymbol || name->childCount || name->implicitNameAbi) return 0;
    const XL6_IrTypeId element = xl6IrLocalOptionalBytesElement(module, decl->storageType);
    const XL6_IrTypeId bytes = element ? element : decl->storageType;
    return name->storageType == bytes || xl6IrLocalOptionalBytesElement(module, name->storageType) == bytes ?
        input : 0;
}

/* The root's use proof covers the entire chain. An alias has no physical
 * slot. Stop at the first real slot, including an ordinary managed one. */
static const XL6_IrStorage* xl6IrLocalReadSpanOwner(const XL6_IrModule* module, const XL6_IrNode* name)
{
    for (size_t n = 0; name && name->targetSymbol && n < module->nodeCount; ++n) {
        const XL6_IrStorage* slot = xl6IrStorageGet(module, name->targetSymbol);
        if (slot) {
            const XL6_IrNode* root = xl6IrNodeGet(module, slot->declaration);
            if (root && root->kind == XL6_IR_NODE_NAME) {
                /* A destructured binding may have no type on the target
                 * itself. Check the typed use and the exact line source. */
                const XL6_IrType* type = xl6IrTypeGet(&module->types, name->storageType);
                return type && type->kind == XL6_IR_TYPE_BUILTIN && type->cAbi == XL6_IR_C_ABI_MANAGED_BYTES &&
                    (xl6IrLocalLinesLoopItemStorage(module, slot) || xl6IrLocalLinesNextItemStorage(module, slot)) ?
                    slot : NULL;
            }
            return root && root->kind == XL6_IR_NODE_VALUE_DECL &&
                xl6IrLocalReadSpanStorageInitializer(module, slot) ? slot : NULL;
        }
        const XL6_IrNode* decl = xl6IrSymbolNodeGet(module, name->targetSymbol);
        if (!decl || decl->symbol != name->targetSymbol) break;
        name = xl6IrNodeGet(module, xl6IrLocalReadSpanAliasInput(module, (XL6_IrNodeId)(decl - module->nodes + 1)));
    }
    return NULL;
}

bool xl6IrLocalReadSpanAlias(const XL6_IrModule* module, XL6_IrNodeId id)
{
    const XL6_IrNodeId input = xl6IrLocalReadSpanAliasInput(module, id);
    return input && xl6IrLocalReadSpanOwner(module, xl6IrNodeGet(module, input));
}

/* A proven private span initialized from ordinary bytes is present even
 * when its data pointer is NULL. A safe getter also needs its loop proof. */
static const XL6_IrStorage* xl6IrLocalPresentBytesStorage(const XL6_IrModule* module, const XL6_IrNode* name)
{
    if (!name || name->kind != XL6_IR_NODE_NAME) return NULL;
    const XL6_IrTypeId element = xl6IrLocalOptionalBytesElement(module, name->storageType);
    if (!element) return NULL;
    const XL6_IrStorage* slot = xl6IrLocalReadSpanOwner(module, name);
    /* A line is ordinary bytes, including the empty result at EOF. */
    const XL6_IrNode* root = slot ? xl6IrNodeGet(module, slot->declaration) : NULL;
    if (root && root->kind == XL6_IR_NODE_NAME) return slot;
    const XL6_IrNodeId init = xl6IrLocalReadSpanStorageInitializer(module, slot);
    const XL6_IrNode* source = xl6IrNodeGet(module, init);
    if (!source) return NULL;
    if (source->storageType == element) return slot;
    XL6_IrLocalStreamCall call;
    if (slot->kind != XL6_IR_STORAGE_LOCAL || !xl6IrLocalFsDirSafeGetter(module, init, true, &call) ||
        call.site->resultType != name->storageType) return NULL;
    const XL6_IrNode* receiver = xl6IrNodeGet(module, call.site->receiver);
    return xl6IrLocalFsDirLoopItemStorage(module, xl6IrStorageGet(module, receiver->targetSymbol)) ? slot : NULL;
}

bool xl6IrLocalStreamNonNullTest(const XL6_IrModule* module, const XL6_IrNode* test)
{
    for (size_t i = 0; i < 2; ++i) {
        const XL6_IrNodeId id = xl6IrLocalStreamChild(module, test, i);
        const XL6_IrNode* name = xl6IrNodeGet(module, id);
        if (name && name->kind == XL6_IR_NODE_NAME && xl6IrLocalLoopNullComparison(module, test, id) &&
            (xl6IrLocalFsDirLoopItemStorage(module, xl6IrStorageGet(module, name->targetSymbol)) ||
             xl6IrLocalPresentBytesStorage(module, name))) return true;
    }
    return false;
}

/* A checked unwrap of the current entry is a borrow when the directory
 * protocol proof has already established that the exact item is present. */
static XL6_IrNodeId xl6IrLocalFsDirCastName(const XL6_IrModule* module, XL6_IrNodeId id)
{
    const XL6_IrNode* cast = xl6IrNodeGet(module, id);
    if (!cast || cast->sourceKind != XL6_AST_TYPE_AS || cast->childCount != 2 ||
        cast->castAbi != XL6_IR_CAST_NULLABLE_NOMINAL_TO_NOMINAL_CHECKED) return 0;
    const XL6_IrNodeId input = xl6IrLocalStreamChild(module, cast, 0);
    const XL6_IrNode* name = xl6IrNodeGet(module, input);
    return name && name->kind == XL6_IR_NODE_NAME &&
        xl6IrLocalFsDirItemType(module, name->storageType) == cast->storageType ? input : 0;
}

const XL6_IrStorage* xl6IrLocalFsDirCastReceiver(const XL6_IrModule* module, XL6_IrNodeId id)
{
    const XL6_IrNode* name = xl6IrNodeGet(module, xl6IrLocalFsDirCastName(module, id));
    const XL6_IrStorage* storage = name ? xl6IrStorageGet(module, name->targetSymbol) : NULL;
    return xl6IrLocalFsDirLoopItemStorage(module, storage) ? storage : NULL;
}

static bool xl6IrLocalFsDirItemUses(const XL6_IrModule* module, XL6_IrNodeId id,
    XL6_IrNodeId owner, XL6_SymbolId symbol)
{
    const XL6_IrNode* node = xl6IrNodeGet(module, id);
    if (!node) return false;
    if (node->targetSymbol == symbol || node->symbol == symbol) {
        const XL6_IrNode* parent = xl6IrNodeGet(module, node->parent);
        if (node->kind != XL6_IR_NODE_NAME || node->targetSymbol != symbol ||
            !xl6IrLocalOwnerUseScope(module, id, owner)) return false;
        const XL6_IrNodeId receiver = xl6IrLocalFsDirCastName(module, node->parent) == id ? node->parent : id;
        if (!xl6IrLocalLoopNullComparison(module, parent, id) &&
            !xl6IrLocalOwnerReceiverUse(module, receiver, XL6_IR_TYPE_LOCAL_FS_INFO, NULL)) return false;
    }
    for (size_t i = 0; i < node->childCount; ++i)
        if (!xl6IrLocalFsDirItemUses(module, xl6IrLocalStreamChild(module, node, i), owner, symbol))
            return false;
    return true;
}

/* A line may be written back to the Buffer that supplied its reader.
 * Carry the current proof through line bindings so this cycle closes
 * at the original owner and any escaping use rejects the whole group. */
static XL6_IrNodeId xl6IrLocalLinesLoopItemFor(const XL6_IrModule* module, const XL6_IrNode* loop,
    const XL6_IrLocalOwnerProof* proof)
{
    XL6_IrNodeId item = xl6IrLocalLinesLoopBinding(module, loop);
    if (!item) return 0;
    XL6_IrLocalStreamCall advance, snapshot;
    if (!xl6IrLocalLinesLoopMethods(module, loop, &advance, &snapshot)) return 0;
    return xl6IrLocalBindingUses(module, xl6IrLocalStreamChild(module, loop, 2),
        item, 0, XL6_IR_TYPE_INVALID, NULL, proof) ? item : 0;
}

XL6_IrNodeId xl6IrLocalLinesLoopItem(const XL6_IrModule* module, const XL6_IrNode* loop)
{
    return xl6IrLocalLinesLoopItemFor(module, loop, NULL);
}

/* The original tuple type describes the source. The physical bytes carrier
 * can change only for the second binding of a private declaration. */
static XL6_IrNodeId xl6IrLocalLinesNextBinding(const XL6_IrModule* module, XL6_IrNodeId origin)
{
    const XL6_IrNode* source = xl6IrNodeGet(module, origin);
    const XL6_IrNode* decl = source ? xl6IrNodeGet(module, source->parent) : NULL;
    if (!decl || decl->sourceKind != XL6_AST_MULTI_VAR_DECL || decl->childCount != 2 ||
        xl6IrLocalStreamChild(module, decl, 1) != origin || decl->storageType != source->storageType ||
        decl->compiledPackageLink || (decl->flags & XL6_AST_FLAG_PUBLIC) ||
        !xl6IrLocalReadSpanSyncContext(module, origin)) return 0;
    const XL6_IrType* product = xl6IrTypeGet(&module->types, decl->storageType);
    if (!product || product->kind != XL6_IR_TYPE_TUPLE || product->cAbi != XL6_IR_C_ABI_PRODUCT ||
        product->paramCount != 3 || !product->params) return 0;
    const XL6_IrType* payload = xl6IrTypeGet(&module->types, product->params[1]);
    const XL6_IrNode* names = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, decl, 0));
    if (!payload || payload->cAbi != XL6_IR_C_ABI_MANAGED_BYTES || !names || names->kind != XL6_IR_NODE_LIST ||
        names->childCount != 3) return 0;
    for (size_t i = 0; i < names->childCount; ++i) {
        const XL6_IrNode* name = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, names, i));
        if (!name || name->kind != XL6_IR_NODE_NAME ||
            (!name->symbol && (!name->text || strcmp(name->text, "_"))) ||
            (name->storageType && name->storageType != product->params[i])) return 0;
    }
    return xl6IrLocalStreamChild(module, names, 1);
}

static XL6_IrNodeId xl6IrLocalLinesNextTarget(const XL6_IrModule* module, XL6_IrNodeId origin, XL6_IrLocalStreamCall* call)
{
    if (!xl6IrLocalDirectCall(module, origin, call) || !call->site->receiver || call->site->argumentCount ||
        call->target->kind != XL6_IR_CALL_TARGET_INTERNAL || call->target->parameterCount != 1 ||
        !call->target->parameterTypes || !call->target->parameterAbis ||
        call->target->parameterAbis[0] != XL6_IR_PARAMETER_ABI_BORROW ||
        call->target->returnType != call->site->resultType) return 0;
    XL6_IrTypeId type = call->target->parameterTypes[0];
    if (xl6IrLocalStreamClass(module, type) != XL6_IR_TYPE_LOCAL_LINES) return 0;
    XL6_IrNodeId id = xl6IrLocalLinesNextBinding(module, origin);
    if (!id) return 0;
    const XL6_IrType* product = xl6IrTypeGet(&module->types, call->site->resultType);
    XL6_IrLocalStreamCall advance, snapshot, ending;
    if (!xl6IrLocalLinesNextMethods(module, call->target, type, product->params[1], &advance, &snapshot, &ending) ||
        advance.native->returnType != product->params[0] || ending.target->returnType != product->params[2]) return 0;
    call->native = advance.native;
    call->ownerKind = XL6_IR_TYPE_LOCAL_LINES;
    return id;
}

static bool xl6IrLocalLinesNextCallFor(const XL6_IrModule* module, XL6_IrNodeId origin,
    XL6_IrLocalStreamCall* call, const XL6_IrLocalOwnerProof* proof)
{
    XL6_IrNodeId id = xl6IrLocalLinesNextTarget(module, origin, call);
    if (!id) return false;
    const XL6_IrNode* binding = xl6IrNodeGet(module, id);
    const XL6_IrNode* site = xl6IrNodeGet(module, origin);
    XL6_IrNodeId function = xl6IrCleanupEnclosingCallable(module, origin);
    return !binding->symbol || xl6IrLocalBindingUses(module, function, id, site->parent,
        XL6_IR_TYPE_INVALID, NULL, proof);
}

bool xl6IrLocalLinesNextCall(const XL6_IrModule* module, XL6_IrNodeId origin, XL6_IrLocalStreamCall* call)
{
    return xl6IrLocalLinesNextCallFor(module, origin, call, NULL);
}

static bool xl6IrLocalXidSyntaxUse(const XL6_IrModule* module, XL6_IrNodeId operand,
    const XL6_IrLocalOwnerProof* proof)
{
    const XL6_IrNode* cursor = xl6IrNodeGet(module, operand);
    for (unsigned depth = 0; cursor && depth < 3; ++depth) {
        const XL6_IrNodeId origin = cursor->parent;
        XL6_IrNodeId inputs[2];
        const XL6_IrLocalXidSyntax syntax = xl6IrLocalXidSyntaxGet(module, origin, inputs);
        if (syntax == XL6_IR_LOCAL_XID_SYNTAX_TEXT && inputs[0] == operand) return true;
        if (syntax == XL6_IR_LOCAL_XID_SYNTAX_NOT_EQUAL && (inputs[0] == operand || inputs[1] == operand))
            return xl6IrLocalOwnerAvailable(module, inputs[inputs[0] == operand ? 1 : 0], XL6_IR_TYPE_LOCAL_XID, proof);
        cursor = xl6IrNodeGet(module, origin);
    }
    const XL6_IrNode* source = xl6IrNodeGet(module, operand);
    XL6_IrLocalStreamCall call;
    if (!source || !xl6IrLocalStreamCallGet(module, source->parent, &call) ||
        call.ownerKind != XL6_IR_TYPE_LOCAL_XID || !call.site->receiver ||
        call.native->runtimeBridge != XL6_IR_RUNTIME_BRIDGE_XID_EQUAL) return false;
    if (call.site->receiver == operand) return xl6IrLocalCallArgumentsAvailable(module, &call, proof);
    return call.ownerArguments[1].origin == operand &&
        xl6IrLocalOwnerAvailable(module, call.site->receiver, XL6_IR_TYPE_LOCAL_XID, proof);
}

static bool xl6IrLocalPodExpressionUse(const XL6_IrModule* module, XL6_IrNodeId operand,
    XL6_IrNodeId origin, const XL6_IrLocalOwnerProof* proof)
{
    XL6_IrNodeId inputs[2];
    XL6_IrTypeKind kinds[2];
    const XL6_IrTypeKind kind = xl6IrLocalPodExpressionKind(module, origin, inputs, kinds);
    if (!kind || (inputs[0] != operand && inputs[1] != operand) ||
        xl6IrLocalPodExpressionAvailable(module, origin, proof) != kind) return false;
    const XL6_IrNode* expression = xl6IrNodeGet(module, origin);
    if (expression->kind == XL6_IR_NODE_VALUE_DECL)
        return xl6IrLocalStreamInitializerFor(module, origin, false, NULL, proof) == origin;
    return xl6IrLocalOwnerReceiverUse(module, origin, kind, proof) ||
        xl6IrLocalOwnerArgumentUse(module, origin, kind, proof) ||
        xl6IrLocalStreamInitializerFor(module, expression->parent, false, NULL, proof) == origin;
}

static int xl6IrLocalOwnerReceiverUse(const XL6_IrModule* module, XL6_IrNodeId receiver, XL6_IrTypeKind kind,
    const XL6_IrLocalOwnerProof* proof)
{
    const XL6_IrNode* node = xl6IrNodeGet(module, receiver);
    const XL6_IrNode* parent = node ? xl6IrNodeGet(module, node->parent) : NULL;
    if (kind == XL6_IR_TYPE_LOCAL_LINES && xl6IrLocalStreamChild(module, parent, 1) == receiver &&
        xl6IrLocalLinesLoopItemFor(module, parent, proof)) return 1;
    if (kind == XL6_IR_TYPE_LOCAL_PATH_ITERATOR && xl6IrLocalStreamChild(module, parent, 1) == receiver &&
        xl6IrLocalPathLoopItem(module, parent)) return 1;
    if (kind == XL6_IR_TYPE_LOCAL_FS_DIR && xl6IrLocalStreamChild(module, parent, 1) == receiver &&
        xl6IrLocalFsDirLoopItem(module, parent)) return 1;
    if (xl6IrLocalOwnerIsPod(kind) && parent && (parent->kind == XL6_IR_NODE_BINARY || parent->kind == XL6_IR_NODE_VALUE_DECL ||
                   parent->kind == XL6_IR_NODE_CONDITIONAL) &&
        xl6IrLocalPodExpressionUse(module, receiver, node->parent, proof)) return 1;
    if (kind == XL6_IR_TYPE_LOCAL_XID_OPTIONAL) {
        XL6_IrNodeId inputs[2];
        const XL6_IrLocalXidSyntax syntax = xl6IrLocalXidSyntaxGet(module, node ? node->parent : 0, inputs);
        if ((syntax == XL6_IR_LOCAL_XID_SYNTAX_IS_NULL || syntax == XL6_IR_LOCAL_XID_SYNTAX_IS_PRESENT) &&
            inputs[0] == receiver) return 1;
        if (xl6IrLocalXidSyntaxIsOptionalCompare(syntax) && (inputs[0] == receiver || inputs[1] == receiver))
            return xl6IrLocalOwnerAvailable(module, inputs[inputs[0] == receiver ? 1 : 0], kind, proof);
        if (!xl6IrLocalXidRefinedName(module, receiver)) return 0;
        kind = XL6_IR_TYPE_LOCAL_XID;
    }
    if (kind == XL6_IR_TYPE_LOCAL_XID && xl6IrLocalXidSyntaxUse(module, receiver, proof)) return 1;
    const bool listIndex = (kind == XL6_IR_TYPE_LOCAL_NET_ADDRESS_LIST ||
        kind == XL6_IR_TYPE_LOCAL_NET_INTERFACE_LIST) && parent && parent->kind == XL6_IR_NODE_INDEX;
    if (!parent || (!listIndex && parent->kind != XL6_IR_NODE_MEMBER &&
            (kind != XL6_IR_TYPE_LOCAL_BUFFER || parent->kind != XL6_IR_NODE_INDEX)) ||
        xl6IrLocalStreamChild(module, parent, 0) != receiver) return 0;
    XL6_IrLocalStreamCall call;
    const bool direct = xl6IrLocalOwnerIsLeaf(kind) && xl6IrLocalStreamCallGet(module, node->parent, &call) &&
        call.ownerKind == kind && call.site->receiver == receiver;
    if (direct && !xl6IrLocalOwnerSnapshot(&call) && !xl6IrLocalOwnerTransform(&call)) return 1;
    XL6_IrNodeId origin = listIndex || direct ? node->parent : parent->parent;
    if (kind == XL6_IR_TYPE_LOCAL_REGEX &&
        (xl6IrLocalRegexPresenceCall(module, origin, &call) || xl6IrLocalRegexOffsetsCall(module, origin, &call)) &&
        call.site->receiver == receiver) return 1;
    if (kind == XL6_IR_TYPE_LOCAL_LINES && xl6IrLocalLinesNextCallFor(module, origin, &call, proof) &&
        call.site->receiver == receiver) return 1;
    if (!xl6IrLocalStreamCallGet(module, origin, &call) ||
        call.ownerKind != kind || call.site->receiver != receiver) return 0;
    if (!xl6IrLocalCallArgumentsAvailable(module, &call, proof)) return 0;
    if (xl6IrLocalOwnerTransform(&call)) {
        const XL6_IrNode* producer = xl6IrNodeGet(module, origin);
        const XL6_IrTypeKind output = xl6IrLocalOwnerResultKind(&call);
        return xl6IrLocalOwnerReceiverUse(module, origin, output, proof) ||
            xl6IrLocalOwnerArgumentUse(module, origin, output, proof) ||
            (producer && xl6IrLocalStreamInitializerFor(module, producer->parent, false, NULL, proof) == origin);
    }
    if (!xl6IrLocalOwnerSnapshot(&call)) return 1;

    /* The snapshot must have a separate, private owner wherever it is read. */
    const XL6_IrNode* snapshot = xl6IrNodeGet(module, origin);
    const XL6_IrNode* consumer = snapshot ? xl6IrNodeGet(module, snapshot->parent) : NULL;
    if (call.site->receiverGate == XL6_IR_CALL_RECEIVER_NULLABLE_GETTER &&
        xl6IrLocalFsDirBytesPresence(module, consumer) == origin) return 1;
    return consumer && (xl6IrLocalReadSpanScalarUse(module, origin) ||
        xl6IrLocalReadSpanDiscardUse(module, origin) ||
        xl6IrLocalReadSpanArgumentUse(module, origin, proof) ||
        xl6IrLocalReadSpanCompareUse(module, origin) ||
        xl6IrLocalReadSpanConcatUse(module, origin, NULL, proof) ||
        xl6IrLocalReadSpanLoopProducer(module, consumer, origin, &call) ||
        xl6IrLocalReadSpanInitializerFor(module, snapshot->parent, proof) == origin);
}

static bool xl6IrLocalOwnerArgumentUse(const XL6_IrModule* module, XL6_IrNodeId argument, XL6_IrTypeKind kind,
    const XL6_IrLocalOwnerProof* proof)
{
    if (kind == XL6_IR_TYPE_LOCAL_XID_OPTIONAL && xl6IrLocalXidRefinedName(module, argument))
        kind = XL6_IR_TYPE_LOCAL_XID;
    const XL6_IrNode* value = xl6IrNodeGet(module, argument);
    const XL6_IrNode* arg = value ? xl6IrNodeGet(module, value->parent) : NULL;
    const XL6_IrNode* args = arg ? xl6IrNodeGet(module, arg->parent) : NULL;
    if (!arg || (arg->sourceKind != XL6_AST_ARG && arg->sourceKind != XL6_AST_NAMED_ARG) || !args) return false;
    XL6_IrNodeId origin = args->parent;
    XL6_IrLocalStreamCall call;
    if (!xl6IrLocalStreamCallGet(module, origin, &call)) return false;
    bool found = false;
    for (size_t p = 0; p < call.native->parameterCount && p < XL6_IR_LOCAL_OWNER_PARAMETER_LIMIT; ++p)
        if (call.ownerArguments[p].origin == argument && call.ownerArguments[p].kind == kind) found = true;
    if (!found) return false;
    if (call.hash.symbol || xl6IrLocalChaCha20(&call)) return xl6IrLocalCallArgumentsAvailable(module, &call, proof);
    if (call.binaryOutput) {
        const XL6_IrNode* producer = xl6IrNodeGet(module, origin);
        const XL6_IrNode* consumer = producer ? xl6IrNodeGet(module, producer->parent) : NULL;
        return consumer && xl6IrLocalReadSpanSyncContext(module, origin) &&
            (xl6IrLocalReadSpanDiscardUse(module, origin) || xl6IrLocalReadSpanScalarUse(module, origin) ||
             xl6IrLocalReadSpanArgumentUse(module, origin, proof) ||
             xl6IrLocalReadSpanCompareUse(module, origin) || xl6IrLocalReadSpanConcatUse(module, origin, NULL, proof) ||
             xl6IrLocalReadSpanLoopProducer(module, consumer, origin, &call) ||
             xl6IrLocalReadSpanInitializerFor(module, producer->parent, proof) == origin);
    }
    if (xl6IrLocalReceiverlessOwnerCall(&call))
        return xl6IrLocalReadSpanSyncContext(module, origin) && xl6IrLocalCallArgumentsAvailable(module, &call, proof);
    if (call.site->receiver)
        return xl6IrLocalReadSpanSyncContext(module, origin) &&
            xl6IrLocalOwnerAvailable(module, call.site->receiver, call.ownerKind, proof);
    if (xl6IrLocalOwnerReceiverUse(module, origin, call.ownerKind, proof) ||
        xl6IrLocalOwnerArgumentUse(module, origin, call.ownerKind, proof)) return true;
    const XL6_IrNode* consumer = xl6IrNodeGet(module, origin);
    return consumer && xl6IrLocalStreamInitializerFor(module, consumer->parent, false, NULL, proof) == origin;
}

bool xl6IrLocalOwnerArgumentAvailable(const XL6_IrModule* module, const XL6_IrLocalStreamCall* call)
{
    return xl6IrLocalCallArgumentsAvailable(module, call, NULL);
}

typedef struct XL6_IrLocalSpanAliases {
    XL6_IrNodeId* items;
    size_t count, capacity;
} XL6_IrLocalSpanAliases;

static int xl6IrLocalStreamUses(const XL6_IrModule* module, XL6_IrNodeId id, XL6_IrNodeId binding,
    XL6_IrNodeId declaration, XL6_IrNodeId owner, XL6_SymbolId symbol, XL6_IrTypeKind kind, XL6_IrNodeId** memo,
    const XL6_IrLocalOwnerProof* proof, XL6_IrLocalSpanAliases* aliases)
{
    const XL6_IrNode* node = xl6IrNodeGet(module, id);
    if (!node) return 0;
    if (id != binding && (node->symbol == symbol || node->targetSymbol == symbol)) {
        const XL6_IrNode* parent = xl6IrNodeGet(module, node->parent);
        if (node->kind != XL6_IR_NODE_NAME || node->targetSymbol != symbol ||
            !(declaration ? xl6IrLocalOwnerBindingAccess(module, id, declaration, owner) :
              xl6IrLocalOwnerUseScope(module, id, owner))) return 0;
        if (kind == XL6_IR_TYPE_INVALID) {
            XL6_IrNodeId read = id;
            const XL6_IrType* type = xl6IrTypeGet(&module->types, node->storageType);
            const bool selected = xl6IrLocalBytesCoalesceInput(module, parent) == id;
            const XL6_IrNodeId alias = selected ? parent->parent : node->parent;
            if (xl6IrLocalReadSpanAliasInput(module, alias) == id) {
                if (aliases->count >= module->nodeCount || !xl6IrGrow((void**)&aliases->items,
                        &aliases->capacity, aliases->count, sizeof(*aliases->items))) return 0;
                aliases->items[aliases->count++] = alias;
                return 1;
            }
            /* Check the consumer of the selected bytes, never the fallback. */
            if (type && type->kind == XL6_IR_TYPE_NULLABLE) {
                if (xl6IrLocalLoopNullComparison(module, parent, id)) return !node->childCount;
                if (selected) {
                    read = node->parent;
                    parent = xl6IrNodeGet(module, parent->parent);
                } else if (!type->params || type->paramCount != 1 || node->type != type->params[0]) return 0;
            }
            if (!xl6IrLocalReadSpanScalarUse(module, read) && !xl6IrLocalReadSpanLoopUse(module, parent, read) &&
                !xl6IrLocalReadSpanArgumentUse(module, read, proof) &&
                !xl6IrLocalReadSpanCompareUse(module, read) && !xl6IrLocalReadSpanConcatUse(module, read, memo, proof))
                return 0;
        } else if (!xl6IrLocalOwnerReceiverUse(module, id, kind, proof) &&
            !xl6IrLocalOwnerArgumentUse(module, id, kind, proof)) return 0;
    }
    for (size_t i = 0; i < node->childCount; ++i) {
        if (!xl6IrLocalStreamUses(module, xl6IrLocalStreamChild(module, node, i), binding,
                declaration, owner, symbol, kind, memo, proof, aliases))
            return 0;
    }
    return 1;
}

/* The iteration binding is initialized on entry to the loop body. A tuple
 * binding is initialized by its enclosing declaration. All aliases must
 * also pass the complete use walk, including earlier module statements. */
static bool xl6IrLocalBindingUses(const XL6_IrModule* module, XL6_IrNodeId scope,
    XL6_IrNodeId binding, XL6_IrNodeId declaration, XL6_IrTypeKind kind, XL6_IrNodeId** memo,
    const XL6_IrLocalOwnerProof* proof)
{
    const XL6_IrNodeId owner = xl6IrCleanupEnclosingCallable(module, binding);
    XL6_IrLocalSpanAliases aliases = {0};
    bool valid = false;
    for (size_t next = 0;; ++next) {
        const XL6_SymbolId symbol = xl6IrNodeGet(module, binding)->symbol;
        for (size_t i = 0; i < module->closureCaptureCount; ++i)
            if (module->closureCaptures[i].sourceSymbol == symbol) goto complete;
        if (!xl6IrLocalStreamUses(module, scope, binding, declaration, owner, symbol, kind, memo, proof, &aliases))
            break;
        if (next == aliases.count) {
            valid = true;
            break;
        }
        binding = declaration = aliases.items[next];
    }
complete:
    xrtFree(aliases.items);
    return valid;
}

static XL6_IrNodeId xl6IrLocalStreamInitializerFor(
    const XL6_IrModule* module, XL6_IrNodeId declaration, bool bytes, XL6_IrNodeId** memo,
    const XL6_IrLocalOwnerProof* proof)
{
    const XL6_IrNode* node = xl6IrNodeGet(module, declaration);
    if (!node || node->kind != XL6_IR_NODE_VALUE_DECL || !node->symbol ||
        (node->sourceKind != XL6_AST_VAR_DECL && node->sourceKind != XL6_AST_CONST_DECL)) return 0;
    const XL6_IrType* type = xl6IrTypeGet(&module->types, node->storageType);
    const XL6_IrTypeKind ownerKind = bytes ? XL6_IR_TYPE_INVALID : xl6IrLocalStreamClass(module, node->storageType);
    if (bytes ? !type || type->cAbi != XL6_IR_C_ABI_MANAGED_BYTES : !ownerKind) return 0;
    XL6_IrNodeId owner = xl6IrCleanupEnclosingCallable(module, declaration);
    const XL6_IrValueInitializer* init = xl6IrValueInitializerGet(module, declaration);
    XL6_IrNodeId operand;
    const bool createsOptional = ownerKind == XL6_IR_TYPE_LOCAL_XID_OPTIONAL &&
        xl6IrLocalXidOptionalSyntaxGet(module, declaration, &operand);
    const bool declaresPod = createsOptional || (!bytes && xl6IrLocalPodAliasOperand(module, declaration));
    if (!init || (!declaresPod && init->abi != XL6_IR_INITIALIZER_EXPLICIT) ||
        !xl6IrLocalOwnerBindingScope(module, node, owner, bytes || xl6IrLocalOwnerModuleKind(ownerKind))) return 0;
    const XL6_IrNodeId origin = declaresPod ? declaration : init->expression;
    const XL6_IrNode* expression = xl6IrNodeGet(module, init->expression);
    XL6_IrTypeId expected = node->storageType;
    if (bytes && type->kind == XL6_IR_TYPE_NULLABLE) {
        const XL6_IrTypeId element = xl6IrLocalOptionalBytesElement(module, expected);
        if (!element || !expression) return 0;
        if (expression->storageType == element) expected = element;
        else if (expression->sourceKind != XL6_AST_SAFE_MEMBER) return 0;
    }
    for (const XL6_IrLocalOwnerProof* active = proof; active; active = active->parent)
        if (active->declaration == declaration) return active->initializer;
    XL6_IrNodeId* localProven = NULL;
    XL6_IrNodeId** proven = proof ? proof->proven : &localProven;
    if (proof && !*proven) {
        *proven = xrtCalloc(module->nodeCount, sizeof(**proven));
        if (!*proven) return 0;
    }
    if (*proven && (*proven)[declaration - 1]) return (*proven)[declaration - 1];

    const XL6_IrLocalOwnerProof current = {declaration, origin, proof, proven};
    XL6_IrNodeId result = 0;
    if (declaresPod) {
        if (xl6IrLocalPodExpressionAvailable(module, declaration, &current) != ownerKind) goto complete;
    } else if (bytes && (xl6IrLocalStaticBytesData(module, init->expression, NULL, NULL) ||
                  xl6IrLocalBytesConcat(module, init->expression))) {
        if (expression->storageType != expected) goto complete;
    } else if (!bytes && xl6IrLocalOwnerIsPod(ownerKind) &&
        expression && (expression->kind == XL6_IR_NODE_BINARY || expression->kind == XL6_IR_NODE_CONDITIONAL)) {
        if (xl6IrLocalPodExpressionAvailable(module, init->expression, &current) != ownerKind) goto complete;
    } else {
        XL6_IrLocalStreamCall call;
        if (!xl6IrLocalStreamCallGet(module, init->expression, &call)) goto complete;
        const bool optionalName = bytes && xl6IrLocalFsInfoNameBytes(&call) &&
            call.site->receiverGate == XL6_IR_CALL_RECEIVER_NULLABLE_GETTER;
        if (bytes && type->kind == XL6_IR_TYPE_NULLABLE && expected == node->storageType && !optionalName)
            goto complete;
        const XL6_IrTypeId resultType = optionalName && call.site->origin != init->expression ?
            call.native->returnType : call.site->resultType;
        if (resultType != expected ||
            (bytes ? !xl6IrLocalStreamReadSpanSymbol(&call) :
                call.site->receiver && !xl6IrLocalOwnerTransform(&call)) ||
            !xl6IrLocalCallArgumentsAvailable(module, &call, &current)) goto complete;
        if (((bytes && (xl6IrLocalRandomByteSpan(&call) || xl6IrLocalDigestKind(call.ownerKind))) ||
             xl6IrLocalOwnerTransform(&call)) &&
            call.site->receiver && !xl6IrLocalOwnerAvailable(module, call.site->receiver, call.ownerKind, &current))
            goto complete;
    }
    if (xl6IrLocalBindingUses(module, owner, declaration, declaration, ownerKind, memo, &current))
        result = origin;

complete:
    /* Cached proofs may rely on an ancestor still on the stack. A failed
     * proof invalidates those assumptions before another branch uses them. */
    if (*proven) {
        if (result) (*proven)[declaration - 1] = result;
        else memset(*proven, 0, module->nodeCount * sizeof(**proven));
    }
    xrtFree(localProven);
    return result;
}

XL6_IrNodeId xl6IrLocalStreamInitializer(const XL6_IrModule* module, XL6_IrNodeId declaration)
{
    return xl6IrLocalStreamInitializerFor(module, declaration, false, NULL, NULL);
}

XL6_IrNodeId xl6IrLocalReadSpanInitializer(const XL6_IrModule* module, XL6_IrNodeId declaration)
{
    return xl6IrLocalReadSpanInitializerFor(module, declaration, NULL);
}

static const char* xl6IrLocalOwnerTypeName(XL6_IrTypeKind kind)
{
    if (xl6IrLocalDigestKind(kind)) return xl6IrLocalDigestStream(kind)->streamType;
    switch (kind) {
    case XL6_IR_TYPE_LOCAL_READER: return "local-io-reader";
    case XL6_IR_TYPE_LOCAL_LINES: return "local-io-lines";
    case XL6_IR_TYPE_LOCAL_WRITER: return "local-io-writer";
    case XL6_IR_TYPE_LOCAL_DATETIME: return "local-datetime";
    case XL6_IR_TYPE_LOCAL_REGEX: return "local-regex";
    case XL6_IR_TYPE_LOCAL_REGEX_OFFSETS: return "local-regex-offsets";
    case XL6_IR_TYPE_LOCAL_REGEX_NAMED: return "local-regex-named";
    case XL6_IR_TYPE_LOCAL_PATTERN: return "local-pattern";
    case XL6_IR_TYPE_LOCAL_PATTERN_OPTIONS: return "local-pattern-options";
    case XL6_IR_TYPE_LOCAL_BUFFER: return "local-buffer";
    case XL6_IR_TYPE_LOCAL_RANDOM: return "local-random";
    case XL6_IR_TYPE_LOCAL_SIPHASHER: return "local-siphasher";
    case XL6_IR_TYPE_LOCAL_XID: return "local-xid";
    case XL6_IR_TYPE_LOCAL_XID_OPTIONAL: return "local-xid-optional";
    case XL6_IR_TYPE_LOCAL_PATH_PARTS: return "local-path-parts";
    case XL6_IR_TYPE_LOCAL_PATH_ITERATOR: return "local-path-iterator";
    case XL6_IR_TYPE_LOCAL_NET_ADDRESS: return "local-net-address";
    case XL6_IR_TYPE_LOCAL_NET_ADDRESS_LIST: return "local-net-address-list";
    case XL6_IR_TYPE_LOCAL_NET_INTERFACE_LIST: return "local-net-interface-list";
    case XL6_IR_TYPE_LOCAL_NET_INTERFACE: return "local-net-interface";
    case XL6_IR_TYPE_LOCAL_NET_INTERFACE_ADDRESS: return "local-net-interface-address";
    case XL6_IR_TYPE_LOCAL_FS_ROOT: return "local-fs-root";
    case XL6_IR_TYPE_LOCAL_FS_FILE: return "local-fs-file";
    case XL6_IR_TYPE_LOCAL_FS_INFO: return "local-fs-info";
    case XL6_IR_TYPE_LOCAL_FS_DIR: return "local-fs-dir";
    case XL6_IR_TYPE_LOCAL_UTF8_VALIDATOR: return "local-utf8-validator";
    default: return NULL;
    }
}

XL6_IrTypeId xl6IrTypeInternLocalStream(XL6_IrModule* module, XL6_IrTypeKind kind)
{
    const char* name = xl6IrLocalOwnerTypeName(kind);
    if (!name) return 0;
    for (size_t i = 0; i < module->types.count; ++i)
        if (module->types.items[i].kind == kind) return (XL6_IrTypeId)(i + 1);
    if (!xl6IrGrow((void**)&module->types.items, &module->types.capacity,
            module->types.count, sizeof(*module->types.items))) return 0;
    XL6_IrType* type = &module->types.items[module->types.count];
    memset(type, 0, sizeof(*type));
    type->kind = kind;
    type->cAbi = kind == XL6_IR_TYPE_LOCAL_READER ? XL6_IR_C_ABI_LOCAL_READER_PTR :
        kind == XL6_IR_TYPE_LOCAL_WRITER ? XL6_IR_C_ABI_LOCAL_WRITER_PTR :
        kind == XL6_IR_TYPE_LOCAL_LINES ? XL6_IR_C_ABI_LOCAL_LINES_PTR :
        kind == XL6_IR_TYPE_LOCAL_RANDOM ? XL6_IR_C_ABI_LOCAL_RANDOM_PTR :
        kind == XL6_IR_TYPE_LOCAL_SIPHASHER ? XL6_IR_C_ABI_LOCAL_SIPHASHER_PTR :
        kind == XL6_IR_TYPE_LOCAL_PATH_PARTS ? XL6_IR_C_ABI_LOCAL_PATH_PARTS_PTR :
        kind == XL6_IR_TYPE_LOCAL_PATH_ITERATOR ? XL6_IR_C_ABI_LOCAL_PATH_ITERATOR_PTR :
        kind == XL6_IR_TYPE_LOCAL_NET_ADDRESS_LIST ? XL6_IR_C_ABI_LOCAL_NET_ADDRESS_LIST_PTR :
        xl6IrLocalNetInterfaceKind(kind) ? XL6_IR_C_ABI_LOCAL_NET_INTERFACE_PTR :
        xl6IrLocalDigestKind(kind) ? XL6_IR_C_ABI_LOCAL_DIGEST_PTR :
        xl6IrLocalFsOwnerKind(kind) ? XL6_IR_C_ABI_LOCAL_FS_OWNER_PTR :
        kind == XL6_IR_TYPE_LOCAL_NET_ADDRESS ? XL6_IR_C_ABI_LOCAL_NET_ADDRESS :
        kind == XL6_IR_TYPE_LOCAL_XID ? XL6_IR_C_ABI_LOCAL_XID :
        kind == XL6_IR_TYPE_LOCAL_XID_OPTIONAL ? XL6_IR_C_ABI_LOCAL_XID_OPTIONAL :
        kind == XL6_IR_TYPE_LOCAL_DATETIME ? XL6_IR_C_ABI_LOCAL_DATETIME :
        kind == XL6_IR_TYPE_LOCAL_REGEX ? XL6_IR_C_ABI_LOCAL_REGEX_PTR :
        kind == XL6_IR_TYPE_LOCAL_REGEX_OFFSETS ? XL6_IR_C_ABI_LOCAL_REGEX_OFFSETS_PTR :
        kind == XL6_IR_TYPE_LOCAL_REGEX_NAMED ? XL6_IR_C_ABI_LOCAL_REGEX_NAMED_PTR :
        kind == XL6_IR_TYPE_LOCAL_PATTERN ? XL6_IR_C_ABI_LOCAL_PATTERN_PTR :
        kind == XL6_IR_TYPE_LOCAL_PATTERN_OPTIONS ? XL6_IR_C_ABI_LOCAL_PATTERN_OPTIONS_PTR :
        kind == XL6_IR_TYPE_LOCAL_UTF8_VALIDATOR ? XL6_IR_C_ABI_LOCAL_UTF8_VALIDATOR_PTR : XL6_IR_C_ABI_LOCAL_BUFFER_PTR;
    const bool pod = xl6IrLocalOwnerIsPod(kind);
    type->ownershipAbi = pod ? XL6_IR_OWNERSHIP_ABI_TRIVIAL : XL6_IR_OWNERSHIP_ABI_MANAGED;
    type->nullAbi = pod ? XL6_IR_NULL_ABI_NONE : XL6_IR_NULL_ABI_POINTER_SENTINEL;
    type->name = xrtStrDup(name);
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
        (type->kind == XL6_IR_TYPE_LOCAL_WRITER && type->cAbi == XL6_IR_C_ABI_LOCAL_WRITER_PTR) ||
        (type->kind == XL6_IR_TYPE_LOCAL_LINES && type->cAbi == XL6_IR_C_ABI_LOCAL_LINES_PTR) ||
        (type->kind == XL6_IR_TYPE_LOCAL_RANDOM && type->cAbi == XL6_IR_C_ABI_LOCAL_RANDOM_PTR) ||
        (type->kind == XL6_IR_TYPE_LOCAL_SIPHASHER && type->cAbi == XL6_IR_C_ABI_LOCAL_SIPHASHER_PTR) ||
        (type->kind == XL6_IR_TYPE_LOCAL_PATH_PARTS && type->cAbi == XL6_IR_C_ABI_LOCAL_PATH_PARTS_PTR) ||
        (type->kind == XL6_IR_TYPE_LOCAL_PATH_ITERATOR && type->cAbi == XL6_IR_C_ABI_LOCAL_PATH_ITERATOR_PTR) ||
        (type->kind == XL6_IR_TYPE_LOCAL_NET_ADDRESS_LIST && type->cAbi == XL6_IR_C_ABI_LOCAL_NET_ADDRESS_LIST_PTR) ||
        (xl6IrLocalNetInterfaceKind(type->kind) && type->cAbi == XL6_IR_C_ABI_LOCAL_NET_INTERFACE_PTR) ||
        (xl6IrLocalDigestKind(type->kind) && type->cAbi == XL6_IR_C_ABI_LOCAL_DIGEST_PTR) ||
        (xl6IrLocalFsOwnerKind(type->kind) && type->cAbi == XL6_IR_C_ABI_LOCAL_FS_OWNER_PTR) ||
        (type->kind == XL6_IR_TYPE_LOCAL_NET_ADDRESS && type->cAbi == XL6_IR_C_ABI_LOCAL_NET_ADDRESS) ||
        (type->kind == XL6_IR_TYPE_LOCAL_XID && type->cAbi == XL6_IR_C_ABI_LOCAL_XID) ||
        (type->kind == XL6_IR_TYPE_LOCAL_XID_OPTIONAL && type->cAbi == XL6_IR_C_ABI_LOCAL_XID_OPTIONAL) ||
        (type->kind == XL6_IR_TYPE_LOCAL_DATETIME && type->cAbi == XL6_IR_C_ABI_LOCAL_DATETIME) ||
        (type->kind == XL6_IR_TYPE_LOCAL_REGEX && type->cAbi == XL6_IR_C_ABI_LOCAL_REGEX_PTR) ||
        (type->kind == XL6_IR_TYPE_LOCAL_REGEX_OFFSETS && type->cAbi == XL6_IR_C_ABI_LOCAL_REGEX_OFFSETS_PTR) ||
        (type->kind == XL6_IR_TYPE_LOCAL_REGEX_NAMED && type->cAbi == XL6_IR_C_ABI_LOCAL_REGEX_NAMED_PTR) ||
        (type->kind == XL6_IR_TYPE_LOCAL_PATTERN && type->cAbi == XL6_IR_C_ABI_LOCAL_PATTERN_PTR) ||
        (type->kind == XL6_IR_TYPE_LOCAL_PATTERN_OPTIONS && type->cAbi == XL6_IR_C_ABI_LOCAL_PATTERN_OPTIONS_PTR) ||
        (type->kind == XL6_IR_TYPE_LOCAL_BUFFER && type->cAbi == XL6_IR_C_ABI_LOCAL_BUFFER_PTR) ||
        (type->kind == XL6_IR_TYPE_LOCAL_UTF8_VALIDATOR && type->cAbi == XL6_IR_C_ABI_LOCAL_UTF8_VALIDATOR_PTR))
        return type->kind;
    return 0;
}

const char* xl6IrLocalStreamReadSpanSymbol(const XL6_IrLocalStreamCall* call)
{
    if (!call->native) return NULL;
    /* The stream and its result have independent lifetimes. A private
     * stream can also produce an escaping writable result via FinalV1. */
    const XL6_IrLocalDigest* digest = xl6IrLocalDigestStream(call->ownerKind);
    if (digest)
        return call->site->receiver && call->native->parameterCount == 1 && call->native->cName &&
            !strcmp(call->native->cName, digest->streamFinal) ? digest->streamSnapshot : NULL;
    if (call->native->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_IO_READ_FILE)
        return "xl6IoReadFileSpan";
    if (xl6IrLocalFsFileRead(call)) return "xlir_fs_file_read_span";
    if (xl6IrLocalFsInfoNameBytes(call)) return "xlir_fs_info_name_span";
    if (xl6IrLocalRandomByteSpan(call)) {
        switch (call->native->runtimeBridgeOperation) {
        case XL6_IR_RUNTIME_BRIDGE_OPERATION_RNG_BYTES: return "xlir_rng_bytes_span";
        case XL6_IR_RUNTIME_BRIDGE_OPERATION_RAND_BYTES: return "xlir_random_bytes_span";
        case XL6_IR_RUNTIME_BRIDGE_OPERATION_SECURE_BYTES: return "xlir_secure_bytes_span";
        default: return NULL;
        }
    }
    if (call->failure) return NULL;
    if (call->netAddress && call->netAddress->result == XL6_IR_LOCAL_NET_ADDRESS_BYTES) return call->netAddress->native;
    if (call->ownerKind == XL6_IR_TYPE_LOCAL_XID && call->native->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_XID_TO_BYTES)
        return "xrtMalloc";
    if (call->digest) return call->digest->helper;
    if (call->binaryOutput) return call->binaryOutput->raw;
    if (call->native->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_FS_WHOLE_READ) return "xlir_fs_whole_read_span";
    if (call->ownerKind == XL6_IR_TYPE_LOCAL_BUFFER)
        return xl6IrLocalBufferSnapshot(call->native) ? "xl6BufferBytesSnapshotV1" : NULL;
    if (call->native->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_IO_WRITER_TO_BYTES)
        return "xl6IoBufferWriterSnapshot";
    if (call->native->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_IO_LINES_BYTES)
        return "xl6IoLinesSnapshot";
    if (call->ownerKind != XL6_IR_TYPE_LOCAL_READER) return NULL;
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

static bool xl6IrLocalReadSpanSyncContext(const XL6_IrModule* module, XL6_IrNodeId id)
{
    const XL6_IrNodeId ownerId = xl6IrCleanupEnclosingCallable(module, id);
    const XL6_IrNode* owner = xl6IrNodeGet(module, ownerId);
    return ownerId == module->root ||
        (owner && owner->sourceKind == XL6_AST_FUNC && !(owner->flags & XL6_AST_FLAG_ASYNC) &&
         !xl6IrGeneratorDeclaration(module, owner));
}

bool xl6IrLocalTemporaryFactory(const XL6_IrModule* module, XL6_IrNodeId id, XL6_IrLocalStreamCall* factory)
{
    const XL6_IrNode* node = xl6IrNodeGet(module, id);
    if (node && (node->kind == XL6_IR_NODE_VALUE_DECL || node->kind == XL6_IR_NODE_CONDITIONAL ||
        (node->kind == XL6_IR_NODE_BINARY &&
         (node->opcode == XL6_IR_OPCODE_NULL_COALESCE || node->sourceKind == XL6_AST_TYPE_AS)))) {
        *factory = (XL6_IrLocalStreamCall){0};
        factory->ownerKind = xl6IrLocalPodExpressionAvailable(module, id, NULL);
        return factory->ownerKind != XL6_IR_TYPE_INVALID;
    }
    if (!xl6IrLocalFactorySyntax(node) || !xl6IrLocalStreamCallGet(module, id, factory) ||
        (factory->site->receiver && (!xl6IrLocalOwnerTransform(factory) ||
            !xl6IrLocalOwnerAvailable(module, factory->site->receiver, factory->ownerKind, NULL))) ||
        !xl6IrLocalOwnerArgumentAvailable(module, factory)) return false;
    const XL6_IrTypeKind kind = factory->ownerKind;
    return xl6IrLocalOwnerIsLeaf(kind) ||
        (xl6IrLocalOwnerIsStream(kind) &&
         xl6IrLocalReadSpanSyncContext(module, id));
}

int xl6IrLocalReadSpanReceiver(const XL6_IrModule* module, const XL6_IrLocalStreamCall* call,
    const XL6_IrStorage** storage, XL6_IrLocalStreamCall* factory)
{
    const XL6_IrNodeId id = call->site->receiver;
    if (!id) {
        *storage = NULL;
        if (!xl6IrLocalReadSpanSyncContext(module, call->site->origin)) return 0;
        if (xl6IrLocalRandomByteSpan(call)) return 1;
        if (!call->digest && !call->binaryOutput)
            return call->native->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_FS_WHOLE_READ ||
                call->native->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_IO_READ_FILE;
        if ((call->digestBuffer || call->ownerArguments[0].origin || xl6IrLocalChaCha20Buffer(call)) &&
            !xl6IrLocalOwnerArgumentAvailable(module, call)) return 0;
        /* Each material or message view may also borrow an anchored value. */
        if (xl6IrLocalHmac(call) || xl6IrLocalChaCha20(call)) return 1;
        if (!call->spanArgument || xl6IrLocalReadSpanStorage(module, call->spanArgument) ||
            xl6IrLocalStaticBytesData(module, call->spanArgument, NULL, NULL) ||
            xl6IrLocalBytesConcat(module, call->spanArgument)) return 1;
        XL6_IrLocalStreamCall producer;
        const XL6_IrStorage* input;
        return xl6IrLocalStreamCallGet(module, call->spanArgument, &producer) &&
            xl6IrLocalStreamReadSpanSymbol(&producer) &&
            xl6IrLocalReadSpanReceiver(module, &producer, &input, factory);
    }
    const XL6_IrNode* receiver = xl6IrNodeGet(module, id);
    *storage = receiver && receiver->kind == XL6_IR_NODE_NAME ?
        xl6IrStorageGet(module, receiver->targetSymbol) : xl6IrLocalFsDirCastReceiver(module, id);
    if (*storage) {
        if (call->site->receiverGate == XL6_IR_CALL_RECEIVER_NULLABLE_GETTER &&
            !xl6IrLocalFsDirLoopItemStorage(module, *storage)) return 0;
        const XL6_IrTypeKind kind = xl6IrLocalStreamType(&module->types, (*storage)->type);
        return kind == call->ownerKind || (kind == XL6_IR_TYPE_LOCAL_XID_OPTIONAL &&
            call->ownerKind == XL6_IR_TYPE_LOCAL_XID && xl6IrLocalXidRefinedName(module, id));
    }
    if (call->ownerKind != XL6_IR_TYPE_LOCAL_BUFFER && call->ownerKind != XL6_IR_TYPE_LOCAL_RANDOM &&
        !xl6IrLocalDigestKind(call->ownerKind) &&
        !xl6IrLocalFsFileRead(call) && !xl6IrLocalFsInfoNameBytes(call) &&
        !xl6IrLocalOwnerIsPod(call->ownerKind) &&
        !xl6IrLocalOwnerIsStream(call->ownerKind)) return 0;
    return xl6IrLocalReadSpanSyncContext(module, id) && xl6IrLocalTemporaryFactory(module, id, factory) &&
        xl6IrLocalOwnerResultKind(factory) == call->ownerKind && xl6IrLocalOwnerReceiverUse(module, id, call->ownerKind, NULL);
}

XL6_IrNodeId xl6IrLocalReadSpanLoopSource(const XL6_IrModule* module, const XL6_IrNode* loop)
{
    XL6_IrNodeId source = xl6IrLocalStreamChild(module, loop, 1);
    if ((xl6IrLocalStaticBytesData(module, source, NULL, NULL) || xl6IrLocalBytesConcat(module, source)) &&
        xl6IrLocalReadSpanLoopUse(module, loop, source) &&
        loop->loopResourceAbi == XL6_IR_LOOP_RESOURCE_BYTES_SNAPSHOT_RELEASE &&
        xl6IrNodeGet(module, source)->storageType == loop->loopResourceType) return source;
    XL6_IrLocalStreamCall call, factory;
    const XL6_IrStorage* storage;
    return source && xl6IrLocalStreamCallGet(module, source, &call) &&
        xl6IrLocalReadSpanLoopProducer(module, loop, source, &call) && xl6IrLocalStreamReadSpanSymbol(&call) &&
        xl6IrLocalReadSpanReceiver(module, &call, &storage, &factory) ? source : 0;
}

int xl6IrLoopResourceStorageTypeCompatible(const XL6_IrModule* module, const XL6_IrNode* loop, XL6_IrTypeId type)
{
    if (!loop || loop->kind != XL6_IR_NODE_LOOP || loop->loopResourceAbi == XL6_IR_LOOP_RESOURCE_NONE) return 0;
    if (type == loop->loopResourceType) return 1;
    const XL6_IrType* physical = xl6IrTypeGet(&module->types, type);
    const XL6_IrTypeKind kind = xl6IrLocalStreamType(&module->types, type);
    if (kind == XL6_IR_TYPE_LOCAL_FS_DIR)
        return xl6IrLocalFsDirLoopItem(module, loop) &&
            xl6IrNodeGet(module, xl6IrLocalStreamChild(module, loop, 1))->kind == XL6_IR_NODE_CALL;
    if (kind == XL6_IR_TYPE_LOCAL_LINES || kind == XL6_IR_TYPE_LOCAL_PATH_ITERATOR) {
        const XL6_IrNode* source = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, loop, 1));
        return source && source->kind == XL6_IR_NODE_CALL &&
            (kind == XL6_IR_TYPE_LOCAL_LINES ? xl6IrLocalLinesLoopItem(module, loop) :
                xl6IrLocalPathLoopItem(module, loop));
    }
    return xl6IrTypeIsCOwned(physical) && physical->kind == XL6_IR_TYPE_BUILTIN &&
        physical->cAbi == XL6_IR_C_ABI_C_BYTES && xl6IrLocalReadSpanLoopSource(module, loop);
}

XL6_IrNodeId xl6IrLocalLinesLoopItemStorage(const XL6_IrModule* module, const XL6_IrStorage* storage)
{
    if (!storage || storage->kind != XL6_IR_STORAGE_LOCAL || storage->cellType) return 0;
    const XL6_IrType* type = xl6IrTypeGet(&module->types, storage->type);
    if (!xl6IrTypeIsCOwned(type) || type->cAbi != XL6_IR_C_ABI_C_BYTES) return 0;
    const XL6_IrNode* name = xl6IrNodeGet(module, storage->declaration);
    const XL6_IrNode* targets = name ? xl6IrNodeGet(module, name->parent) : NULL;
    const XL6_IrNode* loop = targets ? xl6IrNodeGet(module, targets->parent) : NULL;
    return name && name->symbol == storage->symbol && name->kind == XL6_IR_NODE_NAME &&
        xl6IrLocalLinesLoopBinding(module, loop) == storage->declaration ? targets->parent : 0;
}

static XL6_IrNodeId xl6IrLocalLinesNextItemStorage(const XL6_IrModule* module, const XL6_IrStorage* storage)
{
    if (!storage || storage->cellType ||
        (storage->kind != XL6_IR_STORAGE_LOCAL && storage->kind != XL6_IR_STORAGE_GLOBAL)) return 0;
    const XL6_IrType* type = xl6IrTypeGet(&module->types, storage->type);
    if (!xl6IrTypeIsCOwned(type) || type->cAbi != XL6_IR_C_ABI_C_BYTES) return 0;
    const XL6_IrNode* name = xl6IrNodeGet(module, storage->declaration);
    const XL6_IrNode* names = name ? xl6IrNodeGet(module, name->parent) : NULL;
    const XL6_IrNode* declaration = names ? xl6IrNodeGet(module, names->parent) : NULL;
    XL6_IrNodeId source = xl6IrLocalStreamChild(module, declaration, 1);
    return name && name->kind == XL6_IR_NODE_NAME && name->symbol == storage->symbol && source &&
        xl6IrLocalLinesNextBinding(module, source) == storage->declaration ? source : 0;
}

/* A logical bytes declaration or primitive byte loop can use the existing C-owned bytes carrier.
 * Source types and all public or escaping bytes keep their ordinary ABI. */
static XL6_IrNodeId xl6IrLocalReadSpanStorageInitializer(const XL6_IrModule* module, const XL6_IrStorage* storage)
{
    if (!storage || storage->cellType) return 0;
    const XL6_IrType* physical = xl6IrTypeGet(&module->types, storage->type);
    if (!physical || (physical->kind != XL6_IR_TYPE_STATIC_BYTES_VIEW &&
        !(physical->kind == XL6_IR_TYPE_BUILTIN && physical->cAbi == XL6_IR_C_ABI_C_BYTES &&
          xl6IrTypeIsCOwned(physical)))) return 0;
    const XL6_IrNode* decl = storage->kind == XL6_IR_STORAGE_LOCAL ?
        xl6IrNodeGet(module, storage->declaration) : xl6IrLocalPrivateGlobalDeclaration(module, storage);
    if (!decl || storage->owner != xl6IrCleanupEnclosingCallable(module, storage->declaration)) return 0;
    XL6_IrNodeId source;
    if (decl->kind == XL6_IR_NODE_LOOP) source = xl6IrLocalReadSpanLoopSource(module, decl);
    else {
        const XL6_IrType* logical = xl6IrTypeGet(&module->types, decl->storageType);
        if (!logical || logical->cAbi != XL6_IR_C_ABI_MANAGED_BYTES || decl->symbol != storage->symbol) return 0;
        const XL6_IrValueInitializer* init = xl6IrValueInitializerGet(module, storage->declaration);
        source = init && init->abi == XL6_IR_INITIALIZER_EXPLICIT ? init->expression : 0;
    }
    return source && ((physical->cAbi == XL6_IR_C_ABI_STATIC_BYTES_VIEW) ==
                      xl6IrLocalStaticBytesData(module, source, NULL, NULL)) ? source : 0;
}

const XL6_IrStorage* xl6IrLocalReadSpanStorage(const XL6_IrModule* module, XL6_IrNodeId id)
{
    const XL6_IrNode* name = xl6IrNodeGet(module, id);
    const XL6_IrNodeId input = xl6IrLocalBytesCoalesceInput(module, name);
    if (input) return xl6IrLocalPresentBytesStorage(module, xl6IrNodeGet(module, input));
    if (!name || name->kind != XL6_IR_NODE_NAME) return NULL;
    const XL6_IrStorage* storage = xl6IrStorageGet(module, name->targetSymbol);
    if (!storage) return xl6IrLocalReadSpanOwner(module, name);
    return xl6IrLocalReadSpanStorageInitializer(module, storage) ||
        xl6IrLocalLinesLoopItemStorage(module, storage) || xl6IrLocalLinesNextItemStorage(module, storage) ? storage : NULL;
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

static XL6_IrNodeId xl6IrLocalOwnerStorageInitializer(const XL6_IrModule* module, const XL6_IrStorage* storage)
{
    if (!storage) return 0;
    const XL6_IrNode* definition = xl6IrNodeGet(module, storage->declaration);
    const XL6_IrNodeId dirLoop = xl6IrLocalFsDirLoopItemStorage(module, storage);
    if (dirLoop) return dirLoop;
    const XL6_IrTypeKind kind = xl6IrLocalStreamType(&module->types, storage->type);
    if (storage->kind == XL6_IR_STORAGE_LOCAL && definition && definition->kind == XL6_IR_NODE_LOOP &&
        (kind == XL6_IR_TYPE_LOCAL_LINES || kind == XL6_IR_TYPE_LOCAL_PATH_ITERATOR ||
         kind == XL6_IR_TYPE_LOCAL_FS_DIR) &&
        xl6IrLoopResourceStorageTypeCompatible(module, definition, storage->type)) {
        XL6_IrNodeId source = xl6IrLocalStreamChild(module, definition, 1);
        XL6_IrLocalStreamCall factory;
        return xl6IrLocalTemporaryFactory(module, source, &factory) && xl6IrLocalOwnerResultKind(&factory) == kind ? source : 0;
    }
    if (storage->kind == XL6_IR_STORAGE_LOCAL || xl6IrLocalOwnerGlobalStorage(module, storage)) {
        const XL6_IrType* type = xl6IrTypeGet(&module->types, storage->type);
        const XL6_IrNode* decl = xl6IrNodeGet(module, storage->declaration);
        if (type && xl6IrLocalRegexMatchKind(type->kind) && decl &&
            xl6IrLocalRegexMatchField(module, decl->storageType))
            return xl6IrLocalRegexOffsetsInitializer(module, storage->declaration);
        return xl6IrLocalStreamInitializer(module, storage->declaration);
    }
    if (storage->kind != XL6_IR_STORAGE_TEMPORARY) return 0;
    XL6_IrLocalStreamCall factory;
    return xl6IrLocalTemporaryFactory(module, storage->declaration, &factory) &&
        xl6IrLocalFactoryStorageKind(&factory) == kind &&
        (xl6IrLocalOwnerReceiverUse(module, storage->declaration, xl6IrLocalOwnerResultKind(&factory), NULL) ||
         xl6IrLocalOwnerArgumentUse(module, storage->declaration, kind, NULL))
        ? storage->declaration : 0;
}

const XL6_IrStorage* xl6IrLocalRegexOffsetsNullSource(const XL6_IrModule* module, XL6_IrNodeId operand)
{
    const XL6_IrNode* name = xl6IrNodeGet(module, operand);
    if (!name || name->kind != XL6_IR_NODE_NAME || !xl6IrLocalRegexNullComparison(module, operand)) return NULL;
    const XL6_IrStorage* storage = xl6IrStorageGet(module, name->targetSymbol);
    return storage && !storage->cellType &&
        (storage->kind == XL6_IR_STORAGE_LOCAL || xl6IrLocalOwnerGlobalStorage(module, storage)) &&
        xl6IrLocalRegexMatchKind(xl6IrLocalStreamType(&module->types, storage->type)) &&
        storage->owner == xl6IrCleanupEnclosingCallable(module, operand) ? storage : NULL;
}

int xl6IrLocalStreamInstructionCompatible(const XL6_IrModule* module, const XL6_IrInstruction* i,
    XL6_IrLocalStreamCall* call)
{
    if (i->kind != XL6_IR_INSTR_RUNTIME_CALL || !i->result || i->targetSymbol ||
        i->firstOperand > module->operandCount || i->operandCount > module->operandCount - i->firstOperand) return 0;
    if (i->runtimeOp == XL6_IR_RUNTIME_LOCAL_LINES_NEXT) {
        if (i->operandCount != 1 || !xl6IrLocalLinesNextTarget(module, i->origin, call)) return 0;
        const XL6_IrInstruction* load = xl6IrValueDefinition(module, module->operands[i->firstOperand], NULL);
        const XL6_IrStorage* slot = load ? xl6IrStorageGet(module, load->targetSymbol) : NULL;
        const XL6_IrNodeId receiver = call->site->receiver;
        const XL6_IrNode* source = xl6IrNodeGet(module, receiver);
        const XL6_IrType* logical = xl6IrTypeGet(&module->types, call->site->resultType);
        const XL6_IrType* output = xl6IrTypeGet(&module->types, i->type);
        if (!source || !slot || load->kind != XL6_IR_INSTR_LOAD || load->origin != receiver ||
            slot->type != load->type || xl6IrLocalStreamType(&module->types, load->type) != XL6_IR_TYPE_LOCAL_LINES ||
            (source->kind == XL6_IR_NODE_NAME ? slot->symbol != source->targetSymbol :
             slot->kind != XL6_IR_STORAGE_TEMPORARY || slot->declaration != receiver ||
                xl6IrLocalOwnerStorageInitializer(module, slot) != receiver) ||
            !output || output->kind != XL6_IR_TYPE_TUPLE || output->cAbi != XL6_IR_C_ABI_PRODUCT ||
            output->paramCount != 3 || !output->params || output->params[0] != logical->params[0] ||
            output->params[2] != logical->params[2]) return 0;
        const XL6_IrType* bytes = xl6IrTypeGet(&module->types, output->params[1]);
        return xl6IrTypeIsCOwned(bytes) && bytes->cAbi == XL6_IR_C_ABI_C_BYTES;
    }
    const bool directory = xl6IrRuntimeOpIsLocalFsDirIteration(i->runtimeOp);
    if (directory || xl6IrRuntimeOpIsLocalLinesIteration(i->runtimeOp) ||
        xl6IrRuntimeOpIsLocalPathIteration(i->runtimeOp)) {
        const bool path = xl6IrRuntimeOpIsLocalPathIteration(i->runtimeOp);
        const XL6_IrNode* loop = xl6IrNodeGet(module, i->origin);
        const XL6_IrNodeId source = xl6IrLocalStreamChild(module, loop, 1);
        const XL6_IrNode* iterable = xl6IrNodeGet(module, source);
        if (i->operandCount != 1 || !iterable ||
            !(directory ? xl6IrLocalFsDirLoopItem(module, loop) : path ?
              xl6IrLocalPathLoopItem(module, loop) : xl6IrLocalLinesLoopBinding(module, loop))) return 0;
        const XL6_IrInstruction* load = xl6IrValueDefinition(module, module->operands[i->firstOperand], NULL);
        const XL6_IrStorage* slot = load ? xl6IrStorageGet(module, load->targetSymbol) : NULL;
        if (!slot || load->kind != XL6_IR_INSTR_LOAD || slot->type != load->type ||
            xl6IrLocalStreamType(&module->types, load->type) !=
                (directory ? XL6_IR_TYPE_LOCAL_FS_DIR :
                 path ? XL6_IR_TYPE_LOCAL_PATH_ITERATOR : XL6_IR_TYPE_LOCAL_LINES) ||
            (iterable->kind == XL6_IR_NODE_NAME ?
                load->origin != source || slot->symbol != iterable->targetSymbol :
                load->origin != i->origin || slot->declaration != i->origin ||
                    xl6IrLocalOwnerStorageInitializer(module, slot) != source)) return 0;
        if (path) {
            XL6_IrLocalStreamCall calls[3];
            if (!xl6IrLocalPathLoopMethods(module, loop, calls)) return 0;
            *call = calls[i->runtimeOp - XL6_IR_RUNTIME_LOCAL_PATH_ITER_ADVANCE];
            return i->type == call->native->returnType;
        }
        if (directory) {
            const bool snapshot = i->runtimeOp == XL6_IR_RUNTIME_LOCAL_FS_DIR_SNAPSHOT;
            XL6_IrLocalStreamCall other;
            if (!xl6IrLocalFsDirLoopMethods(module, loop, snapshot ? &other : call, snapshot ? call : &other))
                return 0;
            return snapshot ? xl6IrLocalStreamType(&module->types, i->type) == XL6_IR_TYPE_LOCAL_FS_INFO :
                i->type == call->native->returnType;
        }
        const bool snapshot = i->runtimeOp == XL6_IR_RUNTIME_LOCAL_LINES_SNAPSHOT;
        XL6_IrLocalStreamCall other;
        if (!xl6IrLocalLinesLoopMethods(module, loop, snapshot ? &other : call, snapshot ? call : &other)) return 0;
        const XL6_IrType* output = xl6IrTypeGet(&module->types, i->type);
        return snapshot ? xl6IrTypeIsCOwned(output) && output->cAbi == XL6_IR_C_ABI_C_BYTES :
            i->type == call->native->returnType;
    }
    if (i->runtimeOp == XL6_IR_RUNTIME_LOCAL_XID_SYNTAX) {
        XL6_IrNodeId inputs[2];
        memset(call, 0, sizeof(*call));
        call->ownerKind = XL6_IR_TYPE_LOCAL_XID;
        call->xidSyntax = xl6IrLocalXidOptionalSyntaxGet(module, i->origin, &inputs[0]);
        if (!call->xidSyntax && xl6IrLocalStreamType(&module->types, i->type) == XL6_IR_TYPE_LOCAL_XID_OPTIONAL) {
            inputs[0] = i->origin;
            call->xidSyntax = xl6IrLocalXidConditionalArmSyntax(module, i->origin);
        }
        if (call->xidSyntax) {
            if (xl6IrLocalStreamType(&module->types, i->type) != XL6_IR_TYPE_LOCAL_XID_OPTIONAL) return 0;
            if (i->operandCount != xl6IrLocalXidSyntaxOperandCount(call->xidSyntax)) return 0;
            if (call->xidSyntax == XL6_IR_LOCAL_XID_SYNTAX_EMPTY) return 1;
            const XL6_IrInstruction* input = xl6IrValueDefinition(module, module->operands[i->firstOperand], NULL);
            if (!input || !xl6IrLocalPodValue(module, input, inputs[0], XL6_IR_TYPE_LOCAL_XID)) return 0;
            call->ownerArguments[0] = (XL6_IrLocalOwnerArgument){inputs[0], XL6_IR_TYPE_LOCAL_XID};
            return 1;
        }
        const XL6_IrTypeKind expression = xl6IrLocalXidSyntaxProjection(module, i->origin, inputs);
        if (expression) {
            if (i->type == xl6IrFindCanonicalBoolType(module)) call->xidSyntax = XL6_IR_LOCAL_XID_SYNTAX_IS_NULL;
            else if (expression == XL6_IR_TYPE_LOCAL_XID &&
                xl6IrLocalStreamType(&module->types, i->type) == XL6_IR_TYPE_LOCAL_XID)
                call->xidSyntax = XL6_IR_LOCAL_XID_SYNTAX_UNWRAP;
        } else call->xidSyntax = xl6IrLocalXidSyntaxGet(module, i->origin, inputs);
        if (!call->xidSyntax || i->operandCount != xl6IrLocalXidSyntaxOperandCount(call->xidSyntax))
            return 0;
        if (call->xidSyntax == XL6_IR_LOCAL_XID_SYNTAX_UNWRAP ?
            xl6IrLocalStreamType(&module->types, i->type) != XL6_IR_TYPE_LOCAL_XID :
            !expression && i->type != xl6IrNodeGet(module, i->origin)->storageType) return 0;
        const XL6_IrTypeKind inputKind = xl6IrLocalXidSyntaxInputKind(call->xidSyntax);
        for (size_t p = 0; p < i->operandCount; ++p) {
            const XL6_IrInstruction* input = xl6IrValueDefinition(module, module->operands[i->firstOperand + p], NULL);
            if (!input || !xl6IrLocalPodValue(module, input, inputs[p], inputKind)) return 0;
            call->ownerArguments[p] = (XL6_IrLocalOwnerArgument){inputs[p], inputKind};
        }
        return 1;
    }
    if (i->runtimeOp == XL6_IR_RUNTIME_LOCAL_HASH)
        return xl6IrLocalHashInstructionCompatible(module, i, call);
    if (i->runtimeOp == XL6_IR_RUNTIME_LOCAL_DIR_LIST_COUNT) {
        if (!xl6IrTextLengthTypeIs(module, i->type) ||
            !xl6IrLocalDirListCountCall(module, i->origin, call)) return 0;
        const bool omitPattern = xl6IrLocalDirectoryCountOmitsPattern(module, call);
        if (i->operandCount != call->native->parameterCount - omitPattern) return 0;
        size_t operand = i->firstOperand;
        for (size_t p = 0; p < call->native->parameterCount; ++p) {
            if (p == 1 && omitPattern) continue;
            const XL6_IrInstruction* arg = xl6IrValueDefinition(module, module->operands[operand++], NULL);
            if (!arg || arg->type != call->native->parameterTypes[p] ||
                (call->forwardLiterals[p] &&
                 (arg->kind != XL6_IR_INSTR_CONST || arg->origin != call->forwardLiterals[p]))) return 0;
        }
        return 1;
    }
    const bool presence = i->runtimeOp == XL6_IR_RUNTIME_LOCAL_REGEX_PRESENCE;
    const bool offsets = i->runtimeOp == XL6_IR_RUNTIME_LOCAL_REGEX_OFFSETS;
    if (presence ? !xl6IrLocalRegexPresenceCall(module, i->origin, call) :
        offsets ? !xl6IrLocalRegexOffsetsCall(module, i->origin, call) :
                  !xl6IrLocalStreamCallGet(module, i->origin, call)) return 0;
    if (i->runtimeOp == XL6_IR_RUNTIME_LOCAL_LEAF_CREATE &&
        call->ownerKind == XL6_IR_TYPE_LOCAL_REGEX_OFFSETS && !call->regexUse) return 0;
    if (presence) {
        const XL6_IrNode* owner = xl6IrNodeGet(module, xl6IrCleanupEnclosingCallable(module, i->origin));
        if (owner && ((owner->flags & XL6_AST_FLAG_ASYNC) || xl6IrGeneratorDeclaration(module, owner)) &&
            !xl6IrLocalRegexPresenceWorkerCall(module, call)) return 0;
    }
    size_t offset = call->site->receiver ? 1 : 0;
    const bool readerBytes = xl6IrLocalReaderBytesFactory(call);
    const bool sip = call->ownerKind == XL6_IR_TYPE_LOCAL_SIPHASHER;
    const bool xid = call->ownerKind == XL6_IR_TYPE_LOCAL_XID;
    const bool fileWrite = xl6IrLocalFsFileWrite(call);
    if (fileWrite) call->spanOperand = 1; /* The positioned wrapper has already moved the offset. */
    if ((call->alternateSpan || readerBytes || fileWrite || ((sip || xid) && call->spanArgument)) &&
        i->operandCount > call->spanOperand) {
        const XL6_IrInstruction* arg = xl6IrValueDefinition(
            module, module->operands[i->firstOperand + call->spanOperand], NULL);
        const XL6_IrType* data = arg ? xl6IrTypeGet(&module->types, arg->type) : NULL;
        if (!data || (data->cAbi != XL6_IR_C_ABI_STATIC_BYTES_VIEW && data->cAbi != XL6_IR_C_ABI_C_BYTES))
            call->spanArgument = 0;
        else if (call->alternateSpan)
            call->native = call->alternateSpan;
    }
    bool span = i->runtimeOp == XL6_IR_RUNTIME_LOCAL_STREAM_READ_SPAN;
    const bool leaf = xl6IrLocalOwnerIsLeaf(call->ownerKind);
    const bool randomText = xl6IrLocalRandomText(call);
    const bool snapshot = xl6IrLocalOwnerSnapshot(call);
    XL6_IrRuntimeOp expected;
    if (snapshot || (span && (call->digest || call->binaryOutput || xl6IrLocalRandomByteSpan(call) ||
                              xl6IrLocalDigestKind(call->ownerKind))) ||
        call->native->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_FS_WHOLE_READ ||
        call->native->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_IO_READ_FILE)
        expected = XL6_IR_RUNTIME_LOCAL_STREAM_READ_SPAN;
    else if (randomText || xl6IrLocalReceiverlessOwnerCall(call) ||
             (!offset && call->spanArgument && !leaf && !readerBytes)) expected = XL6_IR_RUNTIME_LOCAL_LEAF_READ;
    else if (presence || offsets) expected = i->runtimeOp;
    else if (leaf) expected = offset && !xl6IrLocalOwnerTransform(call) ?
        XL6_IR_RUNTIME_LOCAL_LEAF_READ : XL6_IR_RUNTIME_LOCAL_LEAF_CREATE;
    else if (!offset) expected = XL6_IR_RUNTIME_LOCAL_STREAM_OPEN;
    else expected = span ? XL6_IR_RUNTIME_LOCAL_STREAM_READ_SPAN : XL6_IR_RUNTIME_LOCAL_STREAM_CALL;
    const bool fold = call->dateTime && call->dateTime->result == XL6_IR_LOCAL_DATETIME_FROM_LOCAL;
    const XL6_IrCallTarget* operands = randomText || sip || fold || call->crc32 ? call->target : call->native;
    if (i->operandCount != operands->parameterCount || i->runtimeOp != expected) return 0;
    if (randomText && i->type != call->site->resultType) return 0;
    if (offset) {
        const XL6_IrNode* receiver = xl6IrNodeGet(module, call->site->receiver);
        const XL6_IrInstruction* load = xl6IrValueDefinition(module, module->operands[i->firstOperand], NULL);
        if (!receiver || !load) return 0;
        if (call->site->receiverGate == XL6_IR_CALL_RECEIVER_NULLABLE_GETTER &&
            (load->origin != call->site->receiver ||
             !xl6IrLocalFsDirLoopItemStorage(module, xl6IrStorageGet(module, load->targetSymbol))))
            return 0;
        const bool pod = xl6IrLocalOwnerIsPod(call->ownerKind);
        if (pod ? !xl6IrLocalPodValue(module, load, call->site->receiver, call->ownerKind) :
                load->kind != XL6_IR_INSTR_LOAD) return 0;
        XL6_IrTypeKind physical = xl6IrLocalStreamType(&module->types, load->type);
        if (call->regexRead ? !xl6IrLocalRegexMatchKind(physical) : physical != call->ownerKind) return 0;
        if (!pod && (receiver->targetSymbol != load->targetSymbol || receiver->kind != XL6_IR_NODE_NAME)) {
            const XL6_IrStorage* slot = xl6IrStorageGet(module, load->targetSymbol);
            if (!slot || (slot != xl6IrLocalFsDirCastReceiver(module, call->site->receiver) &&
                (slot->kind != XL6_IR_STORAGE_TEMPORARY || slot->declaration != call->site->receiver ||
                 xl6IrLocalOwnerStorageInitializer(module, slot) != call->site->receiver))) return 0;
        }
        if (call->regexRead) {
            const XL6_IrStorage* slot = xl6IrStorageGet(module, load->targetSymbol);
            XL6_IrNodeId init = xl6IrLocalOwnerStorageInitializer(module, slot);
            const XL6_IrNode* declaration = slot ? xl6IrNodeGet(module, slot->declaration) : NULL;
            if (!init || !declaration) return 0;
            call->regexUse = xl6IrLocalRegexResultUse(module, init, declaration->storageType);
            XL6_IrLocalRegexUse required = xl6IrLocalRegexReadUse(call->regexRead);
            const XL6_IrLocalRegexUse ownership = XL6_IR_LOCAL_REGEX_USE_TEXT | XL6_IR_LOCAL_REGEX_USE_NAMES;
            if (physical != xl6IrLocalRegexStorageKind(call->regexUse) ||
                (call->regexUse & XL6_IR_LOCAL_REGEX_USE_CAPTURE_MASK) < (required & XL6_IR_LOCAL_REGEX_USE_CAPTURE_MASK) ||
                (required & ownership & ~call->regexUse)) return 0;
        }
        XL6_IrTypeId output = randomText || sip ? call->site->resultType : call->native->returnType;
        if (presence || !output) output = xl6IrFindCanonicalBoolType(module);
        if (xl6IrLocalOwnerTransform(call)) {
            if (xl6IrLocalStreamType(&module->types, i->type) != xl6IrLocalFactoryStorageKind(call)) return 0;
        } else if (offsets ? xl6IrLocalStreamType(&module->types, i->type) != xl6IrLocalRegexStorageKind(call->regexUse) :
                           !span && i->type != output) return 0;
    } else if (!randomText && !span) {
        if (xl6IrLocalReceiverlessOwnerCall(call) || (call->spanArgument && !leaf && !readerBytes)) {
            XL6_IrTypeId output = call->spanResult ? call->site->resultType : call->native->returnType;
            if (i->type != output) return 0;
        } else if (xl6IrLocalStreamType(&module->types, i->type) != xl6IrLocalFactoryStorageKind(call)) return 0;
    }
    if (span) {
        const XL6_IrType* type = xl6IrTypeGet(&module->types, i->type);
        if (!xl6IrLocalStreamReadSpanSymbol(call) ||
            (!xl6IrLocalReadSpanScalarUse(module, i->origin) &&
             !xl6IrLocalReadSpanDiscardUse(module, i->origin) &&
             !xl6IrLocalReadSpanArgumentUse(module, i->origin, NULL) &&
             !xl6IrLocalReadSpanCompareUse(module, i->origin) &&
             !xl6IrLocalReadSpanConcatUse(module, i->origin, NULL, NULL) &&
             !xl6IrLocalReadSpanDeclared(module, i->origin, i->type) &&
             !(xl6IrLocalFsInfoNameBytes(call) &&
               xl6IrLocalFsDirBytesPresence(module,
                   xl6IrNodeGet(module, xl6IrNodeGet(module, i->origin)->parent)) == i->origin)) ||
            !xl6IrTypeIsCOwned(type) || type->kind != XL6_IR_TYPE_BUILTIN ||
            type->cAbi != XL6_IR_C_ABI_C_BYTES) return 0;
    }
    for (size_t p = offset; p < i->operandCount; ++p) {
        const XL6_IrInstruction* arg = xl6IrValueDefinition(module, module->operands[i->firstOperand + p], NULL);
        if (!arg) return 0;
        XL6_IrNodeId input = xl6IrLocalSpanInput(call, p);
        if (((input && call->secondSpanArgument) || (span && xl6IrLocalHmac(call) && p < 2)) &&
            arg->type == call->target->parameterTypes[p]) {
            const XL6_IrType* type = xl6IrTypeGet(&module->types, arg->type);
            if (!type) return 0;
            if (type->cAbi == XL6_IR_C_ABI_MANAGED_BYTES) {
                call->managedByteInputs |= 1u << p;
                continue;
            }
        }
        if (input) {
            if (arg->origin != input) return 0;
            const XL6_IrType* physical = xl6IrTypeGet(&module->types, arg->type);
            if (physical && physical->cAbi == XL6_IR_C_ABI_STATIC_BYTES_VIEW) {
                if ((arg->kind == XL6_IR_INSTR_LOAD &&
                     xl6IrLocalReadSpanStorage(module, input) ==
                         xl6IrStorageGet(module, arg->targetSymbol) && arg->targetSymbol) ||
                    xl6IrStaticBytesViewInstructionCompatible(module, arg)) continue;
                return 0;
            }
            if (arg->kind != XL6_IR_INSTR_LOAD) return 0;
            if (sip || xid || readerBytes || fileWrite || call->crc32 || xl6IrLocalWriterByteSpan(call) ||
                call->native->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_FS_WHOLE_WRITE ||
                call->native->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_IO_WRITE_FILE) {
                if (!physical || physical->kind != XL6_IR_TYPE_BUILTIN ||
                    physical->cAbi != XL6_IR_C_ABI_C_BYTES || !xl6IrTypeIsCOwned(physical)) return 0;
                continue;
            }
        }
        const XL6_IrLocalOwnerArgument* owner = &call->ownerArguments[p];
        if (owner->origin) {
            if (xl6IrLocalOwnerIsPod(owner->kind)) {
                if (!xl6IrLocalPodValue(module, arg, owner->origin, owner->kind)) return 0;
                continue;
            }
            /* Storage eligibility is checked once per binding by
             * xl6IrVerifyLocalStreams. Verify the exact load here. */
            const XL6_IrNode* value = xl6IrNodeGet(module, owner->origin);
            const XL6_IrStorage* slot = xl6IrStorageGet(module, arg->targetSymbol);
            if (!value || arg->kind != XL6_IR_INSTR_LOAD || arg->origin != owner->origin ||
                !slot || slot->type != arg->type ||
                xl6IrLocalStreamType(&module->types, arg->type) != owner->kind ||
                (value->kind == XL6_IR_NODE_NAME ?
                    slot->symbol != value->targetSymbol ||
                    (slot->kind != XL6_IR_STORAGE_LOCAL && slot->kind != XL6_IR_STORAGE_GLOBAL) :
                    slot->kind != XL6_IR_STORAGE_TEMPORARY || slot->declaration != owner->origin))
                return 0;
        } else if (arg->type != operands->parameterTypes[p]) return 0;
        if (call->forwardLiterals[p] &&
            (arg->kind != XL6_IR_INSTR_CONST || arg->origin != call->forwardLiterals[p])) return 0;
    }
    /* A managed result needs at least one native input to select a span
     * overload. Fully managed calls retain the original resident entry. */
    if (!span && call->secondSpanArgument && !xl6IrLocalChaCha20Buffer(call)) {
        unsigned inputs = call->thirdSpanArgument ? 3 : 2;
        if (call->managedByteInputs == (1u << inputs) - 1u) return 0;
    }
    return 1;
}

/* Product binding protects the detached field in its own temporary before
 * any destination is initialized. Follow that exact ownership transfer. */
static bool xl6IrLocalLinesNextItemStore(const XL6_IrModule* module, const XL6_IrInstruction* store,
    const XL6_IrStorage* target, XL6_IrNodeId source)
{
    if (store->origin != target->declaration || store->operandCount != 1) return false;
    const XL6_IrInstruction* load = xl6IrValueDefinition(module, module->operands[store->firstOperand], NULL);
    const XL6_IrStorage* temp = load ? xl6IrStorageGet(module, load->targetSymbol) : NULL;
    const XL6_IrNode* call = xl6IrNodeGet(module, source);
    if (!temp || !call || temp->kind != XL6_IR_STORAGE_TEMPORARY || temp->type != target->type ||
        load->kind != XL6_IR_INSTR_LOAD || load->type != target->type || load->origin != call->parent ||
        temp->declaration != call->parent || load - module->instructions < 2 || store == module->instructions) return false;
    const XL6_IrInstruction* stage = load - 1;
    const XL6_IrInstruction* take = load - 2;
    const XL6_IrInstruction* move = store - 1;
    if (stage->kind != XL6_IR_INSTR_STORE || stage->targetSymbol != temp->symbol || stage->operandCount != 1 ||
        stage->firstOperand >= module->operandCount || module->operands[stage->firstOperand] != take->result ||
        move->kind != XL6_IR_INSTR_MOVE || move->targetSymbol != temp->symbol || move->operandCount != 1 ||
        move->firstOperand >= module->operandCount || module->operands[move->firstOperand] != load->result ||
        take->kind != XL6_IR_INSTR_PRODUCT_TAKE || take->type != target->type || take->elementIndex != 1 ||
        take->operandCount != 1 || take->firstOperand >= module->operandCount || take->origin != call->parent) return false;
    const XL6_IrInstruction* producer = xl6IrValueDefinition(module, module->operands[take->firstOperand], NULL);
    return producer && producer->kind == XL6_IR_INSTR_RUNTIME_CALL &&
        producer->runtimeOp == XL6_IR_RUNTIME_LOCAL_LINES_NEXT && producer->origin == source;
}

static const XL6_IrBlock* xl6IrFunctionInstructionBlock(const XL6_IrModule*, const XL6_IrFunction*, size_t);
static int xl6IrOwnedInputDominates(const XL6_IrModule*, const XL6_IrFunction*, size_t, size_t);

static XL6_IrTypeKind xl6IrLocalPodJoinKind(const XL6_IrModule* module, const XL6_IrStorage* storage,
    XL6_IrNodeId inputs[2])
{
    if (!storage || storage->kind != XL6_IR_STORAGE_TEMPORARY) return XL6_IR_TYPE_INVALID;
    XL6_IrTypeKind kinds[2];
    const XL6_IrTypeKind conditional = xl6IrLocalPodConditionalKind(module, storage->declaration, inputs, kinds);
    return conditional ? conditional : xl6IrLocalXidCoalesceKind(module, storage->declaration, inputs);
}

static const XL6_IrInstruction* xl6IrLocalPodJoinTail(const XL6_IrModule* module, const XL6_IrBlock* block)
{
    return block && block->instructionCount ?
        &module->instructions[block->firstInstruction + block->instructionCount - 1] : NULL;
}

static bool xl6IrVerifyLocalPodJoinEdges(const XL6_IrModule* module, const XL6_IrFunction* function,
    const XL6_IrInstruction* branch, const XL6_IrInstruction* trueExit, const XL6_IrInstruction* falseExit)
{
    for (size_t b = function->firstBlock; b < function->firstBlock + function->blockCount; ++b) {
        const XL6_IrBlock* block = &module->blocks[b];
        const XL6_IrInstruction* tail = xl6IrLocalPodJoinTail(module, block);
        if (!tail || tail == branch || tail == trueExit || tail == falseExit) continue;
        const XL6_IrBlockId edges[] = {tail->trueTarget, tail->falseTarget};
        for (size_t e = 0; e < 2; ++e)
            if (edges[e] == branch->trueTarget || edges[e] == branch->falseTarget || edges[e] == trueExit->trueTarget)
                return false;
    }
    return true;
}

static const XL6_IrInstruction* xl6IrLocalPodConditionalExit(const XL6_IrModule* module,
    const XL6_IrFunction* function, const XL6_IrBlock* entry, const XL6_IrBlock* merge,
    const XL6_IrInstruction* store, XL6_IrNodeId arm, XL6_IrTypeKind kind)
{
    const size_t index = (size_t)(store - module->instructions);
    const XL6_IrBlock* stored = xl6IrFunctionInstructionBlock(module, function, index);
    const XL6_IrInstruction* exit = xl6IrLocalPodJoinTail(module, stored);
    if (!entry->instructionCount || !exit || exit != store + 1 || exit->kind != XL6_IR_INSTR_JUMP ||
        exit->trueTarget != (XL6_IrBlockId)(merge - module->blocks + 1) ||
        (entry->firstInstruction != index && !xl6IrOwnedInputDominates(module, function, entry->firstInstruction, index)))
        return NULL;
    const XL6_IrInstruction* value = xl6IrValueDefinition(module, module->operands[store->firstOperand], NULL);
    return value && xl6IrLocalPodValue(module, value, arm, kind) ? exit : NULL;
}

static bool xl6IrVerifyLocalPodConditional(const XL6_IrModule* module, const XL6_IrFunction* function,
    const XL6_IrInstruction* branch, const XL6_IrInstruction* load, const XL6_IrInstruction* stores[2],
    const XL6_IrNodeId arms[2], XL6_IrTypeKind kind)
{
    const XL6_IrBlock* yes = &module->blocks[branch->trueTarget - 1];
    const XL6_IrBlock* no = &module->blocks[branch->falseTarget - 1];
    const XL6_IrBlock* split = xl6IrFunctionInstructionBlock(module, function, (size_t)(branch - module->instructions));
    const XL6_IrBlock* merge = xl6IrFunctionInstructionBlock(module, function, (size_t)(load - module->instructions));
    const XL6_IrNodeId predicate = xl6IrLocalStreamChild(module, xl6IrNodeGet(module, branch->origin), 0);
    const XL6_IrInstruction* test = xl6IrValueDefinition(module, module->operands[branch->firstOperand], NULL);
    const XL6_IrType* boolean = test ? xl6IrTypeGet(&module->types, test->type) : NULL;
    if (!split || !merge || merge == split || merge == yes || merge == no || yes == split || no == split ||
        load != &module->instructions[merge->firstInstruction] || xl6IrLocalPodJoinTail(module, split) != branch ||
        !boolean || boolean->cAbi != XL6_IR_C_ABI_BOOL || (test->origin != predicate && test->origin != branch->origin))
        return false;
    for (size_t i = 0; i < 2; ++i) {
        const XL6_IrInstruction* yesExit = xl6IrLocalPodConditionalExit(module, function, yes, merge, stores[i], arms[0], kind);
        if (!yesExit) continue;
        const XL6_IrInstruction* noExit = xl6IrLocalPodConditionalExit(module, function, no, merge, stores[1-i], arms[1], kind);
        if (noExit && xl6IrVerifyLocalPodJoinEdges(module, function, branch, yesExit, noExit)) return true;
    }
    return false;
}

/* A private join is written on exactly the two selected edges. The present
 * edge projects the tested optional, and the fallback edge owns evaluation
 * of the exact right operand. Error exits never initialize the join. */
static bool xl6IrVerifyLocalPodJoin(const XL6_IrModule* module, const XL6_IrStorage* slot,
    XL6_IrTypeKind kind, const XL6_IrNodeId inputs[2])
{
    const XL6_IrFunction* function = NULL;
    for (size_t f = 0; f < module->functionCount; ++f) {
        const XL6_IrFunction* candidate = &module->functions[f];
        if (candidate->declaration != slot->owner ||
            (candidate->kind != XL6_IR_FUNCTION_USER && candidate->kind != XL6_IR_FUNCTION_MODULE_INIT)) continue;
        if (function) return false;
        function = candidate;
    }
    if (!function) return false;
    const XL6_IrInstruction* branch = NULL;
    const XL6_IrInstruction* load = NULL;
    const XL6_IrInstruction* stores[2];
    size_t count = 0;
    for (size_t p = function->firstInstruction; p < function->firstInstruction + function->instructionCount; ++p) {
        const XL6_IrInstruction* i = &module->instructions[p];
        if (i->origin == slot->declaration && i->kind == XL6_IR_INSTR_BRANCH) {
            if (branch) return false;
            branch = i;
        }
        if (i->targetSymbol != slot->symbol) continue;
        if (i->origin != slot->declaration || i->type != slot->type) return false;
        if (i->kind == XL6_IR_INSTR_STORE && i->operandCount == 1 && count < 2) stores[count++] = i;
        else if (i->kind == XL6_IR_INSTR_LOAD && !load && !i->operandCount) load = i;
        else return false;
    }
    if (!load) return false;
    const bool conditional = xl6IrNodeGet(module, slot->declaration)->kind == XL6_IR_NODE_CONDITIONAL;
    const bool leftNull = xl6IrLocalXidLiteralNull(xl6IrNodeGet(module, inputs[0]));
    const bool rightNull = xl6IrLocalXidLiteralNull(xl6IrNodeGet(module, inputs[1]));
    if (!conditional && (leftNull || rightNull)) {
        if (branch || count != 1 || load != stores[0] + 1) return false;
        const XL6_IrInstruction* source = xl6IrValueDefinition(module, module->operands[stores[0]->firstOperand], NULL);
        return source && xl6IrLocalPodValue(module, source, inputs[leftNull ? 1 : 0], kind);
    }
    if (!branch || count != 2 || branch->operandCount != 1 ||
        branch->trueTarget <= function->firstBlock || branch->trueTarget > function->firstBlock + function->blockCount ||
        branch->falseTarget <= function->firstBlock || branch->falseTarget > function->firstBlock + function->blockCount ||
        branch->trueTarget == branch->falseTarget) return false;
    if (conditional) return xl6IrVerifyLocalPodConditional(module, function, branch, load, stores, inputs, kind);
    const XL6_IrInstruction* test = xl6IrValueDefinition(module, module->operands[branch->firstOperand], NULL);
    if (!test || test->kind != XL6_IR_INSTR_RUNTIME_CALL || test->runtimeOp != XL6_IR_RUNTIME_LOCAL_XID_SYNTAX ||
        test->origin != slot->declaration || test->operandCount != 1 ||
        test->type != xl6IrFindCanonicalBoolType(module)) return false;
    const XL6_IrValueId left = module->operands[test->firstOperand];
    const XL6_IrBlock* present = &module->blocks[branch->falseTarget - 1];
    const XL6_IrBlock* fallback = &module->blocks[branch->trueTarget - 1];
    const XL6_IrInstruction* presentExit = xl6IrLocalPodJoinTail(module, present);
    const XL6_IrBlock* merge = xl6IrFunctionInstructionBlock(module, function, (size_t)(load - module->instructions));
    const XL6_IrBlock* split = xl6IrFunctionInstructionBlock(module, function, (size_t)(branch - module->instructions));
    if (!merge || !split || merge == present || merge == fallback || merge == split ||
        xl6IrLocalPodJoinTail(module, split) != branch || load != &module->instructions[merge->firstInstruction] ||
        !presentExit || presentExit->kind != XL6_IR_INSTR_JUMP || presentExit->trueTarget != (XL6_IrBlockId)(merge - module->blocks + 1))
        return false;
    const bool unwrap = kind == XL6_IR_TYPE_LOCAL_XID;
    if (present->instructionCount != (unwrap ? 3u : 2u)) return false;
    const XL6_IrInstruction* presentStore = presentExit - 1;
    if (presentStore != stores[0] && presentStore != stores[1]) return false;
    const XL6_IrValueId selected = module->operands[presentStore->firstOperand];
    if (unwrap) {
        const XL6_IrInstruction* payload = presentStore - 1;
        if (payload->kind != XL6_IR_INSTR_RUNTIME_CALL || payload->runtimeOp != XL6_IR_RUNTIME_LOCAL_XID_SYNTAX ||
            payload->origin != slot->declaration || payload->type != slot->type || payload->result != selected ||
            payload->operandCount != 1 || module->operands[payload->firstOperand] != left) return false;
    } else if (selected != left) return false;

    const XL6_IrInstruction* fallbackStore = stores[presentStore == stores[0] ? 1 : 0];
    const size_t fallbackIndex = (size_t)(fallbackStore - module->instructions);
    const XL6_IrBlock* fallbackEnd = xl6IrFunctionInstructionBlock(module, function, fallbackIndex);
    const XL6_IrInstruction* fallbackExit = xl6IrLocalPodJoinTail(module, fallbackEnd);
    if (!fallbackExit || fallbackExit != fallbackStore + 1 || fallbackExit->kind != XL6_IR_INSTR_JUMP ||
        fallbackExit->trueTarget != presentExit->trueTarget || !fallback->instructionCount ||
        (fallback->firstInstruction != fallbackIndex &&
         !xl6IrOwnedInputDominates(module, function, fallback->firstInstruction, fallbackIndex))) return false;
    const XL6_IrInstruction* right = xl6IrValueDefinition(module, module->operands[fallbackStore->firstOperand], NULL);
    if (!right || !xl6IrLocalPodValue(module, right, inputs[1], kind)) return false;

    return xl6IrVerifyLocalPodJoinEdges(module, function, branch, presentExit, fallbackExit);
}

/* The checked projection must enter on the present edge of the test
 * of this very value. Require the absent edge to raise the usual error. */
static bool xl6IrVerifyLocalXidCheckedCast(const XL6_IrModule* module, const XL6_IrInstruction* unwrap)
{
    const size_t index = (size_t)(unwrap - module->instructions);
    const XL6_IrFunction* function = NULL;
    for (size_t f = 0; f < module->functionCount; ++f) {
        const XL6_IrFunction* candidate = &module->functions[f];
        if (index >= candidate->firstInstruction && index - candidate->firstInstruction < candidate->instructionCount) {
            function = candidate;
            break;
        }
    }
    if (!function || unwrap->operandCount != 1 ||
        unwrap->firstOperand >= module->operandCount) return false;
    const XL6_IrBlock* present = xl6IrFunctionInstructionBlock(module, function, index);
    if (!present || present->firstInstruction != index || present == &module->blocks[function->firstBlock])
        return false;
    const XL6_IrBlockId found = (XL6_IrBlockId)(present - module->blocks + 1);
    const XL6_IrInstruction* guard = NULL;
    for (size_t b = function->firstBlock; b < function->firstBlock + function->blockCount; ++b) {
        const XL6_IrInstruction* tail = xl6IrLocalPodJoinTail(module, &module->blocks[b]);
        if (!tail || (tail->trueTarget != found && tail->falseTarget != found)) continue;
        if (guard || tail->kind != XL6_IR_INSTR_BRANCH || tail->origin != unwrap->origin ||
            tail->falseTarget != found || tail->trueTarget == found ||
            tail->trueTarget <= function->firstBlock || tail->trueTarget > function->firstBlock + function->blockCount ||
            tail->operandCount != 1 || tail->firstOperand >= module->operandCount) return false;
        guard = tail;
    }
    if (!guard) return false;
    const XL6_IrInstruction* test = xl6IrValueDefinition(module, module->operands[guard->firstOperand], NULL);
    const XL6_IrBlock* absent = &module->blocks[guard->trueTarget - 1];
    const XL6_IrInstruction* raise = absent->instructionCount ? &module->instructions[absent->firstInstruction] : NULL;
    return test && test->kind == XL6_IR_INSTR_RUNTIME_CALL && test->runtimeOp == XL6_IR_RUNTIME_LOCAL_XID_SYNTAX &&
        test->origin == unwrap->origin && test->type == xl6IrFindCanonicalBoolType(module) &&
        test->operandCount == 1 && test->firstOperand < module->operandCount &&
        module->operands[test->firstOperand] == module->operands[unwrap->firstOperand] &&
        raise && raise->kind == XL6_IR_INSTR_ERROR_RAISE && raise->origin == unwrap->origin &&
        raise->immediateText && strcmp(raise->immediateText, "\"TypeError\"") == 0;
}

static int xl6IrVerifyLocalStreams(const XL6_IrModule* module, XL6_DiagList* diags)
{
    int hasLocalStream = 0;
    for (size_t n = 0; n < module->types.count && !hasLocalStream; ++n)
        hasLocalStream = module->types.items[n].cAbi == XL6_IR_C_ABI_C_BYTES ||
            module->types.items[n].cAbi == XL6_IR_C_ABI_STATIC_BYTES_VIEW ||
            xl6IrLocalStreamType(&module->types, (XL6_IrTypeId)(n + 1)) != 0;
    if (!hasLocalStream) return 1;
    XL6_IrNodeId origin = XL6_IR_NODE_INVALID;
    for (size_t n = 0; n < module->storageCount; ++n) {
        const XL6_IrStorage* storage = &module->storages[n];
        origin = storage->declaration;
        XL6_IrNodeId item = xl6IrLocalLinesLoopItemStorage(module, storage);
        if (item && xl6IrLocalLinesLoopItem(module, xl6IrNodeGet(module, item)) != storage->declaration) goto invalid;
        XL6_IrNodeId next = xl6IrLocalLinesNextItemStorage(module, storage);
        XL6_IrLocalStreamCall call;
        if (next && !xl6IrLocalLinesNextCall(module, next, &call)) goto invalid;
        XL6_IrNodeId init = xl6IrLocalReadSpanStorageInitializer(module, storage);
        const XL6_IrType* type = xl6IrTypeGet(&module->types, storage->type);
        if (type && type->cAbi == XL6_IR_C_ABI_STATIC_BYTES_VIEW && !init) goto invalid;
        if (init && xl6IrNodeGet(module, storage->declaration)->kind != XL6_IR_NODE_LOOP &&
            xl6IrLocalReadSpanInitializer(module, storage->declaration) != init) goto invalid;
        XL6_IrTypeKind kind = xl6IrLocalStreamType(&module->types, storage->type);
        if (!kind) continue;
        const XL6_IrNode* decl = xl6IrNodeGet(module, storage->declaration);
        if (!decl || storage->cellType) goto invalid;
        XL6_IrNodeId podInputs[2];
        XL6_IrTypeKind podJoin = xl6IrLocalPodJoinKind(module, storage, podInputs);
        if (podJoin) {
            if (kind != podJoin || !xl6IrVerifyLocalPodJoin(module, storage, kind, podInputs)) goto invalid;
        } else if (!xl6IrLocalOwnerStorageInitializer(module, storage)) goto invalid;
        if (decl->kind == XL6_IR_NODE_LOOP &&
            (kind == XL6_IR_TYPE_LOCAL_LINES || kind == XL6_IR_TYPE_LOCAL_PATH_ITERATOR ||
             kind == XL6_IR_TYPE_LOCAL_FS_DIR) &&
            xl6IrLoopResourceStorageTypeCompatible(module, decl, storage->type)) continue;
        const XL6_IrNodeId dirLoop = xl6IrLocalFsDirLoopItemStorage(module, storage);
        if (dirLoop) {
            if (xl6IrLocalFsDirLoopItem(module, xl6IrNodeGet(module, dirLoop)) != storage->declaration ||
                storage->owner != xl6IrCleanupEnclosingCallable(module, storage->declaration)) goto invalid;
            continue;
        }
        const XL6_IrTypeKind declared = podJoin ? podJoin : xl6IrLocalStreamClass(module, decl->storageType);
        if (declared != kind && (!xl6IrLocalRegexMatchKind(kind) ||
            (declared != XL6_IR_TYPE_LOCAL_REGEX_OFFSETS && !xl6IrLocalRegexMatchField(module, decl->storageType))))
            goto invalid;
        XL6_IrNodeId owner = xl6IrCleanupEnclosingCallable(module, storage->declaration);
        if ((storage->kind == XL6_IR_STORAGE_LOCAL || storage->kind == XL6_IR_STORAGE_GLOBAL) &&
            (decl->symbol != storage->symbol || storage->owner != owner))
            goto invalid;
        if (storage->kind == XL6_IR_STORAGE_TEMPORARY && storage->owner != (owner ? owner : module->root))
            goto invalid;
    }
    for (size_t n = 0; n < module->instructionCount; ++n) {
        const XL6_IrInstruction* i = &module->instructions[n];
        origin = i->origin;
        const XL6_IrTypeKind physical = xl6IrLocalStreamType(&module->types, i->type);
        const bool discardPod = xl6IrLocalOwnerIsPod(physical) && i->kind == XL6_IR_INSTR_DISCARD;
        if (physical == XL6_IR_TYPE_LOCAL_XID && i->kind == XL6_IR_INSTR_RUNTIME_CALL &&
            i->runtimeOp == XL6_IR_RUNTIME_LOCAL_XID_SYNTAX && xl6IrLocalXidCheckedCastOperand(module, i->origin) &&
            !xl6IrVerifyLocalXidCheckedCast(module, i)) goto invalid;
        const bool optionalXid = physical == XL6_IR_TYPE_LOCAL_XID_OPTIONAL &&
            i->kind == XL6_IR_INSTR_RUNTIME_CALL && i->runtimeOp == XL6_IR_RUNTIME_LOCAL_XID_SYNTAX;
        if (optionalXid) {
            XL6_IrLocalStreamCall call;
            if (!xl6IrLocalStreamInstructionCompatible(module, i, &call)) goto invalid;
        }
        if (physical && i->kind != XL6_IR_INSTR_LOAD &&
            i->kind != XL6_IR_INSTR_STORE && i->kind != XL6_IR_INSTR_RELEASE && !discardPod &&
            !(i->kind == XL6_IR_INSTR_RUNTIME_CALL && (xl6IrRuntimeOpIsLocalOwnerCreate(i->runtimeOp) ||
                ((physical == XL6_IR_TYPE_LOCAL_XID || optionalXid) && i->runtimeOp == XL6_IR_RUNTIME_LOCAL_XID_SYNTAX))))
            goto invalid;
        if (i->firstOperand > module->operandCount || i->operandCount > module->operandCount - i->firstOperand)
            continue;
        const XL6_IrStorage* storage = xl6IrStorageGet(module, i->targetSymbol);
        const XL6_IrNodeId pathItem = xl6IrLocalPathLoopItemStorage(module, storage);
        const XL6_IrNodeId dirLoop = xl6IrLocalFsDirLoopItemStorage(module, storage);
        if (dirLoop) {
            if (i->type != storage->type) goto invalid;
            if (i->kind == XL6_IR_INSTR_STORE) {
                const XL6_IrInstruction* input = i->operandCount == 1 ?
                    xl6IrValueDefinition(module, module->operands[i->firstOperand], NULL) : NULL;
                if (!input || input->kind != XL6_IR_INSTR_RUNTIME_CALL ||
                    input->runtimeOp != XL6_IR_RUNTIME_LOCAL_FS_DIR_SNAPSHOT ||
                    input->origin != dirLoop || i->origin != dirLoop || input->type != i->type) goto invalid;
                continue;
            }
            if (i->kind != XL6_IR_INSTR_LOAD && i->kind != XL6_IR_INSTR_RELEASE) goto invalid;
        }
        const XL6_IrNodeId pathKind = storage && storage->declaration &&
            xl6IrLocalPathLoopKindStorage(module, storage->declaration) == storage ? storage->declaration : 0;
        if (pathItem || pathKind) {
            if (i->type != storage->type) goto invalid;
            if (i->kind == XL6_IR_INSTR_STORE) {
                const XL6_IrInstruction* input = i->operandCount == 1 ?
                    xl6IrValueDefinition(module, module->operands[i->firstOperand], NULL) : NULL;
                if (i->origin != (pathItem ? pathItem : pathKind) || !input || input->origin != i->origin)
                    goto invalid;
                if (pathItem) {
                    const XL6_IrStorage* temporary = xl6IrStorageGet(module, input->targetSymbol);
                    if (input->kind != XL6_IR_INSTR_LOAD || !temporary ||
                        temporary->kind != XL6_IR_STORAGE_TEMPORARY || temporary->type != i->type ||
                        temporary->owner != storage->owner || temporary->declaration != pathItem ||
                        input == module->instructions) goto invalid;
                    const XL6_IrInstruction* saved = input - 1;
                    if (saved->kind != XL6_IR_INSTR_STORE || saved->origin != pathItem ||
                        saved->targetSymbol != temporary->symbol || saved->operandCount != 1 ||
                        saved->firstOperand >= module->operandCount) goto invalid;
                    input = xl6IrValueDefinition(module, module->operands[saved->firstOperand], NULL);
                }
                if (!input || input->kind != XL6_IR_INSTR_RUNTIME_CALL || input->origin != i->origin ||
                    input->runtimeOp != (pathItem ? XL6_IR_RUNTIME_LOCAL_PATH_ITER_TEXT : XL6_IR_RUNTIME_LOCAL_PATH_ITER_KIND))
                    goto invalid;
            } else if (i->kind == XL6_IR_INSTR_LOAD) {
                if (xl6IrLocalPathLoopProjection(module, i->origin) != storage) goto invalid;
            } else if (i->kind != XL6_IR_INSTR_RELEASE || !pathItem) goto invalid;
        }
        XL6_IrNodeId item = xl6IrLocalLinesLoopItemStorage(module, storage);
        XL6_IrNodeId next = xl6IrLocalLinesNextItemStorage(module, storage);
        XL6_IrNodeId span = item ? item : xl6IrLocalReadSpanStorageInitializer(module, storage);
        const XL6_IrType* type = xl6IrTypeGet(&module->types, i->type);
        const bool staticView = type && type->cAbi == XL6_IR_C_ABI_STATIC_BYTES_VIEW;
        if (staticView && i->kind == XL6_IR_INSTR_DISCARD && i->operandCount == 1 &&
            !i->targetSymbol) {
            /* Dead trivial storage rewrites the initializer's store to a
             * discard. The same exact static producer must still feed it. */
            const XL6_IrInstruction* input =
                xl6IrValueDefinition(module, module->operands[i->firstOperand], NULL);
            XL6_IrNodeId initializer = xl6IrLocalReadSpanInitializer(module, i->origin);
            if (!initializer || !input || input->origin != initializer ||
                input->type != i->type || !xl6IrStaticBytesViewInstructionCompatible(module, input))
                goto invalid;
            continue;
        }
        if (staticView && (i->kind == XL6_IR_INSTR_RUNTIME_CALL
                ? !xl6IrStaticBytesViewInstructionCompatible(module, i)
                : !span || (i->kind != XL6_IR_INSTR_LOAD && i->kind != XL6_IR_INSTR_STORE))) goto invalid;
        if (next && (i->type != storage->type || (i->kind == XL6_IR_INSTR_STORE
            ? !xl6IrLocalLinesNextItemStore(module, i, storage, next)
            : i->kind != XL6_IR_INSTR_LOAD && i->kind != XL6_IR_INSTR_RELEASE))) goto invalid;
        if (span) {
            if (i->type != storage->type || (i->kind != XL6_IR_INSTR_STORE &&
                i->kind != XL6_IR_INSTR_LOAD && i->kind != XL6_IR_INSTR_RELEASE)) goto invalid;
            if (i->kind == XL6_IR_INSTR_LOAD) {
                const XL6_IrNode* read = xl6IrNodeGet(module, i->origin);
                if (read && (read->kind == XL6_IR_NODE_NAME || xl6IrLocalBytesCoalesceInput(module, read)) &&
                    xl6IrLocalReadSpanStorage(module, i->origin) != storage) goto invalid;
            }
            if (i->kind == XL6_IR_INSTR_STORE) {
                const XL6_IrInstruction* input = i->operandCount == 1 ?
                    xl6IrValueDefinition(module, module->operands[i->firstOperand], NULL) : NULL;
                XL6_IrRuntimeOp producer = item ? XL6_IR_RUNTIME_LOCAL_LINES_SNAPSHOT :
                    staticView ? XL6_IR_RUNTIME_STATIC_BYTES_VIEW : xl6IrLocalBytesConcat(module, span) ?
                    XL6_IR_RUNTIME_CBYTES_CONCAT : XL6_IR_RUNTIME_LOCAL_STREAM_READ_SPAN;
                if (!input || i->origin != (item ? item : storage->declaration) || input->origin != span ||
                    input->kind != XL6_IR_INSTR_RUNTIME_CALL || input->runtimeOp != producer) goto invalid;
            }
        }
        for (size_t p = 0; p < i->operandCount; ++p) {
            const XL6_IrInstruction* input = xl6IrValueDefinition(module, module->operands[i->firstOperand + p], NULL);
            const XL6_IrType* inputType = input ? xl6IrTypeGet(&module->types, input->type) : NULL;
            const bool staticInput = inputType && inputType->cAbi == XL6_IR_C_ABI_STATIC_BYTES_VIEW;
            if (staticInput && staticView && span && i->kind == XL6_IR_INSTR_STORE) continue;
            if (staticInput && xl6IrDirectBytesLiteral(module, i, p, input)) continue;
            if (staticInput || (input && input->kind == XL6_IR_INSTR_LOAD &&
                (xl6IrLocalReadSpanStorageInitializer(module, xl6IrStorageGet(module, input->targetSymbol)) ||
                 xl6IrLocalLinesLoopItemStorage(module, xl6IrStorageGet(module, input->targetSymbol)) ||
                 xl6IrLocalLinesNextItemStorage(module, xl6IrStorageGet(module, input->targetSymbol))))) {
                if (i->kind == XL6_IR_INSTR_RUNTIME_CALL) {
                    const XL6_IrNode* consumer = xl6IrNodeGet(module, i->origin);
                    if (i->runtimeOp == XL6_IR_RUNTIME_C_PRINT || i->runtimeOp == XL6_IR_RUNTIME_C_PRINTLN) {
                        const XL6_IrNode* args = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, consumer, 1));
                        const XL6_IrNode* arg = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, args, p));
                        if (xl6IrLocalStreamChild(module, arg, 0) == input->origin) continue;
                    }
                    if (i->runtimeOp != XL6_IR_RUNTIME_NONE &&
                        i->runtimeOp == xl6IrLocalReadSpanCompareOp(module, i->origin) &&
                        xl6IrLocalStreamChild(module, consumer, p) == input->origin) continue;
                    if (i->runtimeOp == XL6_IR_RUNTIME_CBYTES_CONCAT && xl6IrLocalBytesConcat(module, i->origin) &&
                        xl6IrLocalStreamChild(module, consumer, p) == input->origin) continue;
                }
                XL6_IrLocalStreamCall call;
                if (i->kind != XL6_IR_INSTR_RUNTIME_CALL) goto invalid;
                if (!p && (i->runtimeOp == XL6_IR_RUNTIME_CBYTES_AT || i->runtimeOp == XL6_IR_RUNTIME_CBYTES_LENGTH))
                    continue;
                if (i->runtimeOp == XL6_IR_RUNTIME_LOCAL_HASH &&
                    xl6IrLocalStreamInstructionCompatible(module, i, &call) && xl6IrLocalHashSpan(&call, p)) continue;
                if ((i->runtimeOp != XL6_IR_RUNTIME_LOCAL_LEAF_READ &&
                     i->runtimeOp != XL6_IR_RUNTIME_LOCAL_LEAF_CREATE &&
                     i->runtimeOp != XL6_IR_RUNTIME_LOCAL_STREAM_OPEN &&
                     i->runtimeOp != XL6_IR_RUNTIME_LOCAL_STREAM_CALL &&
                     i->runtimeOp != XL6_IR_RUNTIME_LOCAL_STREAM_READ_SPAN) ||
                    !xl6IrLocalStreamInstructionCompatible(module, i, &call) ||
                    !xl6IrLocalSpanInput(&call, p)) goto invalid;
            }
            if (!input || !xl6IrLocalStreamType(&module->types, input->type)) continue;
            if (i->kind == XL6_IR_INSTR_RUNTIME_CALL && p == 0 &&
                (i->runtimeOp == XL6_IR_RUNTIME_LOCAL_STREAM_CALL ||
                 i->runtimeOp == XL6_IR_RUNTIME_LOCAL_STREAM_READ_SPAN ||
                 i->runtimeOp == XL6_IR_RUNTIME_LOCAL_LEAF_READ || i->runtimeOp == XL6_IR_RUNTIME_LOCAL_REGEX_PRESENCE ||
                 i->runtimeOp == XL6_IR_RUNTIME_LOCAL_REGEX_OFFSETS || i->runtimeOp == XL6_IR_RUNTIME_LOCAL_LINES_NEXT ||
                 xl6IrRuntimeOpIsLocalLinesIteration(i->runtimeOp) || xl6IrRuntimeOpIsLocalPathIteration(i->runtimeOp) ||
                 xl6IrRuntimeOpIsLocalFsDirIteration(i->runtimeOp)))
                continue;
            if (i->kind == XL6_IR_INSTR_NULL_TEST && p == 0 && input->kind == XL6_IR_INSTR_LOAD) {
                const XL6_IrStorage* observed = xl6IrLocalRegexOffsetsNullSource(module, input->origin);
                const XL6_IrNode* name = xl6IrNodeGet(module, input->origin);
                if (observed && observed->symbol == input->targetSymbol && name->parent == i->origin)
                    continue;
            }
            if (i->kind == XL6_IR_INSTR_RUNTIME_CALL && xl6IrRuntimeOpIsLocalOwner(i->runtimeOp)) {
                XL6_IrLocalStreamCall call;
                if (p < XL6_IR_LOCAL_OWNER_PARAMETER_LIMIT &&
                    xl6IrLocalStreamInstructionCompatible(module, i, &call) &&
                    (call.ownerArguments[p].origin || (p == 0 && xl6IrLocalOwnerTransform(&call))))
                    continue;
            }
            if (i->kind == XL6_IR_INSTR_STORE && p == 0) {
                XL6_IrNodeId podInputs[2];
                if (xl6IrLocalPodJoinKind(module, storage, podInputs)) continue;
                if (storage && storage->declaration == i->origin &&
                    xl6IrLocalPodValue(module, input, input->origin, xl6IrLocalStreamType(&module->types, storage->type)) &&
                    xl6IrLocalOwnerStorageInitializer(module, storage) == input->origin) continue;
                const XL6_IrNodeId alias = storage ? xl6IrLocalPodAliasOperand(module, storage->declaration) : 0;
                if (alias && storage->declaration == i->origin &&
                    xl6IrLocalPodValue(module, input, alias, xl6IrLocalStreamType(&module->types, storage->type)) &&
                    xl6IrLocalOwnerStorageInitializer(module, storage) == i->origin) continue;
            }
            if (!xl6IrRuntimeOpIsLocalOwnerCreate(input->runtimeOp) || p != 0) goto invalid;
            if (i->kind == XL6_IR_INSTR_ERROR_TEST || (discardPod && input->type == i->type &&
                xl6IrLocalStreamInitializer(module, i->origin) == input->origin)) continue;
            if (i->kind == XL6_IR_INSTR_STORE) {
                if (storage && storage->declaration == i->origin &&
                    xl6IrLocalOwnerStorageInitializer(module, storage) == input->origin) continue;
            }
            goto invalid;
        }
    }
    return 1;
invalid:
    {
        const XL6_IrNode* node = xl6IrNodeGet(module, origin);
        if (diags)
            xl6DiagAddFile(diags, node ? node->errorSourcePath : NULL,
                node && node->span.line > 0 ? node->span.line : 1,
                node && node->span.column > 0 ? node->span.column : 1,
                "XLIR private native resource escapes its verified owner");
    }
    return 0;
}
