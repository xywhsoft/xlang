/* The lifecycle ABI is void, while the verified finalizer program has a
 * diagnostic-independent result carrier. This fixed adapter owns only that
 * ABI crossing; cleanup ordering and failure control flow remain in XLIR. */
static int xl6IrCgenEmitModuleFiniBoundary(XL6_Output* out, const XL6_IrModule* module)
{
    if (!xl6IrModuleHasFinalizerWork(module)) return 1;
    xl6OutputPrintf(out,
        "static void xlir_module_fini(void)\n{\n"
        "    %s outcome = xlir_module_fini_body();\n"
        "    if (!outcome.ok) xl6ErrorScopePropagateFailure((xl6_error_result){ false, xrtTakeError() });\n"
        "}\n\n"
        "static void xlir_module_fini_after_failure(void)\n{\n"
        "    xl6_error_scope pending = {0}; xl6_error_result outcome;\n"
        "    if (!xl6ErrorScopeBeginCleanup(&pending, true)) abort();\n"
        "    xlir_module_fini();\n"
        "    outcome = xl6ErrorScopeEnd(&pending);\n"
        "    xl6ErrorScopePropagateFailure(outcome);\n"
        "}\n\n", xl6IrCgenErrorResultType(module, XL6_IR_TYPE_INVALID));
    return !xl6OutputHasFailed(out);
}

static void xl6IrCgenEmitResourcePrepareStep(XL6_Output* out, const char* expression)
{
    xl6OutputPrintf(out,
        "    {\n"
        "        XL6_ModulePrepareResult step = %s;\n"
        "        if (step == XL6_MODULE_PREPARE_FAILED || xlir_preparation.failed || xrtGetError()) {\n"
        "            xl6ErrorScopeCaptureFailure(&xlir_preparation); prepared = XL6_MODULE_PREPARE_FAILED;\n"
        "        } else if (step == XL6_MODULE_PREPARE_BUSY) {\n"
        "            if (prepared == XL6_MODULE_PREPARE_READY) prepared = step;\n"
        "        } else if (step != XL6_MODULE_PREPARE_READY) {\n"
        "            xrtSetErrorKind(XERR_INTERNAL); xl6ErrorScopeCaptureFailure(&xlir_preparation);\n"
        "            prepared = XL6_MODULE_PREPARE_FAILED;\n"
        "        }\n"
        "    }\n", expression);
}

/* Every service receives a nonblocking close/probe before any service may
 * wait. The IR's closed ownership ABIs select these direct native calls;
 * neither source spelling nor generated-text inference participates. */
static void xl6IrCgenEmitResourcePreparePass(
    XL6_Output* out, const XL6_IrModule* module)
{
    if (module->abi.executionOwnershipAbi == XL6_IR_MODULE_EXECUTION_OWNERSHIP_RESIDENT_SOURCE_V1)
        xl6IrCgenEmitResourcePrepareStep(out,
            "teardown ? xl6ExecutionModulePrepareV1(xlir_execution_source) : XL6_MODULE_PREPARE_READY");
    if (module->abi.taskPoolOwnershipAbi == XL6_IR_MODULE_TASK_POOL_OWNERSHIP_RESIDENT_NATIVE_JOBS_JOIN_V1)
        xl6IrCgenEmitResourcePrepareStep(out,
            "xl6TaskPoolModulePrepareV1(xlir_async_pool, teardown, stage != 0)");
    if (module->abi.executorOwnershipAbi == XL6_IR_MODULE_EXECUTOR_OWNERSHIP_RESIDENT_WAIT_SLOTS_JOIN_V1)
        xl6IrCgenEmitResourcePrepareStep(out,
            "teardown && !xlir_continuation_quiesce(stage != 0) ? XL6_MODULE_PREPARE_BUSY : XL6_MODULE_PREPARE_READY");
}

static bool xl6IrCgenRawReturnParameters(const XL6_IrModule* module,const XL6_IrFunction* function)
{
    const XL6_IrCallTarget* call=xl6IrCallTargetGet(module,function->symbol);
    if (!call || call->kind!=XL6_IR_CALL_TARGET_INTERNAL || call->variadicAbi!=XL6_IR_CALL_VARIADIC_NONE ||
        call->parameterCount!=function->parameterCount) return false;
    for (size_t p=0;p<call->parameterCount;++p) {
        const XL6_IrType* type=xl6IrTypeGet(&module->types,call->parameterTypes[p]);
        if (!type || call->parameterPhysicalAbis[p]!=XL6_IR_CALL_PARAMETER_PHYSICAL_DIRECT) return false;
        if (call->parameterAbis[p]==XL6_IR_PARAMETER_ABI_VALUE && type->ownershipAbi==XL6_IR_OWNERSHIP_ABI_TRIVIAL)
            continue;
        if (call->parameterAbis[p]!=XL6_IR_PARAMETER_ABI_BORROW ||
            type->kind!=XL6_IR_TYPE_CLASS || type->foreignLifetime!=XL6_FOREIGN_LIFETIME_OWNED) return false;
    }
    return true;
}

static int xl6IrCgenEmitRawPrototype(XL6_Output* out,const XL6_IrModule* module,
    const XL6_IrFunction* function,bool bytes)
{
    xl6OutputPrintf(out,"static %s xlir_raw_%u(",
        bytes ? "xlir_result_bytes_raw" : "xlir_result_foreign_raw",(unsigned)function->symbol);
    if (!function->parameterCount) xl6OutputPuts("void",out);
    for (size_t p=0;p<function->parameterCount;++p) {
        const char* type=xl6IrCgenFunctionParameterType(module,function,p);
        if (!type) return 0;
        xl6OutputPrintf(out,"%s%s s%u",p ? ", " : "",type,
            (unsigned)module->functionParameters[function->firstParameter+p]);
    }
    xl6OutputPuts(")",out);
    return !xl6OutputHasFailed(out);
}

static int xl6IrCgenEmitRawPromotion(XL6_Output* out,const XL6_IrModule* module,
    const XL6_IrFunction* function,XL6_IrLocalForeignReturn raw,XL6_DiagList* diags)
{
    const XL6_IrType* type=xl6IrTypeGet(&module->types,function->returnType);
    const char* result=xl6IrCgenErrorResultType(module,function->returnType);
    if (!type || !result || !xl6IrCgenEmitPrototype(out,module,function,diags)) return 0;
    xl6OutputPrintf(out,"\n{\n    %s raw=xlir_raw_%u(",
        raw.bytes ? "xlir_result_bytes_raw" : "xlir_result_foreign_raw",(unsigned)function->symbol);
    for (size_t p=0;p<function->parameterCount;++p)
        xl6OutputPrintf(out,"%ss%u",p ? ", " : "",(unsigned)module->functionParameters[function->firstParameter+p]);
    xl6OutputPrintf(out,");\n    if (!raw.ok) return (%s){false};\n",result);
    if (raw.bytes) {
        xl6OutputPrintf(out,"    xvalue* boxed=xl6COutputBytesBoxV1(raw.value);\n"
            "    return (%s){boxed!=NULL,boxed};\n}\n\n",result);
        return !xl6OutputHasFailed(out);
    }
    const XL6_IrCallTarget* destroy=raw.destroy;
    xl6OutputPrintf(out,"    xl6_error_scope promotion={0};\n"
        "    if (!xl6ForeignCallBegin(&promotion)) {\n"
        "        xerror* first=xrtTakeError(); %s((%s)raw.value); xrtSetErrorTake(first);\n"
        "        return (%s){false};\n    }\n"
        "    XL6_ForeignView* view=xl6ForeignViewCreateRootV1(raw.value,&%s,xlir_code_owner.size ? &xlir_code_owner : NULL);\n"
        "    if (!view) { xl6ErrorScopeCaptureFailure(&promotion); %s((%s)raw.value); }\n"
        "    xl6_error_result outcome=xl6ErrorScopeEnd(&promotion);\n"
        "    if (!outcome.ok) {\n"
        "        if (view) xl6ForeignViewDropValueV1(view);\n"
        "        xrtSetErrorTake(outcome.error); return (%s){false};\n    }\n"
        "    return (%s){true,view};\n}\n\n",destroy->cName,type->cName,result,type->foreignPolicy,
        destroy->cName,type->cName,result,result);
    return !xl6OutputHasFailed(out);
}

static bool xl6IrCgenSingleReleaseScope(const XL6_IrInstruction* ins,size_t begin,size_t blockEnd)
{
    return blockEnd-begin>=4 && ins[0].kind==XL6_IR_INSTR_CLEANUP_BEGIN && ins[1].kind==XL6_IR_INSTR_RELEASE &&
        ins[2].kind==XL6_IR_INSTR_CLEANUP_CAPTURE && ins[3].kind==XL6_IR_INSTR_CLEANUP_END &&
        ins[0].errorScope==begin+1 && ins[1].errorScope==ins[0].errorScope &&
        ins[2].errorScope==ins[0].errorScope && ins[3].errorScope==ins[0].errorScope;
}

/* A checked length's success edge has just observed an empty diagnostic.
 * Only straight-line C scalar evaluation and omitted releases may intervene. */
static bool xl6IrCgenTextReleaseAfterCheckedLength(const XL6_IrModule* module,
    const XL6_IrFunction* function,const XL6_IrBlock* block,size_t cleanup,
    const XL6_IrCgenTextSlot* text)
{
    if (text->checkedLengthSuccess != (XL6_IrBlockId)(block-module->blocks+1)) return false;
    for (size_t i=block->firstInstruction;i<cleanup;++i) {
        const XL6_IrInstruction* ins=&module->instructions[i];
        if (ins->kind==XL6_IR_INSTR_RELEASE) {
            const XL6_IrCgenTextSlot* released=xl6IrCgenTextSlot(module,xl6IrCgenStorageGet(module,ins->targetSymbol));
            if (!released || !xl6IrCgenTextReleaseOmitted(released,i)) return false;
        } else if (ins->kind==XL6_IR_INSTR_STORE) {
            if (!xl6IrCgenScalarType(module,ins->type) || !xl6IrCgenDirectScalarStore(module,function,ins))
                return false;
        } else if (ins->kind==XL6_IR_INSTR_SCALAR_CONVERT ||
                   !xl6IrCgenPureScalar(module,function,ins)) return false;
    }
    return true;
}

/* A stack slot has no destructor to emit, but the deferred-cleanup safe
 * point may still fail. Let its result drive the sole error test directly. */
static void xl6IrCgenPlanStackCleanupBranches(const XL6_IrModule* module,const XL6_IrFunction* function)
{
    XL6_IrCgenValueIndex* table=xl6IrCgenActiveValues;
    if (!table || table->module!=module) return;
    for (size_t b=function->firstBlock;b<function->firstBlock+function->blockCount;++b) {
        const XL6_IrBlock* block=&module->blocks[b];
        if (block->instructionCount<5) continue;
        size_t end=block->firstInstruction+block->instructionCount;
        const XL6_IrInstruction* cleanup=&module->instructions[end-5];
        const XL6_IrInstruction* test=cleanup+4;
        if (test->kind!=XL6_IR_INSTR_ERROR_TEST || test->operandCount!=1 ||
            !xl6IrCgenSingleReleaseScope(cleanup,end-5,end) ||
            module->operands[test->firstOperand]!=cleanup[3].result) continue;
        const XL6_IrCgenArraySlot* array=xl6IrCgenPrivateArraySlot(module,
            xl6IrCgenStorageGet(module,cleanup[1].targetSymbol));
        XL6_IrCgenValueSite* result=&table->sites[cleanup[3].result];
        if (array && array->onStack && !result->reassigned && result->useCount==1)
            result->stackCleanupBranch=true;
    }
}

static bool xl6IrCgenLocalLeafCleanup(const XL6_IrModule* module,
    const XL6_IrLocalForeignPlan* plan,XL6_SymbolId symbol)
{
    if (!plan->owners) return false;
    const XL6_IrStorage* slot=xl6IrCgenStorageGet(module,symbol);
    const XL6_IrLocalForeignOwner* owner=slot ? xl6IrLocalForeignStorage(plan,slot-module->storages) : NULL;
    const XL6_IrNode* drop=owner && owner->destroy ? xl6IrNodeGet(module,owner->destroy->declaration) : NULL;
    return drop && xl6ForeignCallIsLocalDrop(&drop->foreignCall);
}

/* The bounded read has only its normal edge at runtime. Keep its private
 * scalar continuation beside the read when it rejoins the next emitted block. */
static const XL6_IrBlock* xl6IrCgenBoundedReadContinuation(const XL6_IrModule* module,
    const XL6_IrFunction* function,size_t blockIndex,const XL6_IrLocalForeignPlan* plan,
    XL6_IrCgenBoundedRead* read)
{
    const XL6_IrBlock* block=&module->blocks[blockIndex];
    if (block->instructionCount<2) return NULL;
    size_t accessIndex=block->firstInstruction+block->instructionCount-2;
    const XL6_IrInstruction* access=&module->instructions[accessIndex];
    const XL6_IrInstruction* test=access+1;
    XL6_IrBlockId following=(XL6_IrBlockId)(blockIndex+2);
    if (access->kind!=XL6_IR_INSTR_RUNTIME_CALL || access->operandCount!=2 ||
        test->trueTarget<=following) return NULL;
    const XL6_IrCgenValueSite* site=xl6IrCgenValueSite(module,access->result);
    bool stackArray=site && site->stackArrayOp==XL6_STACK_ARRAY_AT;
    XL6_IrValueId managedView=access->runtimeOp==XL6_IR_RUNTIME_BYTES_AT
        ? xl6IrCgenManagedByteLoopView(module,access->result) : 0;
    if (!stackArray && !managedView && (!plan->owners || access->runtimeOp!=XL6_IR_RUNTIME_BYTES_AT)) return NULL;
    const XL6_IrBlock* next=xl6IrCgenUniqueCheckedSuccess(module,function,test,access->result);
    if (!next || next->instructionCount<2) return NULL;
    size_t end=next->firstInstruction+next->instructionCount-1;
    if (module->instructions[end].kind!=XL6_IR_INSTR_JUMP ||
        module->instructions[end].trueTarget!=following) return NULL;
    for (size_t i=next->firstInstruction;i<end;++i) {
        const XL6_IrInstruction* ins=&module->instructions[i];
        if (xl6IrCgenPureScalar(module,function,ins)) continue;
        if (!xl6IrCgenScalarType(module,ins->type) || !xl6IrCgenDirectScalarStore(module,function,ins))
            return NULL;
    }
    XL6_IrValueId buffer;
    XL6_IrCgenBoundedReadMode mode;
    if (stackArray) {
        buffer=site->arrayView;
        mode=XL6_CGEN_BOUNDED_STACK_ARRAY;
    } else if (managedView) {
        buffer=managedView;
        mode=XL6_CGEN_BOUNDED_MANAGED_BYTES;
    } else {
        const XL6_IrInstruction* bytes=xl6IrCgenValueDefinition(module,module->operands[access->firstOperand],NULL);
        if (!xl6IrCgenRawBytesRangeIndex(module,function,access,accessIndex,bytes,plan,&buffer)) return NULL;
        mode=XL6_CGEN_BOUNDED_RAW_BYTES;
    }
    *read=(XL6_IrCgenBoundedRead){access->result,buffer,module->operands[access->firstOperand+1],mode,false};
    return next;
}

typedef struct XL6_IrCgenBoundedReadBlock {
    const XL6_IrBlock* continuation;
    XL6_IrCgenBoundedRead expression;
    bool inlined;
} XL6_IrCgenBoundedReadBlock;

/* The read and the fused successor share one scalar expression window.
 * Forward through the first write only. Later operands must still observe
 * the original read when an earlier statement changes a local slot. */
static void xl6IrCgenPlanBoundedReadExpr(const XL6_IrModule* module,
    const XL6_IrFunction* function,const XL6_IrBlock* block,const XL6_IrBlock* continuation,
    XL6_IrCgenBoundedRead* read)
{
    XL6_IrCgenValueIndex* table=xl6IrCgenActiveValues;
    if (!table || table->module!=module) {
        read->value=0;
        return;
    }
    size_t accessIndex=block->firstInstruction+block->instructionCount-2;
    const XL6_IrInstruction* access=&module->instructions[accessIndex];
    const XL6_IrInstruction* buffer=xl6IrCgenValueDefinition(module,module->operands[access->firstOperand],NULL);
    size_t first=continuation->firstInstruction;
    size_t end=first+continuation->instructionCount-1;
    size_t barrier=first;
    while (barrier<end && xl6IrCgenPureScalar(module,function,&module->instructions[barrier])) ++barrier;
    if (barrier<end && xl6IrCgenDirectScalarStore(module,function,&module->instructions[barrier])) ++barrier;

    XL6_IrCgenValueSite* result=&table->sites[access->result];
    bool forwardRead=false;
    /* The first use is the removed ERROR_TEST. The only remaining use
     * must print the value through the scalar emitter before a write. */
    if (!result->reassigned && result->useCount==2 && result->firstUse==accessIndex+2) {
        for (size_t i=first;i<barrier && !forwardRead;++i) {
            const XL6_IrInstruction* ins=&module->instructions[i];
            for (size_t p=0;p<ins->operandCount;++p) {
                if (module->operands[ins->firstOperand+p]!=access->result) continue;
                forwardRead=true;
                result->scalarDepth=1;
                break;
            }
        }
    }
    if (!forwardRead) read->value=0;
    else if (read->mode!=XL6_CGEN_BOUNDED_RAW_BYTES) {
        XL6_IrValueId element=xl6IrCgenForwardLoopElement(module,function,continuation,read->value);
        if (element) {
            read->value=element;
            read->elidedBinding=true;
        }
    }
    /* The immutable buffer load is transparent to neighboring scalar
     * loads. A store, call or other effect still ends the window. */
    for (size_t i=accessIndex;i>block->firstInstruction;) {
        const XL6_IrInstruction* ins=&module->instructions[--i];
        if (ins==buffer) continue;
        if (!xl6IrCgenPureScalar(module,function,ins)) break;
        if (ins->kind!=XL6_IR_INSTR_LOAD) continue;
        XL6_IrCgenValueSite* site=&table->sites[ins->result];
        if (site->useCount!=1 || site->reassigned || site->stackArrayOp) continue;
        size_t use=site->firstUse-1;
        if ((use==accessIndex && ins->result==read->subscript) ||
            (use>=first && use<barrier)) site->scalarDepth=1;
    }
}

enum { XL6_CGEN_READ_MEMBER=1, XL6_CGEN_READ_CALL=2, XL6_CGEN_READ_EXIT=4 };

static bool xl6IrCgenHasBackwardEdge(const XL6_IrModule* module,const XL6_IrFunction* function)
{
    for (size_t b=function->firstBlock;b<function->firstBlock+function->blockCount;++b) {
        const XL6_IrBlock* block=&module->blocks[b];
        if (!block->instructionCount) continue;
        const XL6_IrInstruction* end=&module->instructions[block->firstInstruction+block->instructionCount-1];
        if (end->trueTarget && end->trueTarget<=b+1) return true;
        if (end->kind==XL6_IR_INSTR_BRANCH && end->falseTarget && end->falseTarget<=b+1) return true;
    }
    return false;
}

static unsigned char* xl6IrCgenPlanNativeReads(const XL6_IrModule* module,const XL6_IrFunction* function,
    const XL6_IrLocalForeignPlan* localOwner)
{
    unsigned char* candidate=NULL;
    unsigned char* readBlocks=NULL;
    bool found=false;
    /* Give a loop first use of its reads, then share the remaining forward
     * paths. One scope record serves all disjoint regions in the function. */
    for (unsigned pass=0;pass<2;++pass) {
        bool forward=pass!=0;
        size_t unplanned=0;
        for (size_t b=0;b<function->blockCount;++b) {
            if (readBlocks && (readBlocks[b]&XL6_CGEN_READ_MEMBER)) continue;
            const XL6_IrBlock* block=&module->blocks[function->firstBlock+b];
            if (block->instructionCount<2) continue;
            size_t site=block->firstInstruction+block->instructionCount-2;
            const XL6_IrInstruction* call=&module->instructions[site];
            if (call->kind!=XL6_IR_INSTR_CALL || !call->operandCount) continue;
            const XL6_IrCallTarget* target=xl6IrCallTargetGet(module,call->targetSymbol);
            if (!target || target->kind!=XL6_IR_CALL_TARGET_EXTERN_C ||
                target->executionBoundaryAbi!=XL6_IR_CALL_EXECUTION_FOREIGN_NONBLOCKING ||
                target->outputResultAbi!=XL6_IR_CALL_OUTPUT_RESULT_INT_STATUS) continue;
            size_t receiver;
            const XL6_IrInstruction* input=xl6IrCgenValueDefinition(module,module->operands[call->firstOperand],&receiver);
            if (!input || xl6IrLocalForeignInstruction(localOwner,receiver)) continue;
            if (!candidate) {
                if (!forward) forward=!xl6IrCgenHasBackwardEdge(module,function);
                candidate=calloc(function->blockCount,1);
            }
            if (!readBlocks) readBlocks=calloc(function->blockCount,1);
            if (!candidate || !readBlocks) break;
            if (!xl6IrForeignReadLoop(module,function,site,candidate,forward)) {
                ++unplanned;
                continue;
            }

            bool overlaps=false;
            for (size_t m=0;m<function->blockCount;++m) {
                if (!(candidate[m]&XL6_CGEN_READ_MEMBER)) continue;
                /* A forward entry can release the preceding region before
                 * reusing the same scope record for its own first read. */
                if (readBlocks[m] && !(forward && m==b && readBlocks[m]==XL6_CGEN_READ_EXIT)) {
                    overlaps=true;break;
                }
                const XL6_IrBlock* member=&module->blocks[function->firstBlock+m];
                const XL6_IrInstruction* term=&module->instructions[member->firstInstruction+member->instructionCount-1];
                XL6_IrBlockId edges[]={term->trueTarget,term->falseTarget};
                for (size_t e=0;e<2;++e) {
                    if (edges[e]<=function->firstBlock || edges[e]>function->firstBlock+function->blockCount) continue;
                    size_t to=edges[e]-function->firstBlock-1;
                    if (!(candidate[to]&XL6_CGEN_READ_MEMBER)) {
                        candidate[to]|=XL6_CGEN_READ_EXIT;
                        overlaps|=(readBlocks[to]&XL6_CGEN_READ_MEMBER)!=0;
                    }
                }
            }
            if (overlaps) {
                ++unplanned;
                continue;
            }
            found=true;
            for (size_t m=0;m<function->blockCount;++m) readBlocks[m]|=candidate[m];
        }
        if (forward || !candidate || !readBlocks || unplanned<2) break;
    }
    free(candidate);
    if (found) return readBlocks;
    free(readBlocks);
    return NULL;
}

static XL6_IrCgenBoundedReadBlock* xl6IrCgenPlanBoundedReadBlocks(const XL6_IrModule* module,
    const XL6_IrFunction* function,const XL6_IrLocalForeignPlan* owners,const unsigned char* readBlocks)
{
    XL6_IrCgenBoundedReadBlock* plan=NULL;
    for (size_t b=0;b+1<function->blockCount;++b) {
        if ((readBlocks && readBlocks[b]) || (plan && (plan[b].inlined || plan[b+1].inlined))) continue;
        XL6_IrCgenBoundedRead read;
        const XL6_IrBlock* continuation=xl6IrCgenBoundedReadContinuation(module,function,
            function->firstBlock+b,owners,&read);
        if (!continuation) continue;
        size_t target=(size_t)(continuation-module->blocks)-function->firstBlock;
        if ((readBlocks && readBlocks[target]) || (plan && plan[target].inlined)) continue;
        if (!plan) plan=calloc(function->blockCount,sizeof(*plan));
        if (!plan) break;
        plan[target].inlined=true;
        plan[b].continuation=continuation;
        xl6IrCgenPlanBoundedReadExpr(module,function,&module->blocks[function->firstBlock+b],continuation,&read);
        plan[b].expression=read;
    }
    return plan;
}

/* A proven byte preheader has just initialized the ordinal to zero and
 * the limit to the checked length. Test that length at its definition
 * instead of jumping through the header and reloading both locals. */
static bool xl6IrCgenEmitManagedByteEntry(XL6_Output* out,const XL6_IrModule* module,
    const XL6_IrFunction* function,const XL6_IrBlock* block,const XL6_IrInstruction* jump,
    const XL6_IrCgenBoundedReadBlock* plan)
{
    if (!plan || jump->kind!=XL6_IR_INSTR_JUMP || block->instructionCount<6) return false;
    const XL6_IrInstruction* length=jump-4;
    if (length->kind!=XL6_IR_INSTR_RUNTIME_CALL || length->runtimeOp!=XL6_IR_RUNTIME_BYTES_LENGTH ||
        !length->result || xl6IrCgenManagedByteLoopView(module,length->result)!=length->result) return false;
    const XL6_IrInstruction* branch=xl6IrCgenByteLoopLast(module,jump->trueTarget);
    if (!plan[branch->trueTarget-1-function->firstBlock].continuation) return false;
    for (const XL6_IrInstruction* ins=branch-3;ins<branch;++ins)
        if (!xl6IrCgenForwardedScalar(module,ins->result)) return false;
    xl6OutputPrintf(out,"    if (v%u == 0) goto b%u;\n    goto b%u;\n",length->result,
        (unsigned)branch->falseTarget,(unsigned)branch->trueTarget);
    return true;
}

#include "src/cgen/xl6_ir_cgen_local_loops.c"

/* Many failing operations unwind the same live slots. Reuse only an
 * already emitted, standalone block: the caller still emits its own error
 * creation and any preceding effects. The verified scope IDs are local to
 * each copy. Compare the physical releases, including site-specific text
 * elision, and never redirect a catch, finally or suspended exception. */
enum { XL6_CGEN_UNWIND_BUCKETS = 8 };
typedef struct XL6_IrCgenUnwind {
    XL6_IrBlockId block;
    size_t releases;
} XL6_IrCgenUnwind;

static XL6_IrBlockId xl6IrCgenSharedUnwind(const XL6_IrModule* module,
    const XL6_IrBlock* block,size_t first,size_t count,XL6_IrCgenUnwind* cache,bool arrays)
{
    const XL6_IrInstruction* tail=module->instructions+first;
    if (count<3 || tail[0].errorScope!=first+1 ||
        tail[count-2].kind!=XL6_IR_INSTR_ERROR_UNWIND_END ||
        tail[count-2].errorScope!=first+1 || tail[count-1].kind!=XL6_IR_INSTR_THROW)
        return 0;
    /* A failed operation may also unwind a temporary private array view.
     * Skip only a leading run that the release emitter renders as empty.
     * Keep the actual owner and any later releases in their original order. */
    size_t start=1;
    while (arrays && start<count-2 && tail[start].kind==XL6_IR_INSTR_RELEASE &&
        tail[start].errorScope==first+1 && !tail[start].pendingException &&
        xl6IrCgenArrayReleaseOmitted(xl6IrCgenPrivateArraySlot(module,
            xl6IrCgenStorageGet(module,tail[start].targetSymbol)))) ++start;
    size_t releases=count-2-start;
    /* A collision only replaces a candidate. No allocation or scan of
     * earlier blocks, even for functions with many distinct exit plans. */
    XL6_IrCgenUnwind* entry=&cache[releases%XL6_CGEN_UNWIND_BUCKETS];
    const XL6_IrBlock* prior=entry->block ? &module->blocks[entry->block-1] : NULL;
    bool match=prior && entry->releases==releases;
    for (size_t k=start;k<count-2;++k) {
        const XL6_IrInstruction* release=tail+k;
        if (release->kind!=XL6_IR_INSTR_RELEASE || release->errorScope!=first+1 ||
            release->pendingException || !release->targetSymbol) return 0;
        if (!match) continue;
        size_t index=prior->firstInstruction+prior->instructionCount-(count-k);
        const XL6_IrInstruction* other=module->instructions+index;
        match=release->targetSymbol==other->targetSymbol && release->type==other->type;
        if (match) {
            const XL6_IrCgenTextSlot* text=xl6IrCgenTextSlot(module,
                xl6IrCgenStorageGet(module,release->targetSymbol));
            if (text && xl6IrCgenTextReleaseOmitted(text,first+k)!=xl6IrCgenTextReleaseOmitted(text,index))
                match=false;
        }
    }
    if (match) return entry->block;
    if (first==block->firstInstruction) {
        entry->block=(XL6_IrBlockId)(block-module->blocks+1);
        entry->releases=releases;
    }
    return 0;
}

/* A getter can supply a diagnostic even with a usable native result.
 * When the ambient slot was empty, late binding takes that diagnostic.
 * Transfer it to the first failure before any destructor can run. */
static void xl6IrCgenEmitLocalAccessSupport(XL6_Output* out)
{
    xl6OutputPuts(
        "static inline bool xlir_array_access_end(xl6_foreign_error_scope* bound,bool valid,bool missing)\n"
        "{\n"
        "    xl6_foreign_error_scope local;\n"
        "    if (!bound) {\n"
        "        bound=&local;\n"
        "        if (!xl6ForeignCallBegin(bound)) abort();\n"
        "        if (local.previous_diagnostic) {\n"
        "            local.pending=local.previous_diagnostic;\n"
        "            local.previous_diagnostic=NULL; local.failed=true;\n"
        "        }\n"
        "    }\n"
        "    if (!valid) xrtSetErrorKind(XERR_RANGE);\n"
        "    if (missing && !bound->failed && !xrtGetError()) xrtSetErrorKind(XERR_STATE);\n"
        "    xl6_foreign_error_result r=xl6ForeignCallEnd(bound);\n"
        "    if (!r.ok) xrtSetErrorTake(r.error);\n"
        "    return r.ok;\n"
        "}\n",out);
}

/* A private typed int array has no user copy hooks and cannot be
 * published. Only successful scalar accesses are leaves. Bind the
 * ordinary scope before touching an ambient diagnostic or reporting
 * an invalid index, and retain the original checked snapshot retry. */
static bool xl6IrCgenEmitLocalArrayLeaf(XL6_Output* out,const XL6_IrModule* module,
    const XL6_IrInstruction* ins)
{
    bool count=ins->runtimeOp==XL6_IR_RUNTIME_XVALUE_COUNT;
    bool capacity=ins->runtimeOp==XL6_IR_RUNTIME_XVALUE_TYPED_COLLECTION_METHOD &&
        ins->typedCollectionOp==XL6_IR_TYPED_COLLECTION_CAPACITY;
    bool set=ins->runtimeOp==XL6_IR_RUNTIME_XVALUE_ARRAY_SET_I64_NEW;
    bool read=ins->runtimeOp==XL6_IR_RUNTIME_XVALUE_ARRAY_AT_I64_INTEGER;
    if ((!count && !capacity && !set && !read) || !ins->operandCount) return false;
    const XL6_IrValueId* args=module->operands+ins->firstOperand;
    const XL6_IrCgenValueSite* input=xl6IrCgenValueSite(module,args[0]);
    if (!input || !input->localI64Array ||
        xl6IrCallInstructionErrorPhysicalAbi(module,ins)!=XL6_IR_CALL_ERROR_PHYSICAL_FOREIGN_SCOPE) return false;
    unsigned array=args[0],result=ins->result;
    if (read) {
        const XL6_IrInstruction* load=xl6IrCgenValueDefinition(module,array,NULL);
        const XL6_IrStorage* slot=load ? xl6IrCgenStorageGet(module,load->targetSymbol) : NULL;
        if (slot && xl6IrCgenActiveValues->arraySlots[slot-module->storages].borrowedSnapshot) return false;
    }
    xl6OutputPuts("    { xl6_foreign_error_scope errors;\n"
        "      xl6_foreign_error_scope* bound=xrtGetError() ? &errors : NULL;\n"
        "      if (bound && !xl6ForeignCallBegin(bound)) abort();\n",out);
    if (count || capacity) {
        xl6OutputPrintf(out,"      size_t n=%s(v%u);\n"
            "      bool valid=n<=INT64_MAX;\n"
            "      v%u=valid ? (int64_t)n : 0;\n",
            count ? "xrtTypedArrayCount" : "xrtTypedArrayCapacity",array,result);
    } else {
        xl6OutputPrintf(out,"      size_t at; bool valid=xl6ArrayIndexTryV1(v%u,xrtTypedArrayCount(v%u),false,&at);\n"
            "      %sint64_t* items=valid ? (%sint64_t*)%s(v%u%s) : NULL;\n",
            (unsigned)args[1],array,set ? "" : "const ",set ? "" : "const ",
            set ? "xrtTypedArrayData" : "xrtTypedArrayConstGet",array,set ? "" : ",at");
        if (set) {
            const XL6_IrInstruction* box=xl6IrCgenValueDefinition(module,args[2],NULL);
            xl6OutputPrintf(out,"      v%u=items!=NULL; if (items) items[at]=v%u;\n",
                result,(unsigned)module->operands[box->firstOperand]);
        } else xl6OutputPrintf(out,"      v%u=items ? *items : 0;\n",result);
    }
    xl6OutputPrintf(out,
        "      if ((!bound && %s && !xrtGetError()) ? xl6ErrorScopeCompleteLeafCleanupV1()\n"
        "          : xlir_array_access_end(bound,valid,%s)) goto b%u;\n      ",
        (read || set) ? "items" : "valid",read ? "!items" : set ? "valid && !items" : "false",
        (unsigned)ins[1].trueTarget);
    xl6IrCgenEmitErrorSource(out,module,ins);
    xl6OutputPrintf(out,"goto b%u; }\n",(unsigned)ins[1].falseTarget);
    return true;
}

static int xl6IrCgenEmitFunction(
    XL6_Output* out, const XL6_IrModule* module,
    const XL6_IrFunction* function,
    const XL6_IrCgenOptions* options, XL6_DiagList* diags,
    const XL6_IrLocalForeignReturn* rawReturns,bool rawEntry,XL6_IrCgenWriteLocals* emitted)
{
    size_t i;
    const XL6_IrClosureTarget* closure = (function->kind == XL6_IR_FUNCTION_MODULE_INIT ||
                                         function->kind == XL6_IR_FUNCTION_MODULE_FINI)
        ? NULL : xl6IrCgenClosureTargetGet(module, function->symbol);
    const unsigned prof=xl6ProfileFunction(options,module,function);
    const XL6_IrInstruction* forwarding = !rawEntry && !closure && !(options && options->debugMode)
        ? xl6IrDirectCForwardingCall(module, function) : NULL;
    if (forwarding && (prof || xl6ProfileNative(options,module,forwarding))) forwarding=NULL;
    if (forwarding && xl6IrCallTargetGet(module,forwarding->targetSymbol)->foreignOperationAbi==XL6_IR_FOREIGN_OPERATION_FIELD_CALL)forwarding=NULL;
    if (forwarding) {
        const XL6_IrCallTarget* target = xl6IrCallTargetGet(module, forwarding->targetSymbol);
        if (!xl6IrCgenEmitPrototype(out, module, function, diags)) return 0;
        xl6OutputPuts("\n{\n", out);
        for (i = 0; i < function->parameterCount; ++i)
            xl6OutputPrintf(out, "    (void)s%u;\n", (unsigned)module->functionParameters[function->firstParameter + i]);
        if(!xl6IrForeignOperationInvokesFunction(target->foreignOperationAbi)){
            bool dereference=target->foreignOperationAbi==XL6_IR_FOREIGN_OPERATION_DEREF_READ || target->foreignOperationAbi==XL6_IR_FOREIGN_OPERATION_DEREF_WRITE;
            if(dereference)xl6OutputPrintf(out,"    %s*s%u",function->returnType ? "return " : "",(unsigned)xl6IrDirectCForwardingArgument(module,forwarding,0));
            else xl6OutputPrintf(out,"    %ss%u->%s",function->returnType ? "return " : "",
                (unsigned)xl6IrDirectCForwardingArgument(module,forwarding,0),target->cName);
            if(target->foreignOperationAbi==XL6_IR_FOREIGN_OPERATION_FIELD_WRITE || target->foreignOperationAbi==XL6_IR_FOREIGN_OPERATION_DEREF_WRITE)
                xl6OutputPrintf(out," = s%u",(unsigned)xl6IrDirectCForwardingArgument(module,forwarding,1));
            xl6OutputPuts(";\n}\n\n",out);return !xl6OutputHasFailed(out);
        }
        xl6OutputPrintf(out, "    %s%s(", function->returnType ? "return " : "", target->cName);
        for (i = 0; i < forwarding->operandCount; ++i) {
            if (i) xl6OutputPuts(", ", out);
            xl6OutputPrintf(out, "s%u", (unsigned)xl6IrDirectCForwardingArgument(module, forwarding, i));
        }
        xl6OutputPuts(");\n}\n\n", out);
        return !xl6OutputHasFailed(out);
    }
    if ( function->kind == XL6_IR_FUNCTION_MODULE_INIT ) {
        xl6OutputPuts("static int xlir_module_initialized = 0;\n\n", out);
        if (module->abi.continuationAbi != XL6_IR_MODULE_CONTINUATION_NONE)
            xl6OutputPuts("static int xlir_module_initializing;\n"
                "static int xlir_module_init_body(void);\n"
                "static int xlir_module_init(void)\n"
                "{ int ok; if (xlir_module_initialized == 2) return 1;\n"
                "  if (xlir_module_initializing) return 0;\n"
                "  xlir_module_initializing = 1; ok = xlir_module_init_body();\n"
                "  xlir_module_initializing = 0; return ok; }\n", out);
        /* Preflight leaves graph-owned services to their exact adapters.
         * Blocking teardown drains them before the IR global finalizer;
         * retirement steps retain the nonblocking BUSY contract. */
        xl6OutputPuts("static inline XL6_ModulePrepareResult xlir_module_prepare_resources(bool teardown, bool wait)\n{\n"
            "    (void)teardown; (void)wait;\n", out);
        if (module->abi.continuationAbi != XL6_IR_MODULE_CONTINUATION_NONE)
            xl6OutputPuts("    if (xlir_module_initializing) return XL6_MODULE_PREPARE_BUSY;\n", out);
        xl6OutputPuts("    if (xlir_module_initialized == 0) return XL6_MODULE_PREPARE_READY;\n"
            "    if (xlir_module_initialized != 1 && xlir_module_initialized != 2) return XL6_MODULE_PREPARE_BUSY;\n", out);
        if (module->abi.executorOwnershipAbi != XL6_IR_MODULE_EXECUTOR_OWNERSHIP_NONE ||
            module->abi.executionOwnershipAbi != XL6_IR_MODULE_EXECUTION_OWNERSHIP_NONE ||
            module->abi.taskPoolOwnershipAbi != XL6_IR_MODULE_TASK_POOL_OWNERSHIP_NONE) {
            xl6OutputPuts("    XL6_ModulePrepareResult prepared = XL6_MODULE_PREPARE_READY;\n"
                "    xl6_error_scope xlir_preparation = {0};\n"
                "    if (!xl6ErrorScopeBegin(&xlir_preparation)) return XL6_MODULE_PREPARE_FAILED;\n",out);
            xl6OutputPuts("    for (int stage = 0; stage < (wait ? 2 : 1); ++stage) {\n"
                "        prepared = XL6_MODULE_PREPARE_READY;\n",out);
            xl6IrCgenEmitResourcePreparePass(out,module);
            xl6OutputPuts("        if (prepared != XL6_MODULE_PREPARE_BUSY || xlir_preparation.failed) break;\n",out);
            xl6OutputPuts("    }\n"
                "    xl6_error_result outcome = xl6ErrorScopeEnd(&xlir_preparation);\n"
                "    if (!outcome.ok) { xl6ErrorScopePropagateFailure(outcome); return XL6_MODULE_PREPARE_FAILED; }\n"
                "    return prepared;\n",out);
        } else xl6OutputPuts("    return XL6_MODULE_PREPARE_READY;\n",out);
        xl6OutputPuts("}\n"
            "static inline XL6_ModulePrepareResult xlir_module_prepare_retirement(void)\n"
            "{ return xlir_module_prepare_resources(false, false); }\n", out);
        xl6OutputPuts(module->abi.continuationAbi != XL6_IR_MODULE_CONTINUATION_NONE
            ? "static int xlir_module_init_body(void)\n{\n"
            : "static int xlir_module_init(void)\n{\n", out);
        if (options && options->profile && !options->emitMainWrapper)
            xl6OutputPuts("    if (!xpr_start()) return 0;\n",out);
        if (module->abi.codeOwnerAbi == XL6_IR_MODULE_CODE_OWNER_BIND_BEFORE_INIT)
            xl6OutputPuts("    xlir_code_owner_sealed = 1;\n", out);
        if ( module->abi.finalizerFunction != 0 )
            xl6OutputPuts("    if (xlir_module_initialized == 2) return 1;\n"
                           "    if (xlir_module_initialized != 0) return 0;\n", out);
        else xl6OutputPuts("    if (xlir_module_initialized) return 1;\n", out);
        if (module->abi.continuationAbi != XL6_IR_MODULE_CONTINUATION_NONE)
            xl6OutputPuts("    xlir_continuation_executor = xl6ContinuationExecutorCreateFixedV1(XLIR_CONTINUATION_CAPACITY, XLIR_CONTINUATION_WORKERS);\n"
                "    if (xlir_continuation_executor == NULL) return 0;\n", out);
        if(module->abi.deadlineOwnershipAbi==XL6_IR_MODULE_DEADLINE_OWNERSHIP_RESIDENT_BINDINGS_JOIN_V1)
            xl6OutputPuts("    xlir_deadline_source = xl6DeadlineServiceCreateV1(XLIR_DEADLINE_CAPACITY);\n"
                "    if (xlir_deadline_source == NULL) { xerror* pending = xrtTakeError();\n"
                "        if (!xlir_continuation_quiesce(true)) xlir_module_initialized = 1;\n"
                "        xrtSetErrorTake(pending); return 0; }\n",out);
        if (module->abi.taskPoolAbi != XL6_IR_MODULE_TASK_POOL_NONE) {
            xl6OutputPuts("    if (!xlir_async_pool_activate()) {\n", out);
            if (module->abi.continuationAbi != XL6_IR_MODULE_CONTINUATION_NONE)
                xl6OutputPuts("        xerror* pending = xrtTakeError(); if (!xlir_continuation_quiesce(true)) abort(); xrtSetErrorTake(pending);\n", out);
            xl6OutputPuts("        return 0; }\n", out);
        }
        if ( module->abi.finalizerFunction != 0 )
            xl6OutputPuts("    xlir_module_initialized = 1;\n", out);
        if(module->abi.executionOwnershipAbi==XL6_IR_MODULE_EXECUTION_OWNERSHIP_RESIDENT_SOURCE_V1)
            xl6OutputPuts("    if (!xl6ExecutionModuleInitializeV1(&xlir_execution_source)) {\n"
                "        xlir_module_initialized = 1; return 0; }\n",out);
    }
    bool shortTextViews=(!options || !options->debugMode) &&
        function->kind==XL6_IR_FUNCTION_USER && !closure;
    if ((!options || !options->debugMode) && !closure &&
        (function->kind==XL6_IR_FUNCTION_USER || function->kind==XL6_IR_FUNCTION_MODULE_INIT))
        xl6IrCgenPlanDirectSync(module,function);
    bool hasLocalText=shortTextViews && xl6IrCgenPlanUnboxedText(module,function);
    size_t stackWords=0;
    bool privateArrays=shortTextViews || (function->kind==XL6_IR_FUNCTION_MODULE_INIT && (!options || !options->debugMode));
    bool hasPrivateArrays=privateArrays && ((options && options->arrayScope) ||
        xl6IrCgenPlanPrivateI64Arrays(module,function,&stackWords));
    if (shortTextViews && xl6IrCgenPlanBorrowedXvalueOperands(module,function)) {
        if (xl6IrCgenPlanIndexedStackArrays(module,function,&stackWords)) hasPrivateArrays=true;
    }
    if (hasPrivateArrays) xl6IrCgenPlanStackCleanupBranches(module,function);
    if (shortTextViews) xl6IrCgenPlanScalarExpressions(module,function);
    XL6_IrLocalForeignPlan localOwner={0};
    if (shortTextViews)
        localOwner=xl6IrLocalForeignOwnerPlan(module,function,rawReturns,rawEntry,
            options && options->staticNativeReadLoops);
    bool hasManagedByteLoops=shortTextViews && xl6IrCgenPlanManagedByteLoops(module,function,&localOwner);
    if (rawEntry && !localOwner.result.destroy && !localOwner.result.bytes) {
        free(localOwner.owners);
        return xl6IrCgenDiag(diags,module,function->declaration,"XLIR raw native return proof changed during emission");
    }
    bool needsQueues=false;
    unsigned char* readBlocks=NULL;
    if (options && options->staticNativeReadLoops && !options->debugMode &&
        function->kind==XL6_IR_FUNCTION_USER && !closure) {
        readBlocks=xl6IrCgenPlanNativeReads(module,function,&localOwner);
        for (size_t b=0;b<function->blockCount && !needsQueues;++b) {
            const XL6_IrBlock* block=&module->blocks[function->firstBlock+b];
            for (i=block->firstInstruction;i<block->firstInstruction+block->instructionCount;++i) {
                const XL6_IrInstruction* site=&module->instructions[i];
                if (site->kind!=XL6_IR_INSTR_CALL || !site->operandCount) continue;
                const XL6_IrCallTarget* callee=xl6IrCallTargetGet(module,site->targetSymbol);
                const XL6_IrNode* declaration=callee ? xl6IrNodeGet(module,callee->declaration) : NULL;
                if (!declaration || (!xl6ForeignValueOutputIsStatusLeaf(declaration->foreignCall.valueOutput) &&
                    declaration->foreignCall.borrowedViewResult!=XL6_FOREIGN_VIEW_RESULT_LOCAL_STATUS_LEAF)) continue;
                size_t receiver;
                if ((readBlocks && (readBlocks[b]&XL6_CGEN_READ_CALL) && i+2==block->firstInstruction+block->instructionCount) ||
                    (xl6IrCgenValueDefinition(module,module->operands[site->firstOperand],&receiver) &&
                    xl6IrLocalForeignInstruction(&localOwner,receiver))) { needsQueues=true; break; }
            }
        }
    }
    bool localAccess=false;
    bool arrayWrites=shortTextViews && xl6IrCgenPlanArrayWritesAndSnapshots(module,function,readBlocks,&localAccess);
    XL6_IrCgenWriteLocals writeLocals={0};
    XL6_IrCgenWriteBlock* writes=arrayWrites && !readBlocks
        ? xl6IrCgenPlanArrayWriteLoops(module,function,&writeLocals) : NULL;
    /* Emit each shared array helper immediately before its first caller.
     * The module initializer has already opened its body and never pins. */
    if (function->kind!=XL6_IR_FUNCTION_MODULE_INIT) {
        if (localAccess && !emitted->localAccess) {
            xl6IrCgenEmitLocalAccessSupport(out);
            emitted->localAccess=true;
        }
        if (writeLocals.pinnedSet && !emitted->indexed) {
            xl6IrCgenEmitIndexedWriteSupport(out);
            emitted->indexed=true;
        }
        if (writeLocals.appendSpan && !emitted->appendSpan) {
            xl6IrCgenEmitAppendTailSupport(out);
            emitted->appendSpan=true;
        }
        if (!(rawEntry ? xl6IrCgenEmitRawPrototype(out,module,function,rawReturns[function-module->functions].bytes)
                       : xl6IrCgenEmitPrototype(out,module,function,diags))) {
            free(writes);
            free(readBlocks);
            free(localOwner.owners);
            return 0;
        }
        xl6OutputPuts("\n{\n", out);
        if ( closure != NULL ) xl6OutputPuts("    (void)environment;\n", out);
        if ( function->kind == XL6_IR_FUNCTION_MODULE_FINI ) {
            xl6OutputPuts("    if (xlir_module_initialized != 1 && xlir_module_initialized != 2) ", out);
            if (function->errorAbi == XL6_IR_ERROR_ABI_MAY_RAISE)
                xl6OutputPrintf(out, "return (%s){ true };\n",
                    xl6IrCgenErrorResultType(module, XL6_IR_TYPE_INVALID));
            else xl6OutputPuts("return;\n", out);
            if (module->abi.continuationAbi != XL6_IR_MODULE_CONTINUATION_NONE ||
                module->abi.taskPoolAbi != XL6_IR_MODULE_TASK_POOL_NONE ||
                module->abi.executionOwnershipAbi!=XL6_IR_MODULE_EXECUTION_OWNERSHIP_NONE)
                xl6OutputPrintf(out, "    if (xlir_module_prepare_resources(true, true) != XL6_MODULE_PREPARE_READY) return (%s){ false };\n",
                    xl6IrCgenErrorResultType(module, XL6_IR_TYPE_INVALID));
            xl6OutputPuts("    xlir_module_initialized = 3;\n", out);
        }
    }
    xl6IrCgenDeclareUnwindScope(out, module, function);
    /* A native read-loop exit can emit work before the first IR instruction. */
    if (hasLocalText) xl6IrCgenPlanTextDiagnostics(module,function,readBlocks,XL6_CGEN_READ_EXIT);
    XL6_IrCgenBoundedReadBlock* boundedReadBlocks=(localOwner.owners || hasPrivateArrays || hasManagedByteLoops)
        ? xl6IrCgenPlanBoundedReadBlocks(module,function,&localOwner,readBlocks) : NULL;
    for ( i = 0; i < module->storageCount; ++i ) {
        const XL6_IrStorage* storage = &module->storages[i];
        /* The verified finalizer has no local storage. Its root declaration
         * identity must not duplicate the initializer's temporary arena. */
        if ( function->kind == XL6_IR_FUNCTION_MODULE_FINI ||
             function->kind == XL6_IR_FUNCTION_CLASS_FINI ) break;
        if ( (storage->kind == XL6_IR_STORAGE_LOCAL ||
              storage->kind == XL6_IR_STORAGE_TEMPORARY) &&
             storage->owner == function->declaration ) {
            if (options && options->directNamedCalls && xl6IrCgenClosureType(module,storage->type)) continue;
            const XL6_IrCgenArraySlot* array=xl6IrCgenPrivateArraySlot(module,storage);
            if (array && (array->onStack || array->elidedScalar || array->borrowedValue)) continue;
            const XL6_IrCgenTextSlot* text=xl6IrCgenTextSlot(module,storage);
            if (text && text->owner && text->owner!=storage->symbol) continue;
            XL6_IrTypeId physicalType = storage->cellType !=
                    XL6_IR_TYPE_INVALID
                ? storage->cellType : storage->type;
            const XL6_IrLocalForeignOwner* owner=xl6IrLocalForeignStorage(&localOwner,i);
            const char* type=owner ? (owner->rawBytes ? "xbytesview"
                : xl6IrTypeGet(&module->types,physicalType)->cName) : xl6IrCgenType(module,physicalType);
            if (array && array->localI64Array) type="xtypedarray*";
            if (type==NULL) { free(writes); free(boundedReadBlocks); free(readBlocks); free(localOwner.owners); return xl6IrCgenDiag(diags,module,storage->declaration,"XLIR C emitter does not support local storage ABI"); }
            if ( storage->cellType != XL6_IR_TYPE_INVALID ||
                 xl6IrTypeGet(&module->types, storage->type)->ownershipAbi ==
                     XL6_IR_OWNERSHIP_ABI_MANAGED ) {
                /* C zero initialization is valid for both owning aggregates
                 * and pointer carriers; NULL is not an aggregate value. */
                xl6OutputPrintf(out, "    %s s%u = {0};\n", type,
                    (unsigned int)storage->symbol);
            }
            else
                xl6OutputPrintf(out, "    %s s%u;\n", type, (unsigned int)storage->symbol);
        }
    }
    /* This is a mechanical use of the already-declared parameter ABI.  It
     * keeps generated C warning-clean even when a source function does not
     * reference one of its validated parameters. */
    for ( i = 0; i < function->parameterCount; ++i ) {
        XL6_SymbolId symbol = module->functionParameters[function->firstParameter + i];
        xl6OutputPrintf(out, "    (void)s%u;\n", (unsigned int)symbol);
    }
    /* A synchronous, non-addressed stack slot is private. Its xvalue owner
     * remains a reference-counted root until the same detach/drop boundary.
     * Globals, cells, frames and indirect parameters use resident transfers. */
    unsigned localTransfers=shortTextViews &&
        module->abi.slotTransferAbi==XL6_IR_SLOT_TRANSFER_RESIDENT_ORDERED_WRITES_V1
        ? XL6_CGEN_LOCAL_STRING_RELEASE|XL6_CGEN_LOCAL_XVALUE_TRANSFER : 0;
    if (options && options->directNamedCalls) localTransfers|=XL6_CGEN_LOCAL_NAMED_CALL;
    for ( i = function->firstInstruction; i < function->firstInstruction + function->instructionCount; ++i ) {
        const XL6_IrInstruction* instruction = &module->instructions[i];
        if ((localTransfers&XL6_CGEN_LOCAL_NAMED_CALL) && xl6IrCgenClosureType(module,instruction->type)) continue;
        if (localTransfers && instruction->kind==XL6_IR_INSTR_STORAGE_ADDRESS) {
            const XL6_IrStorage* slot=xl6IrCgenStorageGet(module,instruction->targetSymbol);
            if (xl6IrCgenLocalStringSlot(module,function,slot)) localTransfers&=~XL6_CGEN_LOCAL_STRING_RELEASE;
            if (xl6IrCgenLocalXvalueSlot(module,function,slot)) localTransfers&=~XL6_CGEN_LOCAL_XVALUE_TRANSFER;
        }
        const XL6_IrCgenTextValue* text=xl6IrCgenTextValue(module,instruction->result);
        if (text && text->operation==XL6_TEXT_VALUE_OMIT) continue;
        const XL6_IrCgenValueSite* site=xl6IrCgenValueSite(module,instruction->result);
        if (site && site->stackArrayOp==XL6_STACK_ARRAY_STORAGE) {
            unsigned length=site->stackArrayIndex;
            xl6OutputPrintf(out,"    int64_t stack_array_%u[%u];\n",(unsigned)instruction->result,length ? length : 1);
            continue;
        }
        if (site && (site->scalarDepth || site->stackCleanupBranch || site->borrowedXvalueRetain || site->unusedByteLoopLoad ||
                     site->stackArrayOp==XL6_STACK_ARRAY_OMIT ||
                     site->stackArrayOp==XL6_STACK_ARRAY_APPEND)) continue;
        if ( instruction->result != XL6_IR_VALUE_INVALID &&
             !xl6IrCgenIsControlCarrier(module, instruction) &&
             !xl6IrCgenResultStorageOmitted(module, instruction) ) {
            const XL6_IrLocalForeignOwner* owner=xl6IrLocalForeignInstruction(&localOwner,i);
            const char* type=owner ? (owner->rawBytes ? "xbytesview"
                : xl6IrTypeGet(&module->types,instruction->type)->cName) : xl6IrCgenType(module,instruction->type);
            if (site && site->localI64Array) type="xtypedarray*";
            if (type==NULL) { free(writes); free(boundedReadBlocks); free(readBlocks); free(localOwner.owners); return xl6IrCgenDiag(diags,module,instruction->origin,"XLIR C emitter does not support a value ABI"); }
            if(instruction->kind==XL6_IR_INSTR_RUNTIME_CALL && instruction->runtimeOp==XL6_IR_RUNTIME_NATIVE_SEQUENCE_INDEX)
                xl6OutputPrintf(out, "    %s v%u={0};\n", type, (unsigned int)instruction->result);
            else
                xl6OutputPrintf(out, "    %s v%u;\n", type, (unsigned int)instruction->result);
            if (site && site->reuseByteLoopView)
                xl6OutputPrintf(out,"    xbytesview byte_view_%u = { NULL, SIZE_MAX };\n",instruction->result);
            xl6IrCgenNativeSequenceCursorDeclaration(out,instruction);
            if (instruction->kind==XL6_IR_INSTR_RUNTIME_CALL && instruction->runtimeOp==XL6_IR_RUNTIME_XVALUE_CLONE &&
                xl6IrCgenPrivateArrayView(module,instruction->result)) {
                unsigned id=instruction->result;
                xl6OutputPrintf(out,"    const int64_t* private_array_cache_%u=NULL;\n"
                    "    const int64_t* private_array_%u=NULL;\n    size_t private_array_count_%u=0;\n",id,id,id);
            }
        }
    }
    if (readBlocks) {
        xl6OutputPuts("    XL6_ForeignViewCallV1 native_view_0 = {0};\n",out);
        /* The first read reached in a region supplies the typed native scope.
         * Its storage stays valid through every exit from that region. */
        for (size_t b=0;b<function->blockCount;++b) {
            if (!(readBlocks[b]&XL6_CGEN_READ_CALL)) continue;
            const XL6_IrBlock* block=&module->blocks[function->firstBlock+b];
            size_t callIndex=block->firstInstruction+block->instructionCount-2;
            const XL6_IrCallTarget* target=xl6IrCallTargetGet(module,module->instructions[callIndex].targetSymbol);
            const XL6_IrType* root=xl6IrForeignRootType(module,target->parameterTypes[0]);
            if (root->foreignScope)
                xl6OutputPrintf(out,"    %s native_read_scope_fs%lu;\n",root->foreignScope,(unsigned long)callIndex);
        }
    }
    if (readBlocks || needsQueues) xl6OutputPuts("    XL6_ForeignReadLoopQueuesV1 native_read_queues = {0};\n",out);
    if (writes) xl6IrCgenEmitWriteLocals(out,&writeLocals);
    int ok=1;
    const bool debug = options && options->debugMode &&
        function->kind != XL6_IR_FUNCTION_MODULE_FINI && function->kind != XL6_IR_FUNCTION_CLASS_FINI;
    if (prof) xl6OutputPrintf(out,"    xpr_scope xpr_self=xpr_enter(%u);\n",prof);
    unsigned char* visitedSites = NULL;
    if (debug) {
        visitedSites = calloc(module->debugSiteCount+1, 1);
        if (!visitedSites) ok=0;
        else xl6IrCgenDebugMachineEnter(out,module,function,options,NULL,NULL,NULL);
    }
    const XL6_IrInstruction* arrayBackedge=NULL;
    XL6_IrCgenUnwind unwindBlocks[XL6_CGEN_UNWIND_BUCKETS]={0};
    xl6OutputPrintf(out, "    goto b%u;\n", (unsigned int)function->entryBlock);
    for ( i = function->firstBlock; ok && i < function->firstBlock + function->blockCount; ++i ) {
        const XL6_IrBlock* block = &module->blocks[i];
        size_t blockOffset=i-function->firstBlock;
        unsigned char readFlags=readBlocks ? readBlocks[blockOffset] : 0;
        const XL6_IrCgenBoundedReadBlock* raw=boundedReadBlocks ? &boundedReadBlocks[blockOffset] : NULL;
        if ((raw && raw->inlined) ||
            xl6IrCgenDiscardByteLoopFailure(module, function, (XL6_IrBlockId)(i + 1))) continue;
        const XL6_IrBlock* continuation=raw ? raw->continuation : NULL;
        if (boundedReadBlocks && xl6IrCgenActiveValues)
            xl6IrCgenActiveValues->boundedRead=continuation ? &raw->expression : NULL;
        size_t j;
        if ( block->instructionCount == 0 && (XL6_IrBlockId)(i + 1) != function->entryBlock &&
             !xl6IrCgenBlockReferenced(module, function, (XL6_IrBlockId)(i + 1)) ) continue;
        /* A label must precede a statement in C11. The first IR operation
         * may declare a call/error carrier, so use a null statement. */
        xl6OutputPrintf(out, "b%lu:;\n", (unsigned long)(i + 1));
        if (writes && writes[blockOffset].releaseWrite)
            xl6OutputPrintf(out,"#ifdef xlir_leaf_cleanup_head\n"
                "    if (write_owner) goto write_release_%u;\n#endif\n",
                (unsigned)writes[blockOffset].releaseWrite);
        if (readFlags&XL6_CGEN_READ_EXIT)
            xl6OutputPuts("    if (native_view_0.self) xl6ForeignViewReadLoopLeaveV1(&native_view_0);\n",out);
        /* An unmarked block has no live read pin. An exit block has just
         * released it, so unrelated fast edges may bypass empty exits. */
        bool retainedRead=(readFlags&XL6_CGEN_READ_MEMBER)!=0;
        XL6_IrCgenTextLoop textLoop;
        if (shortTextViews && !hasLocalText && !hasPrivateArrays && !retainedRead && !localOwner.owners &&
            xl6IrCgenPlanTextLoop(module,function,i,readBlocks,&textLoop) &&
            !(ok=xl6IrCgenEmitTextLoop(out,module,function,&textLoop,diags,&localOwner))) break;
        XL6_IrCgenArrayLoop arrayLoop;
        if (shortTextViews && xl6IrCgenPlanArrayLoop(module,function,i,readBlocks,&arrayLoop)) {
            arrayBackedge=arrayLoop.branch;
            if (!(ok=xl6IrCgenEmitArrayLoop(out,module,function,&arrayLoop,diags,&localOwner))) break;
        }
        if (writes && writes[blockOffset].boundedTarget)
            xl6OutputPrintf(out,"#ifdef xlir_leaf_cleanup_head\n    goto b%u;\n#else\n",
                (unsigned)writes[blockOffset].boundedTarget);
        for ( j = block->firstInstruction; j < block->firstInstruction + block->instructionCount; ++j ) {
            const XL6_IrInstruction* instruction = &module->instructions[j];
            if (shortTextViews && !readBlocks && instruction->kind==XL6_IR_INSTR_RUNTIME_CALL &&
                instruction->runtimeOp==XL6_IR_RUNTIME_XVALUE_ARRAY_AT_I64_INTEGER &&
                j+2==block->firstInstruction+block->instructionCount &&
                !(ok=xl6IrCgenEmitIndexLoop(out,module,function,i,instruction,diags,&localOwner))) break;
            if (writes && writes[blockOffset].latch && j==block->firstInstruction) {
                const XL6_IrCgenWriteBlock* plan=&writes[blockOffset];
                bool bounded=writes[plan->latch-2-function->firstBlock].boundedTarget!=0;
                ok=xl6IrCgenEmitPinnedArrayWrite(out,module,function,instruction,j,
                    plan,bounded,diags,&localOwner);
                if (!ok) break;
                continue;
            }
            if (continuation && j+1==block->firstInstruction+block->instructionCount) {
                /* A fused stack read must observe deferred failures before
                 * committing the first visible effect of the loop body. */
                if (raw->expression.mode==XL6_CGEN_BOUNDED_STACK_ARRAY)
                    xl6OutputPrintf(out,"    if (!xlir_complete_leaf_cleanup()) goto b%u;\n",
                        (unsigned)instruction->falseTarget);
                size_t end=continuation->firstInstruction+continuation->instructionCount-1;
                size_t first=continuation->firstInstruction+(raw->expression.elidedBinding ? 1u : 0u);
                for (size_t k=first;ok && k<end;++k)
                    ok=xl6IrCgenEmitInstruction(out,module,function,&module->instructions[k],closure,k,
                        diags,false,0,&localOwner,shortTextViews,localTransfers);
                break;
            }
            if (shortTextViews && i+1<function->firstBlock+function->blockCount &&
                j+1==block->firstInstruction+block->instructionCount) {
                XL6_IrBlockId following=(XL6_IrBlockId)(i+2);
                if (!readFlags && xl6IrCgenEmitManagedByteEntry(out,module,function,block,instruction,boundedReadBlocks))
                    continue;
                if (instruction->kind==XL6_IR_INSTR_JUMP && instruction->trueTarget==following) continue;
                if (instruction->kind==XL6_IR_INSTR_BRANCH &&
                    (instruction->trueTarget==following || instruction->falseTarget==following)) {
                    xl6IrCgenEmitScalarBranch(out,module,instruction,following);
                    continue;
                }
                const XL6_IrInstruction* backedge=retainedRead ? NULL :
                    xl6IrCgenScalarLoopBackedge(module,function,i,instruction);
                if (backedge) {
                    /* A cleanup miss checks one item, then reacquires the view
                     * at the header. A failed view probe stays scalar instead
                     * of probing the same unavailable storage on every item. */
                    if (backedge==arrayBackedge)
                        xl6OutputPrintf(out,"#ifdef xlir_leaf_cleanup_head\n    if (array_retry_%u) goto b%u;\n#endif\n",
                            (unsigned)backedge->trueTarget,(unsigned)instruction->trueTarget);
                    XL6_IrCgenExtentLoop extent;
                    if (!readBlocks && xl6IrCgenPlanArrayObservation(module,function,backedge,instruction,false,&extent)) {
                        if (!(ok=xl6IrCgenEmitExtentBackedge(out,module,function,backedge,&extent,diags,&localOwner))) break;
                    } else xl6IrCgenEmitScalarBranch(out,module,backedge,following);
                    continue;
                }
            }
            size_t remaining=block->firstInstruction+block->instructionCount-j;
            if (instruction->kind==XL6_IR_INSTR_ERROR_UNWIND_BEGIN && shortTextViews &&
                !readFlags && !continuation && (!writes || (!writes[blockOffset].releaseWrite &&
                !writes[blockOffset].boundedTarget && !writes[blockOffset].latch))) {
                XL6_IrBlockId target=xl6IrCgenSharedUnwind(module,block,j,remaining,unwindBlocks,
                    (arrayWrites || hasPrivateArrays) && !localOwner.owners);
                if (target) {
                    xl6OutputPrintf(out,"    goto b%u;\n",(unsigned)target);
                    break;
                }
            }
            if (instruction->kind==XL6_IR_INSTR_CLEANUP_BEGIN && remaining>=4) {
                const XL6_IrCgenArraySlot* array=xl6IrCgenPrivateArraySlot(module,
                    xl6IrCgenStorageGet(module,instruction[1].targetSymbol));
                if (array && array->borrowedValue) {
                    const XL6_IrInstruction* end=xl6IrCgenBorrowedXvalueCleanupEnd(module,instruction,remaining);
                    const XL6_IrCgenValueSite* result=end ? xl6IrCgenValueSite(module,end->result) : NULL;
                    if (result && result->stackCleanupBranch) {
                        XL6_IrBlockId following=i+1<function->firstBlock+function->blockCount ? (XL6_IrBlockId)(i+2) : 0;
                        /* Raw C can link the resident function without
                         * importing the standalone queue-head data symbol. */
                        xl6IrCgenEmitLeafCleanupBranch(out,end+1,following,!array->borrowedCall);
                        j=(size_t)(end+1-module->instructions);
                        continue;
                    }
                }
            }
            if (xl6IrCgenSingleReleaseScope(instruction,j,block->firstInstruction+block->instructionCount)) {
                unsigned released=instruction[1].targetSymbol;
                unsigned outcome=instruction[3].result;
                const XL6_IrCgenTextSlot* text=hasLocalText
                    ? xl6IrCgenTextSlot(module,xl6IrCgenStorageGet(module,released)) : NULL;
                if (text) {
                    if (xl6IrCgenTextReleaseOmitted(text,j+1)) {
                        xl6OutputPrintf(out,"    v%u=xlir_complete_leaf_cleanup();\n",outcome);
                    } else {
                        /* Releasing an XRT buffer invokes no language destructor. Preserve
                         * the full transaction if a diagnostic is already active. If the
                         * allocator reports a new diagnostic, capture it before draining. */
                        bool checked=!readFlags &&
                            xl6IrCgenTextReleaseAfterCheckedLength(module,function,block,j,text);
                        xl6OutputPuts(checked ? "    {\n" : "    if (xrtGetError()==NULL) {\n",out);
                        xl6IrCgenEmitTextRelease(out,text,j+1);
                        xl6OutputPrintf(out,"      if (xrtGetError()==NULL) v%u=xlir_complete_leaf_cleanup();\n"
                            "      else { xerror* release_error=xrtTakeError();\n"
                            "        if (!xl6ErrorScopeBegin(&xlir_unwind)) abort();\n"
                            "        xrtSetErrorTake(release_error); xl6ErrorScopeCaptureFailure(&xlir_unwind);\n",outcome);
                        ok=xl6IrCgenEmitErrorStateInstruction(out,module,instruction+3);
                        xl6OutputPuts("      }\n",out);
                        if (!checked) {
                            xl6OutputPuts("    } else {\n",out);
                            for (size_t step=0;ok && step<4;++step)
                                ok=xl6IrCgenEmitInstruction(out,module,function,instruction+step,closure,j+step,diags,
                                    false,0,&localOwner,shortTextViews,localTransfers);
                        }
                        if (!ok) break;
                        xl6OutputPuts("    }\n",out);
                    }
                    j+=3;
                    continue;
                }
                const XL6_IrCgenArraySlot* array=(hasPrivateArrays || localAccess)
                    ? xl6IrCgenPrivateArraySlot(module,xl6IrCgenStorageGet(module,released)) : NULL;
                if (array && array->localI64Array && array->borrowedSnapshot) {
                    xl6OutputPrintf(out,"    v%u=xl6ErrorScopeCompleteLeafCleanupV1();\n",outcome);
                    j+=3;
                    continue;
                }
                if (array && array->onStack) {
                    const XL6_IrCgenValueSite* result=xl6IrCgenValueSite(module,outcome);
                    if (result && result->stackCleanupBranch) {
                        XL6_IrBlockId following=i+1<function->firstBlock+function->blockCount
                            ? (XL6_IrBlockId)(i+2) : 0;
                        xl6IrCgenEmitLeafCleanupBranch(out,instruction+4,following,true);
                        j+=4;
                    } else {
                        xl6OutputPrintf(out,"    v%u=xlir_complete_leaf_cleanup();\n",outcome);
                        j+=3;
                    }
                    continue;
                }
                if (array && array->source) {
                    xl6OutputPrintf(out,"    if (private_array_%u && s%u && s%u==s%u) {\n"
                        "      xvalue* detached=s%u; s%u=NULL; xrtValueRelease(detached);\n"
                        "      v%u=xlir_complete_leaf_cleanup();\n    } else {\n",
                        (unsigned)array->iterator,released,released,(unsigned)array->source,released,released,outcome);
                    for (size_t step=0;ok && step<4;++step)
                        ok=xl6IrCgenEmitInstruction(out,module,function,instruction+step,closure,j+step,diags,
                            false,0,&localOwner,shortTextViews,localTransfers);
                    if (!ok) break;
                    xl6OutputPuts("    }\n",out);
                    j+=3;
                    continue;
                }
                if (xl6IrCgenLocalLeafCleanup(module,&localOwner,released)) {
                    if (!xl6IrCgenEmitInstruction(out,module,function,instruction+1,closure,j+1,diags,
                            false,0,&localOwner,shortTextViews,localTransfers)) { ok=0;break; }
                    xl6OutputPrintf(out,"    v%u = xlir_complete_leaf_cleanup();\n",outcome);
                    j+=3;
                    continue;
                }
            }
            if (prof && (instruction->kind==XL6_IR_INSTR_RETURN || instruction->kind==XL6_IR_INSTR_THROW))
                xl6OutputPrintf(out,"    xpr_leave(&xpr_self,%d);\n",instruction->kind==XL6_IR_INSTR_THROW);
            if (debug && visitedSites)
                xl6IrCgenDebugBefore(out,module,instruction,visitedSites);
            if (localAccess && instruction->kind==XL6_IR_INSTR_RUNTIME_CALL &&
                remaining==2 && instruction->result && instruction[1].kind==XL6_IR_INSTR_ERROR_TEST &&
                module->operands[instruction[1].firstOperand]==instruction->result &&
                xl6IrCgenEmitLocalArrayLeaf(out,module,instruction)) {
                ++j;
                continue;
            }
            XL6_IrBlockId leafSuccess=0;
            if (instruction->kind==XL6_IR_INSTR_CALL && instruction->result &&
                j+2==block->firstInstruction+block->instructionCount) {
                const XL6_IrInstruction* next=instruction+1;
                if (next->kind==XL6_IR_INSTR_ERROR_TEST &&
                    module->operands[next->firstOperand]==instruction->result) leafSuccess=next->trueTarget;
            }
            unsigned nativeSite=xl6ProfileNative(options,module,instruction);
            if (nativeSite) {
                leafSuccess=0;
                xl6OutputPrintf(out,"    xpr_scope xpr_call_%lu=xpr_enter(%u);\n",(unsigned long)j,nativeSite);
            }
            if ( !xl6IrCgenEmitInstruction(
                    out, module, function, instruction, closure, j, diags,
                    (readFlags&XL6_CGEN_READ_CALL) &&
                    j+2==block->firstInstruction+block->instructionCount,leafSuccess,&localOwner,shortTextViews,
                    localTransfers) ) { ok=0;break; }
            if (nativeSite) xl6OutputPrintf(out,"    xpr_leave(&xpr_call_%lu,0);\n",(unsigned long)j);
            if (debug) xl6IrCgenDebugAfter(out,instruction);
        }
        if (writes && writes[blockOffset].boundedTarget) xl6OutputPuts("#endif\n",out);
    }
    xl6OutputPuts("}\n\n", out);
    if (boundedReadBlocks && xl6IrCgenActiveValues) xl6IrCgenActiveValues->boundedRead=NULL;
    free(visitedSites);
    free(writes);
    free(boundedReadBlocks);
    free(readBlocks);
    free(localOwner.owners);
    return ok && !xl6OutputHasFailed(out);
}
