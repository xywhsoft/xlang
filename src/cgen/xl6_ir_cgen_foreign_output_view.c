/* Each raw output has its exact physical type, separate from owned results. */
static void xl6IrCgenRetainedViewAdmission(XL6_Output*,const XL6_IrModule*,XL6_IrTypeId,
    const XL6_ForeignRetainContract*,const char*,const char*,const char*,const char*);
static void xl6IrCgenReserveRootProbeNamed(XL6_Output*,const XL6_IrType*,int,const char*);
static const char* xl6IrCgenOutputRawType(const XL6_IrModule* module,
    const XL6_IrCallTarget* target,size_t ordinal)
{
    if(target->resultConversionAbi==XL6_IR_CALL_RESULT_CONVERSION_NATIVE_VIEW_ADMIT)
        return xl6IrTypeGet(&module->types,target->returnType)->cName;
    const XL6_ForeignOwnedOutputContract* ownedBytes=xl6IrForeignOwnedOutputGet(module,target);
    if(ownedBytes){
        if(ordinal==2)return "int";
        return ordinal==1 ? xl6ForeignOwnedOutputSizeCName(ownedBytes->sizeAbi):xl6ForeignOwnedOutputPointerCName(ownedBytes->pointerAbi);
    }
    const XL6_ForeignNativeSequenceContract* sequence=xl6IrForeignNativeSequenceGet(module,target);
    if(sequence)return ordinal ? (sequence->countAbi==XL6_FOREIGN_SPAN_COUNT_INT ? "int":"size_t"):sequence->dataCName;
    const XL6_ForeignOutputRecordContract* record=xl6IrForeignOutputRecordGet(module,target);
    if(record)return record->recordCName;
    const XL6_ForeignOutputViewContract* row=xl6IrForeignOutputViewGet(module,target,ordinal);
    return row ? row->conversion==XL6_FOREIGN_OUTPUT_CONVERSION_TEXT ? "xstrview":
        row->conversion==XL6_FOREIGN_OUTPUT_CONVERSION_BYTES ? "xbytesview":
        row->conversion==XL6_FOREIGN_OUTPUT_CONVERSION_CSTRING ? "const char*":
        row->conversion==XL6_FOREIGN_OUTPUT_CONVERSION_OWNED_VALUE ? "xvalue*":xl6IrTypeGet(&module->types,row->logicalType)->cName:
        xl6IrCgenType(module,xl6IrForeignOutputType(module,target,ordinal));
}
/* Consume only the verified output type. Fixed values retain their complete
 * inline wrapper for storage/admission, but decay to an element pointer here. */
static const XL6_IrType* xl6IrCgenOutputFixedArray(const XL6_IrModule* module,
    const XL6_IrCallTarget* target,size_t ordinal)
{
    if(xl6IrForeignOwnedOutputGet(module,target) || xl6IrForeignNativeSequenceGet(module,target) || xl6IrForeignOutputRecordGet(module,target) ||
        xl6IrForeignOutputViewGet(module,target,ordinal))return NULL;
    const XL6_IrType* type=xl6IrTypeGet(&module->types,xl6IrForeignOutputType(module,target,ordinal));
    return type && type->kind==XL6_IR_TYPE_C_ARRAY ? type:NULL;
}
static const char* xl6IrCgenOutputPointeeType(const XL6_IrModule* module,
    const XL6_IrCallTarget* target,size_t ordinal)
{
    const XL6_IrType* array=xl6IrCgenOutputFixedArray(module,target,ordinal);
    return array ? xl6IrCgenType(module,array->params[0]):xl6IrCgenOutputRawType(module,target,ordinal);
}
/* A verified trivial result lives in a fresh SSA/carrier payload, never a
 * caller's named destination. Native writes may therefore target it directly.
 * Managed conversion/retention/record projection still requires separate raw
 * storage and transactional admission. Reset a failed trivial output to keep
 * the carrier's existing empty-payload convention. */
static int xl6IrCgenOutputDirectStorage(const XL6_IrModule* module,
    const XL6_IrCallTarget* target)
{
    const XL6_IrNode* node=xl6IrNodeGet(module,target->declaration);
    const XL6_IrType* type=xl6IrTypeGet(&module->types,target->returnType);
    return node && node->foreignCall.valueOutput && type &&
        type->ownershipAbi==XL6_IR_OWNERSHIP_ABI_TRIVIAL &&
        target->resultConversionAbi==XL6_IR_CALL_RESULT_CONVERSION_NATIVE_OUTPUT_VALUE &&
        !xl6ForeignValueOutputHasView(node->foreignCall.valueOutput) &&
        !xl6IrForeignOwnedOutputGet(module,target) &&
        !xl6IrForeignNativeSequenceGet(module,target) &&
        !xl6IrForeignOutputRecordGet(module,target);
}
static void xl6IrCgenOutputAddress(XL6_Output* out,const XL6_IrModule* module,
    const XL6_IrCallTarget* target,size_t ordinal,const char* raw)
{
    int array=xl6IrCgenOutputFixedArray(module,target,ordinal)!=NULL;
    int field=xl6IrForeignOwnedOutputGet(module,target) || xl6IrForeignNativeSequenceGet(module,target) ||
        (!xl6IrForeignOutputRecordGet(module,target) && xl6IrForeignOutputCount(module,target)>1);
    if(!array)xl6OutputPutc('&',out);
    xl6OutputPuts(raw,out);
    if(field)xl6OutputPrintf(out,".e%lu",(unsigned long)ordinal);
    if(array)xl6OutputPuts(".Elements",out);
}
/* Taking the address preserves the array extent in both C and C++ proofs. */
static void xl6IrCgenInlineCStringTest(XL6_Output* out,const char* field)
{
    xl6OutputPrintf(out,"(XLIR_NATIVE_IS_TYPE(&(%s),char (*)[sizeof(%s)]) || "
        "XLIR_NATIVE_IS_TYPE(&(%s),const char (*)[sizeof(%s)]))",field,field,field,field);
}

static int xl6IrCgenOutputRecordProof(XL6_Output* out,const XL6_IrModule* module,
    const XL6_IrCallTarget* target)
{
    const XL6_ForeignOutputRecordContract* record=xl6IrForeignOutputRecordGet(module,target);
    if(!record)return 1;
    if(!xl6IrForeignOutputRecordsMatch(module,target))return 0;
    xl6OutputPrintf(out,"XLIR_NATIVE_ASSERT(XLIR_NATIVE_IS_TYPE((%s*)0,struct %s*), \"borrowed output tagged struct\");\n"
        "XLIR_NATIVE_ASSERT(sizeof(%s)>0, \"borrowed output record completeness\");\n"
        "#ifdef __cplusplus\nXLIR_NATIVE_ASSERT(std::is_trivial<%s>::value && std::is_standard_layout<%s>::value, \"borrowed output trivial C layout\");\n#endif\n",
        record->recordCName,record->recordCName,record->recordCName,record->recordCName,record->recordCName);
    const XL6_ForeignOutputSizeContract* init=xl6IrForeignOutputSizeGet(module,target,0);
    if(init){
        if(!xl6IrForeignOutputSizesMatch(module,target))return 0;
        xl6OutputPrintf(out,
            "XLIR_NATIVE_ASSERT(XLIR_NATIVE_IS_TYPE(((%s*)0)->%s,unsigned char) || "
            "XLIR_NATIVE_IS_TYPE(((%s*)0)->%s,unsigned short) || "
            "XLIR_NATIVE_IS_TYPE(((%s*)0)->%s,unsigned int) || "
            "XLIR_NATIVE_IS_TYPE(((%s*)0)->%s,unsigned long) || "
            "XLIR_NATIVE_IS_TYPE(((%s*)0)->%s,unsigned long long), \"C output size unsigned member\");\n"
            "XLIR_NATIVE_ASSERT(sizeof(%s) <= (~0ULL >> ((sizeof(unsigned long long)-sizeof(((%s*)0)->%s))*CHAR_BIT)), \"C output size field range\");\n",
            record->recordCName,init->field,record->recordCName,init->field,record->recordCName,init->field,
            record->recordCName,init->field,record->recordCName,init->field,
            record->recordCName,record->recordCName,init->field);
    }
    for(size_t o=0;o<xl6IrForeignOutputCount(module,target);++o){
        const XL6_ForeignOutputFieldContract* field=xl6IrForeignOutputFieldGet(module,target,o);
        const XL6_ForeignOutputViewContract* view=xl6IrForeignOutputViewGet(module,target,o);
        const XL6_IrType* type=field ? xl6IrTypeGet(&module->types,field->logicalType):NULL;
        if(!field || !type)return 0;
        if(view && view->conversion==XL6_FOREIGN_OUTPUT_CONVERSION_CSTRING){
            char member[256];snprintf(member,sizeof(member),"((%s*)0)->%s",record->recordCName,field->field);
            xl6OutputPrintf(out,"XLIR_NATIVE_ASSERT(XLIR_NATIVE_IS_TYPE(%s,const char*) || ",member);
            xl6IrCgenInlineCStringTest(out,member);
            xl6OutputPuts(", \"borrowed output record C-string field type\");\n",out);
            continue;
        }
        const char* physical=view ? (view->conversion==XL6_FOREIGN_OUTPUT_CONVERSION_BORROWED_VALUE ? "xvalue*":type->cName):
            xl6IrCgenType(module,field->logicalType);
        xl6OutputPrintf(out,"XLIR_NATIVE_ASSERT(XLIR_NATIVE_IS_TYPE(((%s*)0)->%s,%s), \"borrowed output record field type\");\n",
            record->recordCName,field->field,physical);
    }
    return !xl6OutputHasFailed(out);
}

static void xl6IrCgenOutputRecordCString(XL6_Output* out,const XL6_IrModule* module,
    XL6_IrTypeId type,const char* raw,const char* admitted,const char* scope)
{
    xl6OutputPrintf(out,"    { const char* text = %s;\n    if (",raw);
    xl6IrCgenInlineCStringTest(out,raw);
    xl6OutputPrintf(out,") {\n"
        "        if (!%s.failed && !xrtGetError()) {\n"
        "            const char* end = (const char*)memchr(text,0,sizeof(%s));\n"
        "            if (!end) { xrtSetErrorKind(XERR_VALUE); xl6ErrorScopeCaptureFailure(&%s); }\n"
        "            else {\n"
        "                %s = xlir_string_from_utf8(text,(size_t)(end - text));\n"
        "                if (!%s.Data) xl6ErrorScopeCaptureFailure(&%s);\n"
        "            }\n"
        "        }\n"
        "    } else {\n",scope,raw,scope,admitted,admitted,scope);
    xl6IrCgenEmitBorrowedOwnedAdmission(out,module,type,XL6_IR_CALL_RESULT_C_ABI_CHAR_POINTER,admitted,"text",scope);
    xl6OutputPuts("    }\n    }\n",out);
}
static int xl6IrCgenOutputRawDeclare(XL6_Output* out,const XL6_IrModule* module,
    const XL6_IrCallTarget* target,const char* raw)
{
    const XL6_IrNode* declaration=xl6IrNodeGet(module,target->declaration);
    size_t count=xl6IrForeignOutputCount(module,target);
    if(!xl6IrForeignOutputViewsMatch(module,target))return 0;
    if(xl6IrCgenOutputDirectStorage(module,target)){
        /* NATIVE_OUTPUT_VALUE has fallible admission: the direct call has
         * already cleared its SSA result before entry. Both witness callers
         * initialize their local result carrier. Do not add a second typed
         * zero assignment (it can itself copy a compound literal in TCC). */
        return xl6IrCgenOutputSizeInitialize(out,module,target,raw);
    }
    const XL6_ForeignOwnedOutputContract* ownedBytes=xl6IrForeignOwnedOutputGet(module,target);
    if(ownedBytes){
        /* Only the individual field addresses cross this ABI. Explicit
         * defaults avoid a memset call in TinyCC, including on success. */
        xl6OutputPrintf(out,"    struct { %s e0; %s e1;%s } native_raw;\n"
            "    native_raw.e0=NULL; native_raw.e1=0;%s\n",
            xl6ForeignOwnedOutputPointerCName(ownedBytes->pointerAbi),xl6ForeignOwnedOutputSizeCName(ownedBytes->sizeAbi),
            ownedBytes->scalarIndexPlusOne ? " int e2;":"",ownedBytes->scalarIndexPlusOne ? " native_raw.e2=0;":"");
        return !xl6OutputHasFailed(out);
    }
    const XL6_ForeignNativeSequenceContract* sequence=xl6IrForeignNativeSequenceGet(module,target);
    if(sequence){
        xl6OutputPrintf(out,"    struct { %s e0; %s e1; } native_raw={0};\n",sequence->dataCName,sequence->countAbi==XL6_FOREIGN_SPAN_COUNT_INT ? "int":"size_t");return !xl6OutputHasFailed(out);
    }
    const XL6_ForeignOutputRecordContract* record=xl6IrForeignOutputRecordGet(module,target);
    if(record){
        if(!xl6IrForeignOutputRecordsMatch(module,target))return 0;
        xl6OutputPrintf(out,"    %s native_raw = {0};\n",record->recordCName);
        return xl6IrCgenOutputSizeInitialize(out,module,target,raw) && !xl6OutputHasFailed(out);
    }else if(!xl6ForeignValueOutputHasView(declaration->foreignCall.valueOutput))
        xl6OutputPrintf(out,"    %s native_raw = {0};\n",count==1 ?
            xl6IrCgenOutputRawType(module,target,0):xl6IrCgenType(module,target->returnType));
    else if(count==1)xl6OutputPrintf(out,"    %s native_raw = {0};\n",xl6IrCgenOutputRawType(module,target,0));
    else{
        xl6OutputPuts("    struct {",out);
        for(size_t ordinal=0;ordinal<count;++ordinal)
            xl6OutputPrintf(out," %s e%lu;",xl6IrCgenOutputRawType(module,target,ordinal),(unsigned long)ordinal);
        xl6OutputPuts(" } native_raw = {0};\n",out);
    }
    return xl6IrCgenOutputSizeInitialize(out,module,target,raw);
}
/* Reserve every retained output before the producer can have side effects.
 * A tuple failure does not let a later field force allocation after an earlier
 * native session was already acquired. No output-specific wrapper is emitted. */
static int xl6IrCgenOutputProbesBegin(XL6_Output* out,const XL6_IrModule* module,
    const XL6_IrCallTarget* target,const char* errors)
{
    if(xl6IrForeignNativeSequenceGet(module,target))return xl6IrCgenNativeSequenceOutputBegin(out,module,target,errors);
    size_t count=xl6IrForeignOutputCount(module,target);int opened=0;
    for(size_t ordinal=0;ordinal<count;++ordinal){
        const XL6_ForeignOutputViewContract* row=xl6IrForeignOutputViewGet(module,target,ordinal);
        if(!row || row->conversion!=XL6_FOREIGN_OUTPUT_CONVERSION_RETAINED_NATIVE)continue;
        if(!opened){xl6OutputPuts("    {\n",out);opened=1;}
        xl6OutputPrintf(out,"    XL6_ForeignResultProbeV1 native_output_probe_%lu={0};\n",(unsigned long)ordinal);
    }
    if(!opened)return 0;
    for(size_t ordinal=0;ordinal<count;++ordinal){
        const XL6_ForeignOutputViewContract* row=xl6IrForeignOutputViewGet(module,target,ordinal);
        if(!row || row->conversion!=XL6_FOREIGN_OUTPUT_CONVERSION_RETAINED_NATIVE)continue;
        char probe[48];snprintf(probe,sizeof(probe),"native_output_probe_%lu",(unsigned long)ordinal);
        xl6OutputPrintf(out,"    if(!%s.failed && !",errors);
        xl6IrCgenReserveRootProbeNamed(out,xl6IrTypeGet(&module->types,row->logicalType),0,probe);
        xl6OutputPrintf(out,") xl6ErrorScopeCaptureFailure(&%s);\n",errors);
    }
    xl6OutputPrintf(out,"    if(!%s.failed && !xrtGetError()) {\n",errors);return 1;
}
static void xl6IrCgenOutputProbesEnd(XL6_Output* out,const XL6_IrModule* module,
    const XL6_IrCallTarget* target,const char* errors)
{
    if(xl6IrForeignNativeSequenceGet(module,target)){
        xl6OutputPrintf(out,"    }\n    if(native_sequence_result.self && !xl6NativeSequenceResultEndV1(&native_sequence_result))xl6ErrorScopeCaptureFailure(&%s);\n    }\n",errors);return;
    }
    xl6OutputPuts("    }\n",out);
    for(size_t ordinal=xl6IrForeignOutputCount(module,target);ordinal>0;--ordinal){
        const XL6_ForeignOutputViewContract* row=xl6IrForeignOutputViewGet(module,target,ordinal-1);
        if(!row || row->conversion!=XL6_FOREIGN_OUTPUT_CONVERSION_RETAINED_NATIVE)continue;
        xl6OutputPrintf(out,"    if(native_output_probe_%lu.self && !xl6ForeignResultProbeEndV1(&native_output_probe_%lu)) xl6ErrorScopeCaptureFailure(&%s);\n",
            (unsigned long)(ordinal-1),(unsigned long)(ordinal-1),errors);
    }
    xl6OutputPuts("    }\n",out);
}
static void xl6IrCgenOutputWatchChild(XL6_Output* out,const XL6_IrModule* module,
    const XL6_ForeignOutputViewContract* row,const char* raw,const char* admitted,const char* scope)
{
    const XL6_IrType* type=xl6IrTypeGet(&module->types,row->logicalType);
    xl6OutputPrintf(out,"    if(!%s.failed && !xrtGetError()) {\n"
        "        if(%s) {\n"
        "            %s=xl6ForeignViewBorrowChildV1(%s,native_view_0.root,&%s,xlir_code_owner.size ? &xlir_code_owner : NULL);\n"
        "            if(!%s || xrtGetError())xl6ErrorScopeCaptureFailure(&%s);\n"
        "        }",scope,raw,admitted,raw,type->foreignPolicy,admitted,scope);
    if(type->kind!=XL6_IR_TYPE_NULLABLE)
        xl6OutputPrintf(out," else { xrtSetErrorKind(XERR_STATE); xl6ErrorScopeCaptureFailure(&%s); }",scope);
    xl6OutputPuts("\n    }\n",out);
}
static int xl6IrCgenOutputValuesAdmit(XL6_Output* out,const XL6_IrModule* module,
    const XL6_IrCallTarget* target,const char* place,const char* scope,bool rawBytes)
{
    if(xl6IrCgenOutputDirectStorage(module,target)){
        xl6OutputPrintf(out,"    if (%s.failed || xrtGetError()) %s = (%s){0};\n",scope,place,xl6IrCgenType(module,target->returnType));
        return !xl6OutputHasFailed(out);
    }
    const XL6_IrNode* declaration=xl6IrNodeGet(module,target->declaration);
    const XL6_ForeignOwnedOutputContract* owned=xl6IrForeignOwnedOutputGet(module,target);
    if(owned){
        char field[64];
        const char* payload=place;
        if(owned->scalarIndexPlusOne){
            snprintf(field,sizeof(field),"%s.e0",place);
            payload=field;
        }
        if(owned->kind==XL6_FOREIGN_OWNED_OUTPUT_TEXT){
            /* Both take adapters check the thread diagnostic before admission. */
            if(owned->trustedUtf8)
                xl6OutputPrintf(out,"    if(!xl6COutputTextTakeTrustedUtf8V1(native_raw.e0,(uint64_t)native_raw.e1,!%s.failed,&%s))xl6ErrorScopeCaptureFailure(&%s);\n",
                    scope,payload,scope);
            else
                xl6OutputPrintf(out,"    if(!xl6COutputTextTakeV1(native_raw.e0,(uint64_t)native_raw.e1,!%s.failed,%d,%d,&%s))xl6ErrorScopeCaptureFailure(&%s);\n",
                    scope,declaration->span.line,declaration->span.column,payload,scope);
        }else if(rawBytes){
            xl6OutputPrintf(out,"    if (!xl6COutputBytesTakeUnboxedV1(native_raw.e0,(uint64_t)native_raw.e1,!%s.failed && !xrtGetError(),&%s) && !%s.failed) xl6ErrorScopeCaptureFailure(&%s);\n",
                scope,payload,scope,scope);
        }else{
            xl6OutputPrintf(out,"    %s=xl6COutputBytesTakeV1(native_raw.e0,(uint64_t)native_raw.e1,!%s.failed && !xrtGetError());\n"
                "    if(!%s.failed && (!%s || xrtGetError()))xl6ErrorScopeCaptureFailure(&%s);\n",payload,scope,scope,payload,scope);
        }
        if(owned->scalarIndexPlusOne)
            xl6OutputPrintf(out,"    if (!%s.failed && !xrtGetError()) %s.e1 = native_raw.e2;\n",scope,place);
        return !xl6OutputHasFailed(out);
    }
    if(xl6IrForeignNativeSequenceGet(module,target)){xl6IrCgenNativeSequenceOutputAdmit(out,module,target,place,scope);return !xl6OutputHasFailed(out);}
    const XL6_ForeignOutputRecordContract* record=xl6IrForeignOutputRecordGet(module,target);
    if(!record && !xl6ForeignValueOutputHasView(declaration->foreignCall.valueOutput)){
        xl6OutputPrintf(out,"    if (!%s.failed && !xrtGetError()) %s = native_raw;\n",scope,place);return 1;
    }
    size_t count=xl6IrForeignOutputCount(module,target);
    xl6OutputPrintf(out,"    %s native_admitted = {0};\n",xl6IrCgenType(module,target->returnType));
    /* Secure the producer's borrowed values before other fields can invoke
     * a native retain hook. Only native_admitted owns the retained reference. */
    for(size_t ordinal=0;ordinal<count;++ordinal){
        const XL6_ForeignOutputViewContract* row=xl6IrForeignOutputViewGet(module,target,ordinal);
        if(!row || row->conversion!=XL6_FOREIGN_OUTPUT_CONVERSION_BORROWED_VALUE)continue;
        const XL6_ForeignOutputFieldContract* field=record ? xl6IrForeignOutputFieldGet(module,target,ordinal):NULL;
        if(!field)return 0;
        char admitted[48]="native_admitted";
        if(count>1)snprintf(admitted,sizeof(admitted),"native_admitted.e%lu",(unsigned long)ordinal);
        xl6OutputPrintf(out,"    if(!%s.failed && !xrtGetError()) {\n"
            "        xvalue* borrowed_output_value=native_raw.%s;\n"
            "        %s=borrowed_output_value ? xrtValueRetain(borrowed_output_value) : (xvalue*)xrtValueNull();\n"
            "        if(!%s || xrtGetError())xl6ErrorScopeCaptureFailure(&%s);\n"
            "    }\n",scope,field->field,admitted,admitted,scope);
    }
    /* Attach watchers while all borrowed addresses are still valid, before
     * converting fields that can invoke native retain hooks. */
    for(size_t ordinal=0;ordinal<count;++ordinal){
        const XL6_ForeignOutputViewContract* row=xl6IrForeignOutputViewGet(module,target,ordinal);
        if(!row || row->conversion!=XL6_FOREIGN_OUTPUT_CONVERSION_OWNER_VIEW)continue;
        const XL6_ForeignOutputFieldContract* field=xl6IrForeignOutputFieldGet(module,target,ordinal);
        if(!field)return 0;
        char raw[128],admitted[48]="native_admitted";
        snprintf(raw,sizeof(raw),"native_raw.%s",field->field);
        if(count>1)snprintf(admitted,sizeof(admitted),"native_admitted.e%lu",(unsigned long)ordinal);
        xl6IrCgenOutputWatchChild(out,module,row,raw,admitted,scope);
    }
    for(size_t ordinal=0;ordinal<count;++ordinal){
        const XL6_ForeignOutputViewContract* row=xl6IrForeignOutputViewGet(module,target,ordinal);
        if(row && (row->conversion==XL6_FOREIGN_OUTPUT_CONVERSION_BORROWED_VALUE ||
            row->conversion==XL6_FOREIGN_OUTPUT_CONVERSION_OWNER_VIEW))continue;
        char raw[128],admitted[48];
        if(count>1){snprintf(raw,sizeof(raw),"native_raw.e%lu",(unsigned long)ordinal);
            snprintf(admitted,sizeof(admitted),"native_admitted.e%lu",(unsigned long)ordinal);}
        else{strcpy(raw,"native_raw");strcpy(admitted,"native_admitted");}
        if(record){
            const XL6_ForeignOutputFieldContract* field=xl6IrForeignOutputFieldGet(module,target,ordinal);
            if(!field)return 0;
            snprintf(raw,sizeof(raw),"native_raw.%s",field->field);
        }
        if(row && row->conversion==XL6_FOREIGN_OUTPUT_CONVERSION_OWNED_VALUE){
            xl6OutputPrintf(out,"    if(!%s.failed && !xrtGetError()) { %s=%s; %s=NULL; }\n"
                "    else { if(!%s.failed)xl6ErrorScopeCaptureFailure(&%s);\n"
                "        if(%s) { xerror* output_value_error=xrtTakeError(); xrtValueRelease(%s); %s=NULL; if(xrtGetError())xl6ErrorScopeCaptureFailure(&%s); xrtSetErrorTake(output_value_error); }\n    }\n",
                scope,admitted,raw,raw,scope,scope,raw,raw,raw,scope);
        }else if(row && row->conversion==XL6_FOREIGN_OUTPUT_CONVERSION_RETAINED_NATIVE){
            XL6_ForeignRetainContract retain={0};retain.retainSymbol=row->retainSymbol;retain.rollbackSymbol=row->rollbackSymbol;retain.success=row->retainSuccess;
            char probe[48];snprintf(probe,sizeof(probe),"native_output_probe_%lu",(unsigned long)ordinal);
            xl6OutputPuts("    {\n",out);
            xl6IrCgenRetainedViewAdmission(out,module,row->logicalType,&retain,admitted,raw,scope,probe);
            xl6OutputPuts("    }\n",out);
        }else if(record && row && row->conversion==XL6_FOREIGN_OUTPUT_CONVERSION_CSTRING){
            xl6IrCgenOutputRecordCString(out,module,row->logicalType,raw,admitted,scope);
        }else if(row)xl6IrCgenEmitBorrowedOwnedAdmission(out,module,row->logicalType,
            row->conversion==XL6_FOREIGN_OUTPUT_CONVERSION_TEXT ? XL6_IR_CALL_RESULT_C_ABI_TEXT_VIEW:
            row->conversion==XL6_FOREIGN_OUTPUT_CONVERSION_BYTES ? XL6_IR_CALL_RESULT_C_ABI_BYTES_VIEW:XL6_IR_CALL_RESULT_C_ABI_CHAR_POINTER,
            admitted,raw,scope);
        else xl6OutputPrintf(out,"    %s = %s;\n",admitted,raw);
    }
    xl6OutputPrintf(out,"    if (!%s.failed && !xrtGetError()) %s = native_admitted;\n"
        "    else { xerror* output_view_error = xrtTakeError();\n",scope,place);
    for(size_t reverse=count;reverse>0;--reverse){
        size_t ordinal=reverse-1;
        const XL6_ForeignOutputViewContract* row=xl6IrForeignOutputViewGet(module,target,ordinal);
        if(!row)continue;
        if(row->conversion==XL6_FOREIGN_OUTPUT_CONVERSION_RETAINED_NATIVE ||
            row->conversion==XL6_FOREIGN_OUTPUT_CONVERSION_OWNER_VIEW){
            char admitted[48];if(count>1)snprintf(admitted,sizeof(admitted),"native_admitted.e%lu",(unsigned long)ordinal);else strcpy(admitted,"native_admitted");
            xl6OutputPrintf(out,"        if (%s && !xl6ForeignViewReleaseV1(%s)) xl6ErrorScopeCaptureFailure(&%s);\n",admitted,admitted,scope);
            continue;
        }
        const char* drop=(row->conversion==XL6_FOREIGN_OUTPUT_CONVERSION_BYTES || row->conversion==XL6_FOREIGN_OUTPUT_CONVERSION_OWNED_VALUE ||
            row->conversion==XL6_FOREIGN_OUTPUT_CONVERSION_BORROWED_VALUE) ? "xrtValueRelease":"xlir_string_drop";
        if(count>1)xl6OutputPrintf(out,"        %s(native_admitted.e%lu);\n",drop,(unsigned long)ordinal);
        else xl6OutputPrintf(out,"        %s(native_admitted);\n",drop);
        if(row->conversion==XL6_FOREIGN_OUTPUT_CONVERSION_OWNED_VALUE || row->conversion==XL6_FOREIGN_OUTPUT_CONVERSION_BORROWED_VALUE)
            xl6OutputPrintf(out,"        if(xrtGetError())xl6ErrorScopeCaptureFailure(&%s);\n",scope);
    }
    xl6OutputPuts("        xrtSetErrorTake(output_view_error);\n    }\n",out);return !xl6OutputHasFailed(out);
}
