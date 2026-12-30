/* The same verified C implementation selection feeds emission and artifact
 * dependencies. This is backend library metadata, not a new semantic IR. */
static int xl6IrCgenVisitValueGraphProviders(unsigned providers,int projection,
    XL6_IrCgenNativeModuleVisitor visitor,void* context)
{
    if (providers&~7u) return 0;
    return (!(providers&XL6_IR_GRAPH_LIST_V1) || visitor(context,projection ?
        "xl6PersistenceListGraphProviderV1" : "xl6ListGraphProviderV1")) &&
        (!(providers&XL6_IR_GRAPH_SET_V1) || visitor(context,"xl6SetGraphProviderV1")) &&
        (!(providers&XL6_IR_GRAPH_DICT_V1) || visitor(context,"xl6DictGraphProviderV1"));
}
static void xl6IrCgenAnalyzeCOwnedUse(const XL6_IrModule* module,
    const XL6_IrInstruction* instruction, XL6_IrCgenNeeds* needs)
{
    XL6_IrRuntimeOp op=instruction->runtimeOp;
    switch (op) {
    case XL6_IR_RUNTIME_CSTRING_AT:
    case XL6_IR_RUNTIME_CSTRING_SET_COPY:
        needs->needsStringScalarRuntime=1;
        break;
    case XL6_IR_RUNTIME_CSTRING_LENGTH:
        needs->needsStringUtf8CountOperation=1;
        needs->needsStringViews=1;
        break;
    case XL6_IR_RUNTIME_CBYTES_AT:
        if (!xl6IrCgenBoundedByteLoopRead(module, instruction))
            needs->needsSequenceIndexRuntime = 1;
        break;
    case XL6_IR_RUNTIME_CBYTES_SET_COPY:
        needs->needsSequenceIndexRuntime=1;
        break;
    case XL6_IR_RUNTIME_CBYTES_FORMAT:
        needs->needsCBytesTextRuntime=1;
        break;
    case XL6_IR_RUNTIME_CSTRING_BOX:
    case XL6_IR_RUNTIME_CBYTES_COPY:
    case XL6_IR_RUNTIME_CBYTES_FROM_BYTES:
        needs->needsXValueRuntime=1;
        break;
    case XL6_IR_RUNTIME_C_BORROW_VIEW:
    case XL6_IR_RUNTIME_CBYTES_CONCAT:
    case XL6_IR_RUNTIME_C_COMPARE_EQ:
    case XL6_IR_RUNTIME_C_COMPARE_NE:
    case XL6_IR_RUNTIME_C_COMPARE_LT:
    case XL6_IR_RUNTIME_C_COMPARE_LE:
    case XL6_IR_RUNTIME_C_COMPARE_GT:
    case XL6_IR_RUNTIME_C_COMPARE_GE:
        for (size_t i=0;i<instruction->operandCount;++i) {
            const XL6_IrInstruction* value=xl6IrCgenValueDefinition(module,
                module->operands[instruction->firstOperand+i],NULL);
            const XL6_IrType* type=value ? xl6IrTypeGet(&module->types,value->type) : NULL;
            if (type && type->cAbi==XL6_IR_C_ABI_MANAGED_BYTES)
                needs->needsXValueRuntime=1;
        }
        break;
    default:
        break;
    }
}

static int xl6IrCgenBuildNeeds(const XL6_IrModule* module, XL6_IrCgenNeeds* needs,
    XL6_DiagList* diags, const XL6_IrCgenOptions* options)
{
    memset(needs,0,sizeof(*needs));
    if (!xl6IrCgenVerifyEmittable(module,diags)) return 0;
    if (!xl6IrCgenAnalyzePrimaryNeeds(module,needs,diags) ||
        !xl6IrCgenAnalyzeRuntimeNeeds(module,needs,diags)) return 0;
    /* Imported span overloads introduce types without introducing live C
     * values. Select implementation dependencies from reachable uses only. */
    for(size_t i=0;i<module->instructionCount;++i) {
        const XL6_IrInstruction* instruction=&module->instructions[i];
        if(!xl6IrCgenInstructionIsReachable(module,i))continue;
        if(xl6IrTypeIsCOwned(xl6IrTypeGet(&module->types,instruction->type)))needs->needsCOwnedRuntime=1;
        if (instruction->kind==XL6_IR_INSTR_RUNTIME_CALL && xl6IrCOwnedRuntimeOpIs(instruction->runtimeOp))
            xl6IrCgenAnalyzeCOwnedUse(module,instruction,needs);
        if (instruction->runtimeOp == XL6_IR_RUNTIME_C_PRINT || instruction->runtimeOp == XL6_IR_RUNTIME_C_PRINTLN) {
            needs->needsCOwnedPrintRuntime |= 1u << XL6_IR_PRINT_TEXT;
            for (size_t p = 0; p < instruction->operandCount; ++p)
                needs->needsCOwnedPrintRuntime |= 1u << xl6IrPrintOperandKind(module, instruction, p);
        }
    }
    for(size_t i=0;i<module->callTargetCount;++i) {
        const XL6_IrCallTarget* target=&module->callTargets[i];
        if(target->reachability==XL6_IR_REACHABILITY_UNREACHABLE)continue;
        if(xl6IrForeignOwnedOutputGet(module,target)){
            if(xl6IrForeignOwnedOutputGet(module,target)->kind==XL6_FOREIGN_OWNED_OUTPUT_TEXT)
                needs->needsOwnedTextOutput=needs->needsStringRuntime=needs->needsStringViews=1;
            else needs->needsOwnedBytesOutput=needs->needsBytesRuntime=needs->needsXValueRuntime=1;
        }
        /* Borrowed xvalue results retain through XRT's value implementation.
         * They are native algorithm dependencies, not resident helper symbols. */
        if(target->resultCAbi==XL6_IR_CALL_RESULT_C_ABI_CONST_XVALUE_POINTER)needs->needsXValueRuntime=1;
        for(size_t p=0;p<target->parameterCount;++p)
            if(xl6IrForeignRegionGet(module,target,p))needs->needsBytesRuntime=needs->needsXValueRuntime=1;
        for(size_t o=0;o<xl6IrForeignOutputCount(module,target);++o){
            const XL6_ForeignOutputViewContract* output=xl6IrForeignOutputViewGet(module,target,o);
            if(!output)continue;
            if(output->conversion==XL6_FOREIGN_OUTPUT_CONVERSION_TEXT){
                needs->needsStringRuntime=1;needs->needsStringScalarRuntime=1;needs->needsStringViews=1;
            }else if(output->conversion==XL6_FOREIGN_OUTPUT_CONVERSION_BYTES){needs->needsBytesRuntime=1;needs->needsXValueRuntime=1;}
            else if(output->conversion==XL6_FOREIGN_OUTPUT_CONVERSION_BORROWED_VALUE)
                needs->needsXValueRuntime=1;
        }
        if(xl6IrTypeIsCOwned(xl6IrTypeGet(&module->types,target->returnType)))needs->needsCOwnedRuntime=1;
        for(size_t p=0;p<target->parameterCount;++p)
            if(xl6IrTypeIsCOwned(xl6IrTypeGet(&module->types,target->parameterTypes[p])))needs->needsCOwnedRuntime=1;
    }
    for (size_t i=0;i<module->exportCount;++i)
        if (module->exports[i].resultBridgeAbi==XL6_IR_EXPORT_RESULT_C_OWNED_COPY)
            needs->needsCOwnedRuntime=1;
    /* Scalar text helpers include the managed-string replacement path.
     * Plain C byte ownership only needs its own storage and cleanup header. */
    if (needs->needsCOwnedRuntime && needs->needsStringScalarRuntime) needs->needsStringRuntime=1;
    /* The shared union boxer binds a nominal identity even in a read-only
     * consumer. Close its helper dependency once, not via incidental channel
     * construction or a library-specific call-site exception. */
    if (needs->needsXValueUnionRuntime) needs->needsXValueTypeIdentityRuntime=1;
    needs->needsDebugConsoleRuntime = options != NULL && options->debugMode;
    for(size_t b=0;b<module->callbackBoundaryCount;++b) {
        const XL6_IrCallbackBoundary* boundary=&module->callbackBoundaries[b];
        if(!xl6IrCgenInstructionIsReachable(module,boundary->instruction))continue;
        for(size_t c=0;c<boundary->captureCount;++c)
            if(module->callbackCaptures[boundary->firstCapture+c].destroyAbi==XL6_IR_ASYNC_FRAME_DESTROY_NATIVE_VALUE)
                needs->needsNativeCaptureProfileHeaders=1;
    }
    for (size_t i=0;i<module->storageCount;++i)
        if (module->storages[i].kind==XL6_IR_STORAGE_GLOBAL){
            if(xl6IrCgenOwnershipView(module->storages[i].moduleTraceAbi)!=NULL)
                needs->needsModuleOwnershipViews=1;
            if(module->storages[i].moduleTraceAbi==XL6_IR_FRAME_TRACE_NATIVE_GRAPH)
                needs->needsNativeCaptureProfileHeaders=1;
        }
    if (module->abi.entryKind==XL6_IR_MODULE_ENTRY_XLANG_MAIN ||
        (options && options->emitMainWrapper)) {
        needs->needsForeignErrorRuntime=1;
        needs->needsErrorRuntime=1;
    }
    return 1;
}

/* Only canonical reachable raw entries emitted by definitions need these
 * resident symbols. Ordinary closure values and erased callback parameters
 * do not imply a raw entry; no generated-text or source-name inference. */
static int xl6IrCgenHasRawExecutionActivity(const XL6_IrCgenPlan* plan)
{
    if (plan->options.directNamedCalls) return 0;
    const XL6_IrModule* module=plan->module;
    for (size_t i = 0; i < module->closureTargetCount; ++i)
        if (module->closureTargets[i].reachability != XL6_IR_REACHABILITY_UNREACHABLE &&
            module->closureTargets[i].rawExecutionAbi ==
                XL6_IR_CLOSURE_RAW_EXECUTION_RESIDENT_BORROWED_ACTIVITY_V1) return 1;
    return 0;
}

typedef enum XL6_IrCgenNativeGroup {
#define XL6_IR_CGEN_NATIVE_GROUP(Name, ...) XL6_IR_CGEN_NATIVE_##Name,
#include "src/cgen/xl6_ir_cgen_native_groups.inc"
#undef XL6_IR_CGEN_NATIVE_GROUP
    XL6_IR_CGEN_NATIVE_COUNT
} XL6_IrCgenNativeGroup;

static bool xl6IrCgenPrivateExecution(const XL6_IrModule*,const XL6_IrCgenOptions*);

/* Closed programs whose only dynamic values come from scalar/byte
 * carriers and forwarding operations cannot form a mixed container pair.
 * Keep graph equality there without pulling in typed storage. Any unknown
 * producer, foreign boundary or public entry needs the resident bridge. */
static bool xl6IrCgenNeedsContainerEquality(const XL6_IrModule* module,const XL6_IrCgenOptions* options)
{
    bool equality=false;
    bool open=module->asyncMachineCount || module->generatorMachineCount ||
        module->callbackBoundaryCount || module->abi.entryArgumentAbi==XL6_IR_C_ABI_RUNTIME_XVALUE_PTR ||
        module->abi.readBoundaryAbi!=XL6_IR_MODULE_READ_BOUNDARY_NONE ||
        !xl6IrCgenPrivateExecution(module,options);
    for (size_t i=0;i<module->instructionCount;++i) {
        if (!xl6IrCgenInstructionIsReachable(module,i)) continue;
        const XL6_IrInstruction* op=&module->instructions[i];
        if (op->kind==XL6_IR_INSTR_RUNTIME_CALL && op->runtimeOp==XL6_IR_RUNTIME_XVALUE_EQUAL)
            equality=true;
        if (equality && open) return true;
        if (open || op->result==XL6_IR_VALUE_INVALID) continue;
        const XL6_IrType* type=xl6IrTypeGet(&module->types,op->type);
        if (type && type->cAbi==XL6_IR_C_ABI_RUNTIME_XVALUE_PTR &&
            op->kind!=XL6_IR_INSTR_LOAD && op->kind!=XL6_IR_INSTR_VALUE &&
            !(op->kind==XL6_IR_INSTR_RUNTIME_CALL && op->runtimeOp==XL6_IR_RUNTIME_XVALUE_RETAIN))
            open=true;
    }
    return equality && open;
}


static int xl6IrCgenVisitNativeGroup(XL6_IrCgenNativeGroup group, uint64_t operations,
    unsigned privateReadyPayloads, bool coreBytes, XL6_IrCgenNativeModuleVisitor visitor, void* context)
{
    static const char* const modules[][32] = {
#define XL6_IR_CGEN_NATIVE_GROUP(Name, ...) {__VA_ARGS__},
#include "src/cgen/xl6_ir_cgen_native_groups.inc"
#undef XL6_IR_CGEN_NATIVE_GROUP
    };
    _Static_assert(sizeof(modules)/sizeof(modules[0])==XL6_IR_CGEN_NATIVE_COUNT,
        "Every native implementation group needs a dependency descriptor");
    if (group==XL6_IR_CGEN_NATIVE_FUTURE && privateReadyPayloads)
        group=XL6_IR_CGEN_NATIVE_READY_FUTURE;
    if (group==XL6_IR_CGEN_NATIVE_VALUE_CORE && !coreBytes)
        group=XL6_IR_CGEN_NATIVE_VALUE;
    for (size_t i=0;i<32 && modules[group][i];++i)
        if (!visitor(context,modules[group][i])) return 0;
#define REQUIRE(Name) do { if (!visitor(context,Name)) return 0; } while (0)
    switch (group) {
    case XL6_IR_CGEN_NATIVE_FILESYSTEM0:
    case XL6_IR_CGEN_NATIVE_FILESYSTEM1:
    case XL6_IR_CGEN_NATIVE_FILESYSTEM2:
    case XL6_IR_CGEN_NATIVE_FILESYSTEM3: {
        unsigned base = (unsigned)(group - XL6_IR_CGEN_NATIVE_FILESYSTEM0) * 64;
        for (unsigned bit = 0; bit < 64; ++bit) if (operations & (UINT64_C(1) << bit)) {
            XL6_IrRuntimeBridgeKind kind = (XL6_IrRuntimeBridgeKind)(XL6_IR_RUNTIME_BRIDGE_FS_FILE_OPEN + base + bit);
            const char* name = xl6IrRuntimeFsBridgeModule(kind);
            if (name == NULL || !visitor(context, name)) return 0;
            if (kind >= XL6_IR_RUNTIME_BRIDGE_FS_APP_RESOURCE_DIR && kind <= XL6_IR_RUNTIME_BRIDGE_FS_APP_LIFECYCLE_STATE) {
                REQUIRE("XRT_MODULE_ENVIRONMENT");
                REQUIRE("XRT_MODULE_PATH_SYSTEM");
                REQUIRE("XRT_MODULE_PATH");
                REQUIRE("XRT_MODULE_STRING");
            }
            if (kind == XL6_IR_RUNTIME_BRIDGE_FS_ASYNC_OPEN) { REQUIRE("XRT_MODULE_FILE"); REQUIRE("XRT_MODULE_ATOMIC"); }
            if (kind == XL6_IR_RUNTIME_BRIDGE_FS_ASYNC_TEXT_READ || kind == XL6_IR_RUNTIME_BRIDGE_FS_ASYNC_TEXT_WRITE)
                { REQUIRE("XRT_MODULE_CHARSET"); REQUIRE("XRT_MODULE_CHARSET_DETECT"); }
            if (kind == XL6_IR_RUNTIME_BRIDGE_FS_ASYNC_TREE_COPY || kind == XL6_IR_RUNTIME_BRIDGE_FS_ASYNC_TREE_REMOVE ||
                kind == XL6_IR_RUNTIME_BRIDGE_FS_ASYNC_TREE_STATS || kind == XL6_IR_RUNTIME_BRIDGE_FS_STATS_FROM_VALUE)
                REQUIRE("XRT_MODULE_VALUE_COLLECTION");
            if (xl6IrRuntimeFsBridgeUsesOwner(kind, "xl6_xrt_fs_file_destroy") ||
                xl6IrRuntimeFsBridgeUsesOwner(kind, "xl6_xrt_fs_map_destroy") ||
                xl6IrRuntimeFsBridgeUsesOwner(kind, "xl6_xrt_fs_lock_destroy")) {
                REQUIRE("XRT_MODULE_FILE"); REQUIRE("XRT_MODULE_ATOMIC");
            }
            if (kind == XL6_IR_RUNTIME_BRIDGE_FS_INFO_NAME || kind == XL6_IR_RUNTIME_BRIDGE_FS_DIR_LIST)
                REQUIRE("XRT_MODULE_UNICODE");
            if (kind == XL6_IR_RUNTIME_BRIDGE_FS_PATH_BUILD) REQUIRE("XRT_MODULE_VALUE_COLLECTION");
            if (kind == XL6_IR_RUNTIME_BRIDGE_FS_DIR_ROOTS || kind == XL6_IR_RUNTIME_BRIDGE_FS_DIR_LIST)
                REQUIRE("XRT_MODULE_VALUE_COLLECTION");
            if (kind == XL6_IR_RUNTIME_BRIDGE_FS_WALK_VISIT || kind == XL6_IR_RUNTIME_BRIDGE_FS_DIR_ENTRIES) {
                REQUIRE("XRT_MODULE_VALUE_CONTAINER"); REQUIRE("XRT_MODULE_UNICODE");
            }
            if (kind == XL6_IR_RUNTIME_BRIDGE_FS_DIR_GLOB || kind == XL6_IR_RUNTIME_BRIDGE_FS_DIR_ENTRIES) {
                REQUIRE("XRT_MODULE_VALUE_COLLECTION"); REQUIRE("XRT_MODULE_STRING_GLOB");
                REQUIRE("XRT_MODULE_UNICODE");
            }
        }
        break;
    }
    case XL6_IR_CGEN_NATIVE_CONSOLE_INPUT_SCREEN:
        REQUIRE("XRT_MODULE_CONSOLE");
        if (operations & (XL6_CONSOLE_BIT(READ_LINE) | XL6_CONSOLE_BIT(READ_CHAR)))
            REQUIRE("XRT_MODULE_CONSOLE_INPUT");
        if (operations & (XL6_CONSOLE_BIT(SIZE) | XL6_CONSOLE_BIT(COLOR) | XL6_CONSOLE_BIT(STYLED)))
            REQUIRE("XRT_MODULE_CONSOLE_SCREEN");
        if (operations & ~(XL6_CONSOLE_BIT(READ_LINE) | XL6_CONSOLE_BIT(READ_CHAR) | XL6_CONSOLE_BIT(IS_TERMINAL) |
            XL6_CONSOLE_BIT(SIZE) | XL6_CONSOLE_BIT(COLOR) | XL6_CONSOLE_BIT(STYLED)))
            REQUIRE("XRT_MODULE_CONSOLE_TERMINAL");
        break;
    case XL6_IR_CGEN_NATIVE_VFS:
        if (operations & (XL6_VFS_BIT(MEMORY_CREATE) | XL6_VFS_BIT(MEMORY_DESTROY) |
            XL6_VFS_BIT(MEMORY_PUT_BYTES) | XL6_VFS_BIT(MEMORY_PUT_STRING) |
            XL6_VFS_BIT(MEMORY_SEAL) | XL6_VFS_BIT(MOUNT_MEMORY)))
            REQUIRE("XRT_MODULE_VFS_MEMORY");
        if (operations & (XL6_VFS_BIT(DISK_CREATE) | XL6_VFS_BIT(DISK_DESTROY) | XL6_VFS_BIT(MOUNT_DISK)))
            REQUIRE("XRT_MODULE_VFS_DISK");
        if (operations & (XL6_VFS_BIT(PACK_CREATE) | XL6_VFS_BIT(PACK_DESTROY) |
            XL6_VFS_BIT(PACK_FORMAT) | XL6_VFS_BIT(MOUNT_PACK)))
            REQUIRE("XRT_MODULE_VFS_PACK");
        break;
    case XL6_IR_CGEN_NATIVE_IO_FILES:
        REQUIRE("XRT_MODULE_IO");
        if (operations & (XL6_IO_BIT(READ_FILE) | XL6_IO_BIT(WRITE_FILE) |
            XL6_IO_BIT(WRITE_TEXT_FILE) | XL6_IO_BIT(WRITE_BUFFER_FILE) |
            XL6_IO_BIT(READER_OPEN) | XL6_IO_BIT(WRITER_OPEN))) REQUIRE("XRT_MODULE_IO_FILE");
        if (operations & (XL6_IO_BIT(READ_FILE) | XL6_IO_BIT(READER_BYTES) |
            XL6_IO_BIT(READER_BUFFER) | XL6_IO_BIT(READER_ALL) |
            XL6_IO_BIT(WRITER_BUFFER))) REQUIRE("XRT_MODULE_IO_BUFFER");
        if (operations & (XL6_IO_BIT(READER_INTO) | XL6_IO_BIT(WRITER_WRITE_BUFFER) |
            XL6_IO_BIT(WRITER_ALL_BUFFER) | XL6_IO_BIT(WRITER_TO_BYTES) |
            XL6_IO_BIT(WRITE_BUFFER_FILE))) REQUIRE("XRT_MODULE_BUFFER");
        if (operations & (XL6_IO_BIT(READER_STDIN) | XL6_IO_BIT(WRITER_STANDARD)))
            REQUIRE("XRT_MODULE_IO_STANDARD");
        if (operations & (XL6_IO_BIT(LINES_CREATE) | XL6_IO_BIT(LINES_DESTROY) |
            XL6_IO_BIT(LINES_CLOSE) | XL6_IO_BIT(LINES_ADVANCE) |
            XL6_IO_BIT(LINES_BYTES) | XL6_IO_BIT(LINES_ENDING))) REQUIRE("XRT_MODULE_IO_LINE");
        break;
    case XL6_IR_CGEN_NATIVE_RANDOM:
    case XL6_IR_CGEN_NATIVE_RANDOM_BYTES:
        if (operations & XL6_CGEN_RNG_EXPLICIT_MASK) {
            REQUIRE("XRT_MODULE_RANDOM");
            REQUIRE("XRT_MODULE_THREAD");
        }
        if (operations & XL6_CGEN_RNG_DEFAULT_MASK) REQUIRE("XRT_MODULE_RANDOM_DEFAULT");
        if (operations & XL6_CGEN_RNG_STRING) REQUIRE("XRT_MODULE_RANDOM_TEXT");
        if (operations & XL6_CGEN_RAND_STRING) REQUIRE("XRT_MODULE_RANDOM_TEXT_DEFAULT");
        if (operations & XL6_CGEN_RNG_SECURE_MASK) REQUIRE("XRT_MODULE_RANDOM_SECURE");
        if (operations & XL6_CGEN_SECURE_STRING) REQUIRE("XRT_MODULE_RANDOM_SECURE_TEXT");
        if (operations & XL6_CGEN_SECURE_HEX) REQUIRE("XRT_MODULE_CODEC_HEX");
        if (group == XL6_IR_CGEN_NATIVE_RANDOM &&
            (operations & (XL6_CGEN_RNG_BYTES_MASK | XL6_CGEN_RNG_ARRAY_MASK))) REQUIRE("XRT_MODULE_VALUE_COLLECTION");
        if (operations & XL6_CGEN_RNG_BUFFER_MASK) REQUIRE("XRT_MODULE_BUFFER");
        break;
    case XL6_IR_CGEN_NATIVE_XID:
        if (operations & (1u << (XL6_IR_RUNTIME_BRIDGE_XID_MAKE_MANY -
                XL6_IR_RUNTIME_BRIDGE_XID_MAKE_STRING)))
            REQUIRE("XRT_MODULE_VALUE_COLLECTION");
        break;
    case XL6_IR_CGEN_NATIVE_JSON_VALUE:
        if (operations & XL6_CGEN_JSON_PARSE) REQUIRE("XRT_MODULE_JSON_READ");
        if (operations & XL6_CGEN_JSON_VALID) REQUIRE("XRT_MODULE_JSON_SCAN");
        if (operations & XL6_CGEN_JSON_STRINGIFY) REQUIRE("XRT_MODULE_JSON_WRITE");
        if (operations & (XL6_CGEN_JSON_PARSE_FILE|XL6_CGEN_JSON_WRITE_FILE)) REQUIRE("XRT_MODULE_JSON_FILE");
        break;
    case XL6_IR_CGEN_NATIVE_STRUCTURED_OPTIONS:
        if (operations & XL6_CGEN_CONFIG_XLON_DECODE) REQUIRE("XRT_MODULE_XLON_READ");
        if (operations & XL6_CGEN_CONFIG_JSON_VALID) REQUIRE("XRT_MODULE_JSON_READ");
        if (operations & XL6_CGEN_CONFIG_XLON_VALID) REQUIRE("XRT_MODULE_XLON_READ");
        if (operations & XL6_CGEN_CONFIG_JSONL_VALID) REQUIRE("XRT_MODULE_JSONL_READ");
        if (operations & XL6_CGEN_CONFIG_XLONL_VALID) REQUIRE("XRT_MODULE_XLONL_READ");
        if (operations & XL6_CGEN_CONFIG_JSON_VISIT) REQUIRE("XRT_MODULE_JSON_READ");
        if (operations & XL6_CGEN_CONFIG_XLON_VISIT) REQUIRE("XRT_MODULE_XLON_READ");
        if (operations & (XL6_CGEN_CONFIG_JSON_QUOTE | XL6_CGEN_CONFIG_JSON_QUOTE_DEFAULT)) {
            REQUIRE("XRT_MODULE_JSON_ESCAPE"); REQUIRE("XRT_MODULE_BUFFER");
        }
        if (operations & XL6_CGEN_CONFIG_JSON_QUOTE_TO) REQUIRE("XRT_MODULE_JSON_ESCAPE");
        if (operations & XL6_CGEN_CONFIG_JSON_WRITE_TO) REQUIRE("XRT_MODULE_JSON_WRITE");
        if (operations & XL6_CGEN_CONFIG_XLON_WRITE_TO) REQUIRE("XRT_MODULE_XLON_WRITE");
        if (operations & XL6_CGEN_CONFIG_JSONL_WRITE_TO) REQUIRE("XRT_MODULE_JSONL_WRITE");
        if (operations & XL6_CGEN_CONFIG_XLONL_WRITE_TO) REQUIRE("XRT_MODULE_XLONL_WRITE");
        if (operations & XL6_CGEN_CONFIG_JSON_PARSE) REQUIRE("XRT_MODULE_JSON_READ");
        if (operations & XL6_CGEN_CONFIG_JSON_READ_FILE) REQUIRE("XRT_MODULE_JSON_FILE");
        if (operations & XL6_CGEN_CONFIG_JSON_STRINGIFY) { REQUIRE("XRT_MODULE_JSON_WRITE"); REQUIRE("XRT_MODULE_BUFFER"); }
        if (operations & XL6_CGEN_CONFIG_JSON_WRITE_FILE) REQUIRE("XRT_MODULE_JSON_FILE");
        if (operations & XL6_CGEN_CONFIG_XLON_PARSE) REQUIRE("XRT_MODULE_XLON_READ");
        if (operations & XL6_CGEN_CONFIG_XLON_READ_FILE) REQUIRE("XRT_MODULE_XLON_FILE");
        if (operations & XL6_CGEN_CONFIG_XLON_STRINGIFY) { REQUIRE("XRT_MODULE_XLON_WRITE"); REQUIRE("XRT_MODULE_BUFFER"); }
        if (operations & XL6_CGEN_CONFIG_XLON_WRITE_FILE) REQUIRE("XRT_MODULE_XLON_FILE");
        if (operations & XL6_CGEN_CONFIG_JSONL_PARSE) REQUIRE("XRT_MODULE_JSONL_READ");
        if (operations & XL6_CGEN_CONFIG_JSONL_READ_FILE) REQUIRE("XRT_MODULE_JSONL_FILE");
        if (operations & XL6_CGEN_CONFIG_JSONL_STRINGIFY) { REQUIRE("XRT_MODULE_JSONL_WRITE"); REQUIRE("XRT_MODULE_BUFFER"); }
        if (operations & XL6_CGEN_CONFIG_JSONL_WRITE_FILE) REQUIRE("XRT_MODULE_JSONL_FILE");
        if (operations & XL6_CGEN_CONFIG_XLONL_PARSE) REQUIRE("XRT_MODULE_XLONL_READ");
        if (operations & XL6_CGEN_CONFIG_XLONL_READ_FILE) REQUIRE("XRT_MODULE_XLONL_FILE");
        if (operations & XL6_CGEN_CONFIG_XLONL_STRINGIFY) { REQUIRE("XRT_MODULE_XLONL_WRITE"); REQUIRE("XRT_MODULE_BUFFER"); }
        if (operations & XL6_CGEN_CONFIG_XLONL_WRITE_FILE) REQUIRE("XRT_MODULE_XLONL_FILE");
        break;
    case XL6_IR_CGEN_NATIVE_XLON:
        if (operations & (XL6_CGEN_XLON_PARSE|XL6_CGEN_XLON_VALID|XL6_CGEN_XLON_VISIT))
            REQUIRE("XRT_MODULE_XLON_READ");
        if (operations & XL6_CGEN_XLON_VALID_DEFAULT) REQUIRE("XRT_MODULE_XLON_SCAN");
        if (operations & (XL6_CGEN_XLON_STRINGIFY|XL6_CGEN_XLON_WRITER)) REQUIRE("XRT_MODULE_XLON_WRITE");
        if (operations & (XL6_CGEN_XLON_READ|XL6_CGEN_XLON_WRITE)) REQUIRE("XRT_MODULE_XLON_FILE");
        break;
    case XL6_IR_CGEN_NATIVE_PERSISTENCE:
        if (operations & XL6_IR_PERSIST_FORMAT_JSON) REQUIRE("XRT_MODULE_JSON_WRITE");
        if (operations & XL6_IR_PERSIST_FORMAT_XLON) REQUIRE("XRT_MODULE_XLON_WRITE");
        break;
    default: break;
    }
#undef REQUIRE
    return 1;
}

int xl6IrCgenVisitNativeModules(const XL6_IrModule* module, XL6_DiagList* diags,
    const XL6_IrCgenOptions* options, XL6_IrCgenNativeModuleVisitor visitor, void* context)
{
    XL6_IrCgenPlan plan;
    return visitor && xl6IrCgenPrepare(&plan,module,diags,options) &&
        xl6IrCgenVisitNativeModulesForPlan(&plan,visitor,context);
}

int xl6IrCgenVisitNativeModulesForPlan(const XL6_IrCgenPlan* plan,
    XL6_IrCgenNativeModuleVisitor visitor, void* context)
{
    if (!plan || !plan->module || !visitor) return 0;
    const XL6_IrModule* module = plan->module;
    const XL6_IrCgenOptions* options = &plan->options;
    const XL6_IrCgenNeeds needs = plan->needs;
    if ((module->exportCount != 0 || needs.needsBoundMethodRuntime || xl6IrCgenHasRawExecutionActivity(plan) ||
         (module->abi.hostExecutionAbi == XL6_IR_MODULE_HOST_EXECUTION_RESIDENT_BORROWED_ACTIVITY_V1 &&
          (module->abi.entryKind != XL6_IR_MODULE_ENTRY_NONE || (options && options->emitScriptEntry)))) &&
        (!visitor(context,"XRT_MODULE_MEMORY") || !visitor(context,"XRT_MODULE_ATOMIC") ||
         !visitor(context,"XRT_MODULE_THREAD"))) return 0;
    if ((needs.needsCOwnedPrintRuntime || module->abi.entryKind!=XL6_IR_MODULE_ENTRY_NONE ||
         (options && options->emitScriptEntry)) && !visitor(context,"XRT_MODULE_CONSOLE")) return 0;
    if ((needs.needsCOwnedPrintRuntime & ((1u << XL6_IR_PRINT_SIGNED) | (1u << XL6_IR_PRINT_UNSIGNED) |
                                         (1u << XL6_IR_PRINT_PLATFORM_INTEGER))) &&
        !visitor(context,"XRT_MODULE_NUMBER_INTEGER")) return 0;
    if (((needs.needsCOwnedPrintRuntime & (1u << XL6_IR_PRINT_BYTES)) || needs.needsCBytesTextRuntime) &&
        !visitor(context,"XRT_MODULE_CODEC_BASE64")) return 0;
    if ((needs.needsCOwnedPrintRuntime & (1u << XL6_IR_PRINT_CHAR)) &&
        !visitor(context,"XRT_MODULE_UNICODE")) return 0;
    if ((needs.needsCOwnedPrintRuntime & (1u << XL6_IR_PRINT_CURRENCY)) &&
        !visitor(context,"XRT_MODULE_CURRENCY")) return 0;
    if ((needs.needsCOwnedPrintRuntime & (1u << XL6_IR_PRINT_FLOAT)) &&
        !visitor(context,"XRT_MODULE_NUMBER_FLOAT")) return 0;
    if ((needs.needsCOwnedPrintRuntime & (1u << XL6_IR_PRINT_TIME)) &&
        !visitor(context,"XRT_MODULE_TIME_TEXT")) return 0;
    if(needs.needsDebugConsoleRuntime && !visitor(context,"XRT_MODULE_STRING_FORMAT"))return 0;
    for(size_t t=0;t<module->callTargetCount;++t)
        if(module->callTargets[t].reachability!=XL6_IR_REACHABILITY_UNREACHABLE &&
            xl6IrForeignStorageGet(module,&module->callTargets[t]) && !visitor(context,"XRT_MODULE_MEMORY"))return 0;
    for(size_t t=0;t<module->callTargetCount;++t){
        const XL6_IrCallTarget* target=&module->callTargets[t];
        if(target->reachability==XL6_IR_REACHABILITY_UNREACHABLE)continue;
        for(size_t p=0;p<target->parameterCount;++p){
            const XL6_ForeignParameterContract* row=xl6IrForeignParameterGet(module,target,p);
            if(row && row->kind==XL6_FOREIGN_PARAMETER_RETAINED_CALLBACK &&
                row->callbackResultKind==XL6_FOREIGN_CALLBACK_RESULT_OWNED_TEXT && !visitor(context,"XRT_MODULE_MEMORY"))return 0;
        }
    }
    /* Byte storage, scalar casts and type IDs use only the value core.
     * Dynamic equality calls xrtValueEqual. Preserve graph support there,
     * at external boundaries and for unrestricted global owners. Other
     * adapters and resident providers still request their own modules. */
    const bool coreBytes=needs.needsModuleOwnershipViews ? xl6IrCgenPrivateByteOwners(plan) :
        needs.needsBytesRuntime && !needs.needsXValueCompareRuntime && xl6IrCgenPrivateExecution(module,options);
#define XL6_IR_CGEN_NEED(Type, Field, Group) \
    if (needs.Field && !xl6IrCgenVisitNativeGroup(XL6_IR_CGEN_NATIVE_##Group, \
            (uint64_t)needs.Field,needs.privateReadyPayloads,coreBytes,visitor,context)) return 0;
#include "src/cgen/xl6_ir_cgen_needs.inc"
#undef XL6_IR_CGEN_NEED
    if(needs.needsCOwnedRuntime && !visitor(context,"XRT_MODULE_ATOMIC"))return 0;
    if ((needs.needsPersistenceRestoreFormats & XL6_IR_PERSIST_FORMAT_JSON) &&
        !visitor(context,"XRT_MODULE_JSON_READ")) return 0;
    if ((needs.needsPersistenceRestoreFormats & XL6_IR_PERSIST_FORMAT_XLON) &&
        !visitor(context,"XRT_MODULE_XLON_READ")) return 0;
    if ((needs.needsPersistenceFileFormats & XL6_IR_PERSIST_FORMAT_JSON) &&
        !visitor(context,"XRT_MODULE_JSON_FILE")) return 0;
    if (needs.needsLocalFileReadSpan &&
        !visitor(context, xl6IrRuntimeFsBridgeModule(XL6_IR_RUNTIME_BRIDGE_FS_WHOLE_READ))) return 0;
    if ((needs.needsLocalFileHandleReadSpan || needs.needsLocalFileHandleWriteSpan) &&
        !visitor(context, "XRT_MODULE_FILE")) return 0;
    if (needs.needsLocalFileWriteSpan &&
        !visitor(context, xl6IrRuntimeFsBridgeModule(XL6_IR_RUNTIME_BRIDGE_FS_WHOLE_WRITE))) return 0;
    if (needs.needsLocalIoReadFileSpan &&
        (!visitor(context, "XRT_MODULE_IO_FILE") ||
         !visitor(context, "XRT_MODULE_IO_BUFFER") ||
         !visitor(context, "XRT_MODULE_BUFFER"))) return 0;
    if ((needs.needsLocalReaderSnapshot || needs.needsLocalBufferWriter) &&
        (!visitor(context, "XRT_MODULE_IO_BUFFER") || !visitor(context, "XRT_MODULE_BUFFER"))) return 0;
    if ((needs.needsLocalDirListCount || needs.needsLocalDirGlobCount ||
         needs.needsLocalDirRecordsCount || needs.needsLocalDirMatchingRecordsCount) &&
        !visitor(context, xl6IrRuntimeFsBridgeModule(XL6_IR_RUNTIME_BRIDGE_FS_DIR_LIST))) return 0;
    if ((needs.needsLocalDirListCount || needs.needsLocalDirGlobCount) &&
        !visitor(context, "XRT_MODULE_UNICODE")) return 0;
    if ((needs.needsLocalDirGlobCount || needs.needsLocalDirMatchingRecordsCount) &&
        !visitor(context, "XRT_MODULE_STRING_GLOB")) return 0;
    if (needs.needsLocalDirRootsCount &&
        !visitor(context, xl6IrRuntimeFsBridgeModule(XL6_IR_RUNTIME_BRIDGE_FS_DIR_ROOTS))) return 0;
    if ((needs.localDateTimeModules & XL6_IR_LOCAL_DATETIME_CORE) && !visitor(context, "XRT_MODULE_TIME")) return 0;
    if ((needs.localDateTimeModules & XL6_IR_LOCAL_DATETIME_LOCAL) && !visitor(context, "XRT_MODULE_TIME_LOCAL")) return 0;
    if ((needs.localDateTimeModules & XL6_IR_LOCAL_DATETIME_TEXT) &&
        (!visitor(context, "XRT_MODULE_TIME_TEXT") || !visitor(context, "XRT_MODULE_UNICODE_TEXT"))) return 0;
    if (needs.needsLocalNetAddress && !visitor(context, "XRT_MODULE_NET")) return 0;
    if (needs.needsLocalNetAddressListAt && !visitor(context, "XRT_MODULE_NET_DNS")) return 0;
    if (needs.needsLocalNetAddressLookup && !visitor(context, "XRT_MODULE_NET_INTERFACE")) return 0;
    if (needs.needsLocalXid && !visitor(context, "XRT_MODULE_XID")) return 0;
    if (((needs.localHashModules & XL6_IR_LOCAL_HASH32) && !visitor(context, "XRT_MODULE_HASH32")) ||
        ((needs.localHashModules & XL6_IR_LOCAL_HASH64) && !visitor(context, "XRT_MODULE_HASH64")) ||
        ((needs.localHashModules & XL6_IR_LOCAL_SIPHASH) && !visitor(context, "XRT_MODULE_HASH_KEYED"))) return 0;
    if (needs.needsLocalRegexSearch && !visitor(context, "XRT_MODULE_REGEX_MATCH")) return 0;
    const uint32_t digests = needs.localDigestOperations | needs.localDigestSnapshots;
    if (needs.localDigestSnapshots && !visitor(context, "XRT_MODULE_THREAD")) return 0;
    if (digests) for (size_t i = 0; i < XL6_IR_LOCAL_DIGEST_COUNT; ++i) {
        const XL6_IrLocalDigest* digest = xl6IrLocalDigestGet(i);
        if ((digests & digest->bit) && !visitor(context, digest->nativeModule)) return 0;
    }
    if (needs.localBinaryOutputOperations) for (size_t i = 0; i < XL6_IR_LOCAL_BINARY_OUTPUT_COUNT; ++i) {
        const XL6_IrLocalBinaryOutput* output = xl6IrLocalBinaryOutputGet(i);
        if ((needs.localBinaryOutputOperations & output->bit) && !visitor(context, output->nativeModule)) return 0;
    }
    if ((needs.needsPersistenceFileFormats & XL6_IR_PERSIST_FORMAT_XLON) &&
        !visitor(context,"XRT_MODULE_XLON_FILE")) return 0;
    for (size_t i = 0; i < module->instructionCount; ++i) {
        const XL6_IrInstruction* instruction = &module->instructions[i];
        const XL6_IrPersistenceInvocationContract* configured =
            instruction->kind == XL6_IR_INSTR_RUNTIME_CALL
                ? xl6IrPersistenceInvocationRuntime(instruction->runtimeOp) : NULL;
        if (configured != NULL && xl6IrCgenInstructionIsReachable(module, i) &&
            (!visitor(context, configured->nativeModule) ||
                (configured->action == XL6_IR_PERSISTENCE_INVOKE_ENCODE &&
                    !visitor(context, "XRT_MODULE_BUFFER")))) return 0;
    }
    return 1;
}

static int xl6IrCgenVisitSlotProviders(XL6_IrNativeSlotAbi slot,int projection,
    XL6_IrCgenNativeModuleVisitor visitor,void* context)
{
    switch (slot) {
#define XL6_NATIVE_VALUE_PROFILE(Tag,Name,Abi,CName,Header,Result,Copy,Drop,Eq,Box,Project,Release,Type,Converter,Sequence,Profile,ValueId,...) \
    case XL6_IR_NATIVE_SLOT_##Tag: return visitor(context,#Type) && (!projection || visitor(context,#Converter));
#include "src/type/xl6_native_value_profiles.inc"
#undef XL6_NATIVE_VALUE_PROFILE
#define XL6_IR_CGEN_SLOT_PROVIDER(Slot,Type,Converter) \
    case XL6_IR_NATIVE_SLOT_##Slot: return visitor(context,#Type) && (!projection || visitor(context,#Converter));
#include "src/cgen/xl6_ir_cgen_slot_providers.inc"
#undef XL6_IR_CGEN_SLOT_PROVIDER
    default: return 1; /* Builtin XRT descriptors need no private provider. */
    }
}

static int xl6IrCgenVisitSequenceFactorySymbols(const XL6_IrModule* module,XL6_IrTypeId id,
    XL6_IrCgenNativeModuleVisitor visitor,void* context,size_t depth,bool projectArrays)
{
    const XL6_IrType* type=xl6IrTypeGet(&module->types,id);
    if (!type || depth>64 ||
        !xl6IrSequenceConstructionRecipe(module,id,type->sequenceLayout.role,NULL)) return 0;
    /* Match the verified seed renderer: projected Array witnesses need their
     * physical converter, while retained references and ordinary construction
     * do not. Nested sequences inherit this policy; tree/queue schemas do not. */
    bool converter=projectArrays && type->sequenceLayout.role==XL6_IR_SEQUENCE_ROLE_ARRAY &&
        type->sequenceLayout.transferAbi!=XL6_IR_RUNTIME_RESOURCE_PAYLOAD_XVALUE_RETAIN;
    if (!xl6IrCgenVisitSlotProviders(type->sequenceLayout.slotAbi,converter,visitor,context)) return 0;
    const char* factory=NULL;
    switch (type->sequenceLayout.abi) {
    case XL6_IR_SEQUENCE_LAYOUT_UNION_VALUE_V1: factory="xl6SequenceUnionCreateV1"; break;
    case XL6_IR_SEQUENCE_LAYOUT_NATIVE_VALUE_V1:
        {
            const XL6_IrNativeValuePlan* native=xl6IrNativeValuePlanForType(
                xl6IrTypeGet(&module->types,type->sequenceLayout.elementType));
            if (!native) return 0;
            factory=native->sequenceSymbol;
        }
        break;
    case XL6_IR_SEQUENCE_LAYOUT_DYNAMIC_VALUE:
    case XL6_IR_SEQUENCE_LAYOUT_REFERENCE_V2: factory="xl6SequenceReferenceCreateV1"; break;
    case XL6_IR_SEQUENCE_LAYOUT_PRIMITIVE_V2: factory="xl6SequencePrimitiveCreateV1"; break;
    case XL6_IR_SEQUENCE_LAYOUT_NOMINAL_V2: factory="xl6SequenceNominalCreateV1"; break;
    case XL6_IR_SEQUENCE_LAYOUT_C_SCALAR_V1: factory="xl6SequenceCScalarCreateV1"; break;
    case XL6_IR_SEQUENCE_LAYOUT_NULLABLE_C_SCALAR_V1: factory="xl6SequenceNullableCScalarCreateV1"; break;
    case XL6_IR_SEQUENCE_LAYOUT_NUMERIC_ENUM_V1: factory="xl6SequenceNumericEnumCreateV1"; break;
    case XL6_IR_SEQUENCE_LAYOUT_ERROR_REFERENCE_V1: factory="xl6SequenceErrorCreateV1"; break;
    case XL6_IR_SEQUENCE_LAYOUT_CALLABLE_REFERENCE_V1: factory="xl6SequenceCallableCreateV1"; break;
    case XL6_IR_SEQUENCE_LAYOUT_FUTURE_REFERENCE_V1: factory="xl6SequenceFutureCreateV1"; break;
    case XL6_IR_SEQUENCE_LAYOUT_SEMAPHORE_REFERENCE_V1: factory="xl6SequenceSemCreateV1"; break;
    case XL6_IR_SEQUENCE_LAYOUT_THREAD_REFERENCE_V1: factory="xl6SequenceThreadCreateV1"; break;
    case XL6_IR_SEQUENCE_LAYOUT_MUTEX_REFERENCE_V1:
    case XL6_IR_SEQUENCE_LAYOUT_COND_REFERENCE_V1:
    case XL6_IR_SEQUENCE_LAYOUT_RWLOCK_REFERENCE_V1: factory="xl6SequenceSyncCreateV1"; break;
    case XL6_IR_SEQUENCE_LAYOUT_SEQUENCE_REFERENCE_V1:
        factory="xl6SequenceNestedCreateTakeV2";
        if (!xl6IrCgenVisitSequenceFactorySymbols(module,type->sequenceLayout.baseElementType,visitor,context,depth+1,projectArrays)) return 0;
        break;
    case XL6_IR_SEQUENCE_LAYOUT_LIST_REFERENCE_V1:
    case XL6_IR_SEQUENCE_LAYOUT_SET_REFERENCE_V1:
    case XL6_IR_SEQUENCE_LAYOUT_DICT_REFERENCE_V1: {
        XL6_IrValueCollectionRecipe child={0};
        XL6_IrCollectionAbi family=xl6IrCgenValueCollectionFamily(type->sequenceLayout.abi);
        const XL6_IrCgenValueCollectionTarget* target=xl6IrCgenValueCollectionTarget(family);
        if (!target || !xl6IrValueCollectionConstructionRecipe(module,type->sequenceLayout.baseElementType,&child) ||
            child.family!=family ||
            !visitor(context,target->create) ||
            !visitor(context,target->project) ||
            !visitor(context,"xl6ArrayProjectionTakeV1") ||
            !xl6IrCgenVisitSequenceFactorySymbols(module,child.valueSchemaType,visitor,context,depth+1,true)) return 0;
        factory=target->schema;
        break;
    }
    case XL6_IR_SEQUENCE_LAYOUT_TREE_REFERENCE_V1: {
        XL6_IrTypeId key=0,value=0;
        factory="xl6SequenceTreeCreateTakeV1";
        if (!xl6IrAvlConstructionRecipe(module,type->sequenceLayout.baseElementType,&key,&value,NULL,NULL) ||
            !xl6IrCgenVisitSequenceFactorySymbols(module,key,visitor,context,depth+1,false) ||
            !xl6IrCgenVisitSequenceFactorySymbols(module,value,visitor,context,depth+1,false)) return 0;
        break;
    }
    case XL6_IR_SEQUENCE_LAYOUT_QUEUE_REFERENCE_V1: {
        XL6_IrTypeId schema=0; XL6_IrRuntimeResourceAbi family=XL6_IR_RUNTIME_RESOURCE_NONE;
        if (!xl6IrConcurrentQueueConstructionRecipe(module,type->sequenceLayout.baseElementType,&family,&schema,NULL) ||
            !xl6IrCgenVisitSequenceFactorySymbols(module,schema,visitor,context,depth+1,false)) return 0;
        factory=xl6IrCgenConcurrentQueueAdmissionFactory(family);
        if (!factory) return 0;
        break;
    }
    case XL6_IR_SEQUENCE_LAYOUT_CHANNEL_REFERENCE_V1:
    case XL6_IR_SEQUENCE_LAYOUT_SLOT_MAP_REFERENCE_V1: {
        const XL6_IrType* resource=xl6IrTypeGet(&module->types,type->sequenceLayout.baseElementType);
        bool channel=type->sequenceLayout.abi==XL6_IR_SEQUENCE_LAYOUT_CHANNEL_REFERENCE_V1;
        XL6_IrTypeId schema=resource ? (channel ? resource->messageSchemaType : resource->collectionValueSchemaType) : XL6_IR_TYPE_INVALID;
        if(!schema || !xl6IrCgenVisitSequenceFactorySymbols(module,schema,visitor,context,depth+1,false))return 0;
        factory=channel ? "xl6SequenceChannelCreateTakeV1" : "xl6SequenceSlotMapCreateTakeV1";
        break;
    }
    default: return 0;
    }
    return visitor(context,factory);
}

static int xl6IrCgenVisitNativeValueDrops(const XL6_IrModule* module,XL6_IrTypeId id,
    XL6_IrCgenNativeModuleVisitor visitor,void* context)
{
    const XL6_IrType* type=xl6IrTypeGet(&module->types,id);
    if (!type) return id==XL6_IR_TYPE_INVALID;
    const XL6_IrNativeValuePlan* plan=xl6IrNativeValuePlanForType(type);
    if (plan) return visitor(context,plan->dropSymbol);
    if (type->cAbi!=XL6_IR_C_ABI_PRODUCT) return 1;
    /* Products form a DAG, not a tree. Visit each type once: repeated child
     * products must not cause exponential work or recurse on the C stack. */
    unsigned char* seen=xrtCalloc(module->types.count,1);
    XL6_IrTypeId* pending=xrtCalloc(module->types.count,sizeof(*pending));
    bool ok=seen && pending; size_t count=0;
    if (ok) { pending[count++]=id; seen[id-1]=1; }
    for (size_t at=0;ok && at<count;++at) {
        type=xl6IrTypeGet(&module->types,pending[at]);
        plan=xl6IrNativeValuePlanForType(type);
        if (plan) { ok=visitor(context,plan->dropSymbol)!=0; continue; }
        if (type->cAbi!=XL6_IR_C_ABI_PRODUCT) continue;
        if (type->paramCount && !type->params) { ok=false; break; }
        for (size_t i=0;i<type->paramCount;++i) {
            XL6_IrTypeId child=type->params[i];
            if (!child || child>module->types.count) { ok=false; break; }
            if (!seen[child-1]) { seen[child-1]=1; pending[count++]=child; }
        }
    }
    xrtFree(pending); xrtFree(seen); return ok;
}

static int xl6IrCgenVisitOptionsSymbols(XL6_IrCgenNativeModuleVisitor visitor,void* context)
{
    return visitor(context,"xl6DictErasedProbeV1") && visitor(context,"xl6DictErasedReadV1") &&
        visitor(context,"xl6DictErasedVisitKeysV1") && visitor(context,"xl6DictValueFinishReadV1");
}

int xl6IrCgenVisitResidentSymbols(const XL6_IrModule* module, XL6_DiagList* diags,
    const XL6_IrCgenOptions* options, XL6_IrCgenNativeModuleVisitor visitor, void* context)
{
    XL6_IrCgenPlan plan;
    return visitor && xl6IrCgenPrepare(&plan,module,diags,options) &&
        xl6IrCgenVisitResidentSymbolsForPlan(&plan,visitor,context);
}
