static int xl6IrCgenEmitLocalStream(XL6_Output* out, const XL6_IrModule* module,
    const XL6_IrInstruction* instruction)
{
    XL6_IrLocalStreamCall call;
    if (!xl6IrLocalStreamInstructionCompatible(module, instruction, &call)) return 0;
    const bool open = instruction->runtimeOp == XL6_IR_RUNTIME_LOCAL_STREAM_OPEN;
    const char* resultType = xl6IrCgenType(module, instruction->type);
    if (!resultType) return 0;
    xl6OutputPrintf(out, "    { extern %s %s(", resultType, call.native->cName);
    for (size_t n = 0; n < instruction->operandCount; ++n) {
        const char* type = !open && n == 0 ? "void*" : xl6IrCgenType(module, call.native->parameterTypes[n]);
        const XL6_IrType* parameter = xl6IrTypeGet(&module->types, call.native->parameterTypes[n]);
        if (parameter && parameter->cAbi == XL6_IR_C_ABI_MANAGED_BYTES) type = "const xvalue*";
        if (!type) return 0;
        xl6OutputPrintf(out, "%s%s", n ? ", " : "", type);
    }
    xl6OutputPrintf(out, ");\n      v%u = %s(", instruction->result, call.native->cName);
    for (size_t n = 0; n < instruction->operandCount; ++n)
        xl6OutputPrintf(out, "%sv%u", n ? ", " : "", module->operands[instruction->firstOperand + n]);
    xl6OutputPuts(");\n", out);
    if (open) {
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
