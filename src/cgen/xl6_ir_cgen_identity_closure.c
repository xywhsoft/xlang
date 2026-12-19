static const XL6_IrFunction* xl6IrCgenInstructionOwner(
    const XL6_IrModule* module, size_t instructionIndex)
{
    size_t i;
    if ( module == NULL ) return NULL;
    /* Lowered IR has disjoint instruction ranges, normally in function
     * order. Only return on an exact hit. A reordered module can miss
     * the binary search, so keep the general scan for that case. */
    if ( module->functionCount >= 16 ) {
        size_t first = 0, limit = module->functionCount;
        while ( first < limit ) {
            size_t mid = first + (limit - first) / 2;
            const XL6_IrFunction* function = &module->functions[mid];
            if ( instructionIndex < function->firstInstruction ) limit = mid;
            else if ( instructionIndex - function->firstInstruction < function->instructionCount ) return function;
            else first = mid + 1;
        }
    }
    for ( i = 0; i < module->functionCount; ++i ) {
        const XL6_IrFunction* function = &module->functions[i];
        if ( instructionIndex >= function->firstInstruction &&
             instructionIndex < function->firstInstruction + function->instructionCount ) return function;
    }
    return NULL;
}

static int xl6IrCgenInstructionIsReachable(
    const XL6_IrModule* module, size_t instructionIndex)
{
    const XL6_IrFunction* owner = xl6IrCgenInstructionOwner(module, instructionIndex);
    const XL6_IrCallTarget* target;
    const XL6_IrAsyncMachine* machine;
    size_t block;
    if ( owner == NULL ) return 0;
    if ( owner->reachability != XL6_IR_REACHABILITY_UNREACHABLE ) return 1;
    if ( owner->kind != XL6_IR_FUNCTION_ASYNC_WORKER ) return 0;
    target = xl6IrCallTargetGet(module, owner->symbol);
    machine = target != NULL &&
        target->reachability != XL6_IR_REACHABILITY_UNREACHABLE
        ? xl6IrCgenAsyncMachine(module, target) : NULL;
    if ( machine == NULL || machine->function >= module->functionCount ||
         &module->functions[machine->function] != owner ) return 0;
    /* Canonical machine programs are intentionally absent from the ordinary
     * function emission closure. Runtime dependency discovery follows the same
     * verified block slice as the machine renderer. */
    for ( block = 0; block < machine->blockCount; ++block ) {
        const XL6_IrAsyncMachineBlock* program =
            &module->asyncMachineBlocks[machine->firstBlock + block];
        if ( instructionIndex >= program->firstInstruction &&
             instructionIndex - program->firstInstruction < program->instructionCount )
            return 1;
    }
    return 0;
}

static int xl6IrCgenNominalIdentitySetUsed(
    const XL6_IrModule* module, const XL6_IrNominalIdentitySet* set)
{
    size_t instructionIndex;
    if ( module == NULL || set == NULL ) return 0;
    for ( size_t methodIndex = 0; methodIndex < module->dynamicMethodCount; ++methodIndex ) {
        const XL6_IrDynamicMethod* method = &module->dynamicMethods[methodIndex];
        if ( !xl6IrCgenDynamicMethodNeeded(module, methodIndex) ) continue;
        for ( size_t p = 0; p < method->fixedParameterCount; ++p ) {
            const XL6_IrDynamicMethodParameter* item =
                &module->dynamicMethodParameters[method->firstParameter + p];
            const XL6_IrType* type = xl6IrTypeGet(&module->types, item->type);
            XL6_IrTypeId base = type != NULL && type->kind == XL6_IR_TYPE_NULLABLE
                ? type->params[0] : item->type;
            if ( item->matchAbi == XL6_IR_DYNAMIC_METHOD_MATCH_NOMINAL &&
                 set->targetType == base ) return 1;
        }
    }
    for ( instructionIndex = 0;
          instructionIndex < module->instructionCount; ++instructionIndex ) {
        const XL6_IrInstruction* instruction =
            &module->instructions[instructionIndex];
        if ( instruction->kind != XL6_IR_INSTR_RUNTIME_CALL ||
             !xl6IrCgenInstructionIsReachable(module, instructionIndex) ) continue;
        if (instruction->runtimeOp==XL6_IR_RUNTIME_XVALUE_COLLECTION_CHECKED_REBIND &&
            instruction->collectionAdmissionAbi==XL6_IR_COLLECTION_ADMISSION_NOMINAL &&
            instruction->collectionAdmissionIdentitySet==(size_t)(set-module->nominalIdentitySets)+1) return 1;
        /* The verifier restricts this field to actual admission producers.
         * Consume the declared dependency; do not maintain a second factory
         * list (which omitted get-only nominal Tree construction). */
        if (instruction->sequenceAdmissionIdentitySet==(size_t)(set-module->nominalIdentitySets)+1) return 1;
        if (instruction->runtimeOp==XL6_IR_RUNTIME_SLOT_MAP_CREATE || instruction->runtimeOp==XL6_IR_RUNTIME_ARRAY_IMPORT_CHAIN ||
            instruction->runtimeOp==XL6_IR_RUNTIME_ARRAY_CREATE ||
            instruction->runtimeOp==XL6_IR_RUNTIME_LIST_CREATE ||
            instruction->runtimeOp==XL6_IR_RUNTIME_DICT_CREATE ||
            instruction->runtimeOp==XL6_IR_RUNTIME_LIST_IMPORT_CHAIN ||
            instruction->runtimeOp==XL6_IR_RUNTIME_XVALUE_SET_NEW ||
            instruction->runtimeOp==XL6_IR_RUNTIME_SET_IMPORT_CHAIN ||
            instruction->runtimeOp==XL6_IR_RUNTIME_DICT_IMPORT_CHAIN ||
            instruction->runtimeOp==XL6_IR_RUNTIME_AVL_TREE_KEYS ||
            instruction->runtimeOp==XL6_IR_RUNTIME_AVL_TREE_VALUES ||
            (instruction->runtimeOp==XL6_IR_RUNTIME_SPECIAL_QUEUE_CREATE &&
             xl6IrConcurrentQueueInstructionType(module,instruction))) {
            const XL6_IrType* recipe=xl6IrTypeGet(&module->types,instruction->type);
            if(instruction->runtimeOp==XL6_IR_RUNTIME_SLOT_MAP_CREATE && recipe)
                recipe=xl6IrTypeGet(&module->types,recipe->collectionValueSchemaType);
            if (recipe && (recipe->collectionAbi==XL6_IR_COLLECTION_LIST || recipe->collectionAbi==XL6_IR_COLLECTION_SET || recipe->collectionAbi==XL6_IR_COLLECTION_DICT))
                recipe=xl6IrTypeGet(&module->types,recipe->collectionValueSchemaType);
            if (instruction->runtimeOp==XL6_IR_RUNTIME_SPECIAL_QUEUE_CREATE && recipe)
                recipe=xl6IrTypeGet(&module->types,recipe->messageSchemaType);
            for (size_t depth=0;recipe && depth<=64;++depth) {
                if (recipe->sequenceLayout.abi==XL6_IR_SEQUENCE_LAYOUT_NOMINAL_V2 &&
                    recipe->sequenceLayout.baseElementType==set->targetType) return 1;
                if (recipe->sequenceLayout.abi!=XL6_IR_SEQUENCE_LAYOUT_SEQUENCE_REFERENCE_V1 &&
                    recipe->sequenceLayout.abi!=XL6_IR_SEQUENCE_LAYOUT_LIST_REFERENCE_V1 &&
                    recipe->sequenceLayout.abi!=XL6_IR_SEQUENCE_LAYOUT_SET_REFERENCE_V1 &&
                    recipe->sequenceLayout.abi!=XL6_IR_SEQUENCE_LAYOUT_DICT_REFERENCE_V1) break;
                recipe=xl6IrTypeGet(&module->types,recipe->sequenceLayout.baseElementType);
                if (recipe && (recipe->collectionAbi==XL6_IR_COLLECTION_LIST || recipe->collectionAbi==XL6_IR_COLLECTION_SET || recipe->collectionAbi==XL6_IR_COLLECTION_DICT))
                    recipe=xl6IrTypeGet(&module->types,recipe->collectionValueSchemaType);
            }
        }
        if (instruction->payloadType != set->targetType) continue;
        if (xl6IrInstructionIsNominalRetainProjection(module, instruction)) return 1;
        if ( instruction->runtimeOp ==
                 XL6_IR_RUNTIME_XVALUE_NOMINAL_TEST ||
             instruction->runtimeOp ==
                 XL6_IR_RUNTIME_XVALUE_NOMINAL_CAST_CHECKED ||
             instruction->runtimeOp ==
                 XL6_IR_RUNTIME_XVALUE_NOMINAL_CAST_NULLABLE ) return 1;
    }
    /* Restore-only programs have no explicit ARRAY_CREATE instruction.
     * Their verified seed recipes still own nominal admission literals. */
    for(size_t r=0;r<module->persistenceRestoreRootCount;++r) {
        const XL6_IrPersistenceRestoreRoot* root=&module->persistenceRestoreRoots[r];
        if(root->pending) continue;
        for(size_t n=0;n<root->nodeCount;++n) {
            const XL6_IrPersistenceRestoreNode* node=&module->persistenceRestoreNodes[root->firstNode+n];
            XL6_IrNominalIdentitySetId admission=XL6_IR_NOMINAL_IDENTITY_SET_INVALID;
            int recipe=node->abi==XL6_IR_RESTORE_NODE_LIST ?
                xl6IrListConstructionRecipe(module,node->payloadType,NULL,&admission) :
                node->abi==XL6_IR_RESTORE_NODE_SET ?
                xl6IrSetConstructionRecipe(module,node->payloadType,NULL,&admission,NULL) :
                node->abi==XL6_IR_RESTORE_NODE_ARRAY ?
                xl6IrSequenceConstructionRecipe(module,node->payloadType,XL6_IR_SEQUENCE_ROLE_ARRAY,&admission) : 0;
            if(recipe && admission==(size_t)(set-module->nominalIdentitySets)+1) return 1;
        }
    }
    return 0;
}

/* Render verified, callback-free identity data literally. The resident
 * predicate owns matching; generated programs contain no duplicate matcher. */
static int xl6IrCgenEmitNominalIdentityRuntime(
    XL6_Output* out, const XL6_IrModule* module, XL6_DiagList* diags)
{
    size_t setIndex;
    int needsAdmission = 0;
    if ( out == NULL || module == NULL ) return 0;
    for ( setIndex = 0; setIndex < module->nominalIdentitySetCount;
          ++setIndex ) {
        const XL6_IrNominalIdentitySet* set =
            &module->nominalIdentitySets[setIndex];
        if ( xl6IrCgenNominalIdentitySetUsed(module, set) ) {
            needsAdmission = 1;
            break;
        }
    }
    if ( needsAdmission )
        xl6OutputPuts(
            "#include <__xl_runtime/xl6_nominal_admission_abi.h>\n"
            "extern bool xl6ValueAdmitsNominalV1(const xvalue*, const XL6_NominalAdmissionV1*, bool);\n"
            "extern xvalue* xl6CollectionCheckedNominalTakeV1(xvalue*, int, const XL6_NominalAdmissionV1*, bool);\n",
            out);
    for ( setIndex = 0; setIndex < module->nominalIdentitySetCount;
          ++setIndex ) {
        const XL6_IrNominalIdentitySet* set =
            &module->nominalIdentitySets[setIndex];
        size_t identity;
        if ( !xl6IrCgenNominalIdentitySetUsed(module, set) ) continue;
        if ( set->kind != XL6_IR_NOMINAL_IDENTITY_CLASS_RUNTIME_TAG &&
             set->kind != XL6_IR_NOMINAL_IDENTITY_PROTOCOL_RUNTIME_TAG &&
             set->kind != XL6_IR_NOMINAL_IDENTITY_EXACT_TYPE_ID )
            return xl6IrCgenDiag(diags, module, XL6_IR_NODE_INVALID,
                "XLIR C emitter nominal identity kind is unresolved");
        if (set->identityCount)
            xl6OutputPrintf(out,
                "static const uint64_t xlir_nominal_ids_%u[] = {\n",
                (unsigned int)(setIndex+1));
        for ( identity = 0; identity < set->identityCount; ++identity )
            xl6OutputPrintf(out,
                "    0x%016llXULL,\n",
                (unsigned long long)module->nominalIdentities[
                    set->firstIdentity + identity]);
        if (set->identityCount) xl6OutputPuts("};\n",out);
        xl6OutputPrintf(out,"static const XL6_NominalAdmissionV1 xlir_nominal_set_%u = {%u, 0x%016llXULL, ",
            (unsigned int)(setIndex+1),(unsigned int)set->kind,(unsigned long long)set->nonObjectTypeId);
        if (set->identityCount) xl6OutputPrintf(out,"xlir_nominal_ids_%u",(unsigned int)(setIndex+1));
        else xl6OutputPuts("NULL",out);
        xl6OutputPrintf(out,", %lu};\n",(unsigned long)set->identityCount);
    }
    return 1;
}

static int xl6IrCgenEmitTaggedNullableXValueRuntime(
    XL6_Output* out, const XL6_IrModule* module, XL6_DiagList* diags)
{
    size_t typeIndex;
    xl6OutputPuts(
        "extern bool xrtValueGetBool(const xvalue*, bool*);\n"
        "extern bool xrtValueGetInt(const xvalue*, int64_t*);\n"
        "extern bool xrtValueGetUInt(const xvalue*, uint64_t*);\n"
        "extern bool xrtValueGetFloat(const xvalue*, double*);\n"
        "extern bool xrtValueGetTime(const xvalue*, int64_t*);\n",
        out);
    for ( typeIndex = 0; typeIndex < module->types.count; ++typeIndex ) {
        XL6_IrTypeId typeId = (XL6_IrTypeId)(typeIndex + 1);
        const XL6_IrType* tagged = &module->types.items[typeIndex];
        const XL6_IrType* element = xl6IrCgenTaggedNullableElement(module, typeId);
        XL6_IrTypeId unionElement=xl6IrNullableUnionElementType(module,typeId);
        if (unionElement) element=xl6IrTypeGet(&module->types,unionElement);
        const char* elementType;
        const char* constructor;
        const char* getter;
        const char* zero;
        int constructorNeedsRetain;
        int needsBox = 0;
        int needsGet = 0;
        int needsIterator = 0;
        int needsCast = 0;
        size_t instructionIndex;
        if ( element == NULL ) continue;
        for ( instructionIndex = 0;
              instructionIndex < module->instructionCount; ++instructionIndex ) {
            const XL6_IrInstruction* instruction =
                &module->instructions[instructionIndex];
            const XL6_IrInstruction* operand;
            if ( instruction->kind != XL6_IR_INSTR_RUNTIME_CALL ||
                 !xl6IrCgenInstructionIsReachable(module, instructionIndex) ) continue;
            operand = instruction->operandCount == 1
                ? xl6IrCgenValueDefinition(module,
                    module->operands[instruction->firstOperand], NULL) : NULL;
            if ( instruction->runtimeOp ==
                    XL6_IR_RUNTIME_XVALUE_TAGGED_NULLABLE_BOX &&
                 operand != NULL && operand->type == typeId ) needsBox = 1;
            if ( instruction->runtimeOp ==
                    XL6_IR_RUNTIME_XVALUE_OBJECT_GET_LITERAL_TAGGED_NULLABLE &&
                 instruction->type == typeId ) needsGet = 1;
            if ( instruction->runtimeOp ==
                    XL6_IR_RUNTIME_XVALUE_PROJECT_TAGGED_NULLABLE_COPY &&
                 instruction->type == typeId ) needsIterator = 1;
            if ( instruction->runtimeOp ==
                    XL6_IR_RUNTIME_XVALUE_CAST_NULLABLE_TAGGED &&
                 instruction->type == typeId ) needsCast = 1;
        }
        if ( !needsBox && !needsGet && !needsIterator && !needsCast ) continue;
        if (unionElement) {
            /* Optional union projection has its own verified operation. Only
             * boxing uses this shared optional entry; no scalar getter guess. */
            if (!needsBox || needsGet || needsIterator || needsCast)
                return xl6IrCgenDiag(diags,module,XL6_IR_NODE_INVALID,"XLIR optional union has no exact projection operation");
            xl6OutputPrintf(out,"static xvalue* xlir_xvalue_box_%s(%s value)\n"
                "{ return value.hasValue ? xlir_xvalue_union_box(&value.value, sizeof(value.value), 0x%016llXULL) : "
                "xrtValueRetain(xrtValueNull()); }\n",
                tagged->cName,tagged->cName,(unsigned long long)element->typeValueId);
            continue;
        }
        elementType = xl6IrCgenType(module, tagged->params[0]);
        /* XValue's real accessor writes double, never float*. Narrow only
         * when packing the verified float32 payload in its result carrier. */
        if ( element->cAbi == XL6_IR_C_ABI_F32 ) elementType = "double";
        constructor = element->cAbi == XL6_IR_C_ABI_BOOL ? "xrtValueBool"
            : element->cAbi == XL6_IR_C_ABI_I64 ? "xrtValueInt"
            : element->cAbi == XL6_IR_C_ABI_U64 ? "xrtValueUInt"
            : element->cAbi == XL6_IR_C_ABI_TIME_I64 ? "xrtValueTime"
            : element->cAbi == XL6_IR_C_ABI_CURRENCY_I64 ? "xrtValueCurrency"
            : element->cAbi == XL6_IR_C_ABI_CHAR_U32 ? "xrtValueChar"
            : "xrtValueFloat";
        getter = element->cAbi == XL6_IR_C_ABI_BOOL ? "xrtValueGetBool"
            : element->cAbi == XL6_IR_C_ABI_I64 ? "xrtValueGetInt"
            : element->cAbi == XL6_IR_C_ABI_U64 ? "xrtValueGetUInt"
            : element->cAbi == XL6_IR_C_ABI_TIME_I64 ? "xrtValueGetTime"
            : element->cAbi == XL6_IR_C_ABI_CURRENCY_I64 ? "xrtValueGetCurrency"
            : element->cAbi == XL6_IR_C_ABI_CHAR_U32 ? "xrtValueGetChar"
            : "xrtValueGetFloat";
        zero = element->cAbi == XL6_IR_C_ABI_BOOL ? "false"
            : element->cAbi == XL6_IR_C_ABI_F64 ? "0.0" : "0";
        constructorNeedsRetain = element->cAbi == XL6_IR_C_ABI_BOOL;
        if ( elementType == NULL )
            return xl6IrCgenDiag(diags, module, XL6_IR_NODE_INVALID,
                "XLIR tagged nullable xvalue bridge has no scalar C ABI");
        if (needsGet || needsIterator || needsCast)
            xl6OutputPrintf(out,"extern bool %s(const xvalue*, %s*);\n",getter,elementType);
        if ( needsBox ) {
            xl6OutputPrintf(out,
                "static xvalue* xlir_xvalue_box_%s(%s value)\n"
                "{\n"
                "    if (!value.hasValue) return xrtValueRetain(xrtValueNull());\n"
                "    return %s%s(value.value)%s;\n"
                "}\n",
                tagged->cName, tagged->cName,
                constructorNeedsRetain ? "xrtValueRetain(" : "",
                constructor,
                constructorNeedsRetain ? ")" : "");
        }
        if ( needsGet ) {
            xl6OutputPrintf(out,
                "static %s xlir_xvalue_object_get_literal_%s(const xvalue* object, xlir_string_view key)\n"
                "{\n"
                "    xvalue* item = xrtValueObjectGet(object, key);\n"
                "    %s value = %s;\n"
                "    if (item == NULL) abort();\n"
                "    if (xrtValueType(item) == 0) return (%s){ false };\n"
                "    if (!%s(item, &value)) abort();\n"
                "    return (%s){ true, value };\n"
                "}\n",
                tagged->cName, tagged->cName, elementType, zero,
                tagged->cName, getter, tagged->cName);
        }
        if ( needsIterator ) {
            xl6OutputPrintf(out,
                "static %s xlir_xvalue_project_%s(const xvalue* item)\n"
                "{\n"
                "    %s value = %s;\n"
                "    if (item == NULL) abort();\n"
                "    if (xrtValueType(item) == 0) return (%s){ false };\n"
                "    if (!%s(item, &value)) abort();\n"
                "    return (%s){ true, value };\n"
                "}\n",
                tagged->cName, tagged->cName, elementType, zero,
                tagged->cName, getter, tagged->cName);
        }
        if ( needsCast && !(element->kind == XL6_IR_TYPE_BUILTIN &&
            (element->cAbi == XL6_IR_C_ABI_I64 || element->cAbi == XL6_IR_C_ABI_U64)) ) {
            xl6OutputPrintf(out,
                "static %s xlir_xvalue_try_cast_%s(const xvalue* item, uint64_t exactTypeId)\n"
                "{\n"
                "    %s value = %s;\n"
                "    if (item == NULL || xrtValueType(item) == 0 || xlir_xvalue_type_id(item) != exactTypeId) return (%s){ false };\n"
                "    if (!%s(item, &value)) abort();\n"
                "    return (%s){ true, value };\n"
                "}\n",
                tagged->cName, tagged->cName, elementType, zero,
                tagged->cName, getter, tagged->cName);
        }
    }
    return !xl6OutputHasFailed(out);
}

static int xl6IrCgenIsEntryStorage(const XL6_IrModule* module, const XL6_IrStorage* storage)
{
    const XL6_IrFunction* entry;
    if ( storage == NULL || storage->kind != XL6_IR_STORAGE_PARAMETER ||
         module->abi.entryKind != XL6_IR_MODULE_ENTRY_XLANG_MAIN ) return 0;
    entry = xl6IrCgenFindFunction(module, module->abi.entrySymbol);
    return entry != NULL && entry->parameterCount == 1 &&
           module->functionParameters[entry->firstParameter] == storage->symbol;
}

static int xl6IrCgenEmitExternGlobal(
    XL6_Output* out, const XL6_IrModule* module, const XL6_IrExternGlobal* imported, XL6_DiagList* diags)
{
    const char* type = imported != NULL ? xl6IrCgenType(module, imported->type) : NULL;
    if ( type == NULL )
        return xl6IrCgenDiag(diags, module, XL6_IR_NODE_INVALID,
                             "XLIR C emitter does not support extern global storage ABI");
    xl6OutputPrintf(out, "extern %s %s;\n", type, imported->cName);
    return !xl6OutputHasFailed(out);
}

static int xl6IrCgenEmitExternPrototypeWithBindings(
    XL6_Output* out, const XL6_IrModule* module, const XL6_IrCallTarget* target, XL6_DiagList* diags,
    XL6_IrCgenHeaderBindingVisitor visitor, void* context)
{
    const char* returnType;
    size_t i;
    if ( target == NULL ||
         (target->kind != XL6_IR_CALL_TARGET_EXTERN_C &&
          target->kind != XL6_IR_CALL_TARGET_NATIVE_FACTORY) || target->cName == NULL )
        return xl6IrCgenDiag(diags, module, target != NULL ? target->declaration : XL6_IR_NODE_INVALID,
                             "XLIR extern call target has no deterministic C linkage ABI");
    const XL6_IrNode* declaration = xl6IrNodeGet(module, target->declaration);
    const XL6_ForeignFieldCallContract* fieldCall=xl6IrForeignFieldCallGet(module,target);
    uint32 output = declaration ? declaration->foreignCall.outputIndexPlusOne : 0;
    /* A runtime bridge is not an unresolved foreign symbol: the verified
     * component selected by runtimeBridge has already emitted its canonical
     * definition before this prototype phase.  Re-declaring it from the
     * language's normalized storage type (for example uint32 -> int64_t)
     * would invent a second C ABI and can conflict with the component's
     * fixed-width public signature. */
    if(!xl6IrForeignOperationInvokesFunction(target->foreignOperationAbi)){
        const XL6_IrType* receiver=xl6IrTypeGet(&module->types,target->parameterTypes[0]);
        const XL6_IrType* value=xl6IrTypeGet(&module->types,target->returnType);
        bool write=target->foreignOperationAbi==XL6_IR_FOREIGN_OPERATION_FIELD_WRITE || target->foreignOperationAbi==XL6_IR_FOREIGN_OPERATION_DEREF_WRITE;
        const char* physical=write ?
            xl6IrCgenExternParameterType(module,target,1) : target->resultCAbi==XL6_IR_CALL_RESULT_C_ABI_TEXT_VIEW ? "xstrview" :
            target->resultCAbi==XL6_IR_CALL_RESULT_C_ABI_BYTES_VIEW ? "xbytesview" :
            target->resultCAbi==XL6_IR_CALL_RESULT_C_ABI_FOREIGN_VIEW ? value->cName : xl6IrCgenType(module,target->returnType);
        if(!receiver || !physical)return 0;
        const XL6_ForeignFieldLengthContract* length=xl6IrForeignFieldLengthGet(module,target);
        if(length){
            xl6OutputPrintf(out,"XLIR_NATIVE_ASSERT(XLIR_NATIVE_IS_TYPE(((%s)0)->%s,char*) || XLIR_NATIVE_IS_TYPE(((%s)0)->%s,const char*)",
                receiver->cName,target->cName,receiver->cName,target->cName);
            if(target->resultCAbi==XL6_IR_CALL_RESULT_C_ABI_BYTES_VIEW)
                xl6OutputPrintf(out," || XLIR_NATIVE_IS_TYPE(((%s)0)->%s,unsigned char*) || XLIR_NATIVE_IS_TYPE(((%s)0)->%s,const unsigned char*) || XLIR_NATIVE_IS_TYPE(((%s)0)->%s,void*) || XLIR_NATIVE_IS_TYPE(((%s)0)->%s,const void*)",
                    receiver->cName,target->cName,receiver->cName,target->cName,receiver->cName,target->cName,receiver->cName,target->cName);
            xl6OutputPrintf(out,", \"native field data type\");\nXLIR_NATIVE_ASSERT(XLIR_NATIVE_IS_TYPE(((%s)0)->%s, %s), \"native field length type\");\n",
                receiver->cName,length->field,length->countAbi==XL6_FOREIGN_SPAN_COUNT_SIZE ? "size_t" : "int");
            return !xl6OutputHasFailed(out);
        }
        if(target->resultCAbi==XL6_IR_CALL_RESULT_C_ABI_CONST_CHAR_POINTER){
            /* Inspect the field's address: an array expression would decay
             * under C _Generic and disagree with the C++ ABI witness. */
            xl6OutputPrintf(out,"XLIR_NATIVE_ASSERT(XLIR_NATIVE_IS_TYPE(&((%s)0)->%s,const char**) || XLIR_NATIVE_IS_TYPE(&((%s)0)->%s,const char* const*) || XLIR_NATIVE_IS_TYPE(&((%s)0)->%s,char**) || XLIR_NATIVE_IS_TYPE(&((%s)0)->%s,char* const*), \"native C-string pointer field type\");\n",
                receiver->cName,target->cName,receiver->cName,target->cName,receiver->cName,target->cName,receiver->cName,target->cName);
            return !xl6OutputHasFailed(out);
        }
        if(target->foreignOperationAbi==XL6_IR_FOREIGN_OPERATION_DEREF_READ || target->foreignOperationAbi==XL6_IR_FOREIGN_OPERATION_DEREF_WRITE){
            xl6OutputPrintf(out,"XLIR_NATIVE_ASSERT(XLIR_NATIVE_IS_TYPE(*((%s)0), %s), \"native pointee type\");\n",receiver->cName,physical);
            return !xl6OutputHasFailed(out);
        }
        xl6OutputPrintf(out,"XLIR_NATIVE_ASSERT(XLIR_NATIVE_IS_TYPE(((%s)0)->%s, %s), \"native field type\");\n",
            receiver->cName,target->cName,physical);return !xl6OutputHasFailed(out);
    }
    if ( target->runtimeBridge != XL6_IR_RUNTIME_BRIDGE_NONE ) return 1;
    {
        XL6_IrTypeId physicalResult =
            xl6IrCgenPhysicalResultType(module, target);
        returnType = target->resultCAbi == XL6_IR_CALL_RESULT_C_ABI_INT_STATUS ? "int"
            : target->resultCAbi == XL6_IR_CALL_RESULT_C_ABI_BOOL_STATUS ? "bool"
            : target->returnType == XL6_IR_TYPE_INVALID ? "void"
            : target->resultCAbi == XL6_IR_CALL_RESULT_C_ABI_TEXT_VIEW ? "xstrview"
            : target->resultCAbi == XL6_IR_CALL_RESULT_C_ABI_BYTES_VIEW ? "xbytesview"
            : target->resultCAbi == XL6_IR_CALL_RESULT_C_ABI_CONST_XVALUE_POINTER ? "const xvalue*"
            : target->resultCAbi == XL6_IR_CALL_RESULT_C_ABI_CONST_CHAR_POINTER ? "const char*"
            : target->resultCAbi == XL6_IR_CALL_RESULT_C_ABI_FOREIGN_VIEW ? xl6IrTypeGet(&module->types,target->returnType)->cName
            : target->resultCAbi == XL6_IR_CALL_RESULT_C_ABI_BOOL_STATUS ? "bool"
            : target->resultCAbi == XL6_IR_CALL_RESULT_C_ABI_CHAR_POINTER ? "char*"
            : target->resultConversionAbi == XL6_IR_CALL_RESULT_CONVERSION_BORROWED_VALUE_COPY
                ? "const char*" : xl6IrCgenType(module, physicalResult);
    }
    if (output) returnType=target->outputResultAbi==XL6_IR_CALL_OUTPUT_RESULT_VOID ? "void" : "int";
    if ( returnType == NULL )
        return xl6IrCgenDiag(diags, module, target->declaration, "XLIR C emitter does not support extern return ABI");
    /* Header-owned C types make the included declaration authoritative.
     * Re-declaring its symbol can erase dllimport/calling-convention metadata.
     * Check the complete physical signature without replacing that declaration. */
    const XL6_IrType* resultType=xl6IrTypeGet(&module->types,target->returnType);
    bool headerDeclared=(resultType && resultType->foreignHeader) || xl6IrForeignFunctionHeaderGet(module,target)!=NULL;
    for(size_t p=0;p<target->parameterCount && !headerDeclared;++p){
        const XL6_IrType* type=xl6IrTypeGet(&module->types,target->parameterTypes[p]);
        const XL6_ForeignParameterContract* expansion=xl6IrForeignParameterGet(module,target,p);
        headerDeclared=(type && type->foreignHeader) || (expansion && expansion->header[0]);
    }
    for(size_t p=0;p<target->parameterCount;++p){
        const XL6_ForeignValueContract* projection=xl6IrForeignValueGet(module,target,p);
        if(projection){
            const XL6_IrType* view=xl6IrTypeGet(&module->types,target->parameterTypes[p]);
            xl6OutputPrintf(out,"XLIR_NATIVE_ASSERT(XLIR_NATIVE_IS_TYPE(*((%s)0), %s), \"native pointee value type\");\n"
                "XLIR_NATIVE_ASSERT(sizeof(%s[1])>0, \"native pointee value completeness\");\n",
                view->cName,projection->cName,projection->cName);
        }
    }
    const XL6_ForeignStorageContract* storage=xl6IrForeignStorageGet(module,target);
    if(!xl6IrCgenPackProof(out,module,target))return 0;
    if(!xl6IrCgenArrayProof(out,module,target))return 0;
    if(!xl6IrCgenOutputRecordProof(out,module,target))return 0;
    if(storage)xl6OutputPrintf(out,"XLIR_NATIVE_ASSERT(XLIR_NATIVE_IS_TYPE((%s)0, %s*), \"in-place native record pointer\");\n"
        "XLIR_NATIVE_ASSERT(sizeof(%s[1])>0 && XLIR_NATIVE_ALIGNOF(%s)<=XL6_FOREIGN_RECORD_ALIGNMENT_V1, \"in-place native record size/alignment\");\n",
        resultType->cName,storage->recordCName,storage->recordCName,storage->recordCName);
    if(fieldCall)xl6OutputPrintf(out,"typedef %s (*xlir_native_callee_s%u)(",returnType,(unsigned)target->symbol);
    else if(headerDeclared)xl6OutputPuts("XLIR_NATIVE_ASSERT(XLIR_NATIVE_IS_FUNCTION(&",out);
    else xl6OutputPrintf(out, "extern %s ", returnType);
    size_t startByte = out->buffer.Size;
    if(!fieldCall)xl6OutputPuts(target->cName, out);
    if (!fieldCall && visitor != NULL && !visitor(context, target->symbol, target->cName,
            "function", startByte, out->buffer.Size))
        return xl6IrCgenDiag(diags, module, target->declaration,
                             "cannot collect bounded C extern header binding");
    if(!fieldCall){if(headerDeclared)xl6OutputPrintf(out,", %s (*)(",returnType);
    else xl6OutputPutc('(', out);}
    size_t physicalSteps=xl6IrForeignPhysicalStepCount(module,target);
    if(physicalSteps>target->parameterCount+64)return 0;
    if (!physicalSteps) xl6OutputPuts("void", out);
    for ( i = 0; i < physicalSteps; ++i ) {
        const char* type;
        if ( i > 0 ) xl6OutputPuts(", ", out);
        XL6_ForeignPhysicalStep step;if(!xl6IrForeignPhysicalStepGet(module,target,i,&step))return 0;
        size_t parameter=step.parameter;
        if(step.kind==XL6_FOREIGN_PHYSICAL_STEP_FIXED){
            const XL6_ForeignFixedInputContract* row=xl6IrForeignFixedInputGet(module,target,step.physicalIndex);if(!row)return 0;
            xl6OutputPuts(row->pointerCName,out);continue;
        }
        if(step.kind==XL6_FOREIGN_PHYSICAL_STEP_CALLBACK_GROUP_OWNER){
            const XL6_ForeignPackContract* group=xl6IrForeignPackCallbackOwner(module,target,step.physicalIndex);if(!group)return 0;
            xl6OutputPrintf(out,"const %s*",group->callbackGroupOwnerCName);continue;
        }
        if(step.kind==XL6_FOREIGN_PHYSICAL_STEP_ARRAY_GROUP){
            const XL6_ForeignArrayGroupContract* group=xl6IrForeignArrayGroupGet(module,target,step.physicalIndex);if(!group)return 0;
            if(group->recordCName[0])xl6OutputPrintf(out,"const %s*",group->recordCName);
            else for(size_t c=0;c<group->arrayCount;++c){XL6_ForeignArrayInputContract col;if(!xl6IrForeignArrayColumn(module,group,c,&col,NULL))return 0;
                if(c)xl6OutputPuts(", ",out);
                xl6OutputPuts(col.pointerCName,out);}
            xl6OutputPrintf(out,", %s",xl6ForeignSpanCountCName(group->countAbi));continue;
        }
        if(step.kind==XL6_FOREIGN_PHYSICAL_STEP_PACK){
            const XL6_ForeignPackContract* pack=xl6IrForeignPackGet(module,target,step.physicalIndex);if(!pack)return 0;
            xl6OutputPrintf(out,"const %s*",pack->recordCName);continue;
        }
        if(step.kind==XL6_FOREIGN_PHYSICAL_STEP_OUTPUT && declaration->foreignCall.valueOutput){
            xl6OutputPrintf(out,"%s*",xl6IrCgenOutputPointeeType(module,target,step.ordinal));continue;
        }else if(step.kind==XL6_FOREIGN_PHYSICAL_STEP_OUTPUT){
            const XL6_IrType* result=xl6IrTypeGet(&module->types,target->returnType);
            xl6OutputPrintf(out,"%s%s",target->resultCAbi==XL6_IR_CALL_RESULT_C_ABI_FOREIGN_VIEW ? result->cName:xl6IrCgenType(module,target->returnType),storage ? "":"*");continue;
        }
        if(fieldCall && parameter==0 && fieldCall->receiverField[0]){
            xl6OutputPuts(fieldCall->receiverCName,out);continue;
        }
        if ( target->parameterPhysicalAbis[parameter] == XL6_IR_CALL_PARAMETER_PHYSICAL_RAW_C_CALLBACK ||
             target->parameterPhysicalAbis[parameter] == XL6_IR_CALL_PARAMETER_PHYSICAL_STATIC_C_CALLBACK ) {
            xl6OutputPrintf(out, "xlir_raw_callback_t%u",
                (unsigned int)target->parameterTypes[parameter]);
            continue;
        }
        type = xl6IrCgenExternParameterType(module, target, parameter);
        if ( type == NULL )
            return xl6IrCgenDiag(diags, module, target->declaration, "XLIR C emitter does not support extern parameter ABI");
        if (target->parameterPhysicalAbis[parameter] == XL6_IR_CALL_PARAMETER_PHYSICAL_CONST_C_AGGREGATE_BORROW)
            xl6OutputPrintf(out, "const %s*", type);
        else xl6OutputPuts(type, out);
        if ( xl6IrCgenParameterAbiIsIndirect(target->parameterAbis[parameter]) )
            xl6OutputPuts("*", out);
        const XL6_ForeignParameterContract* expanded=xl6IrForeignParameterGet(module,target,parameter);
        if(expanded && expanded->kind==XL6_FOREIGN_PARAMETER_RETAINED_CALLBACK)
            xl6OutputPrintf(out,", void*, const %s*",expanded->callbackOwnerCName);
        if(expanded && expanded->kind==XL6_FOREIGN_PARAMETER_SYNC_CALLBACK)xl6OutputPuts(", void*",out);
        if(expanded && expanded->kind==XL6_FOREIGN_PARAMETER_SPAN)
            xl6OutputPrintf(out,", %s",xl6ForeignSpanCountCName(expanded->countAbi));
    }
    if ( target->variadicAbi == XL6_IR_CALL_VARIADIC_C )
        xl6OutputPuts(", ...", out);
    if(fieldCall){
        const XL6_IrType* receiverType=xl6IrTypeGet(&module->types,target->parameterTypes[0]);
        xl6OutputPrintf(out,");\nXLIR_NATIVE_ASSERT(XLIR_NATIVE_IS_TYPE(((%s)0)->%s, xlir_native_callee_s%u), \"native callable field ABI\");\n",
            receiverType->cName,fieldCall->field,(unsigned)target->symbol);
        if(fieldCall->receiverField[0])xl6OutputPrintf(out,
            "XLIR_NATIVE_ASSERT(XLIR_NATIVE_IS_TYPE(((%s)0)->%s, %s), \"native callable receiver field ABI\");\n",
            receiverType->cName,fieldCall->receiverField,fieldCall->receiverCName);
    }else xl6OutputPuts(headerDeclared ? ")), \"declared C function ABI\");\n" : ");\n", out);
    return 1;
}

static int xl6IrCgenEmitExternPrototype(
    XL6_Output* out, const XL6_IrModule* module, const XL6_IrCallTarget* target, XL6_DiagList* diags)
{
    return xl6IrCgenEmitExternPrototypeWithBindings(out, module, target, diags, NULL, NULL);
}

static int xl6IrCgenBlockReferenced(const XL6_IrModule* module, const XL6_IrFunction* function, XL6_IrBlockId blockId)
{
    size_t i;
    for ( i = function->firstInstruction; i < function->firstInstruction + function->instructionCount; ++i ) {
        const XL6_IrInstruction* instruction = &module->instructions[i];
        if ( instruction->trueTarget == blockId || instruction->falseTarget == blockId ) return 1;
    }
    return 0;
}

static const char* xl6IrCgenOperator(XL6_IrOpcode opcode)
{
    switch ( opcode ) {
    case XL6_IR_OPCODE_ADD: return "+";
    case XL6_IR_OPCODE_SUB: return "-";
    case XL6_IR_OPCODE_MUL: return "*";
    case XL6_IR_OPCODE_DIV: return "/";
    case XL6_IR_OPCODE_MOD: return "%";
    case XL6_IR_OPCODE_EQ: return "==";
    case XL6_IR_OPCODE_NE: return "!=";
    case XL6_IR_OPCODE_LT: return "<";
    case XL6_IR_OPCODE_LE: return "<=";
    case XL6_IR_OPCODE_GT: return ">";
    case XL6_IR_OPCODE_GE: return ">=";
    case XL6_IR_OPCODE_BIT_AND: return "&";
    case XL6_IR_OPCODE_BIT_OR: return "|";
    case XL6_IR_OPCODE_BIT_XOR: return "^";
    case XL6_IR_OPCODE_SHL: return "<<";
    case XL6_IR_OPCODE_SHR: return ">>";
    case XL6_IR_OPCODE_POS: return "+";
    case XL6_IR_OPCODE_NEG: return "-";
    case XL6_IR_OPCODE_NOT: return "!";
    case XL6_IR_OPCODE_BIT_NOT: return "~";
    default: return NULL;
    }
}

/* The language runtime's dynamic binary ABI is numbered independently from
 * C spelling.  Mapping the already-verified XLIR opcode here preserves the
 * boundary: this is an ABI table, never source-operator reconstruction. */
static int xl6IrCgenXValueBinaryMode(XL6_IrOpcode opcode)
{
    switch ( opcode ) {
    case XL6_IR_OPCODE_ADD: return 0;
    case XL6_IR_OPCODE_SUB: return 1;
    case XL6_IR_OPCODE_MUL: return 2;
    default: return -1;
    }
}

static const XL6_IrClosureTarget* xl6IrCgenClosureTargetGet(
    const XL6_IrModule* module, XL6_SymbolId symbol)
{
    size_t i;
    if ( module == NULL || symbol == 0 ) return NULL;
    for ( i = 0; i < module->closureTargetCount; ++i )
        if ( module->closureTargets[i].targetSymbol == symbol ) return &module->closureTargets[i];
    return NULL;
}

static int xl6IrCgenClosureTypesCompatible(
    const XL6_IrModule* module, XL6_IrTypeId left, XL6_IrTypeId right)
{
    const XL6_IrType* a = xl6IrTypeGet(&module->types, left);
    const XL6_IrType* b = xl6IrTypeGet(&module->types, right);
    size_t i;
    if ( a == NULL || b == NULL || a->kind != XL6_IR_TYPE_FUNCTION ||
         b->kind != XL6_IR_TYPE_FUNCTION || a->cAbi != XL6_IR_C_ABI_CLOSURE_PTR ||
         b->cAbi != XL6_IR_C_ABI_CLOSURE_PTR || a->paramCount != b->paramCount ||
         a->returnCount != b->returnCount ||
         a->callableResultType != b->callableResultType ||
         (a->paramCount != 0 &&
          (a->parameterModes == NULL || b->parameterModes == NULL ||
           a->parameterAbis == NULL || b->parameterAbis == NULL)) ) return 0;
    for ( i = 0; i < a->paramCount; ++i )
        if ( a->params[i] != b->params[i] ||
             a->parameterModes[i] != b->parameterModes[i] ||
             a->parameterAbis[i] != b->parameterAbis[i] ) return 0;
    for ( i = 0; i < a->returnCount; ++i ) if ( a->returns[i] != b->returns[i] ) return 0;
    return 1;
}

static const XL6_IrClosureCapture* xl6IrCgenCaptureGet(
    const XL6_IrModule* module, XL6_SymbolId storageSymbol, size_t* outIndex)
{
    size_t target, capture;
    if ( outIndex != NULL ) *outIndex = 0;
    if ( module == NULL || storageSymbol == 0 ) return NULL;
    for ( target = 0; target < module->closureTargetCount; ++target ) {
        const XL6_IrClosureTarget* closure = &module->closureTargets[target];
        for ( capture = 0; capture < closure->captureCount; ++capture ) {
            const XL6_IrClosureCapture* item = &module->closureCaptures[closure->firstCapture + capture];
            if ( item->storageSymbol == storageSymbol ) {
                if ( outIndex != NULL ) *outIndex = capture;
                return item;
            }
        }
    }
    return NULL;
}

/* Cell operations have one payload/ownership spelling in all execution
 * modes. The caller supplies only a verified frame binding; ordinary local
 * and closure-environment bindings come from the storage/capture tables. */
static int xl6IrCgenEmitCellInstruction(
    XL6_Output* out, const XL6_IrModule* module,
    const XL6_IrInstruction* instruction, const XL6_IrClosureTarget* closure,
    size_t frameSlot, size_t initBit, XL6_DiagList* diags)
{
    const XL6_IrStorage* storage = xl6IrStorageGet(module, instruction->targetSymbol);
    const XL6_IrType* element = storage != NULL
        ? xl6IrTypeGet(&module->types, storage->type) : NULL;
    const char* kind = xl6IrCgenCellKind(element);
    const char* payloadType = storage != NULL ? xl6IrCgenType(module, storage->type) : NULL;
    char place[128], initialized[64];
    if (storage == NULL || storage->cellType == XL6_IR_TYPE_INVALID || kind == NULL || payloadType == NULL ||
        module->abi.cellStorageAbi != xl6IrModuleCellStorageRequirement(module))
        return xl6IrCgenDiag(diags, module, instruction->origin,
            "XLIR C emitter cell element ABI is unresolved");
    if (frameSlot != SIZE_MAX) {
        snprintf(place, sizeof(place), "frame->f%lu", (unsigned long)frameSlot);
    } else if (storage->kind == XL6_IR_STORAGE_CAPTURE) {
        size_t captureIndex;
        const XL6_IrClosureCapture* capture = xl6IrCgenCaptureGet(module, storage->symbol, &captureIndex);
        if (closure == NULL || capture == NULL || capture->abi != XL6_IR_CLOSURE_CAPTURE_RETAIN_CELL ||
            instruction->kind == XL6_IR_INSTR_CELL_NEW || instruction->kind == XL6_IR_INSTR_CELL_INIT ||
            instruction->kind == XL6_IR_INSTR_CELL_RELEASE)
            return xl6IrCgenDiag(diags, module, instruction->origin,
                "XLIR C emitter cannot replace or release a borrowed cell capture");
        snprintf(place, sizeof(place), "((xlir_closure_env_%u*)environment)->c%lu",
            (unsigned int)closure->targetSymbol, (unsigned long)captureIndex);
    } else snprintf(place, sizeof(place), "s%u", (unsigned int)storage->symbol);
    if (initBit != SIZE_MAX) snprintf(initialized, sizeof(initialized), "frame->i%lu", (unsigned long)initBit);
    switch (instruction->kind) {
    case XL6_IR_INSTR_CELL_NEW:
        {
            const XL6_IrNativeValuePlan* native=xl6IrOwnedTransferPlanForType(element);
            if(native){
                if(!native->captureProfileSymbol)return 0;
                xl6OutputPrintf(out,"    v%u = %s(%s());\n",
                    (unsigned)instruction->result,native->graphCapture ? "xl6CellCreateNativeGraphV3" : "xl6CellCreateNativeV2",native->captureProfileSymbol);
            }else xl6OutputPrintf(out, "    v%u = (xl6CellRuntimeV1Get()->Create)(%s, sizeof(%s));\n",
                (unsigned int)instruction->result, kind, payloadType);
        }
        break;
    case XL6_IR_INSTR_CELL_INIT:
        xl6OutputPrintf(out, "    (xl6CellRuntimeV1Get()->Initialize)(v%u, &v%u, sizeof(%s));\n",
            (unsigned int)module->operands[instruction->firstOperand],
            (unsigned int)module->operands[instruction->firstOperand + 1], payloadType);
        {
            char input[32]; snprintf(input,sizeof(input),"v%u",(unsigned int)module->operands[instruction->firstOperand]);
            if (!xl6IrCgenEmitSlotCommit(out,"xlir_cell*",place,input,initBit==SIZE_MAX?NULL:initialized)) return 0;
        }
        break;
    case XL6_IR_INSTR_CELL_LOAD:
        xl6OutputPrintf(out, "    (xl6CellRuntimeV1Get()->Load)(%s, &v%u, sizeof(%s));\n",
            place, (unsigned int)instruction->result, payloadType);
        break;
    case XL6_IR_INSTR_CELL_STORE:
    case XL6_IR_INSTR_CELL_EXCHANGE:
        if (instruction->kind == XL6_IR_INSTR_CELL_EXCHANGE)
            xl6OutputPrintf(out, "    (xl6CellRuntimeV1Get()->Exchange)(%s, &v%u, &v%u, sizeof(%s));\n",
                place, (unsigned int)module->operands[instruction->firstOperand], (unsigned int)instruction->result, payloadType);
        else xl6OutputPrintf(out, "    (xl6CellRuntimeV1Get()->Store)(%s, &v%u, sizeof(%s));\n",
            place, (unsigned int)module->operands[instruction->firstOperand], payloadType);
        break;
    case XL6_IR_INSTR_CELL_RETAIN:
        xl6OutputPrintf(out, "    v%u = xlir_cell_retain(%s);\n", (unsigned int)instruction->result, place);
        break;
    case XL6_IR_INSTR_CELL_RELEASE:
        return xl6IrCgenEmitDetachedRelease(out, "xlir_cell*", "xlir_cell_release", place,
            initBit != SIZE_MAX ? initialized : NULL);
    default: return 0;
    }
    return !xl6OutputHasFailed(out);
}

/* Closure construction and invocation are instruction semantics, not a
 * property of the surrounding synchronous or async renderer.  Keep their C
 * spelling in shared helpers so a verified machine program consumes exactly
 * the same capture/call ABI as an ordinary XLIR function. */
static int xl6IrCgenEmitClosureMakeInstruction(
    XL6_Output* out, const XL6_IrModule* module,
    const XL6_IrInstruction* instruction, size_t instructionIndex,
    XL6_DiagList* diags)
{
    const XL6_IrClosureTarget* target = instruction != NULL
        ? xl6IrCgenClosureTargetGet(module, instruction->targetSymbol) : NULL;
    const XL6_IrType* signature = target != NULL
        ? xl6IrTypeGet(&module->types, target->signatureType) : NULL;
    if (target && target->kind == XL6_IR_CLOSURE_TARGET_C_VARIADIC_NATIVE) {
        const XL6_IrCallTarget* native = xl6IrCallTargetGet(module,target->adaptedTargetSymbol);
        if (!xl6IrCVariadicNativeTargetSupported(module,native,signature))
            return xl6IrCgenDiag(diags,module,instruction->origin,"native variadic closure physical ABI is unresolved");
        xl6OutputPrintf(out,
            "    v%u = xlir_closure_new((void (*)(void))%s, NULL, NULL, NULL, xlir_closure_call_names_%u, xlir_closure_call_defaults_%u, %lu);\n",
            (unsigned)instruction->result,native->cName,(unsigned)target->targetSymbol,
            (unsigned)target->targetSymbol,(unsigned long)target->callParameterCount);
        return !xl6OutputHasFailed(out);
    }
    size_t capture;
    int needsCopies = 0;
    int conditionCount = 0;
    int nativeLayout=target && xl6IrClosureEnvironmentAbi(module,target)>=XL6_IR_CLOSURE_STORAGE_RESIDENT_LAYOUT_V3;
    if ( instruction == NULL || xl6IrCgenType(module, instruction->type) == NULL ||
         target == NULL || signature == NULL ||
         signature->kind != XL6_IR_TYPE_FUNCTION ||
         signature->cAbi != XL6_IR_C_ABI_CLOSURE_PTR ||
         target->callParameterCount != signature->paramCount ||
         (target->callParameterCount != 0 &&
          (target->callParameterNames == NULL ||
           target->callParameterDefaultAbis == NULL ||
           target->callParameterDefaultLiterals == NULL)) ||
         instruction->operandCount != target->captureCount ||
         instruction->result == XL6_IR_VALUE_INVALID ||
         target->firstCapture > module->closureCaptureCount ||
         target->captureCount > module->closureCaptureCount - target->firstCapture )
        return xl6IrCgenDiag(diags, module,
            instruction != NULL ? instruction->origin : XL6_IR_NODE_INVALID,
            "XLIR C emitter closure construction ABI is unresolved");
    if ( target->captureCount == 0 ) {
        xl6OutputPrintf(out,
            "    v%u = xlir_closure_new((void (*)(void))xlir_closure_invoke_%u, ",
            (unsigned int)instruction->result,
            (unsigned int)instruction->targetSymbol);
        if ( xl6IrClosureRawCallbackAbiHasEntry(target->rawCallbackAbi) )
            xl6OutputPrintf(out, "(void (*)(void))xlir_raw_callback_entry_%u, ",
                (unsigned int)instruction->targetSymbol);
        else
            xl6OutputPuts("NULL, ", out);
        xl6OutputPuts("NULL, NULL, ", out);
        if ( target->callParameterCount != 0 )
            xl6OutputPrintf(out, "xlir_closure_call_names_%u",
                            (unsigned int)target->targetSymbol);
        else
            xl6OutputPuts("NULL", out);
        if ( target->callParameterCount != 0 )
            xl6OutputPrintf(out, ", xlir_closure_call_defaults_%u",
                            (unsigned int)target->targetSymbol);
        else
            xl6OutputPuts(", NULL", out);
        xl6OutputPrintf(out, ", %lu);\n",
                        (unsigned long)target->callParameterCount);
        return !xl6OutputHasFailed(out);
    }
    xl6OutputPrintf(out,
        "    xlir_closure_env_%u* e%lu = (xlir_closure_env_%u*)%ssizeof(*e%lu));\n"
        "    if (e%lu != NULL) {\n",
        (unsigned int)target->targetSymbol,(unsigned long)instructionIndex,
        (unsigned int)target->targetSymbol,nativeLayout ? "xrtCalloc(1, " : "xrtMalloc(",(unsigned long)instructionIndex,
        (unsigned long)instructionIndex);
    for ( capture = 0; capture < target->captureCount; ++capture ) {
        const XL6_IrClosureCapture* item =
            &module->closureCaptures[target->firstCapture + capture];
        XL6_IrValueId value = module->operands[instruction->firstOperand + capture];
        if(item->abi==XL6_IR_CLOSURE_CAPTURE_COPY_NATIVE_VALUE){
            const XL6_IrNativeValuePlan* native=xl6IrOwnedTransferPlanForType(xl6IrTypeGet(&module->types,item->type));
            if(!native)return 0;
            needsCopies=1;
            xl6OutputPrintf(out,"        bool native_capture_ok_%lu_%lu = %s(v%u, &e%lu->c%lu);\n",
                (unsigned long)instructionIndex,(unsigned long)capture,native->copySymbol,(unsigned)value,
                (unsigned long)instructionIndex,(unsigned long)capture);
        } else if ( item->abi == XL6_IR_CLOSURE_CAPTURE_COPY_NULLABLE_STRING ) {
            needsCopies = 1;
            xl6OutputPrintf(out, "        e%lu->c%lu = xlir_string_copy(v%u);\n",
                (unsigned long)instructionIndex, (unsigned long)capture,
                (unsigned int)value);
        } else if ( item->abi == XL6_IR_CLOSURE_CAPTURE_COPY_STRING ) {
            needsCopies = 1;
            xl6OutputPrintf(out, "        e%lu->c%lu = xlir_string_copy(v%u);\n",
                (unsigned long)instructionIndex, (unsigned long)capture,
                (unsigned int)value);
        } else if ( item->abi == XL6_IR_CLOSURE_CAPTURE_RETAIN_XVALUE ) {
            needsCopies = 1;
            xl6OutputPrintf(out,
                "        e%lu->c%lu = v%u != NULL ? xrtValueRetain(v%u) : NULL;\n",
                (unsigned long)instructionIndex, (unsigned long)capture,
                (unsigned int)value, (unsigned int)value);
        } else if ( item->abi == XL6_IR_CLOSURE_CAPTURE_RETAIN_FUTURE ) {
            needsCopies = 1;
            xl6OutputPrintf(out,
                "        e%lu->c%lu = v%u != NULL ? xrtFutureRef(v%u) : NULL;\n",
                (unsigned long)instructionIndex, (unsigned long)capture,
                (unsigned int)value, (unsigned int)value);
        } else if ( item->abi == XL6_IR_CLOSURE_CAPTURE_RETAIN_CLOSURE ) {
            needsCopies = 1;
            xl6OutputPrintf(out, "        e%lu->c%lu = xlir_closure_retain(v%u);\n",
                (unsigned long)instructionIndex, (unsigned long)capture,
                (unsigned int)value);
        } else if ( item->abi == XL6_IR_CLOSURE_CAPTURE_RETAIN_CELL ||
                    item->abi == XL6_IR_CLOSURE_CAPTURE_COPY_VALUE ) {
            xl6OutputPrintf(out, "        e%lu->c%lu = v%u;\n",
                (unsigned long)instructionIndex, (unsigned long)capture,
                (unsigned int)value);
        } else {
            return xl6IrCgenDiag(diags, module, instruction->origin,
                "XLIR C emitter closure capture ownership ABI is unresolved");
        }
    }
    if ( needsCopies ) {
        xl6OutputPuts("        if (", out);
        for ( capture = 0; capture < target->captureCount; ++capture ) {
            const XL6_IrClosureCapture* item =
                &module->closureCaptures[target->firstCapture + capture];
            XL6_IrValueId value = module->operands[instruction->firstOperand + capture];
            if(item->abi==XL6_IR_CLOSURE_CAPTURE_COPY_NATIVE_VALUE)
                xl6OutputPrintf(out,"%s!native_capture_ok_%lu_%lu",conditionCount++ ? " || " : "",
                    (unsigned long)instructionIndex,(unsigned long)capture);
            else if ( item->abi == XL6_IR_CLOSURE_CAPTURE_COPY_STRING )
                xl6OutputPrintf(out, "%se%lu->c%lu.Data == NULL",
                    conditionCount++ ? " || " : "", (unsigned long)instructionIndex,
                    (unsigned long)capture);
            else if ( item->abi == XL6_IR_CLOSURE_CAPTURE_COPY_NULLABLE_STRING )
                xl6OutputPrintf(out, "%s(v%u.Data != NULL && e%lu->c%lu.Data == NULL)",
                    conditionCount++ ? " || " : "", (unsigned int)value,
                    (unsigned long)instructionIndex, (unsigned long)capture);
            else if ( item->abi == XL6_IR_CLOSURE_CAPTURE_RETAIN_XVALUE ||
                      item->abi == XL6_IR_CLOSURE_CAPTURE_RETAIN_FUTURE ||
                      item->abi == XL6_IR_CLOSURE_CAPTURE_RETAIN_CLOSURE )
                xl6OutputPrintf(out, "%s(v%u != NULL && e%lu->c%lu == NULL)",
                    conditionCount++ ? " || " : "", (unsigned int)value,
                    (unsigned long)instructionIndex, (unsigned long)capture);
        }
        xl6OutputPrintf(out,
            ") { %s(&xlir_closure_layout_%u, e%lu",
            nativeLayout ? "xlir_closure_env_drop_v3" : "xlir_closure_env_drop",
            (unsigned int)target->targetSymbol, (unsigned long)instructionIndex);
        if(nativeLayout)xl6OutputPrintf(out,", sizeof(*e%lu)",(unsigned long)instructionIndex);
        xl6OutputPrintf(out,"); v%u = NULL; } else {\n",(unsigned)instruction->result);
    }
    if(target->forwardCallMetadata && target->callParameterCount) {
        for(size_t p=0;p<target->callParameterCount;++p)
            xl6OutputPrintf(out,
                "        e%lu->forwarded_defaults[%lu]=(e%lu->c0 && e%lu->c0->call_parameter_count==%lu && e%lu->c0->call_parameter_defaults) ? e%lu->c0->call_parameter_defaults[%lu] : xlir_closure_call_defaults_%u[%lu];\n"
                "        if(e%lu->forwarded_defaults[%lu].abi==%d) e%lu->forwarded_defaults[%lu].program=xlir_forward_default_%u_%lu;\n",
                (unsigned long)instructionIndex,(unsigned long)p,(unsigned long)instructionIndex,
                (unsigned long)instructionIndex,(unsigned long)target->callParameterCount,
                (unsigned long)instructionIndex,(unsigned long)instructionIndex,(unsigned long)p,
                (unsigned)target->targetSymbol,(unsigned long)p,(unsigned long)instructionIndex,(unsigned long)p,
                (int)XL6_IR_DYNAMIC_METHOD_DEFAULT_PROGRAM,(unsigned long)instructionIndex,(unsigned long)p,
                (unsigned)target->targetSymbol,(unsigned long)p);
    }
    xl6OutputPrintf(out,
        "        v%u = %s((void (*)(void))xlir_closure_invoke_%u, NULL, e%lu, ",
        (unsigned int)instruction->result,nativeLayout ? "xlir_closure_new_v3" : "xlir_closure_new",(unsigned int)target->targetSymbol,
        (unsigned long)instructionIndex);
    if(nativeLayout)xl6OutputPrintf(out,"sizeof(*e%lu), ",(unsigned long)instructionIndex);
    xl6OutputPrintf(out,"&xlir_closure_layout_%u, ",(unsigned)target->targetSymbol);
    if(target->forwardCallMetadata && target->callParameterCount)
        xl6OutputPrintf(out,"(e%lu->c0 && e%lu->c0->call_parameter_count==%lu ? e%lu->c0->call_parameter_names : NULL)",
            (unsigned long)instructionIndex,(unsigned long)instructionIndex,(unsigned long)target->callParameterCount,
            (unsigned long)instructionIndex);
    else if ( target->callParameterCount != 0 )
        xl6OutputPrintf(out, "xlir_closure_call_names_%u",
                        (unsigned int)target->targetSymbol);
    else
        xl6OutputPuts("NULL", out);
    if(target->forwardCallMetadata && target->callParameterCount)
        xl6OutputPrintf(out,", e%lu->forwarded_defaults",(unsigned long)instructionIndex);
    else if ( target->callParameterCount != 0 )
        xl6OutputPrintf(out, ", xlir_closure_call_defaults_%u",
                        (unsigned int)target->targetSymbol);
    else
        xl6OutputPuts(", NULL", out);
    xl6OutputPrintf(out,
        ", %lu);\n"
        "        if (v%u == NULL) %s(&xlir_closure_layout_%u, e%lu",
        (unsigned long)target->callParameterCount,
        (unsigned int)instruction->result,nativeLayout ? "xlir_closure_env_drop_v3" : "xlir_closure_env_drop",(unsigned int)target->targetSymbol,
        (unsigned long)instructionIndex);
    if(nativeLayout)xl6OutputPrintf(out,", sizeof(*e%lu)",(unsigned long)instructionIndex);
    xl6OutputPuts(");\n",out);
    if ( needsCopies ) xl6OutputPuts("        }\n", out);
    xl6OutputPrintf(out, "    } else v%u = NULL;\n",
                    (unsigned int)instruction->result);
    if ( target->captureCount != 0 ) {
        int hasCellTransfer = 0;
        for ( capture = 0; capture < target->captureCount; ++capture )
            if ( module->closureCaptures[target->firstCapture + capture].abi ==
                 XL6_IR_CLOSURE_CAPTURE_RETAIN_CELL ) hasCellTransfer = 1;
        if ( hasCellTransfer ) {
            xl6OutputPrintf(out, "    if (e%lu == NULL) {",
                            (unsigned long)instructionIndex);
            for ( capture = 0; capture < target->captureCount; ++capture )
                if ( module->closureCaptures[target->firstCapture + capture].abi ==
                     XL6_IR_CLOSURE_CAPTURE_RETAIN_CELL )
                    xl6OutputPrintf(out, " xlir_cell_release(v%u);",
                        (unsigned int)module->operands[
                            instruction->firstOperand + capture]);
            xl6OutputPuts(" }\n", out);
        }
    }
    return !xl6OutputHasFailed(out);
}

static int xl6IrCgenClosureCallAbi(
    const XL6_IrModule* module, const XL6_IrInstruction* instruction)
{
    const XL6_IrType* signature = instruction != NULL
        ? xl6IrTypeGet(&module->types, instruction->calleeType) : NULL;
    return instruction != NULL &&
        instruction->kind == XL6_IR_INSTR_CLOSURE_CALL &&
        signature != NULL && signature->kind == XL6_IR_TYPE_FUNCTION &&
        signature->cAbi == XL6_IR_C_ABI_CLOSURE_PTR &&
        signature->ownershipAbi == XL6_IR_OWNERSHIP_ABI_MANAGED &&
        signature->nullAbi == XL6_IR_NULL_ABI_POINTER_SENTINEL &&
        (signature->paramCount == 0 ||
         (signature->parameterModes != NULL &&
          signature->parameterAbis != NULL)) &&
        instruction->targetSymbol == 0 &&
        (signature->callableErasureAbi == XL6_IR_CALLABLE_ERASURE_C_VARIADIC
            ? instruction->operandCount >= signature->paramCount
            : instruction->operandCount == signature->paramCount + 1) &&
        instruction->result != XL6_IR_VALUE_INVALID &&
        ((signature->callableResultType == XL6_IR_TYPE_INVALID &&
          instruction->type == XL6_IR_TYPE_INVALID) ||
         (signature->callableResultType != XL6_IR_TYPE_INVALID &&
          instruction->type == signature->callableResultType &&
          xl6IrCgenType(module, instruction->type) != NULL));
}

static bool xl6IrCgenClosureType(const XL6_IrModule* module,XL6_IrTypeId id)
{
    const XL6_IrType* type=xl6IrTypeGet(&module->types,id);
    return type && type->cAbi==XL6_IR_C_ABI_CLOSURE_PTR;
}

/* Only used after proving that the sole store of this local is its
 * named initializer and every load is the callee of a full-arity call.
 * Keep the verified argument evaluations and the caller's cleanup edges. */
static XL6_IrInstruction xl6IrCgenNamedCall(const XL6_IrModule* module,const XL6_IrInstruction* source)
{
    const XL6_IrNode* call=xl6IrNodeGet(module,source->origin);
    const XL6_IrStorage* slot=xl6IrCgenStorageGet(module,call->targetSymbol);
    const XL6_IrValueInitializer* init=xl6IrValueInitializerGet(module,slot->declaration);
    XL6_IrInstruction direct=*source;
    direct.kind=XL6_IR_INSTR_CALL;
    direct.calleeType=XL6_IR_TYPE_INVALID;
    direct.targetSymbol=xl6IrNodeGet(module,init->expression)->namedCallableTargetSymbol;
    ++direct.firstOperand;
    --direct.operandCount;
    return direct;
}

#include "src/cgen/xl6_ir_cgen_native_variadic.c"

static int xl6IrCgenEmitClosureCallInstruction(
    XL6_Output* out, const XL6_IrModule* module,
    const XL6_IrInstruction* instruction, size_t instructionIndex,
    XL6_DiagList* diags)
{
    const XL6_IrType* signature = instruction != NULL
        ? xl6IrTypeGet(&module->types, instruction->calleeType) : NULL;
    const char* resultType = NULL;
    size_t argument;
    if ( !xl6IrCgenClosureCallAbi(module, instruction) )
        return xl6IrCgenDiag(diags, module,
            instruction != NULL ? instruction->origin : XL6_IR_NODE_INVALID,
            "XLIR C emitter closure invoke ABI is unresolved");
    if (signature->callableErasureAbi == XL6_IR_CALLABLE_ERASURE_C_VARIADIC)
        return xl6IrCgenEmitNativeVariadicCall(out,module,instruction,instructionIndex,diags);
    if ( signature->callableResultType != XL6_IR_TYPE_INVALID ) {
        resultType = xl6IrCgenType(module, signature->callableResultType);
        if ( resultType == NULL )
            return xl6IrCgenDiag(diags, module, instruction->origin,
                                 "XLIR C emitter closure result ABI is unresolved");
    }
    xl6OutputPrintf(out, "    XL6_ClosureScope closure_scope_%lu = {0};\n"
        "    xlir_closure_enter(&closure_scope_%lu, v%u);\n",
        (unsigned long)instructionIndex, (unsigned long)instructionIndex,
        (unsigned int)module->operands[instruction->firstOperand]);
    xl6OutputPrintf(out, "    bool c%lu = ((bool (*)(void*",
                    (unsigned long)instructionIndex);
    if ( resultType != NULL ) xl6OutputPrintf(out, ", %s*", resultType);
    for ( argument = 0; argument < signature->paramCount; ++argument ) {
        const char* type = xl6IrCgenType(module, signature->params[argument]);
        if ( type == NULL )
            return xl6IrCgenDiag(diags, module, instruction->origin,
                                 "XLIR C emitter closure parameter ABI is unresolved");
        xl6OutputPrintf(out, ", %s%s", type,
            xl6IrCgenParameterAbiIsIndirect(signature->parameterAbis[argument])
                ? "*" : "");
    }
    xl6OutputPrintf(out, "))v%u->invoke)(v%u->environment",
        (unsigned int)module->operands[instruction->firstOperand],
        (unsigned int)module->operands[instruction->firstOperand]);
    if ( resultType != NULL )
        xl6OutputPrintf(out, ", &v%u", (unsigned int)instruction->result);
    for ( argument = 0; argument < signature->paramCount; ++argument ) {
        XL6_IrValueId value = module->operands[
            instruction->firstOperand + argument + 1];
        if ( xl6IrCgenParameterAbiIsIndirect(signature->parameterAbis[argument]) ) {
            const char* type = xl6IrCgenType(module, signature->params[argument]);
            if ( type == NULL ) return xl6IrCgenDiag(
                diags, module, instruction->origin,
                "XLIR C emitter mutable closure parameter ABI is unresolved");
            xl6OutputPrintf(out, ", (%s*)v%u", type, (unsigned int)value);
        } else {
            xl6OutputPrintf(out, ", v%u", (unsigned int)value);
        }
    }
    xl6OutputPrintf(out, ");\n    xlir_closure_leave(&closure_scope_%lu);\n", (unsigned long)instructionIndex);
    return !xl6OutputHasFailed(out);
}
