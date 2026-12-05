/* Shared only by the audited native module build. Each pass still applies
 * its native predicates to the selected nodes. */
enum {XLS_IR_BUILD_CALLS, XLS_IR_BUILD_MEMBERS, XLS_IR_BUILD_FOR_LOOPS, XLS_IR_BUILD_GROUPS};
_Static_assert(XL6_IR_LOOP_ABI_NONE==0 && XL6_IR_ERROR_ABI_INVALID==0 &&
    XL6_IR_LOOP_KEY_NONE==0 && XL6_IR_LOOP_ITEM_NONE==0 && XL6_IR_LOOP_RESOURCE_NONE==0 &&
    XL6_IR_TYPE_INVALID==0 && XL6_IR_LOOP_TARGET_LIFETIME_NONE==0,
    "Fresh non-for nodes have the native default loop ABI");
_Static_assert(XL6_IR_MEMBER_ABI_NONE==0, "Fresh nodes have no derived member ABI");
#define XLS_IR_BUILD_CANDIDATE_BYTES (1024u * 1024u)
typedef struct xls_ir_build_candidates {
    struct xls_ir_build_candidates* previous;
    const XL6_IrModule* module;
    const XL6_IrNode* nodes;
    uint64_t* masks;
    const uint64_t* cleanup;
    size_t count, words, cleanupCount;
    int attempted;
} xls_ir_build_candidates;
typedef struct xls_ir_build_selection {
    const uint64_t* mask;
    size_t count;
} xls_ir_build_selection;
static _Thread_local xls_ir_build_candidates* xlsActiveIrBuildCandidates;

static void xlsIrBuildCandidateMasks(xls_ir_build_candidates* scan,const XL6_IrModule* module)
{
    scan->attempted=1;
    const size_t count=module->nodeCount;
    if(count<1024 || !module->nodes || count>module->nodeCapacity)return;
    const size_t words=count/64+(count%64!=0);
    if(words>XLS_IR_BUILD_CANDIDATE_BYTES/(XLS_IR_BUILD_GROUPS*sizeof(uint64_t)))return;
    const int captureCleanup=words<=XLS_IR_BUILD_CANDIDATE_BYTES/((XLS_IR_BUILD_GROUPS+1)*sizeof(uint64_t));
    const size_t groups=XLS_IR_BUILD_GROUPS+captureCleanup;
    uint64_t* masks=xrtCalloc(words*groups,sizeof(*masks));
    if(!masks)return;
    uint64_t* cleanup=captureCleanup ? masks+words*XLS_IR_BUILD_GROUPS : NULL;
    size_t cleanupCount=0;
    for(size_t i=0;i<count;++i){
        if(!(i%256) && xlsFrontendCancelPoint(XLS_CANCEL_IR_PHASE,0)){
            xrtFree(masks);
            return;
        }
        size_t word=i/64;
        const XL6_IrNode* node=&module->nodes[i];
        switch(node->kind){
        case XL6_IR_NODE_CALL: masks[word]|=UINT64_C(1)<<(i%64);break;
        case XL6_IR_NODE_NAME:
            /* The native handle projection pass still filters for MEMBER. */
            if(node->implicitNameAbi!=XL6_IR_IMPLICIT_NAME_CLASS_FIELD)break;
            /* fall through */
        case XL6_IR_NODE_MEMBER: masks[words+word]|=UINT64_C(1)<<(i%64);break;
        case XL6_IR_NODE_LOOP:
            if(node->sourceKind==XL6_AST_FOR)masks[2*words+word]|=UINT64_C(1)<<(i%64);
            break;
        case XL6_IR_NODE_VALUE_DECL:
        case XL6_IR_NODE_PATTERN:
            if(cleanup){cleanup[word]|=UINT64_C(1)<<(i%64);++cleanupCount;}
            break;
        default: break;
        }
    }
    scan->nodes=module->nodes;scan->count=count;scan->words=words;scan->masks=masks;
    scan->cleanup=cleanup;scan->cleanupCount=cleanupCount;
}

static xls_ir_build_selection xlsIrBuildSelect(const XL6_IrModule* module,unsigned group)
{
    xls_ir_build_candidates* scan=xlsActiveIrBuildCandidates;
    xls_ir_build_selection selection={.count=module->nodeCount};
    if(!scan || scan->module!=module)return selection;
    if(!scan->attempted)xlsIrBuildCandidateMasks(scan,module);
    if(scan->masks && scan->nodes==module->nodes && scan->count==module->nodeCount)
        selection.mask=scan->masks+group*scan->words;
    return selection;
}

/* Cleanup scans can borrow an existing mask within the audited build.
 * Standalone refresh and verification use the original node enumeration. */
static xls_ir_build_selection xlsIrBuildCleanupSelect(const XL6_IrModule* module,size_t* count)
{
    const xls_ir_build_candidates* scan=xlsActiveIrBuildCandidates;
    xls_ir_build_selection selection={.count=module->nodeCount};
    if(scan && scan->cleanup && scan->module==module && scan->nodes==module->nodes && scan->count==module->nodeCount){
        selection.mask=scan->cleanup;
        *count=scan->cleanupCount;
    }
    return selection;
}

static inline unsigned xlsIrMemoWordBit(uint64_t mask);
static inline size_t xlsIrBuildNext(xls_ir_build_selection selection,size_t next)
{
    if(!selection.mask || next>=selection.count)return next;
    size_t word=next/64;
    uint64_t matches=selection.mask[word] & (UINT64_MAX<<(next%64));
    while(!matches){
        if(++word>(selection.count-1)/64)return selection.count;
        matches=selection.mask[word];
    }
    return word*64+xlsIrMemoWordBit(matches);
}
