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

static bool xl6IrCgenStackArrayOperation(const XL6_IrInstruction* instruction)
{
    if (instruction->kind!=XL6_IR_INSTR_RUNTIME_CALL) return false;
    switch (instruction->runtimeOp) {
    case XL6_IR_RUNTIME_ARRAY_CREATE:
    case XL6_IR_RUNTIME_XVALUE_I64:
    case XL6_IR_RUNTIME_XVALUE_ARRAY_APPEND_NEW:
    case XL6_IR_RUNTIME_XVALUE_CLONE:
    case XL6_IR_RUNTIME_XVALUE_COUNT:
    case XL6_IR_RUNTIME_XVALUE_ARRAY_AT_I64_INTEGER: return true;
    default: return false;
    }
}

int xl6IrCgenVisitResidentSymbolsForPlan(const XL6_IrCgenPlan* plan,
    XL6_IrCgenNativeModuleVisitor visitor, void* context)
{
    if (!plan || !plan->module || !visitor) return 0;
    const XL6_IrModule* module = plan->module;
    const XL6_IrCgenOptions* options = &plan->options;
    const XL6_IrCgenNeeds needs = plan->needs;
    bool nativeArray=false,arrayAppend=false,arraySet=false;
    if (needs.needsXValueCompareRuntime && xl6IrCgenNeedsContainerEquality(module,options) &&
        !visitor(context,"xl6ValueEqualV1")) return 0;
    if (xl6IrCgenNeedsTccRuntime(module) &&
        !visitor(context,"xl6ArrayInputAcquireBoundedV1")) return 0;
    if (needs.needsLocalReader && !visitor(context, "xl6_xrt_io_reader_destroy")) return 0;
    if (needs.needsLocalLines && !visitor(context, "xl6_xrt_io_lines_destroy")) return 0;
    if (needs.needsLocalRegex && !visitor(context, "xl6RegexDestroyV1")) return 0;
    if (needs.needsLocalPattern && !visitor(context, "xl6PatternDestroyV1")) return 0;
    if (needs.needsLocalPatternOptions && !visitor(context, "xl6PatternOptionsDestroyV1")) return 0;
    if (needs.needsLocalBuffer && !visitor(context, "xl6BufferDestroyV1")) return 0;
    if (needs.needsLocalUtf8Validator && !visitor(context, "xl6UnicodeValidatorDestroyV1")) return 0;
    if (needs.needsLocalWriter && !visitor(context, "xl6_xrt_io_writer_destroy")) return 0;
    if (needs.needsNominalIdentityRuntime && !visitor(context,"xl6ValueAdmitsNominalV1")) return 0;
    if ((xl6IrCgenDynamicArgumentAdmissionNeeds(module)&1u) &&
        !visitor(context,"xl6ValueAdmitsV1")) return 0;
    for(size_t t=0;t<module->callTargetCount;++t)
        if(module->callTargets[t].reachability!=XL6_IR_REACHABILITY_UNREACHABLE &&
            module->callTargets[t].runtimeBridge==XL6_IR_RUNTIME_BRIDGE_FS_PATH_BUILD &&
            !visitor(context,"xl6_xrt_fs_path_build"))return 0;
    if(needs.needsNativeFuturePayloadRuntime && !visitor(context,"xl6NativeFuturePayloadRuntimeV1Get"))return 0;
    for(size_t i=0;i<module->storageCount;++i){
        const XL6_IrStorage* storage=&module->storages[i];
        if(storage->kind!=XL6_IR_STORAGE_GLOBAL || storage->moduleTraceAbi!=XL6_IR_FRAME_TRACE_NATIVE_GRAPH)continue;
        const XL6_IrNativeValuePlan* native=xl6IrOwnedTransferPlanForType(xl6IrTypeGet(&module->types,storage->type));
        if(!native || !visitor(context,native->captureProfileSymbol) || !visitor(context,"xl6NativeGraphCaptureProfileV1Get"))return 0;
    }
    if(xl6IrCgenHasNativeGraph(module)){
        if(needs.needsNativeFuturePayloadRuntime && !visitor(context,"xl6NativeGraphFuturePayloadRuntimeV1Get"))return 0;
        if((needs.needsAsyncMachineRuntime || needs.needsAsyncTaskRuntime) && !visitor(context,"xl6ContinuationFrameAllocateGraphV1"))return 0;
        if(needs.needsGeneratorRuntime && (!visitor(context,"xl6GeneratorFrameAllocateGraphV1") || !visitor(context,"xl6GeneratorCreateGraphV1")))return 0;
        if(needs.needsAsyncTaskRuntime && !visitor(context,"xl6TaskFrameAllocateGraphV1"))return 0;
        if(needs.needsFutureContinuationRuntime && !visitor(context,"xl6CallbackFrameAllocateGraphV1"))return 0;
    }
    for(size_t t=0;t<module->callTargetCount;++t) {
        const XL6_IrCallTarget* target=&module->callTargets[t];
        if(target->reachability==XL6_IR_REACHABILITY_UNREACHABLE)continue;
        if(options && options->staticNativeReadLoops) {
            const XL6_IrNode* declaration=xl6IrNodeGet(module,target->declaration);
            if(declaration && xl6ForeignCallIsLocalDrop(&declaration->foreignCall) &&
                !visitor(context,"xl6ErrorScopeCompleteLeafCleanupV1"))return 0;
            if(declaration && xl6ForeignValueOutputIsStatusRead(declaration->foreignCall.valueOutput) &&
                !visitor(context,"xl6ForeignViewReadLoopQueuesV1"))return 0;
            if(declaration && (xl6ForeignValueOutputIsStatusLeaf(declaration->foreignCall.valueOutput) ||
                declaration->foreignCall.borrowedViewResult==XL6_FOREIGN_VIEW_RESULT_LOCAL_STATUS_LEAF) &&
                (!visitor(context,"xl6ForeignViewReadLoopPendingV2") ||
                 !visitor(context,"xl6ForeignViewReadLoopFinishV2") ||
                 !visitor(context,"xl6ForeignViewReadLoopQueuesV1")))return 0;
        }
        for(size_t s=0;s<module->foreignCallbackSpanCount;++s){
            const XL6_ForeignCallbackSpanContract* span=&module->foreignCallbackSpans[s];
            if(span->declaration==target->declaration && span->regionObserver.function[0] &&
                !visitor(context,"xl6ForeignStatusFailureV1"))return 0;
        }
        for(size_t p=0;p<module->foreignDataSnapshotCount;++p){
            const XL6_ForeignDataSnapshotContract* row=&module->foreignDataSnapshots[p];
            if(row->declaration==target->declaration && (!visitor(context,"xl6PersistenceSnapshotNativeV1") ||
                !xl6IrCgenVisitValueGraphProviders(xl6IrValueGraphProvidersForType(module,row->logicalType),1,visitor,context)))return 0;
        }
        for(size_t g=0;g<module->foreignArrayGroupCount;++g)if(module->foreignArrayGroups[g].declaration==target->declaration){
            if(!visitor(context,"xl6SequenceReadPinBeginV1") || !visitor(context,"xl6SequenceReadPinEndV1") ||
                !visitor(context,"xl6SequenceReadPinSlotV1"))return 0;
            for(size_t c=0;c<module->foreignArrayGroups[g].arrayCount;++c){XL6_ForeignArrayInputContract column;
                if(!xl6IrForeignArrayColumn(module,&module->foreignArrayGroups[g],c,&column,NULL))return 0;
                if(column.kind==XL6_FOREIGN_ARRAY_ELEMENT_VIEW_RAW && (!visitor(context,"xl6ForeignViewCopyValueV1") ||
                    !visitor(context,"xl6ForeignViewDropValueV1") || !visitor(context,"xl6ForeignViewCallBeginV1") || !visitor(context,"xl6ForeignViewCallEndV1")))return 0;
            }
        }
        for(size_t p=0;p<target->parameterCount;++p) {
            if(target->parameterPhysicalAbis[p]==XL6_IR_CALL_PARAMETER_PHYSICAL_NATIVE_HANDLE_ACCESS_BORROW) {
                const XL6_IrClassField* field=xl6IrCallTargetNativeAccessField(module,target,p);
                if(!field || !visitor(context,field->nativeHandlePolicyCName) ||
                    !visitor(context,"xl6NativeHandleAccessBeginV1") || !visitor(context,"xl6NativeHandleAccessEndV1"))return 0;
            }
            if(xl6IrForeignPackCallbackMember(module,target,p,NULL,NULL) && !visitor(context,"xl6NativeCallbackGroupRuntimeV1Get"))return 0;
            if(target->parameterPhysicalAbis[p]==XL6_IR_CALL_PARAMETER_PHYSICAL_RETAINED_C_CALLBACK &&
                (!visitor(context,"xl6NativeCallbackRuntimeV1Get") || !visitor(context,"xl6NativeCallbackReportFailureV1") ||
                 !visitor(context,"xl6ForeignScopeBeginV2") || !visitor(context,"xl6ForeignScopeEndV2") || !visitor(context,"xl6ForeignScopeViewMakeV2") ||
                 !visitor(context,"xl6ForeignViewBorrowRootV1") || !visitor(context,"xl6ForeignViewBorrowChildV1") ||
                 !visitor(context,"xl6ForeignViewReleaseV1")))return 0;
            if(target->parameterPhysicalAbis[p]==XL6_IR_CALL_PARAMETER_PHYSICAL_SYNC_C_CALLBACK){
                const XL6_ForeignParameterContract* row=xl6IrForeignParameterGet(module,target,p);
                const XL6_IrType* signature=xl6IrForeignCallbackSignature(module,target,p);
                if(!row || !signature || !visitor(context,"xl6SyncCallbackBeginV1") ||
                    !visitor(context,"xl6SyncCallbackBeginDirectV1") || !visitor(context,"xl6SyncCallbackEndV1") ||
                    !visitor(context,"xl6SyncCallbackCompleteV1") || !visitor(context,"xl6SyncCallbackEnterV1") || !visitor(context,"xl6SyncCallbackLeaveV1") || !visitor(context,"xl6SyncCallbackReportV1"))return 0;
                if(row->callbackOwnerIndexPlusOne && (!visitor(context,"xl6ForeignViewCallBeginV1") || !visitor(context,"xl6ForeignViewCallEndV1")))return 0;
                for(size_t a=0;a<signature->paramCount;++a){
                    const XL6_IrType* item=xl6IrTypeGet(&module->types,signature->params[a]);
                    if(item->foreignLifetime==XL6_FOREIGN_LIFETIME_CALLBACK && (!visitor(context,"xl6ForeignScopeBeginV2") ||
                        !visitor(context,"xl6ForeignScopeEndV2") || !visitor(context,"xl6ForeignScopeViewMakeV2")))return 0;
                    if(item->foreignPolicy && (!visitor(context,"xl6ForeignViewBorrowRootV1") ||
                        !visitor(context,"xl6ForeignViewBorrowChildV1") || !visitor(context,"xl6ForeignViewReleaseV1")))return 0;
                }
            }
            if((xl6IrForeignSpanBufferField(module,target,p) || xl6IrForeignRegionBufferField(module,target,p)) &&
                (!visitor(context,"xl6BufferSpanBeginV1") || !visitor(context,"xl6BufferSpanEndV1")))return 0;
            if(xl6IrForeignViewBorrowPhysical(target->parameterPhysicalAbis[p]) &&
                (!visitor(context,"xl6ForeignViewCallBeginV1") || !visitor(context,"xl6ForeignViewCallEndV1") ||
                 !visitor(context,"xl6ForeignScopeViewGetV2")))return 0;
        }
        if(target->resultConversionAbi==XL6_IR_CALL_RESULT_CONVERSION_NATIVE_VIEW_ADMIT){
            const XL6_IrNode* declaration=xl6IrNodeGet(module,target->declaration);
            const XL6_IrType* type=xl6IrTypeGet(&module->types,target->returnType);
            int owning=declaration->foreignCall.borrowedViewResult==XL6_FOREIGN_VIEW_RESULT_OWNED_NATIVE ||
                declaration->foreignCall.borrowedViewResult==XL6_FOREIGN_VIEW_RESULT_RETAINED_NATIVE;
            const XL6_IrCallTarget* rollback=owning ? NULL:xl6IrCallTargetGet(module,declaration->foreignCall.rollbackSymbol);
            if(rollback && rollback->resultCAbi==XL6_IR_CALL_RESULT_C_ABI_INT_STATUS && !visitor(context,"xl6ForeignStatusFailureV1"))return 0;
            const char* admit=owning ? "xl6ForeignResultProbeMaterializeRootV1" : type->foreignLifetime==XL6_FOREIGN_LIFETIME_CALLBACK ?
                "xl6ForeignScopeViewDeriveV2" : declaration->foreignCall.borrowedViewResult==XL6_FOREIGN_VIEW_RESULT_EXISTING_ROOT ?
                "xl6ForeignViewFindExistingRootV1" : type->foreignLifetime==XL6_FOREIGN_LIFETIME_OWNED ?
                "xl6ForeignViewBorrowRootV1" : "xl6ForeignViewBorrowChildV1";
            if(!visitor(context,admit))return 0;
            if((declaration->foreignCall.outputIndexPlusOne || declaration->foreignCall.borrowedViewResult==XL6_FOREIGN_VIEW_RESULT_RETAINED_NATIVE) &&
                (!visitor(context,owning ? "xl6ForeignResultProbeReserveRootV1":"xl6ForeignResultProbePrepareV1") || !visitor(context,"xl6ForeignResultProbeObserveV1") ||
                 (!owning && !visitor(context,"xl6ForeignResultProbeAliveV1")) || !visitor(context,"xl6ForeignResultProbeEndV1")))return 0;
        }
        const XL6_ForeignStorageContract* storage=xl6IrForeignStorageGet(module,target);
        if(storage && (!visitor(context,"xl6ForeignResultProbeOwnRecordV1") ||
            !visitor(context,"xl6ForeignResultProbeStorageAdoptedV1") ||
            (storage->kind==XL6_FOREIGN_STORAGE_NATIVE_ADOPTION && !visitor(context,"xl6ForeignStatusFailureV1"))))return 0;
        if(xl6IrForeignRetainGet(module,target) && !visitor(context,"xl6ForeignStatusFailureV1"))return 0;
        for(size_t o=0;o<xl6IrForeignOutputCount(module,target);++o){
            const XL6_ForeignOutputViewContract* output=xl6IrForeignOutputViewGet(module,target,o);
            if(output && output->conversion==XL6_FOREIGN_OUTPUT_CONVERSION_OWNER_VIEW &&
                (!visitor(context,"xl6ForeignViewBorrowChildV1") || !visitor(context,"xl6ForeignViewReleaseV1")))return 0;
            if(!output || output->conversion!=XL6_FOREIGN_OUTPUT_CONVERSION_RETAINED_NATIVE)continue;
            if(!visitor(context,"xl6ForeignResultProbeMaterializeRootV1") ||
                !visitor(context,"xl6ForeignResultProbeReserveRootV1") || !visitor(context,"xl6ForeignResultProbeObserveV1") ||
                !visitor(context,"xl6ForeignResultProbeEndV1") || !visitor(context,"xl6ForeignViewReleaseV1") ||
                !visitor(context,"xl6ForeignStatusFailureV1"))return 0;
        }
        if((target->resultCAbi==XL6_IR_CALL_RESULT_C_ABI_INT_STATUS ||
             target->outputResultAbi==XL6_IR_CALL_OUTPUT_RESULT_INT_STATUS) && !visitor(context,"xl6ForeignStatusFailureV1"))return 0;
        const XL6_IrNode* outputDeclaration=target->outputResultAbi==XL6_IR_CALL_OUTPUT_RESULT_INT_VALUE_MIN ?
            xl6IrNodeGet(module,target->declaration):NULL;
        if((target->resultConversionAbi==XL6_IR_CALL_RESULT_CONVERSION_INTEGER_MIN ||
            (outputDeclaration && outputDeclaration->foreignCall.borrowedViewResult==XL6_FOREIGN_VIEW_RESULT_INTEGER_MIN)) &&
            !visitor(context,"xl6ForeignIntegerFailureV1"))return 0;
        if(xl6IrNativeContextIsClassCallback(target->nativeContextAbi)){
            XL6_IrNativeClassCallbackPlan plan={0};
            if(!xl6IrNativeClassCallbackPlanBuild(module,target,&plan)||
                !visitor(context,plan.argumentField->nativeHandlePolicyCName))return 0;
            if(target->nativeContextAbi==XL6_IR_CALL_NATIVE_CONTEXT_CLASS_CALLBACK_V1&&
                !visitor(context,plan.resultField->nativeHandlePolicyCName))return 0;
            continue;
        }
        if(target->nativeContextAbi==XL6_IR_CALL_NATIVE_CONTEXT_CLASS_FIELD_V1) {
            const XL6_IrClassField* field=xl6IrNativeClassContextField(module,target);
            if(!field || !visitor(context,field->nativeHandlePolicyCName))return 0;
            continue;
        }
        if(target->nativeContextAbi==XL6_IR_CALL_NATIVE_CONTEXT_CLASS_ARRAY_V1) {
            const XL6_IrClassField* field=xl6IrNativeClassArrayContextField(module,target);
            const XL6_IrType* array=xl6IrTypeGet(&module->types,target->nativeContextType);
            if(!field || !array || !visitor(context,field->nativeHandlePolicyCName) ||
                !xl6IrCgenVisitSlotProviders(array->sequenceLayout.slotAbi,0,visitor,context))return 0;
            continue;
        }
        if(target->nativeContextAbi!=XL6_IR_CALL_NATIVE_CONTEXT_CHANNEL_SCHEMA_V1)continue;
        XL6_IrTypeId schemaId=0;
        if(!xl6IrChannelConstructionRecipe(module,target->nativeContextType,&schemaId,NULL))return 0;
        const XL6_IrType* schema=xl6IrTypeGet(&module->types,schemaId);
        if(!schema || !xl6IrCgenVisitSlotProviders(schema->sequenceLayout.slotAbi,0,visitor,context))return 0;
    }
    for(size_t t=0;t<module->closureTargetCount;++t){
        const XL6_IrClosureTarget* target=&module->closureTargets[t];
        if(target->reachability==XL6_IR_REACHABILITY_UNREACHABLE)continue;
        if(xl6IrClosureEnvironmentAbi(module,target)<XL6_IR_CLOSURE_STORAGE_RESIDENT_LAYOUT_V3)continue;
        if(!visitor(context,module->abi.closureStorageAbi==XL6_IR_CLOSURE_STORAGE_RESIDENT_GRAPH_LAYOUT_V4 ?
            "xl6ClosureRuntimeV4Get" : "xl6ClosureRuntimeV3Get"))return 0;
        for(size_t c=0;c<target->captureCount;++c){
            const XL6_IrClosureCapture* capture=&module->closureCaptures[target->firstCapture+c];
            if(capture->abi!=XL6_IR_CLOSURE_CAPTURE_COPY_NATIVE_VALUE)continue;
            const XL6_IrNativeValuePlan* native=xl6IrOwnedTransferPlanForType(xl6IrTypeGet(&module->types,capture->type));
            if(!native || !visitor(context,native->captureProfileSymbol) || !visitor(context,native->copySymbol))return 0;
        }
    }
    for(size_t b=0;b<module->callbackBoundaryCount;++b) {
        const XL6_IrCallbackBoundary* boundary=&module->callbackBoundaries[b];
        if(!xl6IrCgenInstructionIsReachable(module,boundary->instruction))continue;
        for(size_t c=0;c<boundary->captureCount;++c) {
            const XL6_IrCallbackCapture* capture=&module->callbackCaptures[boundary->firstCapture+c];
            if(capture->destroyAbi!=XL6_IR_ASYNC_FRAME_DESTROY_NATIVE_VALUE)continue;
            const XL6_IrNativeValuePlan* native=xl6IrOwnedTransferPlanForType(xl6IrTypeGet(&module->types,capture->type));
            if(!native || !visitor(context,native->captureProfileSymbol) || !visitor(context,native->copySymbol))return 0;
        }
    }
    for(size_t t=0;t<module->callTargetCount;++t) {
        const XL6_IrCallTarget* target=&module->callTargets[t];
        if(target->reachability==XL6_IR_REACHABILITY_UNREACHABLE ||
            target->kind!=XL6_IR_CALL_TARGET_INTERNAL_ASYNC || !target->asyncCaptureDestroyAbis)continue;
        for(size_t p=0;p<target->parameterCount;++p) {
            if(target->asyncCaptureDestroyAbis[p]!=XL6_IR_ASYNC_FRAME_DESTROY_NATIVE_VALUE)continue;
            const XL6_IrNativeValuePlan* native=xl6IrOwnedTransferPlanForType(xl6IrTypeGet(&module->types,target->parameterTypes[p]));
            if(!native || !visitor(context,native->captureProfileSymbol) || !visitor(context,native->copySymbol))return 0;
        }
    }
    for(size_t t=0;t<module->callTargetCount;++t) {
        const XL6_IrCallTarget* target=&module->callTargets[t];
        if(target->reachability==XL6_IR_REACHABILITY_UNREACHABLE ||
            target->asyncResultAbi!=XL6_IR_ASYNC_RESULT_OWNED_NATIVE_VALUE)continue;
        const XL6_IrNativeValuePlan* native=xl6IrOwnedTransferPlanForType(xl6IrTypeGet(&module->types,target->workerReturnType));
        if(!native || !visitor(context,native->captureProfileSymbol) || !visitor(context,native->dropSymbol))return 0;
    }
    for(size_t i=0;i<module->instructionCount;++i) {
        const XL6_IrInstruction* instruction=&module->instructions[i];
        if(!xl6IrCgenInstructionIsReachable(module,i))continue;
        XL6_IrTypeId payloads[2]={
            instruction->asyncResultAbi==XL6_IR_ASYNC_RESULT_OWNED_NATIVE_VALUE ?
                (instruction->kind==XL6_IR_INSTR_AWAIT ? instruction->type : instruction->payloadType) : 0,
            instruction->sourceAsyncResultAbi==XL6_IR_ASYNC_RESULT_OWNED_NATIVE_VALUE ? instruction->sourcePayloadType : 0};
        for(size_t p=0;p<2;++p)if(payloads[p]) {
            const XL6_IrNativeValuePlan* native=xl6IrOwnedTransferPlanForType(xl6IrTypeGet(&module->types,payloads[p]));
            if(!native || !visitor(context,native->captureProfileSymbol))return 0;
        }
        if(instruction->runtimeOp==XL6_IR_RUNTIME_TASK_SPAWN_CLOSURE &&
            instruction->asyncResultAbi==XL6_IR_ASYNC_RESULT_OWNED_NATIVE_VALUE &&
            !visitor(context,"xl6TaskSubmitOwnedPolicyV1"))return 0;
    }
    for(size_t m=0;m<module->asyncMachineCount;++m){
        const XL6_IrAsyncMachine* machine=&module->asyncMachines[m];
        const XL6_IrCallTarget* target=xl6IrCallTargetGet(module,machine->targetSymbol);
        if(!target || target->reachability==XL6_IR_REACHABILITY_UNREACHABLE)continue;
        for(size_t f=0;f<machine->frameSlotCount;++f){
            const XL6_IrContinuationFrameSlot* frame=&module->asyncMachineFrameSlots[machine->firstFrameSlot+f];
            if(frame->destroyAbi==XL6_IR_ASYNC_FRAME_DESTROY_NATIVE_VALUE){
                const XL6_IrNativeValuePlan* native=xl6IrOwnedTransferPlanForType(xl6IrTypeGet(&module->types,frame->type));
                if(!native || !native->captureProfileSymbol || !visitor(context,native->captureProfileSymbol))return 0;
                if(frame->transferAbi==XL6_IR_ASYNC_FRAME_TRANSFER_COPY_NATIVE_VALUE && !visitor(context,native->copySymbol))return 0;
            }
        }
    }
    for(size_t m=0;m<module->generatorMachineCount;++m){
        const XL6_IrGeneratorMachine* machine=&module->generatorMachines[m];
        const XL6_IrCallTarget* target=xl6IrCallTargetGet(module,machine->targetSymbol);
        if(!target || target->reachability==XL6_IR_REACHABILITY_UNREACHABLE)continue;
        if(machine->yieldAbi==XL6_IR_GENERATOR_YIELD_MOVE_NATIVE_VALUE){
            const XL6_IrNativeValuePlan* native=xl6IrOwnedTransferPlanForType(xl6IrTypeGet(&module->types,machine->itemType));
            if(!native || !native->captureProfileSymbol || !visitor(context,native->captureProfileSymbol) ||
                !visitor(context,native->dropSymbol))return 0;
        }
        for(size_t f=0;f<machine->frameSlotCount;++f){
            const XL6_IrContinuationFrameSlot* frame=&module->generatorFrameSlots[machine->firstFrameSlot+f];
            if(frame->destroyAbi==XL6_IR_ASYNC_FRAME_DESTROY_NATIVE_VALUE){
                const XL6_IrNativeValuePlan* native=xl6IrOwnedTransferPlanForType(xl6IrTypeGet(&module->types,frame->type));
                if(!native || !native->captureProfileSymbol || !visitor(context,native->captureProfileSymbol))return 0;
                if(frame->transferAbi==XL6_IR_ASYNC_FRAME_TRANSFER_COPY_NATIVE_VALUE && !visitor(context,native->copySymbol))return 0;
            }
        }
    }
    if(needs.needsClosureRuntime && xl6IrCgenHasPointActionSignature(module) &&
       !visitor(context,"xl6ClosureBoxPointActionV1"))return 0;
    if((needs.namedValueOperations&1u) && !visitor(context,"xl6ValueNameReadCopyV1")) return 0;
    if((needs.namedValueOperations&2u) && !visitor(context,"xl6ValueNameSetTakeV1")) return 0;
    if ((needs.structuredOptionsBridgeOperations & ~XL6_CGEN_CONFIG_JSON_QUOTE_DEFAULT) &&
        !xl6IrCgenVisitOptionsSymbols(visitor,context)) return 0;
    if ((xl6IrCgenHasRawExecutionActivity(plan) ||
         (module->abi.hostExecutionAbi == XL6_IR_MODULE_HOST_EXECUTION_RESIDENT_BORROWED_ACTIVITY_V1 &&
          (module->abi.entryKind != XL6_IR_MODULE_ENTRY_NONE || (options && options->emitScriptEntry)))) &&
        (!visitor(context,"xl6CodeActivityEnterV1") || !visitor(context,"xl6CodeActivityLeaveV1"))) return 0;
    if (module->exportCount != 0 &&
        (!visitor(context,"xl6CodeLeaseAcquireScoped") || !visitor(context,"xl6CodeLeaseRelease") ||
         !visitor(context,"xl6CodeScopeEnter") || !visitor(context,"xl6CodeScopeLeave"))) return 0;
    if (needs.needsBoundMethodRuntime &&
        (!visitor(context,"xl6ClosureRuntimeV1Get") || !visitor(context,"xl6ClosureRuntimeV2Get") ||
         !visitor(context,"xl6ClosureBoxErasedV1"))) return 0;
    if(module->abi.entryArgumentAbi == XL6_IR_C_ABI_RUNTIME_XVALUE_PTR &&
        (!visitor(context,"xl6ArrayEntryAcquireV1") ||
         (options && options->emitMainWrapper && !visitor(context,"xl6ArrayOsArgvCreateV1")))) return 0;
    /* All Error text operations share one resident immutable-error provider.
     * This is a verified emission need, not a scan of generated C tokens. */
    for(size_t i=0;i<module->instructionCount;++i)
        if(xl6IrCgenReleaseHasSuspendedError(module,&module->instructions[i])){
            if(!visitor(context,"xl6ErrorScopeNoteCleanupV1"))return 0;
            break;
        }
    if (needs.needsErrorRuntime &&
        (!visitor(context,"xl6ErrorCreateV1") || !visitor(context,"xl6ErrorCreateAtV1") ||
         !visitor(context,"xl6ErrorAttachSourceV1"))) return 0;
    if (needs.needsXValueDynamicCollectionRuntime && !visitor(context,"xl6DynamicCollectionCallTakeV1")) return 0;
    for (size_t i=0;i<module->persistenceProjectSchemaCount;++i)
        if (module->persistenceProjectSchemas[i].dynamicDestroySymbol &&
            !visitor(context,"xl6PersistenceProjectOpenV1")) return 0;
    /* Restore plans produce admitted Sequence owners without an explicit
     * ARRAY_IMPORT instruction. Their declared resident dependency belongs
     * here, not in a fallback scan of emitted C or a force-link-all workaround. */
    for (size_t i=0;i<module->types.count;++i)
        if (module->types.items[i].persistenceRestoreCarrierAbi == XL6_IR_COLLECTION_CARRIER_SEQUENCE_V1 &&
            (xl6IrCgenPersistenceTypeUsed(module, (XL6_IrTypeId)(i + 1), XL6_IR_PERSIST_FORMAT_JSON, 1) ||
             xl6IrCgenPersistenceTypeUsed(module, (XL6_IrTypeId)(i + 1), XL6_IR_PERSIST_FORMAT_XLON, 1)) &&
            (!visitor(context,"xl6ArrayProjectionTakeV1") || !visitor(context,"xl6ArrayImportTakeV1"))) return 0;
    for (size_t r=0;r<module->persistenceRestoreRootCount;++r) {
        const XL6_IrPersistenceRestoreRoot* root=&module->persistenceRestoreRoots[r];
        if (root->pending) {
            if (!visitor(context,"xl6SerializeRestoreReadFinishTakeV1")) return 0;
            continue;
        }
        if (!visitor(context,"xl6PersistenceRestoreParsedTakeV1") ||
            !visitor(context,xl6IrCgenRestoreObjectProviderSymbol(module,root))) return 0;
        if ((root->ownershipGraphProviders&1u) && !visitor(context,"xl6ListOwnershipAdapterV1")) return 0;
        if ((root->ownershipGraphProviders&2u) && !visitor(context,"xl6SetOwnershipAdapterV1")) return 0;
        if ((root->ownershipGraphProviders&4u) && !visitor(context,"xl6DictOwnershipAdapterV1")) return 0;
        for (size_t n=0;n<root->nodeCount;++n) {
            const XL6_IrPersistenceRestoreNode* node=&module->persistenceRestoreNodes[root->firstNode+n];
            if (node->openClassLayout!=SIZE_MAX) {
                if (!visitor(context,"xl6RestoreOpenProviderV1")) return 0;
                const char* isolation=xl6IrCgenRestoreIsolationSymbol(module,
                    module->classLayouts[node->openClassLayout].type,node->openIsolationAbi);
                if (isolation && !visitor(context,isolation)) return 0;
                if (!xl6IrCgenVisitValueGraphProviders(node->openIsolationGraphProviders,0,visitor,context)) return 0;
            }
            if (node->abi==XL6_IR_RESTORE_NODE_ARRAY &&
                (!visitor(context,"xl6ArrayProjectionTakeV1") ||
                 !xl6IrCgenVisitSequenceFactorySymbols(module,node->payloadType,visitor,context,0,true))) return 0;
            if (node->abi==XL6_IR_RESTORE_NODE_LIST || node->abi==XL6_IR_RESTORE_NODE_SET ||
                node->abi==XL6_IR_RESTORE_NODE_DICT) {
                XL6_IrValueCollectionRecipe recipe={0};
                if (!xl6IrValueCollectionConstructionRecipe(module,node->payloadType,&recipe)) return 0;
                const XL6_IrCgenValueCollectionTarget* target=xl6IrCgenValueCollectionTarget(recipe.family);
                if (!target) return 0;
                if (!visitor(context,target->create) || !visitor(context,target->project) ||
                    !visitor(context,"xl6ArrayProjectionTakeV1") ||
                    !visitor(context,target->importProvider) ||
                    !xl6IrCgenVisitSequenceFactorySymbols(module,recipe.valueSchemaType,visitor,context,0,true)) return 0;
            }
            const char* isolation=xl6IrCgenRestoreIsolationSymbol(module,node->payloadType,node->isolationAbi);
            if (isolation && !visitor(context,isolation)) return 0;
            if (!xl6IrCgenVisitValueGraphProviders(node->isolationGraphProviders,0,visitor,context)) return 0;
        }
    }
    for (size_t i=0;i<module->types.count;++i) {
        XL6_IrCollectionCarrierAbi carrier=module->types.items[i].persistenceRestoreCarrierAbi;
        if ((carrier!=XL6_IR_COLLECTION_CARRIER_LIST_V1 && carrier!=XL6_IR_COLLECTION_CARRIER_SET_V1 &&
             carrier!=XL6_IR_COLLECTION_CARRIER_DICT_V1) ||
            (!xl6IrCgenPersistenceTypeUsed(module,(XL6_IrTypeId)(i+1),XL6_IR_PERSIST_FORMAT_JSON,1) &&
             !xl6IrCgenPersistenceTypeUsed(module,(XL6_IrTypeId)(i+1),XL6_IR_PERSIST_FORMAT_XLON,1))) continue;
        XL6_IrValueCollectionRecipe recipe={0};
        if (!xl6IrValueCollectionConstructionRecipe(module,(XL6_IrTypeId)(i+1),&recipe)) return 0;
        const XL6_IrCgenValueCollectionTarget* target=xl6IrCgenValueCollectionTarget(recipe.family);
        if (!target || !visitor(context,target->importProvider) ||
            !visitor(context,target->create) || !visitor(context,target->project) ||
            !visitor(context,"xl6ArrayProjectionTakeV1") ||
            !visitor(context,"xl6CollectionImportChainSourceTakeV1") ||
            !xl6IrCgenVisitSequenceFactorySymbols(module,recipe.valueSchemaType,visitor,context,0,true)) return 0;
    }
    if ((needs.needsCOwnedPrintRuntime & (1u << XL6_IR_PRINT_VALUE)) &&
        !visitor(context,"xl6ValueTextNativeV1")) return 0;
    for (size_t i=0;i<module->instructionCount;++i) {
        if (!xl6IrCgenInstructionIsReachable(module,i)) continue;
        const XL6_IrInstruction* instruction=&module->instructions[i];
        if (options->arrayScope && xl6IrCgenStackArrayOperation(instruction)) continue;
        if (xl6IrRuntimeOpIsLocalOwner(instruction->runtimeOp)) {
            XL6_IrLocalStreamCall call;
            if (!xl6IrLocalStreamInstructionCompatible(module, instruction, &call)) return 0;
            if (instruction->runtimeOp == XL6_IR_RUNTIME_LOCAL_LINES_NEXT &&
                !visitor(context, "xl6_xrt_io_lines_ending")) return 0;
            if (xl6IrLocalDigestKind(call.ownerKind) && xl6IrRuntimeOpIsLocalOwnerCreate(instruction->runtimeOp) &&
                !visitor(context, xl6IrLocalDigestStream(call.ownerKind)->destroy)) return 0;
            if (call.site && !call.crc32 && !xl6IrLocalDigestKind(call.ownerKind) &&
                (!call.digestBuffer || instruction->runtimeOp == XL6_IR_RUNTIME_LOCAL_STREAM_READ_SPAN) &&
                call.ownerArguments[xl6IrLocalBufferArgumentOperand(&call)].kind == XL6_IR_TYPE_LOCAL_BUFFER &&
                !visitor(context, "xl6BufferHandleV1")) return 0;
            if (call.hash.symbol || call.ownerKind == XL6_IR_TYPE_LOCAL_SIPHASHER) {
                if ((call.hash.symbol || call.failure) && !visitor(context, "xl6ErrorCreateV1")) return 0;
            } else if (call.ownerKind == XL6_IR_TYPE_LOCAL_XID_OPTIONAL) {
                if (!visitor(context, "xl6ErrorKindNameV1")) return 0;
            } else if (call.dateTime) {
                if ((call.dateTime->result == XL6_IR_LOCAL_DATETIME_FORMAT ||
                     call.dateTime->result == XL6_IR_LOCAL_DATETIME_FROM_LOCAL) &&
                    !visitor(context, call.dateTime->operation)) return 0;
            } else if (xl6IrLocalFsOwnerKind(call.ownerKind)) {
                if (!visitor(context, xl6IrLocalFsOwnerDestroy(call.ownerKind))) return 0;
                if ((xl6IrLocalFsFileRead(&call) || xl6IrLocalFsFileWrite(&call)) && call.failure &&
                    !visitor(context, "xl6ErrorCreateV1")) return 0;
                if (xl6IrLocalOwnerTransform(&call) && call.resultOwnerKind != call.ownerKind &&
                    !visitor(context, xl6IrLocalFsOwnerDestroy(call.resultOwnerKind))) return 0;
            } else if (!call.netAddress && call.ownerKind != XL6_IR_TYPE_LOCAL_XID &&
                !xl6IrLocalReaderBufferFactory(&call) && instruction->runtimeOp != XL6_IR_RUNTIME_LOCAL_LINES_SNAPSHOT &&
                instruction->runtimeOp != XL6_IR_RUNTIME_LOCAL_DIR_LIST_COUNT &&
                instruction->runtimeOp != XL6_IR_RUNTIME_LOCAL_REGEX_PRESENCE &&
                instruction->runtimeOp != XL6_IR_RUNTIME_LOCAL_REGEX_OFFSETS &&
                call.ownerKind != XL6_IR_TYPE_LOCAL_REGEX_OFFSETS &&
                call.ownerKind != XL6_IR_TYPE_LOCAL_RANDOM && !xl6IrLocalRandomByteSpan(&call) &&
                !xl6IrLocalRandomText(&call) && call.native->runtimeBridge != XL6_IR_RUNTIME_BRIDGE_FS_WHOLE_READ &&
                call.native->runtimeBridge != XL6_IR_RUNTIME_BRIDGE_FS_WHOLE_WRITE &&
                call.native->runtimeBridge != XL6_IR_RUNTIME_BRIDGE_IO_READ_FILE &&
                !(xl6IrLocalReaderBytesFactory(&call) && call.spanArgument) &&
                call.native->runtimeBridge != XL6_IR_RUNTIME_BRIDGE_IO_WRITER_BUFFER &&
                !((call.native->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_IO_WRITER_TO_BYTES ||
                   call.native->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_IO_LINES_BYTES) &&
                  instruction->runtimeOp == XL6_IR_RUNTIME_LOCAL_STREAM_READ_SPAN) &&
                !((call.digest || call.binaryOutput || xl6IrLocalDigestKind(call.ownerKind)) &&
                  instruction->runtimeOp == XL6_IR_RUNTIME_LOCAL_STREAM_READ_SPAN)) {
                const char* symbol = instruction->runtimeOp == XL6_IR_RUNTIME_LOCAL_STREAM_READ_SPAN ?
                    xl6IrLocalStreamReadSpanSymbol(&call) :
                    call.native->runtimeBridge == XL6_IR_RUNTIME_BRIDGE_IO_WRITE_FILE ?
                        "xl6_xrt_io_write_text_file" : call.native->cName;
                if (!visitor(context, symbol)) return 0;
            }
        }
        if (instruction->runtimeOp == XL6_IR_RUNTIME_TEXT_PIECES_COUNT) {
            XL6_IrTextPiecesMode mode = xl6IrTextPiecesInstructionMode(module, instruction);
            if (mode != XL6_IR_TEXT_PIECES_CHARS) {
                const char* symbol = xl6IrCgenTextPiecesCountSymbol(mode);
                if (!symbol || !visitor(context, symbol)) return 0;
            }
        }
        if (xl6IrCgenInstructionIsReachable(module,i) && instruction->displayGraphProviders &&
            !xl6IrCgenVisitValueGraphProviders(instruction->displayGraphProviders,0,visitor,context)) return 0;
        if(instruction->kind==XL6_IR_INSTR_RUNTIME_CALL&&instruction->runtimeOp==XL6_IR_RUNTIME_XVALUE_ENUM_BIND&&
            xl6IrCgenInstructionIsReachable(module,i)&&!visitor(context,"xl6ValueEnumBindTakeV1")) return 0;
        const XL6_IrPersistenceInvocationContract* configured=instruction->kind==XL6_IR_INSTR_RUNTIME_CALL
            ? xl6IrPersistenceInvocationRuntime(instruction->runtimeOp) : NULL;
        if (configured && !configured->nativePretty && !xl6IrPersistenceInvocationIsWriter(configured) &&
            xl6IrCgenInstructionIsReachable(module,i) && !xl6IrCgenVisitOptionsSymbols(visitor,context)) return 0;
        /* Includes nested products; unused builtin registrations are not
         * roots. Never recover these dependencies by scanning generated C. */
        if (xl6IrCgenInstructionIsReachable(module,i) &&
            !xl6IrCgenVisitNativeValueDrops(module,instruction->type,visitor,context)) return 0;
        if (xl6IrCgenInstructionIsReachable(module,i) &&
            instruction->kind==XL6_IR_INSTR_RUNTIME_CALL &&
            xl6IrRuntimeNativeValueOpIs(instruction->runtimeOp)) {
            const XL6_IrNativeValuePlan* plan=xl6IrNativeValueInstructionPlan(module,instruction);
            const char* symbol=xl6IrRuntimeNativeValueSymbol(plan,instruction->runtimeOp);
            if (!symbol || !visitor(context,symbol)) return 0;
        }
        if(instruction->kind==XL6_IR_INSTR_CELL_NEW && xl6IrCgenInstructionIsReachable(module,i)){
            const XL6_IrStorage* storage=xl6IrStorageGet(module,instruction->targetSymbol);
            const XL6_IrNativeValuePlan* native=storage ? xl6IrOwnedTransferPlanForType(xl6IrTypeGet(&module->types,storage->type)) : NULL;
            if(native && (!native->captureProfileSymbol || !visitor(context,native->graphCapture ? "xl6CellCreateNativeGraphV3" : "xl6CellCreateNativeV2") ||
                !visitor(context,native->captureProfileSymbol)))return 0;
        }
        XL6_IrTypeId queueId=xl6IrConcurrentQueueInstructionType(module,instruction);
        if(instruction->kind==XL6_IR_INSTR_RUNTIME_CALL && xl6IrSlotMapIteratorOpIs(instruction->runtimeOp) &&
            xl6IrCgenInstructionIsReachable(module,i)) {
            if(!xl6IrSlotMapIteratorInstructionCompatible(module,instruction) ||
                !visitor(context,xl6IrSlotMapIteratorNativeSymbol(instruction->runtimeOp))) return 0;
            if(instruction->runtimeOp!=XL6_IR_RUNTIME_SLOT_MAP_ITERATOR_KEY_COPY) {
                const XL6_IrInstruction* source=xl6IrCgenValueDefinition(module,module->operands[instruction->firstOperand],NULL);
                XL6_IrValueCollectionRecipe p={0};
                if(!source || !xl6IrSlotMapConstructionRecipe(module,source->type,&p) ||
                    !xl6IrCgenVisitSlotProviders(p.slotAbi,0,visitor,context)) return 0;
                if((instruction->runtimeOp==XL6_IR_RUNTIME_SLOT_MAP_ITERATOR_PAIRS ||
                    instruction->runtimeOp==XL6_IR_RUNTIME_SLOT_MAP_ITERATOR_VALUES) &&
                    (!xl6IrCgenVisitSlotProviders(p.slotAbi,1,visitor,context) ||
                     (p.transferAbi==XL6_IR_RUNTIME_RESOURCE_PAYLOAD_XVALUE_RETAIN &&
                      !visitor(context,"xl6ArrayReferenceConverterV1")))) return 0;
            }
        }
        const char* listIterator=xl6IrCgenListIteratorCreateSymbol(module,instruction);
        if (listIterator && xl6IrCgenInstructionIsReachable(module,i) &&
            !visitor(context,listIterator)) return 0;
        const char* arrayIterator=xl6IrCgenFamilyIteratorCreateSymbol(module,instruction);
        if (arrayIterator && xl6IrCgenInstructionIsReachable(module,i) &&
            !visitor(context,arrayIterator)) return 0;
        if (queueId) {
            if (!xl6IrCgenInstructionIsReachable(module,i)) continue;
            if (!xl6IrConcurrentQueueInstructionCompatible(module,instruction)) return 0;
            const XL6_IrType* type=xl6IrTypeGet(&module->types,queueId);
            const XL6_IrType* schema=xl6IrTypeGet(&module->types,type->messageSchemaType);
            if (!schema || !xl6IrCgenVisitSlotProviders(schema->sequenceLayout.slotAbi,
                    instruction->runtimeOp==XL6_IR_RUNTIME_CONCURRENT_QUEUE_POP_BATCH,visitor,context)) return 0;
            const char* prefix=xl6IrCgenConcurrentQueuePrefix(type->runtimeResourceAbi);
            const char* method=xl6IrCgenConcurrentQueueMethod(type->runtimeResourceAbi,instruction->runtimeOp);
            char symbol[64];
            if (!prefix || !method || snprintf(symbol,sizeof(symbol),"%s%s",prefix,method)<0 ||
                !visitor(context,symbol)) return 0;
            if (instruction->runtimeOp==XL6_IR_RUNTIME_SPECIAL_QUEUE_CREATE &&
                !xl6IrCgenVisitSequenceFactorySymbols(module,type->messageSchemaType,visitor,context,0,false)) return 0;
        }
        if (xl6IrChannelRuntimeOpIs(instruction->runtimeOp) && xl6IrCgenInstructionIsReachable(module,i)) {
            XL6_IrTypeId channelId=xl6IrChannelInstructionType(module,instruction),schemaId=0;
            const XL6_IrChannelReceiveSpec* receive=xl6IrChannelReceiveSpecRuntime(instruction->runtimeOp);
            const XL6_IrChannelSendSpec* send=xl6IrChannelSendSpecRuntime(instruction->runtimeOp);
            const char* method=receive ? receive->nativeSymbol :
                instruction->runtimeOp==XL6_IR_RUNTIME_CHANNEL_CREATE ? "xl6ChannelCreateTakeV1" :
                send ? send->nativeSymbol :
                instruction->runtimeOp==XL6_IR_RUNTIME_CHANNEL_CLOSE ? "xl6ChannelCloseV1" : "xl6ChannelQueryV1";
            if (!xl6IrChannelInstructionCompatible(module,instruction) ||
                !xl6IrChannelConstructionRecipe(module,channelId,&schemaId,NULL) || !visitor(context,method)) return 0;
            const XL6_IrType* schema=xl6IrTypeGet(&module->types,schemaId);
            if (!xl6IrCgenVisitSlotProviders(schema->sequenceLayout.slotAbi,0,visitor,context) ||
                (instruction->runtimeOp==XL6_IR_RUNTIME_CHANNEL_CREATE &&
                 !xl6IrCgenVisitSequenceFactorySymbols(module,schemaId,visitor,context,0,false))) return 0;
        }
        if (instruction->kind==XL6_IR_INSTR_RUNTIME_CALL) {
        if (xl6IrCgenInstructionIsReachable(module,i) &&
            instruction->runtimeOp>=XL6_IR_RUNTIME_STACK_PUSH_BATCH &&
            instruction->runtimeOp<=XL6_IR_RUNTIME_STACK_PEEK_BATCH_AT) {
            bool push=instruction->runtimeOp==XL6_IR_RUNTIME_STACK_PUSH_BATCH;
            if (!xl6IrStackBatchInstructionCompatible(module,instruction) ||
                !visitor(context,push ? "xl6StackPushBatchV1" : "xl6StackExtractArrayV1")) return 0;
            if (!push) {
                const XL6_IrType* array=xl6IrTypeGet(&module->types,instruction->type);
                if (!xl6IrCgenVisitSlotProviders(array->sequenceLayout.slotAbi,1,visitor,context) ||
                    (array->sequenceLayout.transferAbi==XL6_IR_RUNTIME_RESOURCE_PAYLOAD_XVALUE_RETAIN &&
                     !visitor(context,"xl6ArrayReferenceConverterV1"))) return 0;
            }
        }
        if (xl6IrCgenInstructionIsReachable(module,i) &&
            (instruction->runtimeOp==XL6_IR_RUNTIME_LIST_CREATE ||
             instruction->runtimeOp==XL6_IR_RUNTIME_DICT_CREATE ||
             instruction->runtimeOp==XL6_IR_RUNTIME_LIST_IMPORT_CHAIN ||
             instruction->runtimeOp==XL6_IR_RUNTIME_XVALUE_SET_NEW ||
             instruction->runtimeOp==XL6_IR_RUNTIME_SET_IMPORT_CHAIN ||
             instruction->runtimeOp==XL6_IR_RUNTIME_DICT_IMPORT_CHAIN)) {
            XL6_IrValueCollectionRecipe recipe={0}; XL6_IrTypeId chain[65]; size_t count=0;
            bool list=instruction->runtimeOp==XL6_IR_RUNTIME_LIST_CREATE || instruction->runtimeOp==XL6_IR_RUNTIME_LIST_IMPORT_CHAIN;
            bool dict=instruction->runtimeOp==XL6_IR_RUNTIME_DICT_CREATE || instruction->runtimeOp==XL6_IR_RUNTIME_DICT_IMPORT_CHAIN;
            bool importing=instruction->runtimeOp==XL6_IR_RUNTIME_LIST_IMPORT_CHAIN ||
                instruction->runtimeOp==XL6_IR_RUNTIME_SET_IMPORT_CHAIN || instruction->runtimeOp==XL6_IR_RUNTIME_DICT_IMPORT_CHAIN;
            if (!(dict ? importing ? xl6IrDictImportRuntimeInstructionCompatible(module,instruction) :
                                    xl6IrDictCreateRuntimeInstructionCompatible(module,instruction) :
                         list ? importing ? xl6IrListImportRuntimeInstructionCompatible(module,instruction) :
                                    xl6IrListCreateRuntimeInstructionCompatible(module,instruction) :
                         importing ? xl6IrSetImportRuntimeInstructionCompatible(module,instruction) :
                                    xl6IrSetCreateRuntimeInstructionCompatible(module,instruction)) ||
                !xl6IrValueCollectionConstructionRecipe(module,instruction->type,&recipe) ||
                (importing && !xl6IrCollectionImportChainRecipe(module,instruction->type,chain,65,&count)) ||
                !xl6IrCgenVisitSequenceFactorySymbols(module,recipe.valueSchemaType,visitor,context,0,true) ||
                !visitor(context,"xl6ArrayProjectionTakeV1") ||
                !visitor(context,dict ? "xl6DictCreateTakeV1" : list ? "xl6ListCreateTakeV1" : "xl6SetCreateTakeV1") ||
                !visitor(context,dict ? "xl6DictProjectionTakeV1" : list ? "xl6ListProjectionTakeV1" : "xl6SetProjectionTakeV1")) return 0;
            if (importing) {
                if (!visitor(context,"xl6CollectionImportChainSourceTakeV1") ||
                    (count>1 && !visitor(context,"xl6ArrayEraseV1"))) return 0;
                for (size_t j=0;j<count;++j) {
                    XL6_IrCollectionAbi family=xl6IrTypeGet(&module->types,chain[j])->collectionAbi;
                    if (family!=XL6_IR_COLLECTION_ARRAY) {
                        const XL6_IrCgenValueCollectionTarget* target=xl6IrCgenValueCollectionTarget(family);
                        if (!target || !visitor(context,target->importProvider)) return 0;
                    }
                }
            }
        }
        if (xl6IrCgenInstructionIsReachable(module,i) &&
            xl6IrCgenThreadRuntimeOpIs(instruction->runtimeOp) &&
            (!xl6IrCgenRuntimeThreadAbi(module,instruction) ||
             !visitor(context,xl6IrCgenThreadHelper(instruction->runtimeOp)))) return 0;
        if (xl6IrCgenInstructionIsReachable(module,i) &&
            xl6IrCgenSyncRuntimeOpIs(instruction->runtimeOp) &&
            (!xl6IrCgenRuntimeSyncAbi(module,instruction) ||
             !visitor(context,xl6IrCgenSyncHelper(instruction->runtimeOp)))) return 0;
        if (xl6IrCgenInstructionIsReachable(module,i) &&
            (instruction->runtimeOp==XL6_IR_RUNTIME_STACK_CREATE || instruction->runtimeOp==XL6_IR_RUNTIME_ARRAY_CREATE ||
             instruction->runtimeOp==XL6_IR_RUNTIME_ARRAY_IMPORT_CHAIN) &&
            !xl6IrCgenVisitSequenceFactorySymbols(module,instruction->type,visitor,context,0,false)) return 0;
        if (xl6IrCgenInstructionIsReachable(module,i) &&
            ((instruction->runtimeOp==XL6_IR_RUNTIME_INTEGER_CONVERT_CHECKED &&
              instruction->integerTarget==XL6_IR_INTEGER_TARGET_UNICODE_SCALAR &&
              instruction->integerSourceAbi==XL6_IR_INTEGER_SOURCE_XVALUE) ||
             (instruction->runtimeOp==XL6_IR_RUNTIME_XVALUE_CAST_CHECKED &&
              instruction->castAbi==XL6_IR_CAST_XVALUE_TO_CHAR_CHECKED)) &&
            !visitor(context,"xl6CharValueCheckedV1")) return 0;
        if (xl6IrCgenInstructionIsReachable(module,i) &&
            instruction->runtimeOp == XL6_IR_RUNTIME_INTEGER_CONVERT_CHECKED &&
            instruction->integerTarget != XL6_IR_INTEGER_TARGET_UNICODE_SCALAR &&
            (instruction->integerSourceAbi == XL6_IR_INTEGER_SOURCE_MANAGED_STRING ||
             instruction->integerSourceAbi == XL6_IR_INTEGER_SOURCE_XVALUE) &&
            !visitor(context, instruction->integerSourceAbi == XL6_IR_INTEGER_SOURCE_MANAGED_STRING
                ? "xl6IntegerTextConvertV1" : "xl6IntegerValueConvertV1")) return 0;
        if (xl6IrCgenInstructionIsReachable(module,i) &&
            instruction->runtimeOp == XL6_IR_RUNTIME_XVALUE_TO_F64_EXPLICIT &&
            !visitor(context,"xl6Float64ValueConvertV1")) return 0;
        if (xl6IrCgenInstructionIsReachable(module,i) &&
            instruction->runtimeOp == XL6_IR_RUNTIME_STRING_TO_F64_CHECKED &&
            !visitor(context, "xl6Float64TextConvertV1")) return 0;
        if (xl6IrCgenInstructionIsReachable(module,i) &&
            (instruction->runtimeOp==XL6_IR_RUNTIME_STRING_TO_F32_EXPLICIT ||
             instruction->runtimeOp==XL6_IR_RUNTIME_XVALUE_TO_F32_EXPLICIT ||
             instruction->runtimeOp==XL6_IR_RUNTIME_F64_TO_F32_EXPLICIT) &&
            !visitor(context,instruction->runtimeOp==XL6_IR_RUNTIME_STRING_TO_F32_EXPLICIT
                ? "xl6Float32TextConvertV1" : (instruction->runtimeOp==XL6_IR_RUNTIME_XVALUE_TO_F32_EXPLICIT
                    ? "xl6Float32ValueConvertV2" : "xl6Float32ConvertV1"))) return 0;
        if (xl6IrCgenInstructionIsReachable(module,i) && instruction->runtimeOp==XL6_IR_RUNTIME_NATIVE_CONTAINER_PROJECT_CHECKED &&
            (!xl6IrNativeContainerProjectionInstructionCompatible(module,instruction) ||
             !xl6IrCgenContainerProjectionSymbol(module,instruction) ||
             !visitor(context,xl6IrCgenContainerProjectionSymbol(module,instruction)))) return 0;
        if(xl6IrCgenInstructionIsReachable(module,i) &&
            (instruction->runtimeOp==XL6_IR_RUNTIME_NATIVE_SCALAR_AS_CHECKED ||
             instruction->runtimeOp==XL6_IR_RUNTIME_NATIVE_SCALAR_CONVERT_CHECKED)) {
            if(!xl6IrNativeScalarInstructionCompatible(module,instruction))return 0;
            const char* symbol;
            if(instruction->runtimeOp==XL6_IR_RUNTIME_NATIVE_SCALAR_AS_CHECKED)
                symbol=instruction->castAbi==XL6_IR_CAST_XVALUE_TO_NULLABLE_NATIVE_SCALAR_TRY ?
                    "xl6ValueTryReadNativeScalarV1" : "xl6ValueReadNativeScalarV1";
            else symbol=xl6IrNativeScalarConversionInput(xl6IrTypeGet(&module->types,instruction->payloadType))==XL6_SCALAR_INPUT_XVALUE ?
                "xl6ValueConvertNativeScalarV2" : "xl6NativeScalarConvertV1";
            if(!visitor(context,symbol))return 0;
        }
        if(xl6IrCgenInstructionIsReachable(module,i) && instruction->runtimeOp==XL6_IR_RUNTIME_F32_AS_CHECKED &&
            (!xl6IrFloat32AsInstructionCompatible(module,instruction) ||
             !visitor(context,instruction->castAbi==XL6_IR_CAST_XVALUE_TO_NULLABLE_F32_TRY ?
                "xl6ValueTryReadF32V1" : "xl6ValueReadF32V1")))return 0;
        if (instruction->runtimeOp==XL6_IR_RUNTIME_STACK_ERASE && xl6IrCgenInstructionIsReachable(module,i)) {
            const XL6_IrType* sealed=xl6IrTypeGet(&module->types,instruction->runtimeIdentityType);
            if (!xl6IrStackErasureInstructionCompatible(module,instruction) || !visitor(context,"xl6StackEraseTakeV2") ||
                !xl6IrCgenVisitSlotProviders(sealed->sequenceLayout.slotAbi,1,visitor,context)) return 0;
        }
        if(xl6IrCgenInstructionIsReachable(module,i) && instruction->runtimeOp==XL6_IR_RUNTIME_XVALUE_DYNAMIC_CALL &&
           instruction->dynamicCallResultAbi==XL6_IR_DYNAMIC_CALL_RESULT_OWNED_PRODUCT &&
           (!xl6IrDynamicProductType(module,instruction->type) || !visitor(context,"xl6DynamicFunctionProductTakeV1")))return 0;
        if(xl6IrCgenInstructionIsReachable(module,i) && instruction->runtimeOp==XL6_IR_RUNTIME_XVALUE_DYNAMIC_METHOD_CALL &&
           instruction->dynamicCallSite<module->dynamicCallSiteCount &&
           module->dynamicCallSites[instruction->dynamicCallSite].kind==XL6_IR_DYNAMIC_CALL_METHOD &&
           !visitor(context,instruction->dynamicCallResultAbi==XL6_IR_DYNAMIC_CALL_RESULT_OWNED_PRODUCT?
               "xl6DynamicDispatchProductTakeV1":"xl6DynamicDispatchFirstTakeV1"))return 0;
        if(xl6IrCgenInstructionIsReachable(module,i) && instruction->runtimeOp==XL6_IR_RUNTIME_XVALUE_DYNAMIC_METHOD_CALL &&
           instruction->dynamicCallSite<module->dynamicCallSiteCount) {
            const XL6_IrDynamicCallSite* site=&module->dynamicCallSites[instruction->dynamicCallSite];
            if((site->boundCollectionOp!=XL6_IR_DYNAMIC_COLLECTION_INVALID ||
                (site->fallbackCollectionOp>=XL6_IR_DYNAMIC_COLLECTION_TRY_POP && site->fallbackCollectionOp<=XL6_IR_DYNAMIC_COLLECTION_TRY_PEEK_AT)) &&
               (!visitor(context,"xl6DynamicCollectionVectorTakeV1") || !visitor(context,"xl6DynamicCollectionVectorArityV1") ||
                !visitor(context,"xl6DynamicStackMethodProbeV1")))return 0;
        }
        if(xl6IrCgenInstructionIsReachable(module,i) &&
            (instruction->runtimeOp==XL6_IR_RUNTIME_STACK_POP || instruction->runtimeOp==XL6_IR_RUNTIME_STACK_PEEK ||
             instruction->runtimeOp==XL6_IR_RUNTIME_STACK_PEEK_AT || instruction->runtimeOp==XL6_IR_RUNTIME_STACK_TRY_POP ||
             instruction->runtimeOp==XL6_IR_RUNTIME_STACK_TRY_PEEK || instruction->runtimeOp==XL6_IR_RUNTIME_STACK_TRY_PEEK_AT)) {
            const XL6_IrType* payload=xl6IrTypeGet(&module->types,instruction->payloadType);
            if(payload && payload->cAbi==XL6_IR_C_ABI_CLOSURE_PTR && !visitor(context,"xl6StackCallableTakeV1")) return 0;
        }
        if(xl6IrCgenInstructionIsReachable(module,i) &&
            xl6IrSlotMapResourceOpIs(xl6IrSlotMapResourceOp(instruction->runtimeOp))) {
            if(!xl6IrSlotMapInstructionCompatible(module,instruction) ||
                !visitor(context,xl6IrSlotMapNativeSymbol(instruction->runtimeOp))) return 0;
            const XL6_IrInstruction* owner=instruction->runtimeOp==XL6_IR_RUNTIME_SLOT_MAP_CREATE ? instruction :
                xl6IrCgenValueDefinition(module,module->operands[instruction->firstOperand],NULL);
            XL6_IrValueCollectionRecipe domain={0};
            bool projection=instruction->runtimeOp==XL6_IR_RUNTIME_SLOT_MAP_VALUES;
            if(!owner || !xl6IrSlotMapConstructionRecipe(module,owner->type,&domain) ||
                !xl6IrCgenVisitSlotProviders(domain.slotAbi,projection,visitor,context)) return 0;
            if(projection && domain.transferAbi==XL6_IR_RUNTIME_RESOURCE_PAYLOAD_XVALUE_RETAIN &&
                !visitor(context,"xl6ArrayReferenceConverterV1")) return 0;
            if(instruction->runtimeOp==XL6_IR_RUNTIME_SLOT_MAP_CREATE) {
                XL6_IrValueCollectionRecipe plan={0};
                if(!xl6IrSlotMapConstructionRecipe(module,instruction->type,&plan) ||
                    !xl6IrCgenVisitSequenceFactorySymbols(module,plan.valueSchemaType,visitor,context,0,false)) return 0;
            }
        }
        if (xl6IrCgenInstructionIsReachable(module,i) && instruction->runtimeOp==XL6_IR_RUNTIME_ARRAY_IMPORT_CHAIN) {
            XL6_IrTypeId chain[65]; size_t count=0; bool mixed=false;
            if (!xl6IrArrayImportChainRecipe(module,instruction->type,chain,65,&count)) return 0;
            for (size_t d=0;d<count;++d) {
                XL6_IrCollectionAbi family=xl6IrTypeGet(&module->types,chain[d])->collectionAbi;
                if (family==XL6_IR_COLLECTION_ARRAY) continue;
                mixed=true;
                const XL6_IrCgenValueCollectionTarget* target=xl6IrCgenValueCollectionTarget(family);
                if (!target || !visitor(context,target->importProvider)) return 0;
            }
            if (mixed && !visitor(context,"xl6CollectionImportChainSourceTakeV1")) return 0;
        }
        if (xl6IrCgenInstructionIsReachable(module,i) && xl6IrCgenAvlRuntimeOpIs(instruction->runtimeOp)) {
            const XL6_IrInstruction* receiver=instruction->runtimeOp==XL6_IR_RUNTIME_AVL_TREE_CREATE ? NULL :
                xl6IrCgenValueDefinition(module,module->operands[instruction->firstOperand],NULL);
            XL6_IrTypeId owner=receiver ? receiver->type : instruction->type,keyId=0,valueId=0;
            const char* method=xl6IrCgenTreeNativeMethod(instruction->runtimeOp);
            if (!method || !xl6IrAvlConstructionRecipe(module,owner,&keyId,&valueId,NULL,NULL) ||
                !visitor(context,method)) return 0;
            const XL6_IrType* key=xl6IrTypeGet(&module->types,keyId);
            const XL6_IrType* value=xl6IrTypeGet(&module->types,valueId);
            if (!xl6IrCgenVisitSlotProviders(key->sequenceLayout.slotAbi,0,visitor,context) ||
                !xl6IrCgenVisitSlotProviders(value->sequenceLayout.slotAbi,0,visitor,context)) return 0;
            if (instruction->runtimeOp==XL6_IR_RUNTIME_AVL_TREE_CREATE &&
                (!xl6IrCgenVisitSequenceFactorySymbols(module,keyId,visitor,context,0,false) ||
                 !xl6IrCgenVisitSequenceFactorySymbols(module,valueId,visitor,context,0,false))) return 0;
        }
        if (xl6IrCgenInstructionIsReachable(module,i) &&
            xl6IrCgenAvlRuntimeOpIs(instruction->runtimeOp) &&
            instruction->runtimeResourcePayloadAbi==XL6_IR_RUNTIME_RESOURCE_PAYLOAD_XVALUE_RETAIN &&
            !visitor(context,"xl6SequenceStorageTypeV1")) return 0;
        if (xl6IrCgenInstructionIsReachable(module,i) &&
            (instruction->runtimeOp==XL6_IR_RUNTIME_AVL_TREE_KEYS ||
             instruction->runtimeOp==XL6_IR_RUNTIME_AVL_TREE_VALUES)) {
            const XL6_IrType* array=xl6IrTypeGet(&module->types,instruction->type);
            if (!array || !visitor(context,"xl6TreeProjectTakeV1") ||
                !xl6IrCgenVisitSequenceFactorySymbols(module,instruction->type,visitor,context,0,false) ||
                !xl6IrCgenVisitSlotProviders(array->sequenceLayout.slotAbi,1,visitor,context) ||
                (array->sequenceLayout.transferAbi==XL6_IR_RUNTIME_RESOURCE_PAYLOAD_XVALUE_RETAIN &&
                 !visitor(context,"xl6ArrayReferenceConverterV1"))) return 0;
        }
        if (instruction->runtimeOp==XL6_IR_RUNTIME_XVALUE_COLLECTION_REMOVE &&
            instruction->collectionAbi==XL6_IR_COLLECTION_ARRAY && !visitor(context,"xl6ArrayMethodRemoveV1")) return 0;
        if (instruction->runtimeOp==XL6_IR_RUNTIME_XVALUE_COLLECTION_REMOVE &&
            instruction->collectionAbi==XL6_IR_COLLECTION_LIST && !visitor(context,"xl6ListValueRemoveV1")) return 0;
        if (instruction->runtimeOp==XL6_IR_RUNTIME_XVALUE_CONTAINS &&
            !visitor(context,xl6IrCgenCollectionContainsSymbol(module,instruction))) return 0;
        if (instruction->runtimeOp==XL6_IR_RUNTIME_XVALUE_TYPED_COLLECTION_METHOD &&
            instruction->collectionAbi==XL6_IR_COLLECTION_LIST) {
            const char* listMethod=instruction->typedCollectionOp==XL6_IR_TYPED_COLLECTION_CLEAR ? "xl6ListValueClearV1" :
                instruction->typedCollectionOp==XL6_IR_TYPED_COLLECTION_TRIM ||
                instruction->typedCollectionOp==XL6_IR_TYPED_COLLECTION_TRIM_TO ? "xl6ListValueTrimV1" : NULL;
            if (listMethod && !visitor(context,listMethod)) return 0;
        }
        if ((instruction->runtimeOp == XL6_IR_RUNTIME_PUBLIC_DATA_PROJECT || instruction->runtimeOp == XL6_IR_RUNTIME_PERSISTENCE_JSON_PROJECT ||
             instruction->runtimeOp==XL6_IR_RUNTIME_PERSISTENCE_XLON_PROJECT) &&
            (!xl6IrPersistenceProjectInstructionAbi(module,instruction) ||
             !visitor(context,xl6IrCgenPersistenceProjectSymbol(module,instruction)))) return 0;
        if (instruction->runtimeOp == XL6_IR_RUNTIME_PUBLIC_DATA_PROJECT || instruction->runtimeOp == XL6_IR_RUNTIME_PERSISTENCE_JSON_PROJECT ||
            instruction->runtimeOp==XL6_IR_RUNTIME_PERSISTENCE_XLON_PROJECT) {
            if (!xl6IrCgenVisitValueGraphProviders(
                xl6IrValueGraphProvidersForType(module,instruction->payloadType),1,visitor,context)) return 0;
        }
        if (instruction->runtimeOp==XL6_IR_RUNTIME_XVALUE_CLONE &&
            !visitor(context,xl6IrCgenValueCloneSymbol(module,instruction))) return 0;
        if (instruction->runtimeOp==XL6_IR_RUNTIME_XVALUE_LIST_MERGE_RIGHT &&
            !visitor(context,"xl6ListValueMergeRightV1")) return 0;
        if (instruction->runtimeOp==XL6_IR_RUNTIME_XVALUE_LIST_WITHOUT_I64_KEY &&
            !visitor(context,"xl6ListValueWithoutKeyV1")) return 0;
        if (instruction->runtimeOp==XL6_IR_RUNTIME_XVALUE_DEEP_CLONE &&
            (!visitor(context,xl6IrCgenValueDeepCloneSymbol(module,instruction)) ||
             !xl6IrCgenVisitValueGraphProviders(instruction->copyGraphProviders,0,visitor,context))) return 0;
        if (instruction->runtimeOp==XL6_IR_RUNTIME_ARRAY_CREATE &&
            (!xl6IrArrayCreateRuntimeInstructionCompatible(module,instruction) ||
             !visitor(context,"xl6ArrayProjectionTakeV1"))) return 0;
        if (instruction->runtimeOp==XL6_IR_RUNTIME_ARRAY_CREATE && xl6IrCgenNativeI64Array(module,instruction->type))
            nativeArray=true;
        if (instruction->runtimeOp==XL6_IR_RUNTIME_ARRAY_IMPORT_CHAIN &&
            (!xl6IrArrayImportRuntimeInstructionCompatible(module,instruction) ||
             !visitor(context,"xl6ArrayImportChainSourceTakeV1") ||
             !visitor(context,"xl6ArrayEraseV1"))) return 0;
        if (instruction->runtimeOp==XL6_IR_RUNTIME_XVALUE_ARRAY_CONCAT &&
            !visitor(context,"xl6ArrayConcatV1")) return 0;
            const char* method=instruction->runtimeOp==XL6_IR_RUNTIME_XVALUE_ARRAY_REMOVE_VALUE ?
                "xl6ArrayMethodRemoveValueV1" :
                instruction->runtimeOp==XL6_IR_RUNTIME_XVALUE_TYPED_COLLECTION_METHOD &&
                instruction->collectionAbi==XL6_IR_COLLECTION_ARRAY ?
                    xl6IrCgenArrayMethodSymbol(instruction->typedCollectionOp) : NULL;
            if (method && !visitor(context,method)) return 0;
            if (instruction->runtimeOp==XL6_IR_RUNTIME_XVALUE_TYPED_COLLECTION_METHOD &&
                (instruction->typedCollectionOp==XL6_IR_TYPED_COLLECTION_POP || instruction->typedCollectionOp==XL6_IR_TYPED_COLLECTION_TAKE)) {
                const char* extract=instruction->collectionAbi==XL6_IR_COLLECTION_ARRAY ?
                    xl6IrCgenArrayExtractSymbol(xl6IrTypeGet(&module->types,instruction->type)) :
                    instruction->collectionAbi==XL6_IR_COLLECTION_LIST ? "xl6ListValueTakeV1" :
                    instruction->collectionAbi==XL6_IR_COLLECTION_DICT ? "xl6DictValueTakeV1" : NULL;
                if (!extract || !visitor(context,extract)) return 0;
                const XL6_IrNativeValuePlan* native=xl6IrNativeValuePlanForType(xl6IrTypeGet(&module->types,instruction->type));
                if (native && native->profileSymbol && !visitor(context,native->profileSymbol)) return 0;
            }
            if (instruction->runtimeOp==XL6_IR_RUNTIME_XVALUE_TYPED_COLLECTION_METHOD &&
                instruction->typedCollectionOp==XL6_IR_TYPED_COLLECTION_RESIZE &&
                !visitor(context,"xl6ArrayResizeDefaultV1")) return 0;
        }
        if (instruction->kind==XL6_IR_INSTR_RUNTIME_CALL && xl6IrOwnedIndexReadRuntimeOpIs(instruction->runtimeOp)) {
            const char* symbol=xl6IrCgenOwnedIndexReadSymbol(instruction->runtimeOp);
            if (!xl6IrOwnedIndexReadRuntimeInstructionCompatible(module,instruction) || !visitor(context,symbol)) return 0;
            continue;
        }
        if (instruction->kind==XL6_IR_INSTR_RUNTIME_CALL && xl6IrDictDirectSlotRuntimeOpIs(instruction->runtimeOp)) {
            const XL6_IrInstruction* source=xl6IrCgenValueDefinition(module,module->operands[instruction->firstOperand],NULL);
            XL6_IrValueCollectionRecipe recipe={0};
            if (!xl6IrDictDirectSlotRuntimeInstructionCompatible(module,instruction) || !source ||
                !xl6IrDictDirectSlotRecipe(module,source->type,&recipe)) return 0;
            const XL6_IrType* schema=xl6IrTypeGet(&module->types,recipe.valueSchemaType);
            if (!xl6IrCgenVisitSlotProviders(schema->sequenceLayout.slotAbi,0,visitor,context) ||
                !visitor(context,instruction->runtimeOp==XL6_IR_RUNTIME_DICT_READ_SLOT ?
                    "xl6DictReadSlotV1" : "xl6DictSetV1")) return 0;
            continue;
        }
        if (instruction->kind==XL6_IR_INSTR_RUNTIME_CALL &&
            (xl6IrListTypedReadRuntimeOpIs(instruction->runtimeOp) ||
             instruction->runtimeOp==XL6_IR_RUNTIME_LIST_SET_VALUE_TAKE)) {
            if (!xl6IrListIndexRuntimeInstructionCompatible(module,instruction) ||
                !visitor(context,instruction->runtimeOp==XL6_IR_RUNTIME_LIST_SET_VALUE_TAKE ?
                    "xl6ListValueSetTakeV1" : xl6IrCgenListTypedReadSymbol(instruction->runtimeOp))) return 0;
            continue;
        }
        if (instruction->kind==XL6_IR_INSTR_RUNTIME_CALL && instruction->runtimeOp==XL6_IR_RUNTIME_DICT_SET_VALUE_TAKE) {
            if (!xl6IrDictIndexWriteRuntimeInstructionCompatible(module,instruction) ||
                !visitor(context,"xl6DictValueSetTakeV1")) return 0;
            continue;
        }
        if (instruction->kind==XL6_IR_INSTR_RUNTIME_CALL &&
            instruction->runtimeOp==XL6_IR_RUNTIME_ARRAY_READ_FOREIGN_VIEW) {
            if (!xl6IrCollectionReadRuntimeInstructionCompatible(module,instruction) ||
                !visitor(context,"xl6ArrayReadForeignViewV1")) return 0;
            continue;
        }
        if (instruction->kind == XL6_IR_INSTR_RUNTIME_CALL &&
            (xl6IrArrayScalarReadRuntimeOpIs(instruction->runtimeOp) ||
             instruction->runtimeOp==XL6_IR_RUNTIME_XVALUE_ARRAY_AT_I64_STRING_COPY)) {
            if (instruction->runtimeOp==XL6_IR_RUNTIME_XVALUE_ARRAY_AT_I64_INTEGER) {
                const XL6_IrNode* loop=xl6IrNodeGet(module,instruction->origin);
                if (loop && loop->loopResourceAbi==XL6_IR_LOOP_RESOURCE_XVALUE_SHALLOW_SNAPSHOT_RELEASE &&
                    !visitor(context,"xl6ArrayPrivateI64DataV1")) return 0;
            }
            if (!(instruction->runtimeOp==XL6_IR_RUNTIME_XVALUE_ARRAY_AT_I64_STRING_COPY ?
                    xl6IrArrayStringReadRuntimeInstructionCompatible(module,instruction) :
                    xl6IrArrayScalarReadRuntimeInstructionCompatible(module, instruction)) ||
                !visitor(context, xl6IrCgenArrayScalarReadSymbol(instruction->runtimeOp))) return 0;
            continue;
        }
        if (instruction->kind==XL6_IR_INSTR_RUNTIME_CALL) {
            const char* setMethod=xl6IrCgenSetMethodSymbol(module,instruction);
            if (setMethod && !visitor(context,setMethod)) return 0;
            const char* dictMethod=xl6IrCgenDictMethodSymbol(module,instruction);
            if (dictMethod && !visitor(context,dictMethod)) return 0;
            if (instruction->runtimeOp==XL6_IR_RUNTIME_XVALUE_ARRAY_APPEND_NEW) arrayAppend=true;
            if (instruction->runtimeOp==XL6_IR_RUNTIME_XVALUE_ARRAY_SET_I64_NEW) arraySet=true;
            const char* symbol=instruction->runtimeOp==XL6_IR_RUNTIME_XVALUE_ARRAY_APPEND_NEW ?
                "xl6ArrayValueAppendTakeV1" : instruction->runtimeOp==XL6_IR_RUNTIME_XVALUE_ARRAY_SET_I64_NEW ?
                "xl6ArrayValueSetTakeV1" : instruction->runtimeOp==XL6_IR_RUNTIME_XVALUE_INDEX_SET_XVALUE_KEY_NEW ?
                "xl6ValueIndexSetTakeV1" : NULL;
            if (symbol && !visitor(context,symbol)) return 0;
        }
        if (instruction->kind!=XL6_IR_INSTR_RUNTIME_CALL ||
            !xl6IrCollectionCountRuntimeOpIs(instruction->runtimeOp)) continue;
        if (!xl6IrCollectionCountRuntimeInstructionCompatible(module,instruction)) return 0;
        const char* symbol=xl6IrCgenCollectionCountSymbol(module,instruction);
        if (!visitor(context,symbol)) return 0;
    }
    /* Emission may prove individual local receivers. Retain the erased
     * providers for wire arrays and for fallback without the value index. */
    if (!options->debugMode && nativeArray && (arrayAppend || arraySet) &&
        ((arrayAppend && !visitor(context,"xl6ArrayPushV1")) ||
         (arraySet && !visitor(context,"xl6ArraySetV1")) ||
         !visitor(context,"xl6SequenceBeginRoleV1") ||
         !visitor(context,"xl6SequenceStorageV1") || !visitor(context,"xl6SequenceEndV1"))) return 0;
    if ((needs.randomBridgeOperations & XL6_CGEN_RNG_SHUFFLE_ARRAY) &&
        !visitor(context,"xl6ArrayRngShuffleV1")) return 0;
    if ((needs.randomBridgeOperations & XL6_CGEN_RAND_SHUFFLE_ARRAY) &&
        !visitor(context,"xl6ArrayRandShuffleV1")) return 0;
    if (needs.needsCallableArrayFrameProducer && !visitor(context,"xl6ArrayCallFramePackV1")) return 0;
    if (needs.needsCallableArrayFrameExpansion && !visitor(context,"xl6ArrayCallFrameExpandV1")) return 0;
    if (needs.needsCallableDictFrameExpansion && !visitor(context,"xl6DictCallFrameExpandV1")) return 0;
    if ((needs.needsCallableArrayFrameExpansion || needs.needsCallableDictFrameExpansion) &&
        !visitor(context,"xl6CallFrameExpansionFinishV1")) return 0;
    if (needs.needsCallableNativeScalarCodec &&
        (!visitor(context,"xl6ValueReadNativeScalarV1") || !visitor(context,"xl6ValueBoxNativeScalarV1"))) return 0;
    if(needs.needsDynamicNativeScalarAdmission && !visitor(context,"xl6ValueAdmitsNativeScalarV1"))return 0;
    if (needs.needsXValueDynamicFieldRuntime &&
        (!visitor(context,"xl6ValueObjectFieldFindV1") ||
         !visitor(context,"xl6ValueObjectFieldSetTakeV1"))) return 0;
    if (needs.needsXValueErrorBoxRuntime && !visitor(context,"xl6ErrorValueRefV1")) return 0;
    if (needs.needsXValueAddRuntime &&
        (!visitor(context,"xl6ValueAddV1") || !visitor(context,"xl6ValueAddAnchoredV1"))) return 0;
    if(needs.needsXValueBinaryRuntime && (!visitor(context,"xl6ValueNumericBinaryV1")||
        !visitor(context,"xl6ValueNumericUnaryV1"))) return 0;
    if (needs.needsXValueFutureRuntime && !visitor(context,"xl6PayloadBoxFutureV1")) return 0;
    if (needs.needsXValueFutureReader && !visitor(context,"xl6PayloadReadFutureV1")) return 0;
    if ((needs.needsXValueErrorProjectionRuntime ||
         (needs.needsXValueCheckedCastRuntime & xl6IrCgenCheckedCastBit(XL6_IR_CAST_XVALUE_TO_ERROR_CHECKED))) &&
        !visitor(context,"xl6ErrorValueReadRefV1")) return 0;
    if (needs.needsXValueToStringRuntime && !visitor(context,"xl6ValueTextNativeV1")) return 0;
    if (needs.needsClassDerivedToStringRuntime && !visitor(context,"xl6ClassValueTextNativeV1")) return 0;
    if ((needs.needsXValueClassFinalizerRuntime || needs.needsClassValueIdentityRuntime) &&
        !visitor(context,"xl6ClassRuntimeV3Get")) return 0;
    if (needs.needsCallableIntegerCodec &&
        (!visitor(context,"xl6ValueIntegerSlotAdmitsV1") ||
         !visitor(context,"xl6ValueReadIntegerV1") || !visitor(context,"xl6ValueBoxIntegerV1"))) return 0;
    return !needs.needsCallableF32Reader || visitor(context,"xl6ValueReadF32V1");
}
