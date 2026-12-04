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
            xl6IrLocalXidConditionalKind(module, origin, inputs, kinds) == kind;
    }
    return value->kind == XL6_IR_INSTR_LOAD && source && source->kind == XL6_IR_NODE_NAME && storage &&
        storage->symbol == source->targetSymbol && storage->type == value->type &&
        (storage->kind == XL6_IR_STORAGE_LOCAL || storage->kind == XL6_IR_STORAGE_GLOBAL);
}
