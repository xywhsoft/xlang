/* Complete feature discovery before emitting declarations or runtime helpers. */
static int xl6IrCgenAnalyzeRuntimeNeeds(
    const XL6_IrModule* module, XL6_IrCgenNeeds* needs,
    XL6_DiagList* diags)
{
    size_t i;
    for(i=0;i<module->callTargetCount;++i){
        const XL6_IrCallTarget* target=&module->callTargets[i];
        if(target->reachability==XL6_IR_REACHABILITY_UNREACHABLE)continue;
        /* The checked C-string borrow uses the same NUL guard even when no
         * string literal/copy/operation exists in the language body. Select
         * support from its closed physical ABI, not from incidental uses. */
        for(size_t p=0;p<target->parameterCount;++p)
            if(target->parameterPhysicalAbis[p]==XL6_IR_CALL_PARAMETER_PHYSICAL_TERMINATED_STRING_BORROW)
                needs->needsStringRuntime=needs->needsStringViews=1;
        if(
            (module->callTargets[i].nativeContextAbi==XL6_IR_CALL_NATIVE_CONTEXT_CLASS_RESULT_V1||
             xl6IrNativeContextIsClassCallback(module->callTargets[i].nativeContextAbi)))
            needs->needsClassValueIdentityRuntime=needs->needsXValueClassFinalizerRuntime=needs->needsXValueRuntime=1;
    }
    for (i=0;i<module->dynamicMethodCount;++i)
        if (xl6IrCgenDynamicMethodNeeded(module,i) && module->dynamicMethods[i].variadicCarrierAbi==
                XL6_IR_COLLECTION_CARRIER_SEQUENCE_V1)
            needs->needsCallableArrayFrameProducer=1;
    for ( i = 0; i < module->instructionCount; ++i ) {
        if ( !xl6IrCgenInstructionIsReachable(module, i) ) continue;
        if (module->instructions[i].runtimeOp == XL6_IR_RUNTIME_STATIC_BYTES_VIEW)
            needs->needsStaticBytesView = 1;
        if (xl6IrRuntimeOpIsLocalOwner(module->instructions[i].runtimeOp)) {
            XL6_IrLocalStreamCall call;
            if (!xl6IrLocalStreamInstructionCompatible(module, &module->instructions[i], &call))
                return xl6IrCgenDiag(diags, module, module->instructions[i].origin,
                    "Local stream operation has no exact native ABI");
            if (call.digestBuffer && module->instructions[i].runtimeOp != XL6_IR_RUNTIME_LOCAL_STREAM_READ_SPAN) {
                needs->needsLocalBuffer = 1;
                if (call.digest) needs->needsXValueRuntime = 1;
                else needs->needsStringRuntime = needs->needsStringViews = 1;
            } else if (call.crc32) {
                if (!call.spanArgument) needs->needsLocalBuffer = 1;
            } else if (module->instructions[i].runtimeOp == XL6_IR_RUNTIME_LOCAL_DIR_LIST_COUNT) {
                if (call.native->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_FS_DIR_ROOTS) {
                    needs->needsLocalDirRootsCount = 1;
                } else {
                    if (call.native->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_FS_DIR_GLOB)
                        needs->needsLocalDirGlobCount = 1;
                    else if (call.native->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_FS_DIR_ENTRIES) {
                        if (module->instructions[i].operandCount == 5)
                            needs->needsLocalDirMatchingRecordsCount = 1;
                        else needs->needsLocalDirRecordsCount = 1;
                    } else needs->needsLocalDirListCount = 1;
                    needs->needsStringRuntime = needs->needsStringViews = 1;
                }
            } else if (xl6IrLocalRandomByteSpan(&call)) {
                needs->randomByteSpans |=
                    1u << (call.native->runtimeBridgeOperation - XL6_IR_RUNTIME_BRIDGE_OPERATION_RNG_CREATE);
            } else if (call.ownerKind == XL6_IR_TYPE_LOCAL_RANDOM || xl6IrLocalRandomText(&call)) {
                needs->randomBridgeOperations |=
                    1u << (call.native->runtimeBridgeOperation - XL6_IR_RUNTIME_BRIDGE_OPERATION_RNG_CREATE);
            } else if (xl6IrLocalDigestKind(call.ownerKind)) {
                const XL6_IrLocalDigest* digest = xl6IrLocalDigestStream(call.ownerKind);
                needs->localDigestStreams |= digest->bit;
                if (module->instructions[i].runtimeOp == XL6_IR_RUNTIME_LOCAL_STREAM_READ_SPAN)
                    needs->localDigestSnapshots |= digest->bit;
            } else if (call.ownerKind == XL6_IR_TYPE_LOCAL_SIPHASHER) {
                needs->needsLocalSipHasher = 1;
                needs->localHashModules |= XL6_IR_LOCAL_SIPHASH;
                const XL6_IrRuntimeBridgeOperation op = call.native->runtimeBridgeOperation;
                if (!call.spanArgument && (op == XL6_IR_RUNTIME_BRIDGE_OPERATION_SIPHASHER_CREATE ||
                    op == XL6_IR_RUNTIME_BRIDGE_OPERATION_SIPHASHER_UPDATE_BYTES))
                    needs->needsLocalHashBoxedInput = needs->needsXValueRuntime = 1;
            } else if (call.hash.symbol) {
                needs->localHashModules |= call.hash.module;
                for (size_t p = 0; p < 2; ++p) {
                    if (!xl6IrLocalHashSpan(&call, p)) continue;
                    const XL6_IrValueId value = module->operands[module->instructions[i].firstOperand + p];
                    const XL6_IrInstruction* argument = xl6IrCgenValueDefinition(module, value, NULL);
                    const XL6_IrType* type = argument ? xl6IrTypeGet(&module->types, argument->type) : NULL;
                    if (type && type->cAbi == XL6_IR_C_ABI_MANAGED_BYTES)
                        needs->needsLocalHashBoxedInput = needs->needsXValueRuntime = 1;
                }
            } else if (call.ownerKind == XL6_IR_TYPE_LOCAL_XID || call.ownerKind == XL6_IR_TYPE_LOCAL_XID_OPTIONAL) {
                needs->needsLocalXid = 1;
                if (call.ownerKind == XL6_IR_TYPE_LOCAL_XID_OPTIONAL ||
                    call.xidSyntax >= XL6_IR_LOCAL_XID_SYNTAX_IS_NULL)
                    needs->needsLocalXidOptional = 1;
                const XL6_IrRuntimeBridgeKind bridge = call.native ? call.native->runtimeBridge : XL6_IR_RUNTIME_BRIDGE_NONE;
                if (call.xidSyntax == XL6_IR_LOCAL_XID_SYNTAX_TEXT || bridge == XL6_IR_RUNTIME_BRIDGE_XID_TO_STRING ||
                    bridge == XL6_IR_RUNTIME_BRIDGE_XID_PARSE)
                    needs->needsStringRuntime = needs->needsStringViews = 1;
                if (bridge == XL6_IR_RUNTIME_BRIDGE_XID_FROM_BYTES && !call.spanArgument)
                    needs->needsXValueRuntime = 1;
            } else if (call.netAddress) {
                needs->needsLocalNetAddress = 1;
                if (xl6IrLocalNetAddressListAt(&call)) needs->needsLocalNetAddressListAt = 1;
                if (!strcmp(call.netAddress->name, "xl6NetLocalAddressV1")) needs->needsLocalNetAddressLookup = 1;
            } else if (call.ownerKind == XL6_IR_TYPE_LOCAL_NET_ADDRESS_LIST) {
                needs->needsStringRuntime = needs->needsStringViews = 1;
            } else if (xl6IrLocalNetInterfaceKind(call.ownerKind)) {
                const XL6_IrType* result = xl6IrTypeGet(&module->types, module->instructions[i].type);
                if (result && result->cAbi == XL6_IR_C_ABI_MANAGED_STRING)
                    needs->needsStringRuntime = needs->needsStringViews = 1;
            } else if (xl6IrLocalFsFileRead(&call)) {
                needs->needsLocalFileHandleReadSpan = 1;
            } else if (xl6IrLocalFsFileWrite(&call)) {
                if (call.spanArgument) needs->needsLocalFileHandleWriteSpan = 1;
                else {
                    xl6IrCgenRequireFsOperation(needs, call.native->runtimeBridge);
                    needs->needsXValueRuntime = 1;
                }
            } else if (xl6IrLocalFsInfoNameBytes(&call)) {
                needs->needsLocalFsInfoNameSpan = 1;
            } else if (xl6IrLocalFsOwnerKind(call.ownerKind)) {
                xl6IrCgenRequireFsOperation(needs, call.native->runtimeBridge);
            } else if (call.ownerKind == XL6_IR_TYPE_LOCAL_PATH_ITERATOR) {
                needs->needsLocalPathIterator = 1;
            } else if (call.ownerKind == XL6_IR_TYPE_LOCAL_PATH_PARTS) {
                needs->needsLocalPathParts = 1;
            } else if (call.dateTime) {
                needs->needsLocalDateTime = 1;
                needs->localDateTimeModules |= call.dateTime->modules;
            } else if (call.ownerKind == XL6_IR_TYPE_LOCAL_REGEX) {
                needs->needsLocalRegex = 1;
                if (module->instructions[i].runtimeOp == XL6_IR_RUNTIME_LOCAL_REGEX_PRESENCE ||
                    module->instructions[i].runtimeOp == XL6_IR_RUNTIME_LOCAL_REGEX_OFFSETS)
                    needs->needsLocalRegexSearch = 1;
            } else if (call.ownerKind == XL6_IR_TYPE_LOCAL_REGEX_OFFSETS) {
                needs->needsLocalRegexSearch = 1;
            } else if (call.ownerKind == XL6_IR_TYPE_LOCAL_PATTERN) {
                needs->needsLocalPattern = 1;
            } else if (call.ownerKind == XL6_IR_TYPE_LOCAL_PATTERN_OPTIONS) {
                needs->needsLocalPatternOptions = 1;
            } else if (call.ownerKind == XL6_IR_TYPE_LOCAL_BUFFER) {
                needs->needsLocalBuffer = 1;
            } else if (call.ownerKind == XL6_IR_TYPE_LOCAL_UTF8_VALIDATOR) {
                needs->needsLocalUtf8Validator = 1;
            } else if (call.digest && module->instructions[i].runtimeOp == XL6_IR_RUNTIME_LOCAL_STREAM_READ_SPAN) {
                needs->localDigestOperations |= call.digest->bit;
                if (call.managedByteInputs) needs->needsXValueRuntime = 1;
            } else if (call.binaryOutput && module->instructions[i].runtimeOp == XL6_IR_RUNTIME_LOCAL_STREAM_READ_SPAN) {
                needs->localBinaryOutputOperations |= call.binaryOutput->bit;
                if (call.managedByteInputs) needs->needsXValueRuntime = 1;
            } else if (call.native->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_IO_COPY) {
                needs->ioBridgeOperations |= XL6_IO_BIT(COPY);
            } else if (call.native->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_IO_WRITE_BUFFER_FILE) {
                needs->ioBridgeOperations |= XL6_IO_BIT(WRITE_BUFFER_FILE);
                needs->needsStringRuntime = needs->needsStringViews = 1;
            } else if (call.native->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_IO_READ_FILE) {
                needs->needsLocalIoReadFileSpan = 1;
                needs->needsStringRuntime = needs->needsStringViews = 1;
            } else if (xl6IrLocalReaderBufferFactory(&call) ||
                       (xl6IrLocalReaderBytesFactory(&call) && call.spanArgument)) {
                needs->needsLocalReader = needs->needsLocalReaderSnapshot = 1;
            } else if (call.native->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_IO_WRITER_BUFFER ||
                       (call.native->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_IO_WRITER_TO_BYTES &&
                        module->instructions[i].runtimeOp == XL6_IR_RUNTIME_LOCAL_STREAM_READ_SPAN)) {
                needs->needsLocalWriter = needs->needsLocalBufferWriter = 1;
            } else if ((call.spanArgument && !call.site->receiver) ||
                       call.native->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_FS_WHOLE_READ) {
                if (!call.spanArgument) needs->needsLocalFileReadSpan = 1;
                if (call.native->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_FS_WHOLE_WRITE)
                    needs->needsLocalFileWriteSpan = 1;
                needs->needsStringRuntime = needs->needsStringViews = 1;
            } else {
                if (call.ownerKind == XL6_IR_TYPE_LOCAL_LINES) {
                    needs->needsLocalLines = 1;
                } else {
                    if (call.ownerKind == XL6_IR_TYPE_LOCAL_READER) needs->needsLocalReader = 1;
                    else needs->needsLocalWriter = 1;
                    needs->needsStringRuntime = needs->needsStringViews = 1;
                }
                const XL6_IrRuntimeOp op = module->instructions[i].runtimeOp;
                if (op == XL6_IR_RUNTIME_LOCAL_LINES_NEXT) {
                    needs->needsLocalLinesSnapshot = 1;
                    needs->ioBridgeOperations |= XL6_IO_BIT(LINES_ADVANCE) | XL6_IO_BIT(LINES_ENDING);
                } else if (op == XL6_IR_RUNTIME_LOCAL_LINES_SNAPSHOT ||
                    (op == XL6_IR_RUNTIME_LOCAL_STREAM_READ_SPAN &&
                     call.native->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_IO_LINES_BYTES))
                    needs->needsLocalLinesSnapshot = 1;
                else if (op != XL6_IR_RUNTIME_LOCAL_STREAM_READ_SPAN)
                    needs->ioBridgeOperations |= UINT64_C(1) <<
                        (call.native->runtimeBridge - XL6_IR_RUNTIME_BRIDGE_IO_READ_FILE);
            }
            needs->needsErrorRuntime = needs->needsForeignErrorRuntime = 1;
        }
        if (module->instructions[i].runtimeOp >= XL6_IR_RUNTIME_TEXT_PIECES_READ_BEGIN &&
            module->instructions[i].runtimeOp <= XL6_IR_RUNTIME_TEXT_PIECES_READ_LOCAL_BEGIN) {
            if (xl6IrTextLoopPiecesMode(module, module->instructions[i].origin) == XL6_IR_TEXT_PIECES_CHARS)
                needs->needsTextCharViews = 1;
            else needs->needsTextJoinPieces = 1;
            needs->needsStringRuntime = needs->needsStringViews = 1;
        }
        if (module->instructions[i].runtimeOp == XL6_IR_RUNTIME_TEXT_JOIN_PIECES ||
            module->instructions[i].runtimeOp == XL6_IR_RUNTIME_TEXT_PIECES_CHECK ||
            module->instructions[i].runtimeOp == XL6_IR_RUNTIME_TEXT_PIECES_COUNT ||
            module->instructions[i].runtimeOp == XL6_IR_RUNTIME_TEXT_PIECE_AT) {
            XL6_IrTextPiecesMode mode = xl6IrTextPiecesInstructionMode(module, &module->instructions[i]);
            if (mode == XL6_IR_TEXT_PIECES_NONE)
                return xl6IrCgenDiag(diags, module, module->instructions[i].origin,
                    "Text piece operation has no exact producer");
            if (mode == XL6_IR_TEXT_PIECES_CHARS) needs->needsTextCharViews = 1;
            else needs->needsTextJoinPieces = 1;
            needs->needsStringRuntime = needs->needsStringViews = 1;
        }
        if (module->instructions[i].runtimeOp == XL6_IR_RUNTIME_TEXT_JOIN_LOCAL ||
            module->instructions[i].runtimeOp == XL6_IR_RUNTIME_TEXT_PIECE_AT_LOCAL) {
            XL6_IrTextPiecesMode mode;
            if (!xl6IrTextLocalInstructionCompatible(module, &module->instructions[i], NULL, &mode))
                return xl6IrCgenDiag(diags, module, module->instructions[i].origin,
                    "Local text operation has no exact private storage");
            if (mode == XL6_IR_TEXT_PIECES_NONE) needs->needsTextJoinViews = 1;
            else if (mode == XL6_IR_TEXT_PIECES_CHARS) needs->needsTextCharViews = 1;
            else needs->needsTextJoinPieces = 1;
            needs->needsStringRuntime = needs->needsStringViews = 1;
        }
        if (module->instructions[i].runtimeOp == XL6_IR_RUNTIME_TEXT_JOIN_VIEWS) {
            if (!xl6IrTextJoinViewsInstructionCompatible(module, &module->instructions[i]))
                return xl6IrCgenDiag(diags, module, module->instructions[i].origin,
                    "String join has no exact borrowed view contract");
            needs->needsTextJoinViews = 1;
            needs->needsStringRuntime = 1;
            needs->needsStringViews = 1;
        }
        if (module->instructions[i].runtimeOp == XL6_IR_RUNTIME_PATH_JOIN_TEXT) {
            needs->needsPathJoinTextRuntime = 1;
            needs->needsStringRuntime = 1;
            needs->needsStringViews = 1;
        }
        if(module->instructions[i].runtimeOp==XL6_IR_RUNTIME_NATIVE_SCALAR_AS_CHECKED ||
            module->instructions[i].runtimeOp==XL6_IR_RUNTIME_NATIVE_SCALAR_CONVERT_CHECKED) {
            const XL6_IrInstruction* instruction=&module->instructions[i];
            if(!xl6IrNativeScalarInstructionCompatible(module,instruction))
                return xl6IrCgenDiag(diags,module,instruction->origin,"Native scalar projection/conversion has no closed checked contract");
            needs->needsErrorRuntime=needs->needsForeignErrorRuntime=1;
            if(instruction->runtimeOp==XL6_IR_RUNTIME_NATIVE_SCALAR_AS_CHECKED)
                needs->needsNativeScalarAs=needs->needsXValueRuntime=1;
            else {
                unsigned input=xl6IrNativeScalarConversionInput(xl6IrTypeGet(&module->types,instruction->payloadType));
                needs->needsNativeScalarConvert|=input==XL6_SCALAR_INPUT_XVALUE ? 2u : 1u;
                if(input==XL6_SCALAR_INPUT_XVALUE)needs->needsXValueRuntime=1;
            }
        }
        if (module->instructions[i].runtimeOp==XL6_IR_RUNTIME_XVALUE_FUTURE_CAST_CHECKED) {
            if (!xl6IrFutureCastInstructionCompatible(module,&module->instructions[i]))
                return xl6IrCgenDiag(diags,module,module->instructions[i].origin,"Future cast has no exact checked identity contract");
            needs->needsXValueFutureReader=needs->needsFutureRuntime=needs->needsXValueRuntime=1;
        }
        if(module->instructions[i].runtimeOp==XL6_IR_RUNTIME_F32_AS_CHECKED) {
            if(!xl6IrFloat32AsInstructionCompatible(module,&module->instructions[i]))
                return xl6IrCgenDiag(diags,module,module->instructions[i].origin,"F32 as has no lossless status contract");
            needs->needsFloat32As=1;
        }
        if (module->instructions[i].runtimeOp==XL6_IR_RUNTIME_NATIVE_CONTAINER_PROJECT_CHECKED) {
            if (!xl6IrNativeContainerProjectionInstructionCompatible(module,&module->instructions[i]))
                return xl6IrCgenDiag(diags,module,module->instructions[i].origin,"Native container projection has no full target/schema contract");
            const XL6_IrType* target=xl6IrTypeGet(&module->types,module->instructions[i].runtimeIdentityType);
            if(target && target->runtimeResourceAbi==XL6_IR_RUNTIME_RESOURCE_NATIVE_SEQUENCE)needs->needsNativeSequenceRuntime=1;
            else needs->needsNativeContainerProjection=1;
        }
        if (module->instructions[i].runtimeOp == XL6_IR_RUNTIME_STRING_TO_F32_EXPLICIT ||
            module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_TO_F32_EXPLICIT ||
            module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_TO_F64_EXPLICIT ||
            module->instructions[i].runtimeOp == XL6_IR_RUNTIME_F64_TO_F32_EXPLICIT) {
            if (!xl6IrCgenRuntimeCheckedFloatConvertAbi(module, &module->instructions[i]))
                return xl6IrCgenDiag(diags,module,module->instructions[i].origin,
                    "XLIR explicit float conversion has no closed physical ABI");
            needs->needsExplicitF32Text |= module->instructions[i].runtimeOp == XL6_IR_RUNTIME_STRING_TO_F32_EXPLICIT;
            needs->needsExplicitF64Value |= module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_TO_F64_EXPLICIT;
            needs->needsExplicitF32Value |= module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_TO_F32_EXPLICIT;
            needs->needsExplicitF32Scalar |= module->instructions[i].runtimeOp == XL6_IR_RUNTIME_F64_TO_F32_EXPLICIT;
            needs->needsStringViews = 1;
        }
        if(module->instructions[i].runtimeOp==XL6_IR_RUNTIME_NAMED_READ_LITERAL_COPY ||
            module->instructions[i].runtimeOp==XL6_IR_RUNTIME_NAMED_SET_LITERAL_TAKE) {
            if(!xl6IrNamedValueInstructionCompatible(module,&module->instructions[i]))
                return xl6IrCgenDiag(diags,module,module->instructions[i].origin,"XLIR named record implementation has an invalid owned contract");
            needs->namedValueOperations|=module->instructions[i].runtimeOp==XL6_IR_RUNTIME_NAMED_READ_LITERAL_COPY ? 1u : 2u;
            needs->needsXValueRuntime=1; needs->needsStringViews=1; needs->needsForeignErrorRuntime=1;
        }
        if (xl6IrCgenInstructionUsesListMethods(module,&module->instructions[i]))
            needs->needsListMethodsRuntime=1;
        if (xl6IrCgenSetMethodSymbol(module,&module->instructions[i])) needs->needsSetMethodsRuntime=1;
        if (xl6IrCgenDictMethodSymbol(module,&module->instructions[i])) needs->needsDictMethodsRuntime=1;
        if (module->instructions[i].kind==XL6_IR_INSTR_RUNTIME_CALL &&
            xl6IrCollectionCountRuntimeOpIs(module->instructions[i].runtimeOp)) {
            const char* symbol=xl6IrCgenCollectionCountSymbol(module,&module->instructions[i]);
            if (symbol && !strncmp(symbol,"xl6SetValueCount",16)) needs->needsSetMethodsRuntime=1;
            if (symbol && !strncmp(symbol,"xl6CollectionCountAll",21)) needs->needsCollectionCountAllRuntime=1;
        }
        if (xl6IrCgenListIteratorCreateSymbol(module,&module->instructions[i]))
            needs->needsListValueIteratorRuntime=1;
        if (module->instructions[i].kind==XL6_IR_INSTR_RUNTIME_CALL &&
            module->instructions[i].runtimeOp==XL6_IR_RUNTIME_XVALUE_FOREIGN_SCALAR) {
            needs->needsCallableNativeScalarCodec=1;
            needs->needsXValueRuntime=1;
        }
        if (module->instructions[i].kind==XL6_IR_INSTR_RUNTIME_CALL &&
            module->instructions[i].runtimeOp==XL6_IR_RUNTIME_XVALUE_PROJECT_SCALAR_COPY) {
            const XL6_IrType* type=xl6IrTypeGet(&module->types,module->instructions[i].type);
            if (type && xl6IrNativeScalarProfileForCAbi(type->cAbi)!=XL6_NATIVE_SCALAR_NONE)
                needs->needsCallableNativeScalarCodec=1;
        }
        if (module->instructions[i].kind==XL6_IR_INSTR_RUNTIME_CALL &&
            module->instructions[i].runtimeOp==XL6_IR_RUNTIME_XVALUE_PROJECT_TAGGED_NULLABLE_COPY &&
            xl6IrNativeScalarProfileForCAbi(xl6IrNullableScalarElementAbi(module,module->instructions[i].type))!=
                XL6_NATIVE_SCALAR_NONE) needs->needsCallableNativeScalarCodec=1;
        if (module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
            xl6IrCgenSpecialF64RuntimeOpIs(module->instructions[i].runtimeOp))
            needs->needsSpecialF64Runtime = 1;
        if ( (module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
              module->instructions[i].runtimeOp >= XL6_IR_RUNTIME_STRING_DUP &&
              module->instructions[i].runtimeOp <= XL6_IR_RUNTIME_STRING_ORDER_GE) ||
             (module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
              (module->instructions[i].runtimeOp == XL6_IR_RUNTIME_STRING_FROM_UTF8 ||
               module->instructions[i].runtimeOp == XL6_IR_RUNTIME_STRING_UTF8_COUNT ||
               module->instructions[i].runtimeOp == XL6_IR_RUNTIME_STRING_UTF8_AT ||
               module->instructions[i].runtimeOp == XL6_IR_RUNTIME_STRING_CONTAINS)) ||
             (module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
               (module->instructions[i].runtimeOp == XL6_IR_RUNTIME_ERROR_MESSAGE_COPY ||
                 module->instructions[i].runtimeOp == XL6_IR_RUNTIME_ERROR_FILE_COPY ||
                 module->instructions[i].runtimeOp == XL6_IR_RUNTIME_ERROR_DOMAIN_COPY ||
                module->instructions[i].runtimeOp == XL6_IR_RUNTIME_ERROR_OPERATION_COPY ||
                module->instructions[i].runtimeOp == XL6_IR_RUNTIME_ERROR_DATA_COPY ||
                module->instructions[i].runtimeOp == XL6_IR_RUNTIME_ERROR_KIND_COPY)) ||
             (module->instructions[i].kind == XL6_IR_INSTR_RELEASE &&
              xl6IrTypeGet(&module->types, module->instructions[i].type) != NULL &&
              xl6IrTypeGet(&module->types, module->instructions[i].type)->cAbi == XL6_IR_C_ABI_MANAGED_STRING) ) {
            needs->needsStringRuntime = 1;
        }
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             (module->instructions[i].runtimeOp == XL6_IR_RUNTIME_CHAR_TO_STRING ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_STRING_SCALAR_AT ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_STRING_SCALAR_SET_COPY ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_STRING_CONCAT_CHAR_RIGHT ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_STRING_CONCAT_CHAR_LEFT) ) {
            needs->needsStringScalarRuntime = 1;
            needs->needsStringRuntime = 1;
            needs->needsStringViews = 1;
            needs->needsStringViewOperations = 1;
        }
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL ) {
            switch (module->instructions[i].runtimeOp) {
            case XL6_IR_RUNTIME_BYTES_FROM_DATA:
            case XL6_IR_RUNTIME_BYTES_RETAIN:
                needs->needsBytesRuntime = 1;
                break;
            case XL6_IR_RUNTIME_BYTES_EQUAL:
            case XL6_IR_RUNTIME_BYTES_ORDER_LT:
            case XL6_IR_RUNTIME_BYTES_ORDER_LE:
            case XL6_IR_RUNTIME_BYTES_ORDER_GT:
            case XL6_IR_RUNTIME_BYTES_ORDER_GE:
                needs->needsBytesCompare = needs->needsBytesRuntime = 1;
                break;
            case XL6_IR_RUNTIME_BYTES_LENGTH: needs->needsBytesLength = needs->needsBytesRuntime = 1; break;
            case XL6_IR_RUNTIME_BYTES_CONCAT: needs->needsBytesConcat = needs->needsBytesRuntime = 1; break;
            case XL6_IR_RUNTIME_BYTES_AT: needs->needsBytesAt = needs->needsBytesRuntime = 1; break;
            case XL6_IR_RUNTIME_BYTES_SET_COPY: needs->needsBytesSet = needs->needsBytesRuntime = 1; break;
            default: break;
            }
        }
        if ( (module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
              module->instructions[i].runtimeOp >= XL6_IR_RUNTIME_XVALUE_NULL &&
              module->instructions[i].runtimeOp <= XL6_IR_RUNTIME_XVALUE_OBJECT_GET_LITERAL_I64) ||
             (module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
              (module->instructions[i].runtimeOp == XL6_IR_RUNTIME_BYTES_FROM_DATA ||
               module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_CHAR ||
               module->instructions[i].runtimeOp == XL6_IR_RUNTIME_BYTES_RETAIN ||
               module->instructions[i].runtimeOp == XL6_IR_RUNTIME_BYTES_CONCAT ||
               module->instructions[i].runtimeOp == XL6_IR_RUNTIME_BYTES_EQUAL ||
               module->instructions[i].runtimeOp == XL6_IR_RUNTIME_BYTES_ORDER_LT ||
               module->instructions[i].runtimeOp == XL6_IR_RUNTIME_BYTES_ORDER_LE ||
               module->instructions[i].runtimeOp == XL6_IR_RUNTIME_BYTES_ORDER_GT ||
               module->instructions[i].runtimeOp == XL6_IR_RUNTIME_BYTES_ORDER_GE ||
               module->instructions[i].runtimeOp == XL6_IR_RUNTIME_BYTES_LENGTH ||
               module->instructions[i].runtimeOp == XL6_IR_RUNTIME_BYTES_AT ||
               module->instructions[i].runtimeOp == XL6_IR_RUNTIME_BYTES_SET_COPY ||
               module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_NATIVE_HANDLE_BORROW ||
               module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_RAW_POINTER_BORROW ||
               module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_U64 ||
               module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_ARRAY_AT_I64_U64 ||
                module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_INT_MAP_AT_I64_U64 ||
                module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_OBJECT_GET_LITERAL_U64 ||
                module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_OBJECT_GET_LITERAL_BOOL ||
                module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_OBJECT_GET_LITERAL_F64 ||
                module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_OBJECT_GET_LITERAL_TIME ||
                 module->instructions[i].runtimeOp ==
                     XL6_IR_RUNTIME_XVALUE_OBJECT_GET_LITERAL_RAW_POINTER ||
                 module->instructions[i].runtimeOp ==
                     XL6_IR_RUNTIME_XVALUE_OBJECT_GET_LITERAL_NATIVE_POINTER_BORROW ||
                 module->instructions[i].runtimeOp ==
                      XL6_IR_RUNTIME_XVALUE_OBJECT_GET_LITERAL_NATIVE_HANDLE_BORROW ||
                 module->instructions[i].runtimeOp ==
                      XL6_IR_RUNTIME_XVALUE_OBJECT_TAKE_LITERAL_NATIVE_HANDLE ||
                  xl6IrCgenTypedDictLiteralRuntimeOpIs(
                     module->instructions[i].runtimeOp) ||
                 module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_BINARY_ADD ||
                module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_BINARY_SUB ||
                module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_BINARY_MUL ||
                module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_BINARY_DIV ||
                module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_BINARY_MOD ||
                module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_BINARY_BIT_AND ||
                module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_BINARY_BIT_OR ||
                module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_BINARY_BIT_XOR ||
                module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_BINARY_SHL ||
                module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_BINARY_SHR ||
                module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_UNARY_POS ||
                module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_UNARY_NEG ||
                module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_UNARY_BIT_NOT ||
                module->instructions[i].runtimeOp ==
                    XL6_IR_RUNTIME_XVALUE_TAGGED_NULLABLE_BOX ||
                module->instructions[i].runtimeOp ==
                    XL6_IR_RUNTIME_XVALUE_OBJECT_GET_LITERAL_TAGGED_NULLABLE ||
                module->instructions[i].runtimeOp ==
                    XL6_IR_RUNTIME_XVALUE_INDEX_GET_XVALUE_KEY ||
                module->instructions[i].runtimeOp ==
                    XL6_IR_RUNTIME_XVALUE_INDEX_SET_XVALUE_KEY_NEW ||
                module->instructions[i].runtimeOp ==
                    XL6_IR_RUNTIME_XVALUE_CONTAINS)) ||
             (module->instructions[i].kind == XL6_IR_INSTR_RELEASE &&
              xl6IrTypeGet(&module->types, module->instructions[i].type) != NULL &&
              (xl6IrTypeGet(&module->types, module->instructions[i].type)->cAbi == XL6_IR_C_ABI_RUNTIME_XVALUE_PTR ||
               xl6IrTypeGet(&module->types, module->instructions[i].type)->cAbi == XL6_IR_C_ABI_MANAGED_BYTES)) )
            needs->needsXValueRuntime = 1;
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             (module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_BINARY_ADD ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_BINARY_SUB ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_BINARY_MUL ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_BINARY_DIV ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_BINARY_MOD ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_BINARY_BIT_AND ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_BINARY_BIT_OR ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_BINARY_BIT_XOR ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_BINARY_SHL ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_BINARY_SHR ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_UNARY_POS ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_UNARY_NEG ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_UNARY_BIT_NOT) ) {
            needs->needsXValueBinaryRuntime = 1;
            needs->needsStringViews = 1;
            /* Arithmetic consumes boxes directly. Array/count and managed
             * string rendering belong to their actual RuntimeOps; dynamic
             * addition requests its independent resident data adapters. */
        }
        if (module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
            module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_BINARY_ADD)
            needs->needsXValueAddRuntime = 1;
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             xl6IrCollectionAlgebraRuntimeOpIs(
                 module->instructions[i].runtimeOp) ) {
            XL6_IrRuntimeOp collectionOperation =
                module->instructions[i].runtimeOp;
            needs->needsCollectionAlgebraRuntime = 1;
            if ( collectionOperation ==
                     XL6_IR_RUNTIME_XVALUE_LIST_MERGE_RIGHT )
                needs->needsCollectionListMergeRuntime = 1;
            else if ( collectionOperation ==
                          XL6_IR_RUNTIME_XVALUE_LIST_WITHOUT_I64_KEY )
                needs->needsCollectionListWithoutRuntime = 1;
            else if ( collectionOperation ==
                          XL6_IR_RUNTIME_XVALUE_DICT_MERGE_RIGHT )
                needs->needsCollectionDictMergeRuntime = 1;
            else if ( collectionOperation ==
                          XL6_IR_RUNTIME_XVALUE_DICT_WITHOUT_STRING_KEY ) {
                needs->needsCollectionDictWithoutRuntime = 1;
                needs->needsStringViews = 1;
            }
        }
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             (module->instructions[i].runtimeOp == XL6_IR_RUNTIME_I64_APPROX ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_U64_APPROX ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_F64_APPROX) )
            needs->needsScalarApproxRuntime = 1;
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             module->instructions[i].runtimeOp == XL6_IR_RUNTIME_STRING_APPROX ) {
            needs->needsStringRuntime = 1;
            needs->needsStringViews = 1;
            needs->needsStringSimilarityOperation = 1;
        }
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             (module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_EQUAL ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_ORDER_LT ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_ORDER_LE ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_ORDER_GT ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_ORDER_GE ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_APPROX) ) {
            needs->needsXValueRuntime = 1;
            needs->needsXValueCompareRuntime = 1;
            needs->needsScalarApproxRuntime = 1;
            needs->needsStringViews = 1;
            needs->needsStringComparisonOperation = 1;
            needs->needsStringSimilarityOperation = 1;
        }
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_TRUTHY )
            needs->needsXValueRuntime = 1;
        if ( module->instructions[i].kind == XL6_IR_INSTR_NULL ) {
            const XL6_IrType* nullType = xl6IrTypeGet(
                &module->types, module->instructions[i].type);
            if ( nullType != NULL && nullType->nullAbi == XL6_IR_NULL_ABI_XVALUE_SENTINEL )
                needs->needsXValueRuntime = 1;
        }
        if ( module->instructions[i].kind == XL6_IR_INSTR_NULL_TEST &&
             module->instructions[i].operandCount == 1 ) {
            const XL6_IrInstruction* tested = xl6IrCgenValueDefinition(
                module, module->operands[module->instructions[i].firstOperand], NULL);
            const XL6_IrType* testedType = tested != NULL
                ? xl6IrTypeGet(&module->types, tested->type) : NULL;
            if ( testedType != NULL && testedType->nullAbi == XL6_IR_NULL_ABI_XVALUE_SENTINEL )
                needs->needsXValueRuntime = 1;
        }
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             (module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_ARRAY_NEW ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_ARRAY_APPEND_NEW) )
            needs->needsXValueArrayRuntime = 1;
        if (module->instructions[i].kind==XL6_IR_INSTR_RUNTIME_CALL &&
            xl6IrOwnedIndexReadRuntimeOpIs(module->instructions[i].runtimeOp)) {
            /* The leaf header is declaration-only; native requirements come
             * from the exact resident symbol rather than a generic library bit. */
            needs->needsXValueRuntime=1;
            if (module->instructions[i].runtimeOp==XL6_IR_RUNTIME_LIST_READ_VALUE_COPY ||
                module->instructions[i].runtimeOp==XL6_IR_RUNTIME_LIST_READ_VALUE_OR_NULL_COPY ||
                module->instructions[i].runtimeOp==XL6_IR_RUNTIME_LIST_READ_VALUE_REQUIRED_COPY)
                needs->needsListOwnedReadRuntime=1;
            else if (module->instructions[i].runtimeOp==XL6_IR_RUNTIME_DICT_READ_VALUE_COPY ||
                module->instructions[i].runtimeOp==XL6_IR_RUNTIME_DICT_READ_VALUE_OR_NULL_COPY ||
                module->instructions[i].runtimeOp==XL6_IR_RUNTIME_DICT_READ_VALUE_REQUIRED_COPY)
                needs->needsDictValueIndexRuntime=1;
            else needs->needsXValueArrayOwnedReadRuntime=1;
        }
        if (module->instructions[i].kind==XL6_IR_INSTR_RUNTIME_CALL &&
            module->instructions[i].runtimeOp==XL6_IR_RUNTIME_XVALUE_CLONE &&
            xl6IrCgenCollectionReceiverIsList(module,&module->instructions[i]))
            needs->needsListAlgebraRuntime=1;
        if (module->instructions[i].kind==XL6_IR_INSTR_RUNTIME_CALL &&
            xl6IrListTypedReadRuntimeOpIs(module->instructions[i].runtimeOp)) {
            needs->needsXValueRuntime=1; needs->needsListTypedReadRuntime=1;
        }
        if (module->instructions[i].kind==XL6_IR_INSTR_RUNTIME_CALL &&
            module->instructions[i].runtimeOp==XL6_IR_RUNTIME_LIST_SET_VALUE_TAKE) {
            needs->needsXValueRuntime=1; needs->needsListWriteRuntime=1;
        }
        if (module->instructions[i].kind==XL6_IR_INSTR_RUNTIME_CALL &&
            module->instructions[i].runtimeOp==XL6_IR_RUNTIME_DICT_SET_VALUE_TAKE) {
            needs->needsXValueRuntime=1; needs->needsDictValueIndexRuntime=1;
        }
        if (module->instructions[i].kind==XL6_IR_INSTR_RUNTIME_CALL &&
            xl6IrDictDirectSlotRuntimeOpIs(module->instructions[i].runtimeOp)) {
            needs->needsXValueRuntime=1; needs->needsDictCreateRuntime=1;
        }
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             (module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_ARRAY_AT_I64 ||
               module->instructions[i].runtimeOp ==
                   XL6_IR_RUNTIME_XVALUE_ARRAY_AT_I64_OR_NULL) )
            needs->needsXValueArrayReadRuntime = 1;
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             module->instructions[i].runtimeOp ==
                 XL6_IR_RUNTIME_XVALUE_ARRAY_AT_I64_OR_NULL )
            needs->needsXValueCountRuntime = 1;
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             module->instructions[i].runtimeOp ==
                 XL6_IR_RUNTIME_XVALUE_INDEX_GET_XVALUE_KEY ) {
            needs->needsXValueDynamicKeyIndexReadRuntime = 1;
            needs->needsXValueArrayReadRuntime = 1;
            needs->needsXValueCountRuntime = 1;
            needs->needsXValueIntMapRuntime = 1;
            needs->needsXValueIntMapReadRuntime = 1;
            needs->needsXValueObjectRuntime = 1;
            needs->needsStringViews = 1;
        }
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             module->instructions[i].runtimeOp ==
                 XL6_IR_RUNTIME_XVALUE_INDEX_SET_XVALUE_KEY_NEW ) {
            needs->needsXValueDynamicKeyIndexWriteRuntime = 1;
            needs->needsXValueArraySetRuntime = 1;
            needs->needsXValueIntMapRuntime = 1;
            needs->needsXValueObjectRuntime = 1;
            needs->needsStringViews = 1;
        }
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_CONTAINS ) {
            if (!xl6IrCgenCollectionReceiverIsList(module,&module->instructions[i]))
                needs->needsXValueContainsRuntime = 1;
            needs->needsStringViews = 1;
        }
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             module->instructions[i].runtimeOp ==
                 XL6_IR_RUNTIME_XVALUE_ARRAY_REMOVE_VALUE )
            needs->needsXValueArrayMethodsRuntime = 1;
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             module->instructions[i].runtimeOp ==
                  XL6_IR_RUNTIME_XVALUE_TYPED_COLLECTION_METHOD ) {
            XL6_IrTypedCollectionOp typedCollectionOp =
                module->instructions[i].typedCollectionOp;
            const XL6_IrType* resultType = xl6IrTypeGet(
                &module->types, module->instructions[i].type);
            if (module->instructions[i].collectionAbi == XL6_IR_COLLECTION_ARRAY &&
                xl6IrCgenArrayMethodSymbol(typedCollectionOp))
                needs->needsXValueArrayMethodsRuntime = 1;
            else needs->needsXValueTypedCollectionBaseRuntime = 1;
            if ( typedCollectionOp == XL6_IR_TYPED_COLLECTION_RESIZE )
                needs->needsXValueTypedArrayResizeRuntime = 1;
            if (typedCollectionOp==XL6_IR_TYPED_COLLECTION_POP || typedCollectionOp==XL6_IR_TYPED_COLLECTION_TAKE) {
                if (module->instructions[i].collectionAbi!=XL6_IR_COLLECTION_DICT)
                    needs->needsArrayExtractRuntime=1;
                if (resultType && resultType->cAbi==XL6_IR_C_ABI_MANAGED_STRING) {
                    needs->needsStringRuntime=1; needs->needsStringViews=1;
                }
            }
        }
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             (module->instructions[i].runtimeOp ==
                  XL6_IR_RUNTIME_XVALUE_DYNAMIC_COLLECTION_METHOD ||
              (module->instructions[i].runtimeOp ==
                   XL6_IR_RUNTIME_XVALUE_DYNAMIC_METHOD_CALL &&
               module->instructions[i].dynamicCollectionOp !=
                   XL6_IR_DYNAMIC_COLLECTION_INVALID)) ) {
            needs->needsXValueDynamicCollectionRuntime = 1;
        }
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_ARRAY_AT_I64_INTEGER ) {
            needs->needsXValueArrayReadRuntime = 1;
            needs->needsXValueArrayIntegerReadRuntime = 1;
            needs->needsRuntimeTrap = 1;
        }
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_ARRAY_AT_I64_U64 ) {
            needs->needsXValueArrayReadRuntime = 1;
            needs->needsXValueArrayU64ReadRuntime = 1;
            needs->needsRuntimeTrap = 1;
        }
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_ARRAY_AT_I64_BOOL ) {
            needs->needsXValueArrayReadRuntime = 1;
            needs->needsXValueArrayBoolReadRuntime = 1;
            needs->needsRuntimeTrap = 1;
        }
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_ARRAY_AT_I64_F64 ) {
            needs->needsXValueArrayReadRuntime = 1;
            needs->needsXValueArrayF64ReadRuntime = 1;
            needs->needsRuntimeTrap = 1;
        }
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_ARRAY_AT_I64_STRING_COPY ) {
            needs->needsXValueArrayStringReadRuntime = 1;
            needs->needsStringRuntime = 1;
            needs->needsStringViews = 1;
            needs->needsRuntimeTrap = 1;
        }
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_COUNT )
            needs->needsXValueCountRuntime = 1;
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             (module->instructions[i].runtimeOp ==
                  XL6_IR_RUNTIME_XVALUE_COUNT_TAGGED_NULLABLE ||
              module->instructions[i].runtimeOp ==
                  XL6_IR_RUNTIME_XVALUE_COUNT_OR_NULL) ) {
            needs->needsXValueCountRuntime = 1;
            needs->needsXValueSafeCountRuntime = 1;
        }
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_ARRAY_SET_I64_NEW )
            needs->needsXValueArraySetRuntime = 1;
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
              (module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_INT_MAP_NEW ||
               module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_INT_MAP_AT_I64 ||
               module->instructions[i].runtimeOp ==
                   XL6_IR_RUNTIME_XVALUE_INT_MAP_AT_I64_OR_NULL ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_INT_MAP_AT_I64_INTEGER ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_INT_MAP_AT_I64_U64 ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_INT_MAP_AT_I64_BOOL ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_INT_MAP_AT_I64_F64 ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_INT_MAP_AT_I64_STRING_COPY ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_INT_MAP_SET_I64_NEW) )
            needs->needsXValueIntMapRuntime = 1;
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             (module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_INT_MAP_AT_I64 ||
              module->instructions[i].runtimeOp ==
                  XL6_IR_RUNTIME_XVALUE_INT_MAP_AT_I64_OR_NULL) )
            needs->needsXValueIntMapReadRuntime = 1;
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_INT_MAP_AT_I64_INTEGER ) {
            needs->needsXValueIntMapReadRuntime = 1;
            needs->needsXValueIntMapIntegerReadRuntime = 1;
            needs->needsRuntimeTrap = 1;
        }
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_INT_MAP_AT_I64_U64 ) {
            needs->needsXValueIntMapReadRuntime = 1;
            needs->needsXValueIntMapU64ReadRuntime = 1;
            needs->needsRuntimeTrap = 1;
        }
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_INT_MAP_AT_I64_BOOL ) {
            needs->needsXValueIntMapReadRuntime = 1;
            needs->needsXValueIntMapBoolReadRuntime = 1;
            needs->needsRuntimeTrap = 1;
        }
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_INT_MAP_AT_I64_F64 ) {
            needs->needsXValueIntMapReadRuntime = 1;
            needs->needsXValueIntMapF64ReadRuntime = 1;
            needs->needsRuntimeTrap = 1;
        }
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_INT_MAP_AT_I64_STRING_COPY ) {
            needs->needsXValueIntMapReadRuntime = 1;
            needs->needsXValueIntMapStringReadRuntime = 1;
            needs->needsStringRuntime = 1;
            needs->needsStringViews = 1;
            needs->needsRuntimeTrap = 1;
        }
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             module->instructions[i].runtimeOp ==
                 XL6_IR_RUNTIME_XVALUE_COLLECTION_REMOVE ) {
            needs->needsXValueCollectionRemoveRuntime = 1;
            /* The declaration block contains the dict-key signature even in
             * an array-only module, so its canonical view typedef is part of
             * this runtime surface unconditionally. */
            needs->needsStringViews = 1;
        }
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             (module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_OBJECT_NEW ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_CLASS_NEW ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_CLASS_FIELD_INIT_NEW ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_OBJECT_SET_LITERAL_NEW ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_OBJECT_GET_LITERAL ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_OBJECT_GET_STRING ||
              module->instructions[i].runtimeOp ==
                  XL6_IR_RUNTIME_XVALUE_DYNAMIC_FIELD_SET_LITERAL_NEW ||
              module->instructions[i].runtimeOp ==
                  XL6_IR_RUNTIME_XVALUE_DYNAMIC_FIELD_GET_LITERAL ||
              module->instructions[i].runtimeOp ==
                  XL6_IR_RUNTIME_XVALUE_DYNAMIC_FIELD_GET_STRING ||
              module->instructions[i].runtimeOp ==
                  XL6_IR_RUNTIME_XVALUE_DYNAMIC_FIELD_SET_STRING_NEW ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_INDEX_GET_XVALUE_KEY ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_INDEX_SET_XVALUE_KEY_NEW ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_OBJECT_SET_STRING_NEW ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_OBJECT_GET_LITERAL_I64 ||
               module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_OBJECT_GET_LITERAL_U64 ||
               module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_OBJECT_GET_LITERAL_BOOL ||
               module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_OBJECT_GET_LITERAL_F64 ||
               module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_OBJECT_GET_LITERAL_TIME ||
               module->instructions[i].runtimeOp ==
                   XL6_IR_RUNTIME_XVALUE_OBJECT_GET_LITERAL_RAW_POINTER ||
               module->instructions[i].runtimeOp ==
                   XL6_IR_RUNTIME_XVALUE_OBJECT_GET_LITERAL_NATIVE_POINTER_BORROW ||
               module->instructions[i].runtimeOp ==
                   XL6_IR_RUNTIME_XVALUE_OBJECT_GET_LITERAL_NATIVE_HANDLE_BORROW ||
               module->instructions[i].runtimeOp ==
                   XL6_IR_RUNTIME_XVALUE_OBJECT_TAKE_LITERAL_NATIVE_HANDLE ||
               module->instructions[i].runtimeOp ==
                   XL6_IR_RUNTIME_XVALUE_OBJECT_GET_LITERAL_TAGGED_NULLABLE ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_OBJECT_GET_LITERAL_STRING_COPY ||
               module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_OBJECT_SET_LITERAL_CLOSURE ||
               module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_OBJECT_GET_LITERAL_CLOSURE ||
               xl6IrCgenTypedDictLiteralRuntimeOpIs(
                   module->instructions[i].runtimeOp)) )
            needs->needsXValueObjectRuntime = 1;
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             (module->instructions[i].runtimeOp ==
                  XL6_IR_RUNTIME_XVALUE_DYNAMIC_FIELD_SET_LITERAL_NEW ||
              module->instructions[i].runtimeOp ==
                  XL6_IR_RUNTIME_XVALUE_DYNAMIC_FIELD_GET_LITERAL ||
              module->instructions[i].runtimeOp ==
                  XL6_IR_RUNTIME_XVALUE_DYNAMIC_FIELD_GET_STRING ||
               module->instructions[i].runtimeOp ==
                   XL6_IR_RUNTIME_XVALUE_DYNAMIC_FIELD_SET_STRING_NEW) )
        {
            needs->needsXValueDynamicFieldRuntime = 1;
            needs->needsXValueRuntime = 1;
            needs->needsXValueObjectRuntime = 1;
            needs->needsStringViews = 1;
        }
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_CLASS_NEW )
            needs->needsXValueClassRuntime = 1;
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             module->instructions[i].runtimeOp >= XL6_IR_RUNTIME_TAGGED_ENUM_NEW &&
             module->instructions[i].runtimeOp <= XL6_IR_RUNTIME_TAGGED_ENUM_PAYLOAD_PROJECT ) {
            const XL6_IrInstruction* instruction = &module->instructions[i];
            needs->needsRuntimeTrap = 1;
            needs->needsXValueRuntime = 1;
            needs->needsStringViews = 1;
            needs->needsXValueObjectRuntime = 1;
            if ( instruction->runtimeOp == XL6_IR_RUNTIME_TAGGED_ENUM_NEW ) {
                needs->needsXValueClassRuntime = 1;
                needs->needsTaggedEnumConstruction = 1;
            }
            if ( instruction->runtimeOp == XL6_IR_RUNTIME_TAGGED_ENUM_NEW ||
                 instruction->runtimeOp == XL6_IR_RUNTIME_TAGGED_ENUM_TAG_EQUAL )
                needs->needsXValueObjectLiteralI64Runtime = 1;
            if ( instruction->runtimeOp == XL6_IR_RUNTIME_TAGGED_ENUM_PAYLOAD_PROJECT &&
                 instruction->enumPayload < module->enumPayloadCount ) {
                const XL6_IrType* payloadType = xl6IrTypeGet(
                    &module->types,
                    module->enumPayloads[instruction->enumPayload].type);
                if ( payloadType != NULL ) {
                    switch ( payloadType->cAbi ) {
                    case XL6_IR_C_ABI_BOOL:
                        needs->needsXValueObjectLiteralBoolRuntime = 1;
                        break;
                    case XL6_IR_C_ABI_I64:
                        needs->needsXValueObjectLiteralI64Runtime = 1;
                        break;
                    case XL6_IR_C_ABI_U64:
                    case XL6_IR_C_ABI_TYPE_ID:
                        needs->needsXValueObjectLiteralU64Runtime = 1;
                        break;
                    case XL6_IR_C_ABI_F64:
                        needs->needsXValueObjectLiteralF64Runtime = 1;
                        break;
                    case XL6_IR_C_ABI_TIME_I64:
                        needs->needsXValueObjectLiteralTimeRuntime = 1;
                        break;
                    case XL6_IR_C_ABI_MANAGED_STRING:
                        needs->needsXValueObjectLiteralStringRuntime = 1;
                        needs->needsStringRuntime = 1;
                        break;
                    default:
                        break;
                    }
                }
            }
        }
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             (module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_OBJECT_GET_LITERAL_I64 ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_DICT_GET_LITERAL_I64) )
            needs->needsXValueObjectLiteralI64Runtime = 1;
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             (module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_OBJECT_GET_LITERAL_U64 ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_DICT_GET_LITERAL_U64) )
            needs->needsXValueObjectLiteralU64Runtime = 1;
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             (module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_OBJECT_GET_LITERAL_BOOL ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_DICT_GET_LITERAL_BOOL) )
            needs->needsXValueObjectLiteralBoolRuntime = 1;
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             (module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_OBJECT_GET_LITERAL_F64 ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_DICT_GET_LITERAL_F64) )
            needs->needsXValueObjectLiteralF64Runtime = 1;
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             module->instructions[i].runtimeOp ==
                 XL6_IR_RUNTIME_XVALUE_OBJECT_GET_LITERAL_TIME )
            needs->needsXValueObjectLiteralTimeRuntime = 1;
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             module->instructions[i].runtimeOp ==
                 XL6_IR_RUNTIME_XVALUE_OBJECT_GET_LITERAL_RAW_POINTER )
            needs->needsXValueObjectLiteralRawPointerRuntime = 1;
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             module->instructions[i].runtimeOp ==
                 XL6_IR_RUNTIME_XVALUE_OBJECT_GET_LITERAL_NATIVE_POINTER_BORROW )
            needs->needsXValueObjectLiteralNativePointerRuntime = 1;
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             module->instructions[i].runtimeOp ==
                 XL6_IR_RUNTIME_XVALUE_OBJECT_GET_LITERAL_NATIVE_HANDLE_BORROW )
            needs->needsXValueObjectLiteralNativeHandleRuntime = 1;
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             module->instructions[i].runtimeOp ==
                 XL6_IR_RUNTIME_XVALUE_OBJECT_TAKE_LITERAL_NATIVE_HANDLE )
            needs->needsXValueObjectLiteralNativeHandleTakeRuntime = 1;
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             (module->instructions[i].runtimeOp ==
                  XL6_IR_RUNTIME_XVALUE_TAGGED_NULLABLE_BOX ||
              module->instructions[i].runtimeOp ==
                  XL6_IR_RUNTIME_XVALUE_OBJECT_GET_LITERAL_TAGGED_NULLABLE) )
            needs->needsXValueTaggedNullableRuntime = 1;
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             (module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_OBJECT_GET_LITERAL_STRING_COPY ||
              module->instructions[i].runtimeOp ==
                  XL6_IR_RUNTIME_XVALUE_DICT_GET_LITERAL_STRING_COPY) ) {
            needs->needsXValueObjectLiteralStringRuntime = 1;
            needs->needsStringRuntime = 1;
            needs->needsStringViews = 1;
            needs->needsRuntimeTrap = 1;
        }
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             (module->instructions[i].runtimeOp ==
                  XL6_IR_RUNTIME_XVALUE_OBJECT_SET_LITERAL_CLOSURE ||
              module->instructions[i].runtimeOp ==
                  XL6_IR_RUNTIME_XVALUE_OBJECT_GET_LITERAL_CLOSURE) ) {
            needs->needsXValueClosureFieldRuntime = 1;
            needs->needsXValueClosureBridgeRuntime = 1;
            if ( module->instructions[i].runtimeOp ==
                     XL6_IR_RUNTIME_XVALUE_OBJECT_GET_LITERAL_CLOSURE &&
                 xl6IrCgenRuntimeCallableHasClosureResult(
                     module, module->instructions[i].calleeType) )
                needs->needsXValueClosureProjectionRuntime = 1;
        }
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             (module->instructions[i].runtimeOp == XL6_IR_RUNTIME_STRING_CONCAT ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_STRING_EQUAL ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_NULLABLE_STRING_EQUAL ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_STRING_ORDER_LT ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_STRING_ORDER_LE ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_STRING_ORDER_GT ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_STRING_ORDER_GE ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_STRING_COPY ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_OBJECT_GET_STRING ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_OBJECT_SET_STRING_NEW ||
              module->instructions[i].runtimeOp ==
                  XL6_IR_RUNTIME_XVALUE_DYNAMIC_FIELD_GET_STRING ||
              module->instructions[i].runtimeOp ==
                  XL6_IR_RUNTIME_XVALUE_DYNAMIC_FIELD_SET_STRING_NEW) ) {
            needs->needsStringViews = 1;
        }
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             (module->instructions[i].runtimeOp == XL6_IR_RUNTIME_STRING_CONCAT ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_STRING_EQUAL ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_NULLABLE_STRING_EQUAL) )
            needs->needsStringViewOperations = 1;
        if (module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
            module->instructions[i].runtimeOp == XL6_IR_RUNTIME_NULLABLE_STRING_EQUAL)
            needs->needsNullableStringCompare = 1;
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             (module->instructions[i].runtimeOp == XL6_IR_RUNTIME_STRING_ORDER_LT ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_STRING_ORDER_LE ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_STRING_ORDER_GT ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_STRING_ORDER_GE) )
            needs->needsStringComparisonOperation = 1;
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             module->instructions[i].runtimeOp == XL6_IR_RUNTIME_STRING_UTF8_COUNT ) {
            needs->needsStringUtf8CountOperation = 1;
            needs->needsStringViews = 1;
        }
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             module->instructions[i].runtimeOp == XL6_IR_RUNTIME_STRING_UTF8_AT ) {
            needs->needsStringUtf8AtOperation = 1;
            needs->needsStringViews = 1;
        }
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             module->instructions[i].runtimeOp == XL6_IR_RUNTIME_STRING_CONTAINS ) {
            needs->needsStringContainsOperation = 1;
            needs->needsStringViews = 1;
        }
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             module->instructions[i].runtimeOp == XL6_IR_RUNTIME_I64_RANGE_CONTAINS )
            needs->needsI64RangeContainsRuntime = 1;
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             (module->instructions[i].runtimeOp == XL6_IR_RUNTIME_BOOL_TO_STRING ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_I64_TO_STRING ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_U64_TO_STRING ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_F64_TO_STRING ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_TIME_TO_STRING ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_TYPE_ID_TO_STRING ||
              module->instructions[i].runtimeOp ==
                  XL6_IR_RUNTIME_CLASS_DERIVED_TO_STRING ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_TO_STRING) ) {
            needs->needsStringRuntime = 1;
            needs->needsStringViews = 1;
            if ( module->instructions[i].runtimeOp == XL6_IR_RUNTIME_BOOL_TO_STRING )
                needs->needsBoolToStringRuntime = 1;
            else if ( module->instructions[i].runtimeOp == XL6_IR_RUNTIME_I64_TO_STRING )
                needs->needsI64ToStringRuntime = 1;
            else if ( module->instructions[i].runtimeOp == XL6_IR_RUNTIME_U64_TO_STRING )
                needs->needsU64ToStringRuntime = 1;
            else if ( module->instructions[i].runtimeOp == XL6_IR_RUNTIME_F64_TO_STRING )
                needs->needsF64ToStringRuntime = 1;
            else if ( module->instructions[i].runtimeOp == XL6_IR_RUNTIME_TIME_TO_STRING )
                needs->needsTimeToStringRuntime = 1;
            else if ( module->instructions[i].runtimeOp ==
                      XL6_IR_RUNTIME_TYPE_ID_TO_STRING )
                needs->needsTypeIdToStringRuntime = 1;
            else if ( module->instructions[i].runtimeOp ==
                      XL6_IR_RUNTIME_CLASS_DERIVED_TO_STRING ) {
                needs->needsClassDerivedToStringRuntime = 1;
                needs->needsXValueRuntime = 1;
            }
            else {
                needs->needsXValueToStringRuntime = 1;
                needs->needsXValueRuntime = 1;
            }
        }
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             (module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_CLASS_NEW ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_CLASS_CONSTRUCTION_COMMIT) ) {
            needs->needsXValueClassFinalizerRuntime = 1;
            needs->needsXValueRuntime = 1;
            needs->needsXValueObjectRuntime = 1;
        }
        if ( module->instructions[i].kind == XL6_IR_INSTR_RUNTIME_CALL &&
             (module->instructions[i].runtimeOp ==
                  XL6_IR_RUNTIME_CLASS_DERIVED_EQUAL ||
              module->instructions[i].runtimeOp ==
                  XL6_IR_RUNTIME_XVALUE_CLASS_IDENTITY_BIND ||
              module->instructions[i].runtimeOp == XL6_IR_RUNTIME_XVALUE_CLASS_NEW) ) {
            needs->needsClassValueIdentityRuntime = 1;
            needs->needsXValueRuntime = 1;
        }
    }
    if ( needs->needsXCallRuntime ) {
        for ( i = 0; i < module->types.count; ++i ) {
            XL6_IrTypeId signatureType = (XL6_IrTypeId)(i + 1);
            int forward = xl6IrCgenRuntimeCallableAdapterNeeded(
                module, signatureType, 0);
            int reverse = xl6IrCgenRuntimeCallableAdapterNeeded(
                module, signatureType, 1);
            const XL6_IrType* signature = xl6IrTypeGet(&module->types, signatureType);
            size_t parameter;
            int errorParameter = xl6IrCgenRuntimeCallableHasErrorParameter(
                module, signatureType);
            int errorResult = xl6IrCgenRuntimeCallableHasErrorResult(
                module, signatureType);
            if ((forward || reverse) && signature != NULL &&
                signature->kind == XL6_IR_TYPE_FUNCTION) {
                const XL6_IrCallableBridge* bridge = xl6IrCallableBridgeGet(module, signatureType);
                if (!bridge) return 0;
                if (forward && bridge->variadicCarrierAbi == XL6_IR_COLLECTION_CARRIER_SEQUENCE_V1)
                    needs->needsCallableArrayFrameProducer = 1;
                if (reverse && bridge->reverseFrameExpansionAbi == XL6_IR_CALLABLE_EXPAND_ARRAY_SNAPSHOT_V1)
                    needs->needsCallableArrayFrameExpansion=1;
                if (reverse && bridge->reverseFrameExpansionAbi == XL6_IR_CALLABLE_EXPAND_DICT_SNAPSHOT_V1)
                    needs->needsCallableDictFrameExpansion=1;
                for (parameter = 0; parameter < bridge->parameterCount; ++parameter)
                    if (module->callableBridgeParameters[bridge->firstParameter + parameter].nativeScalarProfile != XL6_NATIVE_SCALAR_NONE)
                        needs->needsCallableNativeScalarCodec = 1;
                for (parameter = 0; parameter < bridge->resultCount; ++parameter)
                    if (module->callableBridgeResults[bridge->firstResult + parameter].nativeScalarProfile != XL6_NATIVE_SCALAR_NONE)
                        needs->needsCallableNativeScalarCodec = 1;
                for (parameter = 0; parameter < bridge->parameterCount; ++parameter)
                    if (module->callableBridgeParameters[bridge->firstParameter + parameter].integerDomain.rule != XL6_VALUE_ADMIT_NONE)
                        needs->needsCallableIntegerCodec = 1;
                for (parameter = 0; parameter < bridge->resultCount; ++parameter)
                    if (module->callableBridgeResults[bridge->firstResult + parameter].integerDomain.rule != XL6_VALUE_ADMIT_NONE)
                        needs->needsCallableIntegerCodec = 1;
                if (forward) for (parameter = 0; parameter < bridge->parameterCount; ++parameter)
                    if (module->callableBridgeParameters[bridge->firstParameter + parameter].decodeAbi == XL6_IR_CALLABLE_BRIDGE_F32)
                        needs->needsCallableF32Reader = 1;
                if (reverse) for (parameter = 0; parameter < bridge->resultCount; ++parameter)
                    if (module->callableBridgeResults[bridge->firstResult + parameter].decodeAbi == XL6_IR_CALLABLE_BRIDGE_F32)
                        needs->needsCallableF32Reader = 1;
                for (parameter = 0; parameter < signature->paramCount; ++parameter) {
                    const XL6_IrType* value = xl6IrTypeGet(
                        &module->types, signature->params[parameter]);
                    if (value != NULL && value->cAbi == XL6_IR_C_ABI_MANAGED_STRING)
                        needs->needsStringRuntime = 1;
                }
                for (parameter = 0; parameter < signature->returnCount; ++parameter) {
                    const XL6_IrType* value = xl6IrTypeGet(
                        &module->types, signature->returns[parameter]);
                    if (value != NULL && value->cAbi == XL6_IR_C_ABI_MANAGED_STRING)
                        needs->needsStringRuntime = 1;
                }
            }
            if ( (forward && errorResult) || (reverse && errorParameter) )
                needs->needsXValueErrorBoxRuntime = 1;
            if ( (forward && errorParameter) || (reverse && errorResult) )
                needs->needsXValueCheckedCastRuntime |= xl6IrCgenCheckedCastBit(XL6_IR_CAST_XVALUE_TO_ERROR_CHECKED);
            if ( ((forward || reverse) &&
                  (errorParameter || errorResult)) ) {
                needs->needsXValueHandleRuntime = 1;
                needs->needsXValueTypeIdentityRuntime = 1;
                needs->needsXValueRuntime = 1;
                needs->needsErrorRuntime = 1;
            }
        }
    }
    if ( needs->needsPersistenceRestoreFormats != XL6_IR_PERSIST_FORMAT_NONE ) {
        for ( i = 0; i < module->classLayoutCount; ++i ) {
            const XL6_IrClassLayout* layout = &module->classLayouts[i];
            if ( layout->persistenceObjectAbi !=
                     XL6_IR_PERSISTENCE_OBJECT_OPEN_DYNAMIC_SCHEMA ) continue;
            if ( ((needs->needsPersistenceRestoreFormats & XL6_IR_PERSIST_FORMAT_JSON) != 0 &&
                  xl6IrCgenPersistenceLayoutSupported(
                      module, layout->type, XL6_IR_PERSIST_FORMAT_JSON)) ||
                 ((needs->needsPersistenceRestoreFormats & XL6_IR_PERSIST_FORMAT_XLON) != 0 &&
                  xl6IrCgenPersistenceLayoutSupported(
                      module, layout->type, XL6_IR_PERSIST_FORMAT_XLON)) ) {
                needs->needsPersistenceDynamicFields = 1;
                break;
            }
        }
    }
    if ( needs->needsPersistenceDynamicFields || needs->needsXValueDynamicFieldRuntime ) {
        for ( i = 0; i < module->classLayoutCount; ++i ) {
            const XL6_IrClassLayout* layout = &module->classLayouts[i];
            if ( layout->persistenceObjectAbi !=
                     XL6_IR_PERSISTENCE_OBJECT_OPEN_DYNAMIC_ROOT ) continue;
            if ( layout->persistenceDynamicField >= module->classFieldCount ||
                 layout->persistenceDynamicHandleField >=
                     module->classFieldCount )
                return xl6IrCgenDiag(diags, module, layout->declaration,
                    "XLIR C emitter open dynamic record has no exact storage path");
            needs->openDynamicField = &module->classFields[
                layout->persistenceDynamicField];
            needs->openDynamicHandleField = &module->classFields[
                layout->persistenceDynamicHandleField];
            break;
        }
        if ( needs->needsPersistenceDynamicFields &&
             (needs->openDynamicField == NULL || needs->openDynamicHandleField == NULL) )
            return xl6IrCgenDiag(diags, module, XL6_IR_NODE_INVALID,
                "XLIR C emitter dynamic record operation has no open-object storage ABI");
    }
    return 1;
}
