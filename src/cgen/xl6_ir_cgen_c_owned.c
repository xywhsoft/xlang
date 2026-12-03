/* Mechanical emission of verified C owner operations. */
static void xl6IrCgenEmitPrintTextView(XL6_Output* out, const XL6_IrModule* module,
    const XL6_IrInstruction* definition)
{
    if (xl6IrInstructionIsZeroPayload(module, definition)) {
        xl6OutputPuts("(xstrview){\"null\",4}", out);
        return;
    }
    const XL6_IrType* type = xl6IrTypeGet(&module->types, definition->type);
    unsigned value = (unsigned)definition->result;
    if (type->cAbi == XL6_IR_C_ABI_RUNTIME_ERROR_PTR) {
        xl6OutputPrintf(out, "v%u ? xrtErrorMessageView(v%u) : (xstrview){\"null\",4}", value, value);
        return;
    }
    if (type->kind == XL6_IR_TYPE_NULLABLE) {
        if (type->cAbi == XL6_IR_C_ABI_C_STRING)
            xl6OutputPrintf(out, "xl6COwnedIsNoneV1(v%u) ? (xstrview){\"null\",4} : ", value);
        else xl6OutputPrintf(out, "!v%u.Data ? (xstrview){\"null\",4} : ", value);
    }
    xl6OutputPrintf(out, "(xstrview){(const char*)v%u.Data,v%u.Size}", value, value);
}

static void xl6IrCgenEmitPrintText(XL6_Output* out, const XL6_IrModule* module, const XL6_IrInstruction* ins)
{
    unsigned result = (unsigned)ins->result;
    int newline = ins->runtimeOp == XL6_IR_RUNTIME_C_PRINTLN;
    if (!ins->operandCount) {
        xl6OutputPrintf(out, newline ? "    v%u = xrtConsoleWriteLine(XCONSOLE_STDOUT,(xstrview){\"\",0});\n"
                                     : "    v%u = true;\n", result);
    }
    for (size_t i = 0; i < ins->operandCount; ++i) {
        unsigned value = (unsigned)module->operands[ins->firstOperand + i];
        const XL6_IrInstruction* def = xl6IrCgenValueDefinition(module, value, NULL);
        if (i) xl6OutputPrintf(out, "    v%u = v%u && xrtConsoleWrite(XCONSOLE_STDOUT,(xstrview){\" \",1});\n", result, result);
        xl6OutputPrintf(out, "    v%u = ", result);
        if (i) xl6OutputPrintf(out, "v%u && ", result);
        xl6OutputPuts(newline && i + 1 == ins->operandCount ? "xrtConsoleWriteLine(XCONSOLE_STDOUT,"
                                                         : "xrtConsoleWrite(XCONSOLE_STDOUT,", out);
        xl6IrCgenEmitPrintTextView(out, module, def);
        xl6OutputPuts(");\n", out);
    }
    if (newline || ins->operandCount)
        xl6OutputPrintf(out, "    if (!v%u && !xrtGetError()) xrtSetErrorKind(XERR_IO);\n", result);
}

static void xl6IrCgenEmitPrintBytesPreparation(XL6_Output* out, const XL6_IrType* type,
    unsigned result, size_t i, unsigned value)
{
    int managed = type->cAbi == XL6_IR_C_ABI_MANAGED_BYTES;
    xl6OutputPrintf(out, "    xbytesview print_bytes_%u_%zu = {0};\n", result, i);
    if (type->kind == XL6_IR_TYPE_NULLABLE) {
        xl6OutputPrintf(out, "    bool print_bytes_present_%u_%zu = v%u && ", result, i, result);
        if (managed) xl6OutputPrintf(out, "v%u && xrtValueType(v%u);\n", value, value);
        else xl6OutputPrintf(out, "!xl6COwnedIsNoneV1(v%u);\n", value);
        xl6OutputPrintf(out, "    if (print_bytes_present_%u_%zu) {\n", result, i);
    } else xl6OutputPrintf(out, "    if (v%u) {\n", result);
    if (managed)
        xl6OutputPrintf(out, "        if (!xrtValueGetBytes(v%u,&print_bytes_%u_%zu)) abort();\n", value, result, i);
    else xl6OutputPrintf(out, "        print_bytes_%u_%zu = (xbytesview){(const uint8_t*)v%u.Data,v%u.Size};\n",
                         result, i, value, value);
    xl6OutputPrintf(out, "        v%u = xlir_print_bytes_check(print_bytes_%u_%zu.Size);\n    }\n", result, result, i);
}

static void xl6IrCgenBeginPrintScalar(XL6_Output* out, unsigned result, size_t i,
    const char* capacity, int tagged, unsigned value)
{
    xl6OutputPrintf(out, "    char print_number_%u_%zu[%s];\n    size_t print_size_%u_%zu = 0;\n",
                    result, i, capacity, result, i);
    xl6OutputPrintf(out, "    if (v%u", result);
    if (tagged) xl6OutputPrintf(out, " && v%u.hasValue", value);
    xl6OutputPuts(") {\n", out);
}

static void xl6IrCgenEmitPrintPreparation(XL6_Output* out, const XL6_IrModule* module,
    const XL6_IrInstruction* ins, size_t i)
{
    unsigned result = (unsigned)ins->result;
    unsigned value = (unsigned)module->operands[ins->firstOperand + i];
    const XL6_IrInstruction* def = xl6IrCgenValueDefinition(module, value, NULL);
    const XL6_IrType* type = xl6IrTypeGet(&module->types, def->type);
    XL6_IrPrintKind kind = xl6IrPrintOperandKind(module, ins, i);
    int tagged = type->cAbi == XL6_IR_C_ABI_TAGGED_NULLABLE && kind != XL6_IR_PRINT_VALUE;
    const char* field = tagged ? ".value" : "";
    switch (kind) {
    case XL6_IR_PRINT_TEXT:
    case XL6_IR_PRINT_BOOL:
        break;
    case XL6_IR_PRINT_BYTES:
        xl6IrCgenEmitPrintBytesPreparation(out, type, result, i, value);
        break;
    case XL6_IR_PRINT_SIGNED:
    case XL6_IR_PRINT_UNSIGNED:
    case XL6_IR_PRINT_PLATFORM_INTEGER:
    case XL6_IR_PRINT_CURRENCY:
        xl6IrCgenBeginPrintScalar(out, result, i,
            kind == XL6_IR_PRINT_CURRENCY ? "XRT_CURRENCY_TEXT_CAPACITY" : "21", tagged, value);
        if (kind == XL6_IR_PRINT_PLATFORM_INTEGER) {
            /* Match the target C implementation's char/wchar_t signedness. */
            XL6_IrCAbi abi = tagged ? xl6IrNullableScalarElementAbi(module, def->type) : type->cAbi;
            xl6OutputPrintf(out, "        v%u =\n#if %s < 0\n            xrtIntWrite(\n"
                                "#else\n            xrtUIntWrite(\n#endif\n            v%u%s,",
                            result, abi == XL6_IR_C_ABI_C_CHAR ? "CHAR_MIN" : "WCHAR_MIN", value, field);
        } else
            xl6OutputPrintf(out, "        v%u = %s(v%u%s,", result, kind == XL6_IR_PRINT_CURRENCY
                            ? "xrtCurrencyWrite" : (kind == XL6_IR_PRINT_SIGNED ? "xrtIntWrite" : "xrtUIntWrite"), value, field);
        if (kind != XL6_IR_PRINT_CURRENCY) xl6OutputPuts("10u,", out);
        xl6OutputPrintf(out, "print_number_%u_%zu,sizeof(print_number_%u_%zu),&print_size_%u_%zu%s);\n    }\n",
                        result, i, result, i, result, i, kind == XL6_IR_PRINT_CURRENCY ? "" : ",0");
        break;
    case XL6_IR_PRINT_CHAR:
        xl6IrCgenBeginPrintScalar(out, result, i, "4", tagged, value);
        xl6OutputPrintf(out, "        print_size_%u_%zu = xrtUtf8Encode(v%u%s,print_number_%u_%zu);\n"
                            "        v%u = print_size_%u_%zu != 0;\n"
                            "        if (!v%u) xrtSetErrorKind(XERR_VALUE);\n    }\n",
                        result, i, value, field, result, i,
                        result, result, i, result);
        break;
    case XL6_IR_PRINT_FLOAT:
        xl6IrCgenBeginPrintScalar(out, result, i, "128", tagged, value);
        xl6OutputPrintf(out, "        v%u = xrtNumFormatTo(v%u%s,(xstrview){\"\",0},"
                            "print_number_%u_%zu,sizeof(print_number_%u_%zu),&print_size_%u_%zu);\n    }\n",
                        result, value, field, result, i, result, i, result, i);
        break;
    case XL6_IR_PRINT_POINTER:
        xl6IrCgenBeginPrintScalar(out, result, i, "128", tagged, value);
        xl6OutputPrintf(out, "        int written = snprintf(print_number_%u_%zu,sizeof(print_number_%u_%zu),\"%%p\",v%u%s);\n"
                            "        v%u = written >= 0 && (size_t)written < sizeof(print_number_%u_%zu);\n"
                            "        if (v%u) print_size_%u_%zu = (size_t)written;\n"
                            "        else xrtSetErrorKind(XERR_RANGE);\n    }\n",
                        result, i, result, i, value, field,
                        result, result, i, result, result, i);
        break;
    case XL6_IR_PRINT_TIME:
        /* XLON time tags use UTC RFC 3339. ASCII payloads need no escaping. */
        xl6IrCgenBeginPrintScalar(out, result, i, "6 + 64 + 2", tagged, value);
        xl6OutputPrintf(out, "        print_size_%u_%zu = xrtTimeWriteRFC3339(print_number_%u_%zu + 6,64,v%u%s,0);\n"
                            "        v%u = print_size_%u_%zu != XRT_NPOS;\n"
                            "        if (v%u) {\n"
                            "            memcpy(print_number_%u_%zu,\"time(\\\"\",6);\n"
                            "            memcpy(print_number_%u_%zu + 6 + print_size_%u_%zu,\"\\\")\",2);\n"
                            "            print_size_%u_%zu += 8;\n"
                            "        }\n    }\n",
                        result, i, result, i, value, field,
                        result, result, i, result, result, i, result, i, result, i, result, i);
        break;
    case XL6_IR_PRINT_VALUE:
        xl6OutputPrintf(out, "    xstrview print_value_%u_%zu = {0};\n"
                            "    if (v%u) {\n        print_value_%u_%zu = xl6ValueTextNativeV1(v%u,",
                            result, i, result, result, i, value);
        if (ins->displayGraphProviders) xl6OutputPrintf(out, "print_graph_%u", result);
        else xl6OutputPuts("NULL", out);
        xl6OutputPrintf(out, ");\n        v%u = print_value_%u_%zu.Data != NULL;\n    }\n", result, result, i);
        break;
    }
}

static void xl6IrCgenEmitPrintMixed(XL6_Output* out, const XL6_IrModule* module, const XL6_IrInstruction* ins)
{
    unsigned result = (unsigned)ins->result;
    int newline = ins->runtimeOp == XL6_IR_RUNTIME_C_PRINTLN;
    xl6OutputPrintf(out, "    v%u = true;\n", result);
    if (ins->displayGraphProviders) {
        xl6OutputPrintf(out, "    const XL6_ValueGraphPlanV1* print_graph_%u = ", result);
        xl6IrCgenEmitValueGraphPlan(out, ins->displayGraphProviders, 0);
        xl6OutputPuts(";\n", out);
    }
    for (size_t i = 0; i < ins->operandCount; ++i)
        xl6IrCgenEmitPrintPreparation(out, module, ins, i);
    for (size_t i = 0; i < ins->operandCount; ++i) {
        unsigned value = (unsigned)module->operands[ins->firstOperand + i];
        const XL6_IrInstruction* def = xl6IrCgenValueDefinition(module, value, NULL);
        const XL6_IrType* type = xl6IrTypeGet(&module->types, def->type);
        XL6_IrPrintKind kind = xl6IrPrintOperandKind(module, ins, i);
        int last = newline && i + 1 == ins->operandCount;
        if (i) xl6OutputPrintf(out, "    v%u = v%u && xrtConsoleWrite(XCONSOLE_STDOUT,(xstrview){\" \",1});\n", result, result);
        if (kind == XL6_IR_PRINT_BYTES) {
            xl6OutputPrintf(out, "    if (v%u) {\n", result);
            if (type->kind == XL6_IR_TYPE_NULLABLE)
                xl6OutputPrintf(out, "        if (!print_bytes_present_%u_%zu) v%u = xrtConsoleWrite(XCONSOLE_STDOUT,(xstrview){\"null\",4});\n"
                                    "        else\n", result, i, result);
            xl6OutputPrintf(out, "        v%u = xlir_print_bytes(print_bytes_%u_%zu);\n    }\n", result, result, i);
            if (last) xl6OutputPrintf(out, "    v%u = v%u && xrtConsoleWriteLine(XCONSOLE_STDOUT,(xstrview){\"\",0});\n", result, result);
            continue;
        }
        xl6OutputPrintf(out, "    v%u = v%u && %s(XCONSOLE_STDOUT,", result, result,
                        last ? "xrtConsoleWriteLine" : "xrtConsoleWrite");
        int tagged = type->cAbi == XL6_IR_C_ABI_TAGGED_NULLABLE && kind != XL6_IR_PRINT_VALUE;
        if (tagged) xl6OutputPrintf(out, "!v%u.hasValue ? (xstrview){\"null\",4} : ", value);
        if (kind == XL6_IR_PRINT_TEXT) xl6IrCgenEmitPrintTextView(out, module, def);
        else if (kind == XL6_IR_PRINT_BOOL)
            xl6OutputPrintf(out, "v%u%s ? (xstrview){\"true\",4} : (xstrview){\"false\",5}", value, tagged ? ".value" : "");
        else if (kind == XL6_IR_PRINT_VALUE) xl6OutputPrintf(out, "print_value_%u_%zu", result, i);
        else xl6OutputPrintf(out, "(xstrview){print_number_%u_%zu,print_size_%u_%zu}", result, i, result, i);
        xl6OutputPuts(");\n", out);
    }
    for (size_t i = ins->operandCount; i-- > 0;) {
        XL6_IrPrintKind kind = xl6IrPrintOperandKind(module, ins, i);
        if (kind == XL6_IR_PRINT_VALUE)
            xl6OutputPrintf(out, "    xrtFree((void*)print_value_%u_%zu.Data);\n", result, i);
    }
    xl6OutputPrintf(out, "    if (!v%u && !xrtGetError()) xrtSetErrorKind(XERR_IO);\n", result);
}

static int xl6IrCgenEmitCOwned(XL6_Output* out,const XL6_IrModule* module,
    const XL6_IrInstruction* ins,XL6_DiagList* diags)
{
    if(!xl6IrCOwnedInstructionCompatible(module,ins))
        return xl6IrCgenDiag(diags,module,ins->origin,"C owner operation has no exact physical ABI");
    unsigned result=(unsigned)ins->result;
    unsigned source=ins->operandCount ? (unsigned)module->operands[ins->firstOperand] : 0;
    if(ins->runtimeOp==XL6_IR_RUNTIME_C_PRINT || ins->runtimeOp==XL6_IR_RUNTIME_C_PRINTLN) {
        if (xl6IrPrintOnlyText(module, ins)) {
            xl6IrCgenEmitPrintText(out, module, ins);
            return !xl6OutputHasFailed(out);
        }
        xl6IrCgenEmitPrintMixed(out, module, ins);
    } else if(ins->runtimeOp==XL6_IR_RUNTIME_CSTRING_SET_COPY) {
        const XL6_IrInstruction* input=xl6IrCgenValueDefinition(module,source,NULL);
        const XL6_IrType* type=xl6IrTypeGet(&module->types,input->type);
        xl6OutputPrintf(out,"    v%u = xl6CStringFromStringV1(xlir_string_scalar_set_copy(%s(v%u), v%u, v%u));\n"
            "    bool projection_ok_%u = v%u.Data != NULL;\n",result,type->kind==XL6_IR_TYPE_NULLABLE ? "xl6CStringNullableViewV1" : "xl6CStringViewV1",source,
            (unsigned)module->operands[ins->firstOperand+1],(unsigned)module->operands[ins->firstOperand+2],result,result);
    } else if(ins->runtimeOp==XL6_IR_RUNTIME_CBYTES_SET_COPY) {
        unsigned key=(unsigned)module->operands[ins->firstOperand+1],item=(unsigned)module->operands[ins->firstOperand+2];
        const XL6_IrInstruction* input=xl6IrCgenValueDefinition(module,source,NULL);
        const XL6_IrType* type=xl6IrTypeGet(&module->types,input->type);
        char length[64];
        if(type->kind==XL6_IR_TYPE_NULLABLE) {
            xl6OutputPrintf(out,"    size_t c_write_size_%u=xl6COwnedIsNoneV1(v%u) ? 0 : v%u.Size;\n",result,source,source);
            snprintf(length,sizeof(length),"c_write_size_%u",result);
        } else snprintf(length,sizeof(length),"v%u.Size",source);
        xl6OutputPrintf(out,"    v%u = (XL6_COwnedV1){0};\n    { size_t index;\n"
            "      if (xlir_sequence_index(%s, v%u, &index)) {\n"
            "        unsigned char* data = (unsigned char*)xrtMalloc(%s);\n"
            "        if (data) { memcpy(data,v%u.Data,%s); data[index]=(unsigned char)v%u;\n"
            "          v%u=xl6COwnedTakeV1(data,%s,xrtFree); }\n      } }\n"
            "    bool projection_ok_%u = v%u.Owner != NULL;\n",result,length,key,length,source,length,item,result,length,result,result);
    } else if(ins->runtimeOp==XL6_IR_RUNTIME_CBYTES_FORMAT) {
        xl6OutputPrintf(out,"    v%u=(xlir_string){0};\n"
            "    { xxlonwriteconfig config; xrtXlonWriteConfigInit(&config); xxlonwriter* writer=xrtXlonWriterCreate(&config);\n"
            "      if(writer && xrtXlonWriterBytes(writer,xl6CBytesViewV1(v%u)) && xrtXlonWriterFinish(writer)) {\n"
            "        size_t size=0; char* text=xrtXlonWriterTake(writer,&size); v%u=(xlir_string){text,text ? size : 0}; }\n"
            "      xrtXlonWriterFree(writer); }\n",result,source,result);
    } else if(ins->runtimeOp==XL6_IR_RUNTIME_C_OWNED_COPY) {
        xl6OutputPrintf(out,"    v%u = xl6COwnedCopyV1(v%u);\n    bool projection_ok_%u = !v%u.Data || v%u.Data != NULL;\n",result,source,result,source,result);
    } else if(ins->runtimeOp==XL6_IR_RUNTIME_CSTRING_FROM_STRING) {
        const XL6_IrInstruction* definition=xl6IrCgenValueDefinition(module,source,NULL);
        const XL6_IrType* type=xl6IrTypeGet(&module->types,definition->type);
        xl6OutputPrintf(out,"    v%u = %s(v%u);\n",result,type->kind==XL6_IR_TYPE_NULLABLE ? "xl6CStringFromNullableStringV1" : "xl6CStringFromStringV1",source);
    } else if(ins->runtimeOp==XL6_IR_RUNTIME_CBYTES_FROM_BYTES) {
        const XL6_IrInstruction* definition=xl6IrCgenValueDefinition(module,source,NULL);
        const XL6_IrType* type=xl6IrTypeGet(&module->types,definition->type);
        if(type->kind==XL6_IR_TYPE_NULLABLE)
            xl6OutputPrintf(out,"    v%u=xl6CBytesFromNullableBytesV1(v%u);\n    bool projection_ok_%u=xl6COwnedIsNoneV1(v%u) || v%u.Owner!=NULL;\n",result,source,result,result,result);
        else xl6OutputPrintf(out,"    v%u = xl6CBytesFromBytesV1(v%u);\n    bool projection_ok_%u = v%u.Owner != NULL;\n",result,source,result,result);
    } else if(ins->runtimeOp==XL6_IR_RUNTIME_C_BORROW_VIEW) {
        const XL6_IrInstruction* def=xl6IrCgenValueDefinition(module,module->operands[ins->firstOperand],NULL);
        const XL6_IrType* type=xl6IrTypeGet(&module->types,def->type);
        if(type->cAbi==XL6_IR_C_ABI_MANAGED_STRING)
            xl6OutputPrintf(out,"    v%u=(XL6_COwnedV1){(void*)v%u.Data,v%u.Size,NULL};\n",result,source,source);
        else xl6OutputPrintf(out,"    { xbytesview bytes; if(!xrtValueGetBytes(v%u,&bytes))abort();\n"
            "      v%u=(XL6_COwnedV1){(void*)bytes.Data,bytes.Size,NULL}; }\n",source,result);
    } else if(ins->runtimeOp==XL6_IR_RUNTIME_CSTRING_VIEW) {
        const XL6_IrInstruction* definition=xl6IrCgenValueDefinition(module,source,NULL);
        const XL6_IrType* type=xl6IrTypeGet(&module->types,definition->type);
        xl6OutputPrintf(out,"    v%u = %s(v%u);\n",result,type->kind==XL6_IR_TYPE_NULLABLE ? "xl6CStringNullableViewV1" : "xl6CStringViewV1",source);
    } else if(ins->runtimeOp==XL6_IR_RUNTIME_CBYTES_CONCAT || ins->runtimeOp>=XL6_IR_RUNTIME_C_COMPARE_EQ) {
        int nullableComparison=0;
        for(size_t i=0;i<2;++i) {
            const XL6_IrInstruction* value=xl6IrCgenValueDefinition(module,module->operands[ins->firstOperand+i],NULL);
            nullableComparison|=xl6IrTypeGet(&module->types,value->type)->kind==XL6_IR_TYPE_NULLABLE;
        }
        for(unsigned i=0;i<2;++i) {
            unsigned value=(unsigned)module->operands[ins->firstOperand+i];
            const XL6_IrInstruction* def=xl6IrCgenValueDefinition(module,value,NULL);
            const XL6_IrType* type=xl6IrTypeGet(&module->types,def->type);
            xl6OutputPrintf(out,nullableComparison ? "    xbytesview c_view_%u_%u={0};\n" : "    xbytesview c_view_%u_%u;\n",result,i);
            if(type->kind==XL6_IR_TYPE_NULLABLE) {
                if(xl6IrTypeIsCOwned(type))xl6OutputPrintf(out,"    bool c_none_%u_%u=xl6COwnedIsNoneV1(v%u);\n",result,i,value);
                else if(type->cAbi==XL6_IR_C_ABI_MANAGED_STRING)xl6OutputPrintf(out,"    bool c_none_%u_%u=!v%u.Data;\n",result,i,value);
                else xl6OutputPrintf(out,"    bool c_none_%u_%u=!v%u || !xrtValueType(v%u);\n",result,i,value,value);
                xl6OutputPrintf(out,"    if(!c_none_%u_%u) {\n",result,i);
            } else if(nullableComparison)xl6OutputPrintf(out,"    bool c_none_%u_%u=false;\n",result,i);
            if(type->cAbi==XL6_IR_C_ABI_MANAGED_BYTES)
                xl6OutputPrintf(out,"    if (!xrtValueGetBytes(v%u, &c_view_%u_%u)) abort();\n",value,result,i);
            else xl6OutputPrintf(out,"    c_view_%u_%u = (xbytesview){ (const uint8*)v%u.Data, v%u.Size };\n",result,i,value,value);
            if(type->kind==XL6_IR_TYPE_NULLABLE)xl6OutputPuts("    }\n",out);
        }
        if(ins->runtimeOp==XL6_IR_RUNTIME_CBYTES_CONCAT) {
            xl6OutputPrintf(out,"    v%u=(XL6_COwnedV1){0};\n"
                "    { xbytesview a=c_view_%u_0,b=c_view_%u_1;\n"
                "      if(a.Size>SIZE_MAX-b.Size)xrtSetErrorKind(XERR_RANGE); else {\n"
                "        size_t size=a.Size+b.Size; unsigned char* data=(unsigned char*)xrtMalloc(size ? size : 1u);\n"
                "        if(data) { if(a.Size)memcpy(data,a.Data,a.Size); if(b.Size)memcpy(data+a.Size,b.Data,b.Size);\n"
                "          v%u=xl6COwnedTakeV1(data,size,xrtFree); } } }\n"
                "    bool projection_ok_%u = v%u.Owner != NULL;\n",result,result,result,result,result,result);
        } else {
        const char* relation=ins->runtimeOp==XL6_IR_RUNTIME_C_COMPARE_EQ ? "==" :
            ins->runtimeOp==XL6_IR_RUNTIME_C_COMPARE_NE ? "!=" : ins->runtimeOp==XL6_IR_RUNTIME_C_COMPARE_LT ? "<" :
            ins->runtimeOp==XL6_IR_RUNTIME_C_COMPARE_LE ? "<=" : ins->runtimeOp==XL6_IR_RUNTIME_C_COMPARE_GT ? ">" : ">=";
        xl6OutputPrintf(out,"    { xbytesview a=c_view_%u_0, b=c_view_%u_1; size_t n=a.Size<b.Size ? a.Size : b.Size;\n"
            "      int order=n ? memcmp(a.Data,b.Data,n) : 0; if (!order) order=(a.Size>b.Size)-(a.Size<b.Size);\n"
            "      v%u = order %s 0; }\n",result,result,result,relation);
        if(nullableComparison && (ins->runtimeOp==XL6_IR_RUNTIME_C_COMPARE_EQ || ins->runtimeOp==XL6_IR_RUNTIME_C_COMPARE_NE))
            xl6OutputPrintf(out,"    if(c_none_%u_0 || c_none_%u_1) v%u=(c_none_%u_0 %s c_none_%u_1);\n",
                result,result,result,result,ins->runtimeOp==XL6_IR_RUNTIME_C_COMPARE_EQ ? "==" : "!=",result);
        }
    } else if(ins->runtimeOp==XL6_IR_RUNTIME_CSTRING_LENGTH) {
        xl6OutputPrintf(out,"    v%u = (int64_t)xrtUtf8Count(xl6CStringViewV1(v%u));\n",result,source);
    } else if(ins->runtimeOp==XL6_IR_RUNTIME_CBYTES_LENGTH) {
        xl6OutputPrintf(out,"    v%u = (int64_t)v%u.Size;\n",result,source);
    } else if(ins->runtimeOp==XL6_IR_RUNTIME_CSTRING_AT || ins->runtimeOp==XL6_IR_RUNTIME_CBYTES_AT) {
        unsigned key=(unsigned)module->operands[ins->firstOperand+1];
        if(ins->runtimeOp==XL6_IR_RUNTIME_CSTRING_AT)
            xl6OutputPrintf(out,"    bool projection_ok_%u = xlir_string_scalar_at(xl6CStringViewV1(v%u), v%u, &v%u);\n",result,source,key,result);
        else xl6OutputPrintf(out,"    size_t c_index_%u;\n    bool projection_ok_%u = xlir_sequence_index(v%u.Size, v%u, &c_index_%u);\n"
            "    if (projection_ok_%u) v%u = ((const unsigned char*)v%u.Data)[c_index_%u];\n",
            result,result,source,key,result,result,result,source,result);
    } else if(ins->runtimeOp==XL6_IR_RUNTIME_CBYTES_SIZE_TAKE || ins->runtimeOp==XL6_IR_RUNTIME_CSTRING_SIZE_TAKE) {
        xl6OutputPrintf(out,"    v%u = (XL6_COwnedV1){0};\n"
            "    bool projection_ok_%u = %s(v%u, v%u, &v%u);\n",
            result,result,ins->runtimeOp==XL6_IR_RUNTIME_CSTRING_SIZE_TAKE ? "xl6CStringSizeTakeV1" : "xl6CBytesSizeTakeV1",
            source,(unsigned)module->operands[ins->firstOperand+1],result);
    } else if(ins->runtimeOp==XL6_IR_RUNTIME_CSTRING_TAKE || ins->runtimeOp==XL6_IR_RUNTIME_CBYTES_TAKE) {
        const XL6_IrCallTarget* releaser=xl6IrCallTargetGet(module,ins->targetSymbol);
        xl6OutputPrintf(out,"    extern void %s(void*);\n",releaser->cName);
        if(ins->runtimeOp==XL6_IR_RUNTIME_CSTRING_TAKE)
            xl6OutputPrintf(out,"    v%u = xl6CStringTakeV1(v%u, %s);\n    bool projection_ok_%u = !v%u || v%u.Owner != NULL;\n",result,source,releaser->cName,result,source,result);
        else xl6OutputPrintf(out,"    v%u = xl6CBytesTakeV1(v%u, 0, %s);\n    bool projection_ok_%u = !v%u || v%u.Owner != NULL;\n",result,source,releaser->cName,result,source,result);
    } else {
        const char* function=ins->runtimeOp==XL6_IR_RUNTIME_CSTRING_COPY ? "xl6CStringCopyV1" :
            ins->runtimeOp==XL6_IR_RUNTIME_CSTRING_BOX ? "xl6CStringBoxV1" : "xl6CBytesCopyV1";
        xl6OutputPrintf(out,"    v%u = %s(v%u);\n",result,function,source);
        if(ins->runtimeOp==XL6_IR_RUNTIME_CSTRING_COPY) {
            const XL6_IrInstruction* definition=xl6IrCgenValueDefinition(module,source,NULL);
            const XL6_IrType* type=xl6IrTypeGet(&module->types,definition->type);
            if(type->kind==XL6_IR_TYPE_NULLABLE)
                xl6OutputPrintf(out,"    bool projection_ok_%u=xl6COwnedIsNoneV1(v%u) || v%u.Data!=NULL;\n",result,source,result);
            else xl6OutputPrintf(out,"    bool projection_ok_%u=v%u.Data!=NULL;\n",result,result);
        }
    }
    return !xl6OutputHasFailed(out);
}
