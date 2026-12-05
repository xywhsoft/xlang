/* Keep existing snapshot copies and their cleanup, substituting private
 * handles only for the exact resident factories and their verified consumers. */
static bool xl6IrLocalNetInterfaceTransform(const XL6_IrModule* module, XL6_IrLocalStreamCall* call,
    XL6_IrTypeId receiverType)
{
    static const XL6_IrLocalNetAddress address = {
        "xl6NetInterfaceAddressValueV1", NULL, XL6_IR_LOCAL_NET_ADDRESS_INTERFACE_ADDRESS, 1
    };
    const XL6_IrCallTarget* target = call->target;
    if (!call->site->receiver || target->kind != XL6_IR_CALL_TARGET_NATIVE_FACTORY || !target->cName ||
        target->returnType != call->site->resultType || target->parameterCount != call->site->argumentCount + 1 ||
        !target->parameterTypes || !target->parameterAbis || target->parameterAbis[0] != XL6_IR_PARAMETER_ABI_BORROW ||
        target->resultPhysicalAbi != XL6_IR_CALL_RESULT_PHYSICAL_NATIVE_CLASS_FIELD_TAKE ||
        target->errorPhysicalAbi != XL6_IR_CALL_ERROR_PHYSICAL_XRT_THREAD_ERROR ||
        !xl6IrLocalReadSpanSyncContext(module, call->site->origin)) return false;
    XL6_IrTypeKind resultKind = XL6_IR_TYPE_INVALID;
    const bool indexed = target->parameterCount == 2;
    if (call->ownerKind == XL6_IR_TYPE_LOCAL_NET_INTERFACE_LIST && indexed &&
        (!strcmp(target->cName, "xl6NetInterfacesGetV1") || !strcmp(target->cName, "xl6NetInterfacesItemV1")))
        resultKind = XL6_IR_TYPE_LOCAL_NET_INTERFACE;
    if (call->ownerKind == XL6_IR_TYPE_LOCAL_NET_INTERFACE && indexed && !strcmp(target->cName, "xl6NetInterfaceAddressV1"))
        resultKind = XL6_IR_TYPE_LOCAL_NET_INTERFACE_ADDRESS;
    if (call->ownerKind == XL6_IR_TYPE_LOCAL_NET_INTERFACE_ADDRESS && !indexed && !strcmp(target->cName, address.name))
        resultKind = XL6_IR_TYPE_LOCAL_NET_ADDRESS;
    if (!resultKind || xl6IrLocalStreamClass(module, target->returnType) != resultKind) return false;
    const XL6_IrClassField* result = xl6IrResidentNativeResourceField(module, target->returnType, xl6IrLocalLeafDestroy(resultKind));
    const XL6_IrClassField* receiver = xl6IrResidentNativeResourceField(module, receiverType, xl6IrLocalLeafDestroy(call->ownerKind));
    if (!receiver || xl6IrCallTargetNativeClassPhysicalField(module, target, 0) != receiver || !result ||
        xl6IrCallTargetNativeClassResultField(module, target) != result ||
        !xl6IrRuntimeDirectBridgeTargetMatches(module, target)) return false;
    call->native = target;
    call->resultOwnerKind = resultKind;
    if (resultKind == XL6_IR_TYPE_LOCAL_NET_ADDRESS) call->netAddress = &address;
    return true;
}

/* A verified list lookup copies the borrowed address into private POD storage.
 * The standard index method must forward the original receiver and index. */
static bool xl6IrLocalNetAddressListAtCall(const XL6_IrModule* module, XL6_IrLocalStreamCall* call,
    XL6_IrTypeId listType)
{
    static const XL6_IrLocalNetAddress operation = {
        "xl6NetAddressListAtV1", "xl6NetAddressListAtRaw", XL6_IR_LOCAL_NET_ADDRESS_LIST_AT, 2
    };
    const XL6_IrCallTarget* target = call->target;
    if (!call->site->receiver || call->site->argumentCount != 1 || target->parameterCount != 2 ||
        !target->parameterTypes || target->returnType != call->site->resultType ||
        xl6IrLocalStreamClass(module, target->returnType) != XL6_IR_TYPE_LOCAL_NET_ADDRESS ||
        !xl6IrLocalReadSpanSyncContext(module, call->site->origin)) return false;
    const XL6_IrTypeId addressType = target->returnType;
    const XL6_IrTypeId indexType = target->parameterTypes[1];
    if (target->kind == XL6_IR_CALL_TARGET_INTERNAL) {
        const XL6_IrNode* decl = xl6IrNodeGet(module, target->declaration);
        const XL6_IrNode* owner = xl6IrNodeGet(module, xl6IrBuildEnclosingClass(module, target->declaration));
        const XL6_IrNode* params = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, decl, 1));
        XL6_IrLocalStreamCall forward;
        if (!owner || !(owner->flags & XL6_AST_FLAG_STDLIB_LOCAL_OWNER) || !params || params->childCount != 1 ||
            !xl6IrLocalDirectCall(module, xl6IrLocalSingleReturn(module, decl), &forward) ||
            forward.site->argumentCount != 1 || forward.site->resultType != addressType) return false;
        const XL6_IrNode* self = xl6IrNodeGet(module, forward.site->receiver);
        const XL6_IrNode* parameter = xl6IrNodeGet(module, xl6IrLocalStreamChild(module, params, 0));
        const XL6_IrCallArgument* binding = xl6IrCallSiteEvaluationArgument(module, forward.site, 0);
        const XL6_IrNode* index = binding ? xl6IrNodeGet(module, binding->expression) : NULL;
        if (!self || self->kind != XL6_IR_NODE_NAME || !self->text || strcmp(self->text, "self") ||
            self->storageType != listType || !parameter || !binding || binding->parameter != 0 ||
            binding->source != XL6_IR_CALL_ARGUMENT_EXPLICIT || !index || index->kind != XL6_IR_NODE_NAME ||
            index->targetSymbol != parameter->symbol || index->storageType != indexType) return false;
        target = forward.target;
    }
    const XL6_IrClassField* result = xl6IrResidentNativeResourceField(module, addressType, "xl6NetAddressDestroyV1");
    const XL6_IrClassField* list = xl6IrResidentNativeResourceField(module, listType, "xl6NetAddressListDestroyV1");
    if (!list || !result || !target->cName || strcmp(target->cName, operation.name) ||
        target->kind != XL6_IR_CALL_TARGET_NATIVE_FACTORY || target->returnType != addressType ||
        target->parameterCount != 2 || !target->parameterTypes || !target->parameterAbis ||
        target->parameterTypes[0] != listType || target->parameterTypes[1] != indexType ||
        target->parameterAbis[0] != XL6_IR_PARAMETER_ABI_BORROW || target->parameterAbis[1] != XL6_IR_PARAMETER_ABI_VALUE ||
        xl6IrCallTargetNativeClassPhysicalField(module, target, 0) != list ||
        xl6IrCallTargetNativeClassResultField(module, target) != result ||
        target->resultPhysicalAbi != XL6_IR_CALL_RESULT_PHYSICAL_NATIVE_CLASS_FIELD_TAKE ||
        target->errorPhysicalAbi != XL6_IR_CALL_ERROR_PHYSICAL_FOREIGN_SCOPE ||
        !xl6IrRuntimeDirectBridgeTargetMatches(module, target)) return false;
    call->native = target;
    call->netAddress = &operation;
    return true;
}

/* Only resident, immutable address operations can use the private POD. The
 * DNS constructor and all unverified consumers still receive class values. */
static int xl6IrLocalNetAddressCall(const XL6_IrModule* module,
    XL6_IrLocalStreamCall* call, XL6_IrTypeId ownerType)
{
#define ADDRESS(Name, Native, Result, Count) \
    {"xl6NetAddress" #Name "V1", Native, XL6_IR_LOCAL_NET_ADDRESS_##Result, Count}
    static const XL6_IrLocalNetAddress operations[] = {
        ADDRESS(Default, "xl6NetAddressDefaultRaw", CREATE, 0),
        ADDRESS(Parse, "xl6NetAddressParseRaw", CREATE, 2),
        ADDRESS(Endpoint, "xl6NetAddressEndpointRaw", CREATE, 2),
        ADDRESS(Any, "xl6NetAddressAnyRaw", CREATE, 2),
        ADDRESS(Loopback, "xl6NetAddressLoopbackRaw", CREATE, 2),
        {"xl6NetLocalAddressV1", "xl6NetLocalAddressRaw", XL6_IR_LOCAL_NET_ADDRESS_CREATE, 1},
        ADDRESS(Unmap, "xrtNetAddrUnmap", CREATE, 1),
        ADDRESS(WithPort, "xl6NetAddressWithPortRaw", CREATE, 2),
        ADDRESS(WithScope, "xl6NetAddressWithScopeRaw", CREATE, 2),
        ADDRESS(Family, "Family", FIELD, 1),
        ADDRESS(Port, "Port", FIELD, 1),
        ADDRESS(Scope, "Scope", FIELD, 1),
        ADDRESS(IsUnspecified, "xrtNetAddrIsUnspecified", PREDICATE, 1),
        ADDRESS(IsLoopback, "xrtNetAddrIsLoopback", PREDICATE, 1),
        ADDRESS(IsMulticast, "xrtNetAddrIsMulticast", PREDICATE, 1),
        ADDRESS(IsLinkLocal, "xrtNetAddrIsLinkLocal", PREDICATE, 1),
        ADDRESS(IsPrivate, "xrtNetAddrIsPrivate", PREDICATE, 1),
        ADDRESS(IsMapped, "xrtNetAddrIsMapped", PREDICATE, 1),
        ADDRESS(Equal, "xrtNetAddrEqual", PREDICATE, 2),
        ADDRESS(SameIP, "xrtNetAddrSameIP", PREDICATE, 2),
        ADDRESS(Compare, "xrtNetAddrCompare", COMPARE, 2),
        ADDRESS(Text, "xl6NetAddressFormatRaw", TEXT, 1),
        ADDRESS(EndpointText, "xl6NetAddressFormatRaw", ENDPOINT_TEXT, 1),
        ADDRESS(Bytes, "xrtMalloc", BYTES, 1)
    };
#undef ADDRESS
    const XL6_IrCallTarget* target = call->target;
    if (!target->cName || target->returnType != call->site->resultType ||
        target->parameterCount != call->site->argumentCount + !!call->site->receiver ||
        (target->parameterCount && (!target->parameterTypes || !target->parameterAbis ||
            !target->parameterPhysicalAbis)) || !xl6IrLocalReadSpanSyncContext(module, call->site->origin)) return 0;
    const XL6_IrLocalNetAddress* operation = NULL;
    for (size_t i = 0; i < sizeof(operations) / sizeof(operations[0]); ++i) {
        if (strcmp(target->cName, operations[i].name)) continue;
        operation = &operations[i];
        break;
    }
    if (!operation || target->parameterCount != operation->parameterCount) return 0;
    if (operation->result == XL6_IR_LOCAL_NET_ADDRESS_CREATE) {
        const bool receiver = call->site->receiver != 0;
        if (!xl6IrLocalOwnerNativeFactory(module, target, call->ownerKind, receiver)) return 0;
        if (!strcmp(operation->native, "xl6NetLocalAddressRaw") &&
            !xl6IrRuntimeDirectBridgeTargetMatches(module, target)) return 0;
        const XL6_IrCallParameterPhysicalAbi first = target->parameterCount
            ? target->parameterPhysicalAbis[0] : XL6_IR_CALL_PARAMETER_PHYSICAL_DIRECT;
        if (receiver != (first == XL6_IR_CALL_PARAMETER_PHYSICAL_NATIVE_CLASS_HANDLE_BORROW)) return 0;
        if (receiver) {
            const XL6_IrClassField* field = xl6IrCallTargetNativeClassResultField(module, target);
            if (target->returnType != ownerType || !field || !target->parameterAbis ||
                target->parameterAbis[0] != XL6_IR_PARAMETER_ABI_BORROW ||
                xl6IrCallTargetNativeClassPhysicalField(module, target, 0) != field) return 0;
        }
    } else {
        const XL6_IrClassField* field = xl6IrResidentNativeResourceField(module, ownerType,
            xl6IrLocalLeafDestroy(call->ownerKind));
        const XL6_IrType* output = xl6IrTypeGet(&module->types, target->returnType);
        const bool text = operation->result == XL6_IR_LOCAL_NET_ADDRESS_TEXT ||
            operation->result == XL6_IR_LOCAL_NET_ADDRESS_ENDPOINT_TEXT;
        const bool bytes = operation->result == XL6_IR_LOCAL_NET_ADDRESS_BYTES;
        const bool fallible = text || bytes;
        const XL6_IrCAbi abi = text ? XL6_IR_C_ABI_MANAGED_STRING : bytes ? XL6_IR_C_ABI_MANAGED_BYTES :
            operation->result == XL6_IR_LOCAL_NET_ADDRESS_PREDICATE ? XL6_IR_C_ABI_BOOL : XL6_IR_C_ABI_I64;
        if (!call->site->receiver || !field || !output || output->kind != XL6_IR_TYPE_BUILTIN || output->cAbi != abi ||
            target->kind != XL6_IR_CALL_TARGET_EXTERN_C || target->runtimeBridge != XL6_IR_RUNTIME_BRIDGE_TEXT_VALUE ||
            target->resultPhysicalAbi != XL6_IR_CALL_RESULT_PHYSICAL_DIRECT ||
            target->resultConversionAbi != XL6_IR_CALL_RESULT_CONVERSION_DIRECT ||
            target->errorAbi != (fallible ? XL6_IR_ERROR_ABI_MAY_RAISE : XL6_IR_ERROR_ABI_NO_RAISE) ||
            target->errorPhysicalAbi != (fallible ? XL6_IR_CALL_ERROR_PHYSICAL_XRT_THREAD_ERROR :
                XL6_IR_CALL_ERROR_PHYSICAL_NONE)) return 0;
        for (size_t p = 0; p < operation->parameterCount; ++p) {
            if (target->parameterTypes[p] != ownerType || target->parameterAbis[p] != XL6_IR_PARAMETER_ABI_BORROW ||
                xl6IrCallTargetNativeClassPhysicalField(module, target, p) != field) return 0;
        }
        if (operation->parameterCount == 2 && !xl6IrLocalBindOwnerArgument(module, call, 1, call->ownerKind))
            return 0;
    }
    call->native = target;
    call->netAddress = operation;
    return 1;
}
