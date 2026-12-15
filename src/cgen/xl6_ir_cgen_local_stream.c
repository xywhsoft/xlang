static bool xl6IrCgenLocalStreamByteParameter(const XL6_IrModule* module,
    const XL6_IrCallTarget* target, size_t index)
{
    const XL6_IrType* type = xl6IrTypeGet(&module->types, target->parameterTypes[index]);
    return type && type->cAbi == XL6_IR_C_ABI_C_BYTES &&
        target->parameterPhysicalAbis[index] == XL6_IR_CALL_PARAMETER_PHYSICAL_C_SPAN_BORROW;
}

static const char* xl6IrCgenRegexCaptureDetail(XL6_IrLocalRegexUse use)
{
    if (use == XL6_IR_LOCAL_REGEX_USE_SPANS) return "XL6_REGEX_CAPTURE_SPANS";
    if (use == XL6_IR_LOCAL_REGEX_USE_GROUPS) return "XL6_REGEX_CAPTURE_GROUPS";
    return "XL6_REGEX_CAPTURE_NONE";
}

static void xl6IrCgenEmitLocalNetAddress(XL6_Output* out, const XL6_IrInstruction* instruction,
    const XL6_IrValueId* arguments, const XL6_IrLocalNetAddress* operation, bool receiver)
{
    const unsigned result = instruction->result;
    switch (operation->result) {
    case XL6_IR_LOCAL_NET_ADDRESS_INTERFACE_ADDRESS:
        xl6OutputPrintf(out, "    v%u = (xnetaddr){0};\n    bool projection_ok_%u;\n"
            "    { const xnetinterfaceaddress* entry = v%u;\n"
            "      const xnetaddr* address = entry ? &entry->Address : NULL;\n"
            "      projection_ok_%u = xl6NetAddressValidFamily(address) && xrtGetError() == NULL;\n"
            "      if (projection_ok_%u) v%u = *address; }\n",
            result, result, arguments[0], result, result, result);
        break;
    case XL6_IR_LOCAL_NET_ADDRESS_LIST_AT:
        xl6OutputPrintf(out, "    v%u = (xnetaddr){0};\n"
            "    { const xnetaddr* address = %s(v%u, v%u);\n"
            "      if (address && xl6NetAddressValidFamily(address)) v%u = *address; }\n",
            result, operation->native, arguments[0], arguments[1], result);
        break;
    case XL6_IR_LOCAL_NET_ADDRESS_CREATE:
        xl6OutputPrintf(out, "    v%u = (xnetaddr){0};\n    bool projection_ok_%u = %s(",
            result, result, operation->native);
        for (size_t p = 0; p < instruction->operandCount; ++p)
            xl6OutputPrintf(out, "%sv%u, ", !p && receiver ? "&" : "", arguments[p]);
        xl6OutputPrintf(out, "&v%u) && xrtGetError() == NULL;\n", result);
        break;
    case XL6_IR_LOCAL_NET_ADDRESS_FIELD:
        xl6OutputPrintf(out, "    v%u = v%u.%s;\n", result, arguments[0], operation->native);
        break;
    case XL6_IR_LOCAL_NET_ADDRESS_PREDICATE:
    case XL6_IR_LOCAL_NET_ADDRESS_COMPARE:
        xl6OutputPrintf(out, "    v%u = %s(&v%u", result, operation->native, arguments[0]);
        if (instruction->operandCount == 2) xl6OutputPrintf(out, ", &v%u", arguments[1]);
        xl6OutputPuts(");\n", out);
        break;
    case XL6_IR_LOCAL_NET_ADDRESS_TEXT:
    case XL6_IR_LOCAL_NET_ADDRESS_ENDPOINT_TEXT:
        xl6OutputPrintf(out, "    v%u = %s(&v%u, %s);\n", result, operation->native, arguments[0],
            operation->result == XL6_IR_LOCAL_NET_ADDRESS_ENDPOINT_TEXT ? "true" : "false");
        break;
    case XL6_IR_LOCAL_NET_ADDRESS_BYTES:
        xl6OutputPrintf(out,
            "    bool projection_ok_%u;\n"
            "    { size_t length = v%u.Family == XNET_FAMILY_IPV4 ? 4u : 16u;\n"
            "      void* data = %s(length);\n"
            "      projection_ok_%u = data != NULL && xrtGetError() == NULL;\n"
            "      if (projection_ok_%u) {\n"
            "          memcpy(data, v%u.Address, length);\n"
            "          v%u = (XL6_COwnedV1){data, length, NULL};\n"
            "      } else {\n"
            "          xerror* error = xrtTakeError();\n"
            "          xrtFree(data); xrtClearError(); xrtSetErrorTake(error);\n"
            "          v%u = (XL6_COwnedV1){0};\n"
            "      }\n"
            "    }\n", result, arguments[0], operation->native, result, result, arguments[0], result, result);
        break;
    }
}

static void xl6IrCgenEmitHashByteView(XL6_Output* out, const XL6_IrModule* module,
    XL6_IrValueId value, const char* name)
{
    const XL6_IrInstruction* argument = xl6IrCgenValueDefinition(module, value, NULL);
    const XL6_IrType* type = argument ? xl6IrTypeGet(&module->types, argument->type) : NULL;
    if (type && type->cAbi == XL6_IR_C_ABI_MANAGED_BYTES)
        xl6OutputPrintf(out, "      xbytesview %s = xlir_hash_bytes_view(v%u);\n", name, value);
    else xl6OutputPrintf(out, "      xbytesview %s = {(const uint8*)v%u.Data, v%u.Size};\n", name, value, value);
}

/* Borrow only after all expressions have been evaluated and anchored.
 * Preserve the native key-before-message validation and error ordering. */
static void xl6IrCgenEmitLocalHmac(XL6_Output* out, const XL6_IrModule* module,
    const XL6_IrInstruction* instruction, const XL6_IrLocalStreamCall* call)
{
    const XL6_IrValueId* args = module->operands + instruction->firstOperand;
    const unsigned result = instruction->result;
    const XL6_IrType* data = xl6IrTypeGet(&module->types, call->target->parameterTypes[1]);
    xl6OutputPrintf(out, "    v%u = (XL6_COwnedV1){0};\n    bool projection_ok_%u = false;\n    {\n", result, result);
    for (size_t p = 0; p < 2; ++p) {
        const char* name = p ? "data" : "key";
        if (p && call->digestBuffer)
            xl6OutputPrintf(out,
                "        extern void* xl6BufferHandleV1(void*);\n"
                "        const xbuffer* buffer = xl6BufferHandleV1(v%u);\n"
                "        if (buffer && xrtGetError() == NULL) ", args[p]);
        else if (call->managedByteInputs & (1u << p))
            xl6OutputPrintf(out,
                "      xbytesview %s;\n"
                "      if (!v%u || !xrtValueGetBytes(v%u, &%s)) xrtSetErrorKind(XERR_ARGUMENT);\n"
                "      else ", name, args[p], args[p], name);
        else xl6OutputPrintf(out, "      xbytesview %s = {(const uint8*)v%u.Data, v%u.Size};\n      ",
            name, args[p], args[p]);
        if (!p) xl6OutputPuts("if (xlir_digest_prefix(&key, -1, false)) {\n", out);
    }
    xl6OutputPrintf(out, "projection_ok_%u = %s(key, %s, v%u, %s, &v%u);\n      }\n    }\n",
        result, call->digest->helper, call->digestBuffer ? "xrtBufferView(buffer)" : "data", args[2],
        data->cAbi == XL6_IR_C_ABI_MANAGED_STRING ? "true" : "false", result);
}

/* Material is always consumed in full. Resolve the message only after all
 * arguments (including counter and size) have been evaluated. */
static void xl6IrCgenEmitLocalChaCha20(XL6_Output* out, const XL6_IrModule* module,
    const XL6_IrInstruction* instruction, const XL6_IrLocalStreamCall* call)
{
    const XL6_IrValueId* args = module->operands + instruction->firstOperand;
    const unsigned result = instruction->result;
    xl6OutputPrintf(out, "    v%u = (XL6_COwnedV1){0};\n    bool projection_ok_%u = false;\n    do {\n",
        result, result);
    for (size_t p = 0; p < 3; ++p) {
        const char* name = p == 0 ? "key" : p == 1 ? "nonce" : "data";
        if (p == 2 && call->binaryOutput->inputAbi == XL6_IR_C_ABI_MANAGED_STRING) {
            xl6OutputPrintf(out,
                "      xstrview text = v%u;\n"
                "      if (!xl6TextSelectRaw(&text, v%u)) break;\n"
                "      xbytesview data = {(const uint8*)text.Data, text.Size};\n", args[p], args[4]);
            break;
        }
        if (call->ownerArguments[p].origin)
            xl6OutputPrintf(out,
                "      const xbuffer* buffer = xl6BufferChecked(v%u);\n"
                "      if (!buffer) break;\n"
                "      xbytesview data = xrtBufferView(buffer);\n", args[p]);
        else if (call->managedByteInputs & (1u << p))
            xl6OutputPrintf(out,
                "      xbytesview %s;\n"
                "      if (!v%u || !xrtValueGetBytes(v%u, &%s)) { xrtSetErrorKind(XERR_ARGUMENT); break; }\n",
                name, args[p], args[p], name);
        else xl6OutputPrintf(out, "      xbytesview %s = {(const uint8*)v%u.Data, v%u.Size};\n",
            name, args[p], args[p]);
        if (p < 2) xl6OutputPrintf(out, "      if (!xl6BufferSelect(&%s, -1)) break;\n", name);
        else xl6OutputPrintf(out, "      if (!xl6BufferSelect(&data, v%u)) break;\n", args[4]);
    }
    xl6OutputPrintf(out,
        "      bytes output = %s(key, nonce, data, v%u);\n"
        "      if (!output) break;\n"
        "      v%u = (XL6_COwnedV1){output, data.Size, NULL};\n"
        "      projection_ok_%u = true;\n    } while (0);\n", call->binaryOutput->raw, args[3], result, result);
}

static void xl6IrCgenEmitLocalThrow(XL6_Output* out, const char* kind, const XL6_IrNode* failure,
    const XL6_IrNode* message)
{
    xl6OutputPrintf(out, "        xrtSetErrorTake(xl6ErrorCreateV1(\"%s\","
        " (xstrview){(const char*)(const unsigned char[]){", kind);
    for (size_t p = 0; p < message->literalSize; ++p)
        xl6OutputPrintf(out, "0x%02x,", (unsigned)message->literalData[p]);
    xl6OutputPrintf(out, "0}, %zu}, %d, %d));\n",
        message->literalSize, failure->span.line, failure->span.column);
}

static void xl6IrCgenEmitLocalHash(XL6_Output* out, const XL6_IrModule* module,
    const XL6_IrInstruction* instruction, const XL6_IrLocalStreamCall* call)
{
    const XL6_IrValueId* args = module->operands + instruction->firstOperand;
    const unsigned result = instruction->result;
    const bool buffer = call->ownerArguments[0].origin != 0;
    const bool keyed = call->hash.keyFailure != NULL;
    xl6OutputPrintf(out, "    v%u = 0;\n    bool projection_ok_%u = true;\n    {\n", result, result);
    if (keyed) {
        xl6IrCgenEmitHashByteView(out, module, args[1], "key");
        xl6OutputPuts("      if (key.Size != 16u) {\n", out);
        xl6IrCgenEmitLocalThrow(out, "ValueError", call->hash.keyFailure, call->hash.keyMessage);
        xl6OutputPrintf(out, "        projection_ok_%u = false;\n", result);
        xl6OutputPuts("      } else ", out);
    } else xl6OutputPuts("      ", out);
    const XL6_IrValueId size = args[instruction->operandCount - 1];
    xl6OutputPrintf(out, "if (v%u < -1) {\n", size);
    xl6IrCgenEmitLocalThrow(out, "RangeError", call->failure, call->message);
    xl6OutputPrintf(out, "        projection_ok_%u = false;\n", result);
    xl6OutputPuts("      } else {\n", out);
    if (buffer) {
        xl6OutputPrintf(out,
            "        extern void* xl6BufferHandleV1(void*);\n"
            "        const xbuffer* buffer = xl6BufferHandleV1(v%u);\n"
            "        projection_ok_%u = buffer != NULL && xrtGetError() == NULL;\n"
            "        xbytesview data = projection_ok_%u ? (xbytesview){buffer->Data, buffer->Size} : (xbytesview){0};\n"
            "        if (projection_ok_%u) ", args[0], result, result, result);
    } else {
        xl6IrCgenEmitHashByteView(out, module, args[0], "data");
        xl6OutputPuts("        ", out);
    }
    xl6OutputPrintf(out, "v%u = %s(data.Data, xlir_hash_limit(data.Size, v%u)", result, call->hash.symbol, size);
    if (keyed) xl6OutputPuts(", xl6SipHashKey16(key.Data)", out);
    else if (instruction->operandCount == 3) xl6OutputPrintf(out, ", v%u", args[1]);
    xl6OutputPuts(");\n      }\n    }\n", out);
}

static void xl6IrCgenEmitLocalSipHasher(XL6_Output* out, const XL6_IrModule* module,
    const XL6_IrInstruction* instruction, const XL6_IrLocalStreamCall* call)
{
    const XL6_IrRuntimeBridgeOperation op = call->native->runtimeBridgeOperation;
    const XL6_IrValueId* args = module->operands + instruction->firstOperand;
    const unsigned result = instruction->result;
    if (op == XL6_IR_RUNTIME_BRIDGE_OPERATION_SIPHASHER_CREATE) {
        xl6OutputPrintf(out, "    v%u = NULL;\n    {\n", result);
        xl6IrCgenEmitHashByteView(out, module, args[0], "key");
        xl6OutputPuts("      if (key.Size != 16u) {\n", out);
        if (call->failure) xl6IrCgenEmitLocalThrow(out, "ValueError", call->failure, call->message);
        else xl6OutputPuts("        xrtSetErrorKind(XERR_VALUE);\n", out);
        xl6OutputPrintf(out,
            "      } else {\n"
            "        xlir_siphasher64* hasher = xrtMalloc(sizeof(*hasher));\n"
            "        if (hasher && xrtGetError() == NULL) {\n"
            "          hasher->key = xl6SipHashKey16(key.Data);\n"
            "          xrtSipHashInit(&hasher->state, hasher->key);\n"
            "          v%u = hasher;\n"
            "        } else xrtFree(hasher);\n"
            "      }\n    }\n", result);
        return;
    }
    if (op == XL6_IR_RUNTIME_BRIDGE_OPERATION_SIPHASHER_CLONE) {
        xl6OutputPrintf(out,
            "    v%u = xrtMalloc(sizeof(xlir_siphasher64));\n"
            "    if (v%u && xrtGetError() == NULL) memcpy(v%u, v%u, sizeof(xlir_siphasher64));\n"
            "    else { xrtFree(v%u); v%u = NULL; }\n", result, result, result, args[0], result, result);
        return;
    }
    xl6OutputPrintf(out, "    v%u = 0;\n    bool projection_ok_%u;\n"
        "    {\n      xlir_siphasher64* hasher = v%u;\n", result, result, args[0]);
    if (call->sipUpdateFailure) {
        const XL6_IrValueId size = args[2];
        xl6OutputPrintf(out, "      if (v%u < -1) {\n", size);
        xl6IrCgenEmitLocalThrow(out, "RangeError", call->failure, call->message);
        xl6OutputPuts("      } else {\n", out);
        if (op == XL6_IR_RUNTIME_BRIDGE_OPERATION_SIPHASHER_UPDATE_RAW)
            xl6OutputPrintf(out,
                "        extern void* xl6BufferHandleV1(void*);\n"
                "        const xbuffer* buffer = xl6BufferHandleV1(v%u);\n"
                "        xbytesview data = buffer ? (xbytesview){buffer->Data, buffer->Size} : (xbytesview){0};\n"
                "        if (buffer && xrtGetError() == NULL)\n", args[1]);
        else xl6IrCgenEmitHashByteView(out, module, args[1], "data");
        xl6OutputPrintf(out, "        v%u = xrtSipHashUpdate(&hasher->state, data.Data, xlir_hash_limit(data.Size, v%u));\n"
            "        if (!v%u && xrtGetError() == NULL) {\n", result, size, result);
        xl6IrCgenEmitLocalThrow(out, "RangeError", call->sipUpdateFailure, call->sipUpdateMessage);
        xl6OutputPuts("        }\n      }\n", out);
    } else if (op == XL6_IR_RUNTIME_BRIDGE_OPERATION_SIPHASHER_RESET)
        xl6OutputPrintf(out, "      xrtSipHashInit(&hasher->state, hasher->key);\n      v%u = true;\n", result);
    else if (op == XL6_IR_RUNTIME_BRIDGE_OPERATION_SIPHASHER_DIGEST)
        xl6OutputPrintf(out, "      v%u = xrtSipHashFinal(&hasher->state);\n", result);
    else
        xl6OutputPrintf(out, "      v%u = hasher->state.Total;\n", result);
    xl6OutputPrintf(out, "      projection_ok_%u = xrtGetError() == NULL;\n    }\n", result);
}

static void xl6IrCgenEmitLocalXid(XL6_Output* out, const XL6_IrModule* module,
    const XL6_IrInstruction* instruction, const XL6_IrLocalStreamCall* call)
{
    const unsigned result = instruction->result;
    const XL6_IrValueId* args = instruction->operandCount ? module->operands + instruction->firstOperand : NULL;
    if (call->ownerKind == XL6_IR_TYPE_LOCAL_XID_OPTIONAL) {
        xl6OutputPrintf(out,
            "    v%u = (xlir_xid_optional){0};\n"
            "    bool projection_ok_%u;\n"
            "    { extern const char* xl6ErrorKindNameV1(const xerror*);\n"
            "      v%u.Has = xrtXidParse(v%u, &v%u.Value);\n"
            "      const xerror* error = xrtGetError();\n"
            "      projection_ok_%u = error == NULL;\n"
            "      if (error && strcmp(xl6ErrorKindNameV1(error), \"ValueError\") == 0) {\n"
            "        xrtErrorFree(xrtTakeError());\n"
            "        v%u = (xlir_xid_optional){0};\n"
            "        projection_ok_%u = xrtGetError() == NULL;\n"
            "      }\n    }\n", result, result, result, args[0], result, result, result, result);
        return;
    }
    if (call->xidSyntax == XL6_IR_LOCAL_XID_SYNTAX_WRAP) {
        xl6OutputPrintf(out, "    v%u = (xlir_xid_optional){.Has = true, .Value = v%u};\n", result, args[0]);
        return;
    }
    if (call->xidSyntax == XL6_IR_LOCAL_XID_SYNTAX_EMPTY) {
        xl6OutputPrintf(out, "    v%u = (xlir_xid_optional){0};\n", result);
        return;
    }
    if (xl6IrLocalXidSyntaxIsOptionalCompare(call->xidSyntax)) {
        xl6OutputPrintf(out, "    v%u = %s(v%u.Has == v%u.Has && (!v%u.Has || xrtXidEqual(&v%u.Value, &v%u.Value)));\n",
            result, call->xidSyntax == XL6_IR_LOCAL_XID_SYNTAX_OPTIONAL_NOT_EQUAL ? "!" : "",
            args[0], args[1], args[0], args[0], args[1]);
        return;
    }
    if (call->xidSyntax >= XL6_IR_LOCAL_XID_SYNTAX_IS_NULL) {
        if (call->xidSyntax == XL6_IR_LOCAL_XID_SYNTAX_UNWRAP)
            xl6OutputPrintf(out, "    v%u = v%u.Value;\n", result, args[0]);
        else xl6OutputPrintf(out, "    v%u = %sv%u.Has;\n", result,
            call->xidSyntax == XL6_IR_LOCAL_XID_SYNTAX_IS_NULL ? "!" : "", args[0]);
        return;
    }
    const XL6_IrRuntimeBridgeKind op = call->native ? call->native->runtimeBridge :
        call->xidSyntax == XL6_IR_LOCAL_XID_SYNTAX_TEXT ? XL6_IR_RUNTIME_BRIDGE_XID_TO_STRING :
        XL6_IR_RUNTIME_BRIDGE_XID_EQUAL;
    switch (op) {
    case XL6_IR_RUNTIME_BRIDGE_XID_MAKE:
        xl6OutputPrintf(out, "    v%u = (xid){0};\n"
            "    bool projection_ok_%u = xrtXidMake(&v%u) && xrtGetError() == NULL;\n", result, result, result);
        break;
    case XL6_IR_RUNTIME_BRIDGE_XID_PARSE:
        xl6OutputPrintf(out, "    v%u = (xid){0};\n"
            "    bool projection_ok_%u = xrtXidParse(v%u, &v%u) && xrtGetError() == NULL;\n",
            result, result, args[0], result);
        break;
    case XL6_IR_RUNTIME_BRIDGE_XID_FROM_BYTES:
        xl6OutputPrintf(out, "    v%u = (xid){0};\n    bool projection_ok_%u = false;\n    {\n", result, result);
        if (call->spanArgument) {
            xl6IrCgenEmitHashByteView(out, module, args[0], "view");
            xl6OutputPuts("      ", out);
        }
        else xl6OutputPrintf(out, "      xbytesview view = {0};\n"
            "      if (!v%u || !xrtValueGetBytes(v%u, &view)) xrtSetErrorKind(XERR_TYPE);\n      else ",
            args[0], args[0]);
        xl6OutputPrintf(out,
            "if (view.Size != XID_BINARY_SIZE || !view.Data)\n"
            "        xrtSetErrorTake(xrtErrorCreate(XERR_VALUE, \"xlang.xid\", 0, \"XID requires exactly 24 bytes\"));\n"
            "      else {\n"
            "        memcpy(v%u.Data, view.Data, XID_BINARY_SIZE);\n"
            "        projection_ok_%u = xrtGetError() == NULL;\n      }\n    }\n", result, result);
        break;
    case XL6_IR_RUNTIME_BRIDGE_XID_TO_STRING:
        xl6OutputPrintf(out,
            "    v%u = (xlir_string){0};\n    bool projection_ok_%u;\n"
            "    { char text[XID_TEXT_CAPACITY];\n"
            "      if (xrtXidWrite(&v%u, text, sizeof(text)) && xrtGetError() == NULL)\n"
            "        v%u = xlir_string_from_utf8(text, XID_TEXT_SIZE);\n"
            "      projection_ok_%u = v%u.Data && xrtGetError() == NULL;\n"
            "      if (!projection_ok_%u && v%u.Data) {\n"
            "        xerror* error = xrtTakeError();\n"
            "        xlir_string_drop(v%u); v%u = (xlir_string){0};\n"
            "        xrtClearError(); xrtSetErrorTake(error);\n"
            "      }\n    }\n",
            result, result, args[0], result, result, result, result, result, result, result);
        break;
    case XL6_IR_RUNTIME_BRIDGE_XID_TO_BYTES:
        xl6OutputPrintf(out,
            "    v%u = (XL6_COwnedV1){0};\n    bool projection_ok_%u;\n"
            "    { void* data = xrtMalloc(XID_BINARY_SIZE);\n"
            "      projection_ok_%u = data && xrtGetError() == NULL;\n"
            "      if (projection_ok_%u) {\n"
            "        memcpy(data, v%u.Data, XID_BINARY_SIZE);\n"
            "        v%u = (XL6_COwnedV1){data, XID_BINARY_SIZE, NULL};\n"
            "      } else {\n"
            "        xerror* error = xrtTakeError();\n"
            "        xrtFree(data); xrtClearError(); xrtSetErrorTake(error);\n"
            "      }\n    }\n", result, result, result, result, args[0], result);
        break;
    case XL6_IR_RUNTIME_BRIDGE_XID_TIMESTAMP:
        xl6OutputPrintf(out, "    { xtime time = 0; (void)xrtXidTime(&v%u, &time); v%u = (int64_t)time; }\n",
            args[0], result);
        break;
    case XL6_IR_RUNTIME_BRIDGE_XID_COMPARE:
        xl6OutputPrintf(out, "    v%u = (int64_t)xrtXidCompare(&v%u, &v%u);\n", result, args[0], args[1]);
        break;
    case XL6_IR_RUNTIME_BRIDGE_XID_EQUAL:
        xl6OutputPrintf(out, "    v%u = %sxrtXidEqual(&v%u, &v%u);\n", result,
            call->xidSyntax == XL6_IR_LOCAL_XID_SYNTAX_NOT_EQUAL ? "!" : "", args[0], args[1]);
        break;
    case XL6_IR_RUNTIME_BRIDGE_XID_IS_ZERO:
        xl6OutputPrintf(out, "    v%u = xrtXidIsZero(&v%u);\n", result, args[0]);
        break;
    default:
        break;
    }
}

static void xl6IrCgenEmitLocalDateTime(XL6_Output* out, const XL6_IrModule* module,
    const XL6_IrInstruction* instruction, const XL6_IrLocalDateTime* operation)
{
    const unsigned result = instruction->result;
    const XL6_IrValueId* args = module->operands + instruction->firstOperand;
    switch (operation->result) {
    case XL6_IR_LOCAL_DATETIME_CREATE:
        xl6OutputPrintf(out, "    bool projection_ok_%u = %s(", result, operation->operation);
        for (size_t n = 0; n < instruction->operandCount; ++n)
            xl6OutputPrintf(out, "v%u, ", args[n]);
        xl6OutputPrintf(out, "&v%u) && xrtGetError() == NULL;\n"
            "    if (!projection_ok_%u && xrtGetError() == NULL) xrtSetErrorKind(XERR_ARGUMENT);\n", result, result);
        break;
    case XL6_IR_LOCAL_DATETIME_FIELD:
        xl6OutputPrintf(out, "    v%u = v%u.fields.%s;\n", result, args[0], operation->operation);
        break;
    case XL6_IR_LOCAL_DATETIME_TIME:
        xl6OutputPrintf(out, "    v%u = %s(&v%u);\n", result, operation->operation, args[0]);
        break;
    case XL6_IR_LOCAL_DATETIME_FROM_LOCAL:
        xl6OutputPrintf(out, "    { extern int64_t xl6TimeFromLocalV1(void*, int64_t);\n"
            "      v%u = xl6TimeFromLocalV1(&v%u, v%u); }\n", result, args[0], args[1]);
        break;
    case XL6_IR_LOCAL_DATETIME_FORMAT:
        xl6OutputPrintf(out, "    { extern xlir_string xl6DateTimeFormatV1(void*, xlir_string, int64_t);\n"
            "      v%u = xl6DateTimeFormatV1(&v%u, v%u, v%u); }\n", result, args[0], args[1], args[2]);
        break;
    }
}

static int xl6IrCgenEmitLocalStream(XL6_Output* out, const XL6_IrModule* module,
    const XL6_IrInstruction* instruction, size_t instructionIndex)
{
    XL6_IrLocalStreamCall call;
    if (!xl6IrLocalStreamInstructionCompatible(module, instruction, &call)) return 0;
    if (call.ownerKind == XL6_IR_TYPE_LOCAL_XID || call.ownerKind == XL6_IR_TYPE_LOCAL_XID_OPTIONAL) {
        xl6IrCgenEmitLocalXid(out, module, instruction, &call);
        return 1;
    }
    if (call.ownerKind == XL6_IR_TYPE_LOCAL_SIPHASHER) {
        xl6IrCgenEmitLocalSipHasher(out, module, instruction, &call);
        return 1;
    }
    if (call.hash.symbol) {
        xl6IrCgenEmitLocalHash(out, module, instruction, &call);
        return 1;
    }
    if (call.crc32) {
        const XL6_IrValueId* args = module->operands + instruction->firstOperand;
        const size_t data = instruction->operandCount - 2;
        xl6OutputPrintf(out, "    { extern int64_t %s(uint64_t, %s, int64_t);\n      v%u = %s(",
            call.native->cName, call.spanArgument ? "xbytesview" : "void*", instruction->result, call.native->cName);
        if (data) xl6OutputPrintf(out, "(uint64_t)v%u, ", args[0]);
        else xl6OutputPuts("0, ", out);
        if (call.spanArgument)
            xl6OutputPrintf(out, "(xbytesview){(const uint8*)v%u.Data, v%u.Size}", args[data], args[data]);
        else xl6OutputPrintf(out, "v%u", args[data]);
        xl6OutputPrintf(out, ", v%u); }\n", args[data + 1]);
        return 1;
    }
    if (call.dateTime) {
        xl6IrCgenEmitLocalDateTime(out, module, instruction, call.dateTime);
        return 1;
    }
    if (call.netAddress) {
        const XL6_IrValueId* args = instruction->operandCount ? module->operands + instruction->firstOperand : NULL;
        xl6IrCgenEmitLocalNetAddress(out, instruction, args, call.netAddress, call.site->receiver != 0);
        return 1;
    }
    const bool ownsText = (call.regexUse & XL6_IR_LOCAL_REGEX_USE_TEXT) != 0;
    const bool ownsNames = (call.regexUse & XL6_IR_LOCAL_REGEX_USE_NAMES) != 0;
    const XL6_IrLocalRegexUse captures = call.regexUse & XL6_IR_LOCAL_REGEX_USE_CAPTURE_MASK;
    if (instruction->runtimeOp == XL6_IR_RUNTIME_LOCAL_REGEX_PRESENCE) {
        unsigned result = instruction->result;
        const XL6_IrValueId* args = module->operands + instruction->firstOperand;
        xl6OutputPrintf(out, "    bool projection_ok_%u = xl6RegexMatchPresent(v%u, v%u, v%u, v%u, v%u, &v%u);\n",
            result, args[0], args[1], args[2], args[3], args[4], result);
        return 1;
    }
    if (instruction->runtimeOp == XL6_IR_RUNTIME_LOCAL_REGEX_OFFSETS) {
        unsigned result = instruction->result;
        const XL6_IrValueId* args = module->operands + instruction->firstOperand;
        if (ownsNames)
            xl6OutputPrintf(out, "    bool projection_ok_%u = xl6RegexNamedSearch(v%u, v%u, v%u, v%u, v%u, %s, %s, &v%u);\n",
                result, args[0], args[1], args[2], args[3], args[4], xl6IrCgenRegexCaptureDetail(captures),
                ownsText ? "true" : "false", result);
        else if (!ownsText && captures == XL6_IR_LOCAL_REGEX_USE_SPANS)
            xl6OutputPrintf(out, "    bool projection_ok_%u = xl6RegexOffsetsSearch(v%u, v%u, v%u, v%u, v%u, &v%u);\n",
                result, args[0], args[1], args[2], args[3], args[4], result);
        else
            xl6OutputPrintf(out, "    bool projection_ok_%u = %s(v%u, v%u, v%u, v%u, v%u, %s, &v%u);\n",
                result, ownsText ? "xl6RegexTextSearch" : "xl6RegexMetadataSearch",
                args[0], args[1], args[2], args[3], args[4], xl6IrCgenRegexCaptureDetail(captures), result);
        return 1;
    }
    if (call.ownerKind == XL6_IR_TYPE_LOCAL_REGEX_OFFSETS) {
        unsigned result = instruction->result;
        const XL6_IrValueId* args = module->operands + instruction->firstOperand;
        if (instruction->runtimeOp == XL6_IR_RUNTIME_LOCAL_LEAF_CREATE) {
            if (ownsNames)
                xl6OutputPrintf(out, "    v%u = xl6RegexNamedCreate(v%u, v%u, v%u, v%u, v%u, %s, %s);\n",
                    result, args[0], args[1], args[2], args[3], args[4], xl6IrCgenRegexCaptureDetail(captures),
                    ownsText ? "true" : "false");
            else if (!ownsText && captures == XL6_IR_LOCAL_REGEX_USE_SPANS)
                xl6OutputPrintf(out, "    v%u = xl6RegexOffsetsCreate(v%u, v%u, v%u, v%u, v%u);\n",
                    result, args[0], args[1], args[2], args[3], args[4]);
            else
                xl6OutputPrintf(out, "    v%u = %s(v%u, v%u, v%u, v%u, v%u, %s);\n",
                    result, ownsText ? "xl6RegexTextCreate" : "xl6RegexMetadataCreate",
                    args[0], args[1], args[2], args[3], args[4], xl6IrCgenRegexCaptureDetail(captures));
            xl6OutputPrintf(out, "    if (!v%u && !xrtGetError()) xrtSetErrorKind(XERR_ARGUMENT);\n", result);
        } else {
            const char* payload = ownsNames ? "xl6RegexNamedPayload(" : "";
            const char* payloadEnd = ownsNames ? ")" : "";
            const char* prefix = ownsNames ? "xl6RegexNamedOffsets(" : ownsText ? "xl6RegexTextOffsets(" : "";
            const char* suffix = ownsNames ? (ownsText ? ", true)" : ", false)") : ownsText ? ")" : "";
            switch (call.regexRead) {
            case XL6_IR_LOCAL_REGEX_READ_MATCHED:
            case XL6_IR_LOCAL_REGEX_READ_COUNT:
                xl6OutputPrintf(out, "    v%u = %s(%sv%u%s);\n", result,
                    call.regexRead == XL6_IR_LOCAL_REGEX_READ_MATCHED ? "xl6RegexOffsetsMatched" :
                                                                      "xl6RegexOffsetsCount", prefix, args[0], suffix);
                break;
            case XL6_IR_LOCAL_REGEX_READ_GROUP:
                xl6OutputPrintf(out, "    v%u = %s(%sv%u%s, v%u);\n", result,
                    captures == XL6_IR_LOCAL_REGEX_USE_SPANS ? "xl6RegexOffsetsGroupMatched" :
                                                               "xl6RegexMetadataGroupMatched",
                    prefix, args[0], suffix, args[1]);
                break;
            case XL6_IR_LOCAL_REGEX_READ_START:
            case XL6_IR_LOCAL_REGEX_READ_END:
                xl6OutputPrintf(out, "    v%u = xl6RegexOffsetsRead(%sv%u%s, v%u, %s);\n",
                    result, prefix, args[0], suffix, args[1], call.regexRead == XL6_IR_LOCAL_REGEX_READ_END ? "true" : "false");
                break;
            case XL6_IR_LOCAL_REGEX_READ_INPUT:
                xl6OutputPrintf(out, "    v%u = xl6RegexTextInput(%sv%u%s);\n", result, payload, args[0], payloadEnd);
                break;
            case XL6_IR_LOCAL_REGEX_READ_TEXT:
                xl6OutputPrintf(out, "    v%u = xl6RegexTextCapture(%sv%u%s, v%u);\n",
                    result, payload, args[0], payloadEnd, args[1]);
                break;
            case XL6_IR_LOCAL_REGEX_READ_NAME:
                xl6OutputPrintf(out, "    v%u = xl6RegexNamedCaptureName(v%u, %sv%u%s, v%u);\n",
                    result, args[0], prefix, args[0], suffix, args[1]);
                break;
            case XL6_IR_LOCAL_REGEX_READ_INDEX:
                xl6OutputPrintf(out, "    v%u = xl6RegexNamedCaptureIndex(v%u, v%u, v%u);\n", result,
                    args[0], args[1], args[2]);
                break;
            default:
                return 0;
            }
        }
        return 1;
    }
    if (instruction->runtimeOp == XL6_IR_RUNTIME_LOCAL_DIR_LIST_COUNT) {
        unsigned result = instruction->result;
        if (call.native->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_FS_DIR_ROOTS) {
            xl6OutputPrintf(out, "    bool projection_ok_%u = xlir_fs_dir_roots_count(&v%u);\n", result, result);
            return 1;
        }
        const XL6_IrValueId* args = module->operands + instruction->firstOperand;
        if (call.native->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_FS_DIR_ENTRIES) {
            if (instruction->operandCount == 5)
                xl6OutputPrintf(out, "    bool projection_ok_%u = xlir_fs_dir_match_count(v%u, v%u, v%u, v%u, v%u, &v%u);\n",
                    result, args[0], args[1], args[2], args[3], args[4], result);
            else xl6OutputPrintf(out, "    bool projection_ok_%u = xlir_fs_dir_records_count(v%u, v%u, v%u, v%u, &v%u);\n",
                    result, args[0], args[1], args[2], args[3], result);
            return 1;
        }
        const char* symbol = call.native->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_FS_DIR_GLOB
            ? "xlir_fs_dir_glob_count" : "xlir_fs_dir_list_count";
        xl6OutputPrintf(out, "    bool projection_ok_%u = %s(v%u, v%u, v%u, v%u, &v%u);\n",
            result, symbol, args[0], args[1], args[2], args[3], result);
        return 1;
    }
    if (instruction->runtimeOp == XL6_IR_RUNTIME_LOCAL_LINES_NEXT) {
        unsigned result = instruction->result;
        unsigned owner = module->operands[instruction->firstOperand];
        const char* product = xl6IrCgenType(module, instruction->type);
        if (!product) return 0;
        xl6OutputPrintf(out,
            "    v%u = (%s){0};\n"
            "    bool projection_ok_%u;\n"
            "    { extern bool xl6_xrt_io_lines_advance(void*);\n"
            "      extern int64_t xl6_xrt_io_lines_ending(void*);\n"
            "      bool found = xl6_xrt_io_lines_advance(v%u);\n"
            "      projection_ok_%u = xrtGetError() == NULL;\n"
            "      if (projection_ok_%u && found) {\n"
            "          xbytesview line = {0};\n"
            "          projection_ok_%u = xl6IoLinesSnapshot(v%u, &line) && xrtGetError() == NULL;\n"
            "          if (projection_ok_%u) {\n"
            "              int64_t ending = xl6_xrt_io_lines_ending(v%u);\n"
            "              projection_ok_%u = xrtGetError() == NULL;\n"
            "              if (projection_ok_%u) v%u = (%s){true, {(void*)line.Data, line.Size, NULL}, ending};\n"
            "          }\n"
            "          if (!projection_ok_%u) xrtFree((void*)line.Data);\n"
            "      }\n"
            "    }\n", result, product, result, owner, result, result, result, owner,
            result, owner, result, result, result, product, result);
        return 1;
    }
    if (instruction->runtimeOp == XL6_IR_RUNTIME_LOCAL_STREAM_READ_SPAN ||
        instruction->runtimeOp == XL6_IR_RUNTIME_LOCAL_LINES_SNAPSHOT) {
        unsigned result = instruction->result;
        const char* symbol = xl6IrLocalStreamReadSpanSymbol(&call);
        if (xl6IrLocalHmac(&call)) {
            xl6IrCgenEmitLocalHmac(out, module, instruction, &call);
            return 1;
        }
        if (call.digest) {
            unsigned input = module->operands[instruction->firstOperand];
            if (call.ownerArguments[0].kind == XL6_IR_TYPE_LOCAL_BUFFER) {
                xl6OutputPrintf(out,
                    "    v%u = (XL6_COwnedV1){0};\n"
                    "    bool projection_ok_%u;\n"
                    "    { extern void* xl6BufferHandleV1(void*);\n"
                    "      const xbuffer* buffer = xl6BufferHandleV1(v%u);\n"
                    "      projection_ok_%u = buffer && xrtGetError() == NULL &&\n"
                    "          %s(xrtBufferView(buffer), v%u, false, &v%u); }\n",
                    result, result, input, result, symbol, module->operands[instruction->firstOperand + 1], result);
                return 1;
            }
            const XL6_IrType* type = xl6IrTypeGet(&module->types, call.native->parameterTypes[0]);
            xl6OutputPrintf(out,
                "    v%u = (XL6_COwnedV1){0};\n"
                "    bool projection_ok_%u = %s((xbytesview){(const uint8*)v%u.Data, v%u.Size}, v%u, %s, &v%u);\n",
                result, result, symbol, input, input, module->operands[instruction->firstOperand + 1],
                type->cAbi == XL6_IR_C_ABI_MANAGED_STRING ? "true" : "false", result);
            return 1;
        }
        if (xl6IrLocalRandomByteSpan(&call)) {
            const XL6_IrValueId* args = module->operands + instruction->firstOperand;
            if (call.failure) {
                xl6OutputPrintf(out, "    v%u = (XL6_COwnedV1){0};\n"
                    "    if (v%u < 0) xrtSetErrorTake(xl6ErrorCreateV1(\"RangeError\", "
                    "(xstrview){(const char*)(const unsigned char[]){", result, args[0]);
                for (size_t n = 0; n < call.message->literalSize; ++n)
                    xl6OutputPrintf(out, "0x%02x,", (unsigned)call.message->literalData[n]);
                xl6OutputPrintf(out, "0}, %zu}, %d, %d));\n    else ", call.message->literalSize,
                    call.failure->span.line, call.failure->span.column);
            } else xl6OutputPuts("    ", out);
            if (call.site->receiver)
                xl6OutputPrintf(out, "v%u = %s(v%u, v%u);\n", result, symbol, args[0], args[1]);
            else xl6OutputPrintf(out, "v%u = %s(v%u);\n", result, symbol, args[0]);
            return 1;
        }
        if (xl6IrLocalChaCha20(&call)) {
            xl6IrCgenEmitLocalChaCha20(out, module, instruction, &call);
            return 1;
        }
        if (call.binaryOutput) {
            xl6OutputPrintf(out, "    bool projection_ok_%u;\n    { size_t length = 0;\n      bytes data = %s(", result, symbol);
            for (size_t i = 0; i < instruction->operandCount; ++i) {
                unsigned arg = module->operands[instruction->firstOperand + i];
                if (!i && call.binaryOutput->span)
                    xl6OutputPrintf(out, "(xbytesview){(const uint8*)v%u.Data, v%u.Size}, ", arg, arg);
                else
                    xl6OutputPrintf(out, "v%u, ", arg);
            }
            xl6OutputPrintf(out,
                "&length);\n"
                "      projection_ok_%u = data && length <= INT64_MAX && !xrtGetError();\n"
                "      if (projection_ok_%u) v%u = (XL6_COwnedV1){data, length, NULL};\n"
                "      else { xlir_binary_output_failed(data, length, %s); v%u = (XL6_COwnedV1){0}; }\n"
                "    }\n", result, result, result,
                call.binaryOutput->bit & (XL6_IR_LOCAL_CODEC_OUTPUT_MASK | XL6_IR_LOCAL_COMPRESS_OUTPUT_MASK)
                    ? "true" : "false", result);
            return 1;
        }
        if (call.ownerKind == XL6_IR_TYPE_LOCAL_BUFFER) {
            xl6OutputPrintf(out,
                "    { extern bool %s(void*, int64_t, xbytesview*);\n"
                "      xbytesview snapshot = {0};\n"
                "      if (!%s(v%u, v%u, &snapshot)) xl6ErrorScopeCaptureFailure(&fs%zu);\n"
                "      v%u = (XL6_COwnedV1){(void*)snapshot.Data, snapshot.Size, NULL};\n"
                "    }\n", symbol, symbol, module->operands[instruction->firstOperand],
                module->operands[instruction->firstOperand + 1], instructionIndex, result);
            return 1;
        }
        if (xl6IrLocalFsInfoNameBytes(&call) || xl6IrLocalDigestKind(call.ownerKind)) {
            xl6OutputPrintf(out, "    v%u = (XL6_COwnedV1){0};\n"
                "    bool projection_ok_%u = %s(v%u, &v%u);\n", result, result, symbol,
                module->operands[instruction->firstOperand], result);
            return 1;
        }
        if (xl6IrLocalFsFileRead(&call)) {
            const XL6_IrValueId* args = module->operands + instruction->firstOperand;
            xl6OutputPrintf(out, "    v%u = (XL6_COwnedV1){0};\n", result);
            if (call.failure) {
                xl6OutputPrintf(out, "    bool projection_ok_%u = false;\n    if (v%u < 0) {\n", result, args[3]);
                xl6IrCgenEmitLocalThrow(out, "RangeError", call.failure, call.message);
                xl6OutputPrintf(out, "    } else projection_ok_%u", result);
            } else xl6OutputPrintf(out, "    bool projection_ok_%u", result);
            xl6OutputPrintf(out, " = %s(v%u, v%u, v%u, v%u, &v%u);\n",
                symbol, args[0], args[1], args[2], args[3], result);
            return 1;
        }
        if (call.native->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_FS_WHOLE_READ) {
            xl6OutputPrintf(out,
                "    v%u = (XL6_COwnedV1){0};\n"
                "    bool projection_ok_%u = %s(v%u, v%u, &v%u);\n",
                result, result, symbol, module->operands[instruction->firstOperand],
                module->operands[instruction->firstOperand + 1], result);
            return 1;
        }
        if (call.native->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_IO_READ_FILE) {
            const XL6_IrValueId* args = module->operands + instruction->firstOperand;
            xl6OutputPrintf(out,
                "    bool projection_ok_%u = false;\n"
                "    v%u = (XL6_COwnedV1){0};\n"
                "    if (v%u < 0) {\n"
                "        xrtSetErrorTake(xl6ErrorCreateV1(\"RangeError\", (xstrview){"
                "(const char*)(const unsigned char[]){", result, result, args[1]);
            for (size_t n = 0; n < call.message->literalSize; ++n)
                xl6OutputPrintf(out, "0x%02x,", (unsigned)call.message->literalData[n]);
            xl6OutputPrintf(out,
                "0}, %zu}, %d, %d));\n"
                "    } else {\n"
                "        xbytesview span = {0};\n"
                "        if (%s((xstrview){v%u.Data, v%u.Size}, v%u, &span)) {\n"
                "            if (xrtGetError() != NULL) xrtFree((void*)span.Data);\n"
                "            else { v%u = (XL6_COwnedV1){(void*)span.Data, span.Size, NULL}; projection_ok_%u = true; }\n"
                "        }\n"
                "    }\n", call.message->literalSize, call.failure->span.line, call.failure->span.column,
                symbol, args[0], args[0], args[1], result, result);
            return 1;
        }
        if (call.native->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_IO_WRITER_TO_BYTES ||
            call.native->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_IO_LINES_BYTES) {
            unsigned owner = module->operands[instruction->firstOperand];
            xl6OutputPrintf(out,
                "    bool projection_ok_%u;\n"
                "    { xbytesview span = {0};\n"
                "      projection_ok_%u = %s(v%u, &span);\n"
                "      if (projection_ok_%u && xrtGetError() != NULL) {\n"
                "          xrtFree((void*)span.Data); span = (xbytesview){0}; projection_ok_%u = false;\n"
                "      }\n"
                "      v%u = (XL6_COwnedV1){(void*)span.Data, span.Size, NULL};\n"
                "    }\n", result, result, symbol, owner, result, result, result);
            return 1;
        }
        bool all = call.native->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_IO_READER_ALL;
        bool exact = call.native->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_IO_READER_EXACT;
        xl6OutputPrintf(out,
            "    bool projection_ok_%u;\n"
            "    { extern bool %s(void*, int64_t, %sxbytesview*);\n"
            "      xbytesview span;\n"
            "      projection_ok_%u = %s(v%u, v%u, %s&span);\n"
            "      if (projection_ok_%u && xrtGetError() != NULL) {\n"
            "          xrtFree((void*)span.Data); span = (xbytesview){0}; projection_ok_%u = false;\n"
            "      }\n"
            "      v%u = (XL6_COwnedV1){(void*)span.Data, span.Size, NULL};\n"
            "    }\n", result, symbol, all ? "" : "bool, ", result, symbol,
            module->operands[instruction->firstOperand], module->operands[instruction->firstOperand + 1],
            all ? "" : exact ? "true, " : "false, ", result, result, result);
        return 1;
    }
    if (xl6IrLocalFsFileWrite(&call)) {
        const XL6_IrValueId* args = module->operands + instruction->firstOperand;
        const XL6_IrValueId result = instruction->result;
        if (call.failure) {
            xl6OutputPrintf(out, "    v%u = 0;\n    if (v%u < 0) {\n", result, args[4]);
            xl6IrCgenEmitLocalThrow(out, "RangeError", call.failure, call.message);
            xl6OutputPuts("    } else\n", out);
        }
        if (call.spanArgument)
            xl6OutputPrintf(out, "    v%u = xlir_fs_file_write_span(v%u, (xbytesview){(const uint8*)v%u.Data, v%u.Size}, v%u, v%u, v%u);\n",
                result, args[0], args[1], args[1], args[2], args[3], args[4]);
        else
            xl6OutputPrintf(out, "    v%u = xl6_xrt_fs_file_write(v%u, v%u, v%u, v%u, v%u);\n",
                result, args[0], args[1], args[2], args[3], args[4]);
        return 1;
    }
    if (call.native->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_FS_WHOLE_WRITE) {
        const XL6_IrValueId* args = module->operands + instruction->firstOperand;
        xl6OutputPrintf(out,
            "    v%u = xlir_fs_whole_write_span(xlir_string_cstr(v%u), "
            "(xbytesview){(const uint8*)v%u.Data, v%u.Size}, v%u, v%u);\n",
            instruction->result, args[0], args[1], args[1], args[2], args[3]);
        return 1;
    }
    if (xl6IrLocalRandomText(&call)) {
        const XL6_IrValueId* args = module->operands + instruction->firstOperand;
        const size_t offset = call.site->receiver ? 1 : 0;
        const XL6_IrValueId count = args[offset], alphabet = args[offset + 1], limit = args[offset + 2];
        unsigned result = instruction->result;
        xl6OutputPrintf(out, "    v%u = (xlir_string){0};\n"
            "    if (v%u < 0 || v%u < -1) {\n"
            "      xrtSetErrorTake(xl6ErrorCreateV1(\"RangeError\", "
            "(xstrview){(const char*)(const unsigned char[]){", result, count, limit);
        for (size_t n = 0; n < call.message->literalSize; ++n)
            xl6OutputPrintf(out, "0x%02x,", (unsigned)call.message->literalData[n]);
        xl6OutputPrintf(out, "0}, %zu}, %d, %d));\n"
            "    } else {\n      const char* text = %s(", call.message->literalSize,
            call.failure->span.line, call.failure->span.column, call.native->cName);
        if (offset) xl6OutputPrintf(out, "v%u, ", args[0]);
        xl6OutputPrintf(out, "v%u.Data, v%u.Size, v%u, v%u);\n"
            "      if (text != NULL) v%u = (xlir_string){text, (size_t)v%u};\n"
            "    }\n", alphabet, alphabet, limit, count, result, count);
        return 1;
    }
    const bool open = xl6IrRuntimeOpIsLocalOwnerCreate(instruction->runtimeOp);
    const bool returnsVoid = call.native->returnType == XL6_IR_TYPE_INVALID;
    const char* resultType = xl6IrCgenType(module, instruction->type);
    const char* nativeResultType = returnsVoid ? "void" :
        call.spanResult ? xl6IrCgenType(module, call.native->returnType) : resultType;
    if (!resultType || !nativeResultType) return 0;
    /* The counted text entry forwards the original bytes to the same writer. */
    const bool ioWrite = call.native->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_IO_WRITE_FILE;
    const bool ioBufferWrite = call.native->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_IO_WRITE_BUFFER_FILE;
    const bool writerSpan = xl6IrLocalWriterByteSpan(&call);
    const bool memoryReaderSpan = xl6IrLocalReaderBytesFactory(&call) && call.spanArgument;
    const bool bufferReader = xl6IrLocalReaderBufferFactory(&call);
    const bool bufferWriter = call.native->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_IO_WRITER_BUFFER;
    const size_t bufferOperand = xl6IrLocalBufferArgumentOperand(&call);
    const bool bufferArgument = !call.digestBuffer && !xl6IrLocalDigestKind(call.ownerKind) &&
        call.ownerArguments[bufferOperand].kind == XL6_IR_TYPE_LOCAL_BUFFER;
    const bool randomFactory = open && call.ownerKind == XL6_IR_TYPE_LOCAL_RANDOM;
    const char* symbol = memoryReaderSpan ? "xl6IoReaderSnapshot" : bufferWriter ? "xl6IoBufferWriter" :
        ioWrite ? "xl6_xrt_io_write_text_file" : call.native->cName;
    if (randomFactory)
        symbol = call.native->runtimeBridgeOperation == XL6_IR_RUNTIME_BRIDGE_OPERATION_RNG_CREATE ?
            "xl6RandomStateCreate" : "xl6RandomStateCreateDefault";
    if (bufferReader)
        xl6OutputPrintf(out, "    { extern void* xl6BufferHandleV1(void*);\n"
            "      void* buffer = xl6BufferHandleV1(v%u);\n"
            "      v%u = buffer && xrtGetError() == NULL ? xl6IoReaderSnapshot(",
            module->operands[instruction->firstOperand], instruction->result);
    else if (memoryReaderSpan || bufferWriter || randomFactory)
        xl6OutputPrintf(out, "    {\n      v%u = %s(", instruction->result, symbol);
    else {
        xl6OutputPrintf(out, "    { extern %s %s(", nativeResultType, symbol);
        for (size_t n = 0; n < instruction->operandCount; ++n) {
            const char* type = ((ioWrite && n < 2) || (ioBufferWrite && !n) || (writerSpan && n == call.spanOperand)) ? "xstrview" :
                xl6IrCgenLocalStreamByteParameter(module, call.native, n) ? "xbytesview" :
                ((n == 0 && (!open || call.site->receiver)) || call.ownerArguments[n].origin) ? "void*" :
                xl6IrCgenType(module, call.native->parameterTypes[n]);
            const XL6_IrType* parameter = xl6IrTypeGet(&module->types, call.native->parameterTypes[n]);
            if (!ioWrite && parameter && parameter->cAbi == XL6_IR_C_ABI_MANAGED_BYTES) type = "const xvalue*";
            if (!n && call.site->receiver && call.ownerKind == XL6_IR_TYPE_LOCAL_NET_ADDRESS_LIST)
                type = !strcmp(symbol, "xl6NetAddressListCloneV1") ? "void*" : "const void*";
            else if (!n && call.site->receiver && (xl6IrLocalNetInterfaceKind(call.ownerKind) ||
                xl6IrLocalFsOwnerKind(call.ownerKind))) type = "void*";
            if (!type) return 0;
            xl6OutputPrintf(out, "%s%s", n ? ", " : "", type);
        }
        if (bufferArgument)
            xl6OutputPrintf(out, ");\n      extern void* xl6BufferHandleV1(void*);\n"
                "      void* buffer = xl6BufferHandleV1(v%u);\n"
                "      v%u = buffer && xrtGetError() == NULL ? %s(",
                module->operands[instruction->firstOperand + bufferOperand], instruction->result, symbol);
        else if (call.managedByteInputs) {
            /* A mixed call can borrow more than one already anchored value. */
            xl6OutputPuts(");\n", out);
            for (unsigned p = 0; p < instruction->operandCount; ++p)
                if (call.managedByteInputs & (1u << p)) xl6OutputPrintf(out, "      xbytesview view%u;\n", p);
            const char* prefix = "      if (";
            for (unsigned p = 0; p < instruction->operandCount; ++p) {
                if (!(call.managedByteInputs & (1u << p))) continue;
                unsigned value = module->operands[instruction->firstOperand + p];
                xl6OutputPrintf(out, "%s!v%u || !xrtValueGetBytes(v%u, &view%u)", prefix, value, value, p);
                prefix = " || ";
            }
            xl6OutputPrintf(out, ") { xrtSetErrorKind(XERR_ARGUMENT); v%u = (%s){0}; }\n"
                "      else v%u = %s(", instruction->result, resultType, instruction->result, symbol);
        } else if (call.spanResult) xl6OutputPrintf(out, ");\n      int64_t offset = %s(", symbol);
        else if (returnsVoid) xl6OutputPrintf(out, ");\n      %s(", symbol);
        else xl6OutputPrintf(out, ");\n      v%u = %s(", instruction->result, symbol);
    }
    for (size_t n = 0; n < instruction->operandCount; ++n) {
        unsigned value = module->operands[instruction->firstOperand + n];
        if ((ioWrite && n < 2) || (ioBufferWrite && !n) || (writerSpan && n == call.spanOperand))
            xl6OutputPrintf(out, "%s(xstrview){(const char*)v%u.Data, v%u.Size}", n ? ", " : "", value, value);
        else if (bufferArgument && n == bufferOperand)
            xl6OutputPrintf(out, "%s%s", n ? ", " : "", bufferReader ? "xrtBufferView((xbuffer*)buffer)" : "buffer");
        else if (call.managedByteInputs & (1u << n))
            xl6OutputPrintf(out, "%sview%u", n ? ", " : "", (unsigned)n);
        else if ((!n && memoryReaderSpan) || xl6IrCgenLocalStreamByteParameter(module, call.native, n))
            xl6OutputPrintf(out, "%s(xbytesview){(const uint8*)v%u.Data, v%u.Size}", n ? ", " : "", value, value);
        else xl6OutputPrintf(out, "%sv%u", n ? ", " : "", value);
    }
    if (bufferArgument)
        xl6OutputPrintf(out, ") : %s;\n", bufferReader ? "NULL" :
            (ioBufferWrite || call.native->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_IO_WRITER_ALL_BUFFER) ? "false" : "-1");
    else
        xl6OutputPuts(");\n", out);
    if (call.spanResult == XL6_IR_LOCAL_SPAN_RESULT_UTF8_VALID)
        xl6OutputPrintf(out, "      v%u = offset == -1;\n", instruction->result);
    else if (call.spanResult == XL6_IR_LOCAL_SPAN_RESULT_UTF8_VALID_AND_OFFSET)
        xl6OutputPrintf(out, "      v%u = (%s){offset == -1, offset};\n", instruction->result, resultType);
    else if (returnsVoid)
        xl6OutputPrintf(out, "      v%u = true;\n", instruction->result);
    if (randomFactory) {
        xl6OutputPrintf(out, "      if (!v%u && xrtGetError() == NULL) xrtSetErrorKind(XERR_ARGUMENT);\n",
            instruction->result);
    } else if (open) {
        unsigned result = instruction->result;
        const char* destroy = xl6IrCgenStorageReleaseFunction(xl6IrTypeGet(&module->types, instruction->type));
        if (!destroy) return 0;
        xl6OutputPrintf(out, "      if (v%u && xrtGetError() != NULL) { %s(v%u); v%u = NULL; }\n"
                            "      else if (!v%u && xrtGetError() == NULL) xrtSetErrorKind(XERR_ARGUMENT);\n",
            result, destroy, result, result, result);
    } else if (call.failure) {
        xl6OutputPrintf(out, "      if (xrtGetError() != NULL) v%u = false;\n      else if (!v%u) {\n"
            "          xrtSetErrorTake(xl6ErrorCreateV1(\"IOError\", (xlir_string){(const char*)(const unsigned char[]){",
            instruction->result, instruction->result);
        for (size_t n = 0; n < call.message->literalSize; ++n)
            xl6OutputPrintf(out, "0x%02x,", (unsigned)call.message->literalData[n]);
        xl6OutputPrintf(out, "0}, %zu}, %d, %d));\n      }\n",
            call.message->literalSize, call.failure->span.line, call.failure->span.column);
    }
    xl6OutputPuts("    }\n", out);
    return 1;
}
