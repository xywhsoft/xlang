/* Included in the shared IR TU by an audited build overlay. The original
 * rules stay below; indexes omit unrelated candidates and proofs are local
 * to one immutable verification. Compiler materials are never modified. */
#include "analysis/frontend_ir.h"
#include "analysis/frontend_types.h"
#include "analysis/frontend_ir_regions.h"
#include "analysis/frontend_cancel.h"
#include "analysis/frontend_ir_plan_direct.h"
#include "analysis/frontend_ir_initializers.inc"
#include "analysis/frontend_ir_exit_scope.h"

#define XLS_IR_SCAN_BYTES (16u*1024u*1024u)
#define XLS_IR_PLAN_BYTES (8u*1024u*1024u)
#define XLS_IR_SCOPE_BYTES (1u*1024u*1024u)
#define XLS_IR_CALL_BYTES (8u*1024u*1024u)
typedef struct xls_ir_candidate { XL6_IrNodeId owner,node; } xls_ir_candidate;
typedef struct xls_ir_plan_candidate { XL6_IrNodeId origin; size_t index; } xls_ir_plan_candidate;
typedef struct xls_ir_scan {
    const XL6_IrModule* module;
    const XL6_IrNode* nodes;
    size_t count;
    xarray all,routed;
    size_t previousSlot;
    xarray plans,positions,scopeProof;
    xls_ir_plan_direct directPlans;
    const XL6_IrExitPlan* planSource;
    const XL6_IrExitPlan* scopeSource;
    size_t planCount,planBudget;
    size_t directPlanBudget;
    size_t scopeCount;
    int ready,topology,plansReady,plansAttempted,verifying,scopeAttempted,scopeReady;
    int topologyPending;
    int originalClassifiers; /* Inherit independent native reference selection. */
#ifdef XLS_NATIVE_IR_EMPTY_FOREIGN_CONTRACTS
    int foreignContractsAbsent;
#endif
    xls_ir_region_index regions;
    size_t regionBudget;
    int regionsAttempted;
    struct xls_ir_scan* previous;
} xls_ir_scan;
static _Thread_local xls_ir_scan* xlsActiveIrScan;
#ifdef XLS_NATIVE_IR_BUILD_CANDIDATES
#include "analysis/frontend_ir_build_candidates.inc"
#endif
static _Thread_local xls_ir_scan_work xlsIrScanWork;
static _Thread_local xls_ir_plan_scan_work xlsIrPlanWork;
static _Thread_local xls_ir_scope_proof_work xlsIrScopeWork;
static const xls_ir_region_index* xlsIrRegions(const XL6_IrModule* module)
{
    xls_ir_scan* scan=xlsActiveIrScan;
    if(!scan || !scan->topology || scan->module!=module || scan->nodes!=module->nodes || scan->count!=module->nodeCount) return NULL;
    if(!scan->regionsAttempted) {
        scan->regionsAttempted=1;
        xlsIrRegionBuild(&scan->regions,module,scan->regionBudget);
    }
    return &scan->regions;
}
static size_t xlsIrFirstRegionBlock(const XL6_IrModule* module,uint32 region)
{ return xlsIrRegionFirst(xlsIrRegions(module),module,region); }
static size_t xlsIrNextRegionBlock(const XL6_IrModule* module,uint32 region,size_t current)
{ return xlsIrRegionNext(xlsIrRegions(module),module,region,current); }
static XL6_IrNodeId xl6IrCleanupEnclosingCallable(const XL6_IrModule*,XL6_IrNodeId);
static int xl6IrVerifyNodeTopology(const XL6_IrModule*,XL6_DiagList*);
static int xlsIrRefreshExitPlansOriginal(XL6_IrModule*);
#if XLS_EXPERIMENTAL_IR_FUNCTION_EXITS
static int xlsFnExitTry(XL6_IrModule*);
#endif
static int xlsIrVerifyModuleOriginal(const XL6_IrModule*,XL6_DiagList*);
static int xlsIrVerifyScopeExitActionsOriginal(const XL6_IrModule*,const XL6_IrExitPlan*);
static int xlsIrBuildImplicitConversionAbisOriginal(XL6_IrModule*);
static int xlsIrBuildModuleOriginal(XL6_IrModule*,const XL6_AstNode*,XL6_DiagList*);
static const XL6_AstNode* xlsIrFindTypeDeclOriginal(const XL6_AstNode*,const XL6_AstNode*);
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
static const XL6_IrCallSite* xlsIrCallSiteGetOriginal(const XL6_IrModule*,XL6_IrNodeId);
#ifdef XLS_NATIVE_IR_MEMBER_ABI_CANDIDATES
static int xlsIrBuildMemberAbisOriginal(XL6_IrModule*,xls_ir_build_selection);
#else
static int xlsIrBuildMemberAbisOriginal(XL6_IrModule*);
#endif
static int xlsIrRefreshLoopAbisOriginal(XL6_IrModule*);
#endif

#define XLS_IR_TYPE_LOOKUP_BYTES (8u*1024u*1024u)
typedef struct xls_ir_type_lookup {
    struct xls_ir_type_lookup* previous;
    const XL6_AstNode* root;
    XL6_AstNode** sourceChildren;
    size_t sourceCount;
    XL6_AstNode filtered;
    XL6_AstNode** items;
    int ready;
} xls_ir_type_lookup;
static _Thread_local xls_ir_type_lookup* xlsActiveTypeLookup;
static _Thread_local xls_ir_type_lookup_work xlsIrTypeLookupWork;
static int xlsIrNominalCandidate(const XL6_AstNode* node)
{
    return node && (node->kind==XL6_AST_CLASS || node->kind==XL6_AST_PROTOCOL ||
        node->kind==XL6_AST_UNION || node->kind==XL6_AST_ENUM
#ifdef XLS_NATIVE_AST_C_RECORD
        || node->kind==XL6_AST_C_RECORD
#endif
        );
}
static void xlsIrTypeLookupBegin(xls_ir_type_lookup* scan,const XL6_AstNode* root,size_t bytes)
{
    memset(scan,0,sizeof(*scan)); scan->root=root; scan->previous=xlsActiveTypeLookup; xlsActiveTypeLookup=scan;
    if(!root || !bytes) return;
    if(bytes>XLS_IR_TYPE_LOOKUP_BYTES) bytes=XLS_IR_TYPE_LOOKUP_BYTES;
    size_t count=0;
    for(size_t i=0;i<root->childCount;++i) {
        ++xlsIrTypeLookupWork.rootVisits;
        if(xlsIrNominalCandidate(root->children[i]) && ++count>bytes/sizeof(*scan->items)) return;
    }
    size_t charged=count*sizeof(*scan->items);
    scan->items=count ? xrtMalloc(charged) : NULL;
    if(count && !scan->items) return;
    size_t next=0;
    for(size_t i=0;i<root->childCount;++i)
        if(xlsIrNominalCandidate(root->children[i])) scan->items[next++]=root->children[i];
    scan->sourceChildren=root->children; scan->sourceCount=root->childCount;
    scan->filtered=*root; scan->filtered.children=scan->items;
    scan->filtered.childCount=scan->filtered.childCapacity=count; scan->ready=1;
    ++xlsIrTypeLookupWork.indexes; xlsIrTypeLookupWork.declarations+=count;
    if(charged>xlsIrTypeLookupWork.peakBytes) xlsIrTypeLookupWork.peakBytes=charged;
}
static const XL6_AstNode* xl6IrFindTypeDecl(const XL6_AstNode* root,const XL6_AstNode* type)
{
    xls_ir_type_lookup* scan=xlsActiveTypeLookup; ++xlsIrTypeLookupWork.queries;
    if(scan && scan->ready && scan->root==root && root->children==scan->sourceChildren && root->childCount==scan->sourceCount) {
        ++xlsIrTypeLookupWork.indexedQueries; return xlsIrFindTypeDeclOriginal(&scan->filtered,type);
    }
    ++xlsIrTypeLookupWork.linearQueries; return xlsIrFindTypeDeclOriginal(root,type);
}
int xlsFrontendIrBuildTypeBudget(XL6_IrModule* module,const XL6_AstNode* root,XL6_DiagList* diags,size_t bytes)
{
    if(bytes>XLS_IR_TYPE_LOOKUP_BYTES) bytes=XLS_IR_TYPE_LOOKUP_BYTES;
    xls_ir_type_lookup scan; xlsIrTypeLookupBegin(&scan,module ? root : NULL,bytes);
    size_t charged=scan.ready ? scan.filtered.childCount*sizeof(*scan.items) : 0;
    xls_type_alias_scope aliases;
    xlsFrontendTypeAliasBegin(&aliases,module ? root : NULL,bytes-charged);
#if defined(XLS_NATIVE_IR_TYPE_RESOURCE_GUARD)
    xls_ir_type_resource_scope resources={.previous=xlsActiveTypeResource};xlsActiveTypeResource=&resources;
#endif
#ifdef XLS_NATIVE_IR_BUILD_CANDIDATES
    xls_ir_build_candidates candidates={.previous=xlsActiveIrBuildCandidates};
    if(!xlsActiveIrScan || !xlsActiveIrScan->originalClassifiers)candidates.module=module;
    xlsActiveIrBuildCandidates=&candidates;
#endif
    int okay=xlsIrBuildModuleOriginal(module,root,diags);
#ifdef XLS_NATIVE_IR_BUILD_CANDIDATES
    xlsActiveIrBuildCandidates=candidates.previous;
    xrtFree(candidates.masks);
#endif
#if defined(XLS_NATIVE_IR_TYPE_RESOURCE_GUARD)
    xlsActiveTypeResource=resources.previous;
    if(resources.failed){xl6IrModuleFree(module);xl6DiagAdd(diags,0,0,"resource failure constructing native IR");okay=0;}
#endif
    xlsFrontendTypeAliasEnd(&aliases);
    xlsActiveTypeLookup=scan.previous; xrtFree(scan.items); return okay;
}
int xl6IrBuildModuleFromAst(XL6_IrModule* module,const XL6_AstNode* root,XL6_DiagList* diags)
{ return xlsFrontendIrBuildTypeBudget(module,root,diags,XLS_IR_TYPE_LOOKUP_BYTES); }
#ifdef XLS_NATIVE_IR_CLASSIFIER_PREFIXES
/* TU-private independent builder used by the self-including contract fixture.
 * Real nested scopes inherit this selector; no scan/index is fabricated. */
static int xlsIrClassifierReferenceBuild(XL6_IrModule* module,const XL6_AstNode* root,XL6_DiagList* diags)
{
    xls_ir_scan reference={.previous=xlsActiveIrScan,.originalClassifiers=1};
    xlsActiveIrScan=&reference;
    int okay=xl6IrBuildModuleFromAst(module,root,diags);
    xlsActiveIrScan=reference.previous;return okay;
}
#endif
void xlsFrontendIrTypeLookupReset(void) { memset(&xlsIrTypeLookupWork,0,sizeof(xlsIrTypeLookupWork)); }
xls_ir_type_lookup_work xlsFrontendIrTypeLookupWork(void) { return xlsIrTypeLookupWork; }

typedef struct xls_ir_call_scan {
    const XL6_IrModule* module;
    const XL6_IrCallSite* source;
    size_t count,budget;
    xarray calls,positions;
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
    xarray first;
#endif
    int attempted,ready,ordered;
#ifdef XLS_NATIVE_IR_C_VARARG_SCAN
    int hasCVarargs;
#endif
    struct xls_ir_call_scan* previous;
} xls_ir_call_scan;
static _Thread_local xls_ir_call_scan* xlsActiveCallScan;
static _Thread_local xls_ir_call_scan_work xlsIrCallWork;

static void xlsIrCallScanBegin(xls_ir_call_scan* scan,const XL6_IrModule* module,size_t bytes)
{
    memset(scan,0,sizeof(*scan)); scan->module=module;
    scan->budget=bytes<XLS_IR_CALL_BYTES ? bytes : XLS_IR_CALL_BYTES;
    scan->previous=xlsActiveCallScan; xlsActiveCallScan=scan;
}
static void xlsIrCallScanDone(xls_ir_call_scan* scan)
{
    xlsActiveCallScan=scan->previous; xrtArrayUnit(&scan->calls); xrtArrayUnit(&scan->positions);
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
    xrtArrayUnit(&scan->first);
#endif
}
static int xlsIrCallCompare(const void* a,const void* b)
{
    const xls_ir_plan_candidate *left=a,*right=b;
    if(left->origin!=right->origin) return left->origin<right->origin ? -1 : 1;
    return left->index<right->index ? -1 : left->index!=right->index;
}
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
/* Optional first-record addresses for compact origin domains. Keep the
 * existing sorted successor index and share its aggregate byte budget.
 * No node/argument/type predicates belong here: arbitrary uint32 origins,
 * including invalid ones, keep the original first physical match. Sparse
 * domains, insufficient bytes and allocation failure use the sorted path. */
static void xlsIrCallDirectBuild(xls_ir_call_scan* scan,uint64_t* bytes)
{
    size_t maximum=scan->ordered ? scan->source[scan->count-1].origin :
        ((const xls_ir_plan_candidate*)scan->calls.Data)[scan->count-1].origin;
    size_t available=scan->budget-(size_t)*bytes;
    if(maximum>=available/(2*sizeof(size_t)) || !xrtArrayInit(&scan->first,sizeof(size_t)) ||
       !xrtArrayResize(&scan->first,maximum+1))goto failed;
    if(scan->first.Capacity>available/sizeof(size_t))goto failed;
    size_t* first=(size_t*)scan->first.Data;
    for(size_t i=scan->count;i;--i)first[scan->source[i-1].origin]=i;
    *bytes+=(uint64_t)scan->first.Capacity*sizeof(size_t);++xlsIrCallWork.directIndexes;return;
failed:xrtArrayUnit(&scan->first);
}
#endif
static const xls_ir_call_scan* xlsIrCallScan(const XL6_IrModule* module)
{
    xls_ir_call_scan* scan=xlsActiveCallScan;
    if(!scan || scan->module!=module || !module) return NULL;
    if(!scan->attempted) {
        scan->attempted=1;
        /* Only origin and physical index are collected. Bounds precede the
         * first read; malformed arguments/types are left to the original
         * query. No negative result or conversion effect is cached. */
        const XL6_IrCallSite* source=module->callSites;
        size_t count=module->callSiteCount;
        if(!source || !count || count>module->callSiteCapacity ||
           count>scan->budget/(2*(sizeof(xls_ir_plan_candidate)+sizeof(size_t))))return NULL;
        size_t ordered=1;
#ifdef XLS_NATIVE_IR_C_VARARG_SCAN
        scan->hasCVarargs=source[0].variadicAbi==XL6_IR_CALL_VARIADIC_C;
#endif
        while(ordered<count && source[ordered-1].origin<=source[ordered].origin){
#ifdef XLS_NATIVE_IR_C_VARARG_SCAN
            scan->hasCVarargs|=source[ordered].variadicAbi==XL6_IR_CALL_VARIADIC_C;
#endif
            ++ordered;
        }
        scan->ordered=ordered==count;
        uint64_t bytes=0;
        /* The original phase owns and pins the records for this scope. In
         * physical origin order, equal origins are already in first-match
         * order and the successor index is the physical position itself. */
        if(!scan->ordered) {
            if(!xrtArrayInit(&scan->calls,sizeof(xls_ir_plan_candidate)) ||
               !xrtArrayInit(&scan->positions,sizeof(size_t)) ||
               !xrtArrayReserve(&scan->calls,count) || !xrtArrayResize(&scan->positions,count))goto failed;
            bytes=(uint64_t)scan->calls.Capacity*sizeof(xls_ir_plan_candidate)+
                (uint64_t)scan->positions.Capacity*sizeof(size_t);
            if(bytes>scan->budget)goto failed;
            for(size_t i=0;i<count;++i) {
#ifdef XLS_NATIVE_IR_C_VARARG_SCAN
                scan->hasCVarargs|=source[i].variadicAbi==XL6_IR_CALL_VARIADIC_C;
#endif
                xls_ir_plan_candidate item={source[i].origin,i};
                if(!xrtArrayPush(&scan->calls,&item))goto failed;
            }
            if(!xrtArraySort(&scan->calls,xlsIrCallCompare))goto failed;
            for(size_t i=0;i<count;++i) {
                const xls_ir_plan_candidate* item=xrtArrayConstGet(&scan->calls,i);
                *(size_t*)xrtArrayGet(&scan->positions,item->index)=i;
            }
        }
        scan->source=source; scan->count=count; scan->ready=1;
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
        xlsIrCallDirectBuild(scan,&bytes);
#endif
        ++xlsIrCallWork.indexes; xlsIrCallWork.records+=count;
        if(bytes>xlsIrCallWork.peakBytes) xlsIrCallWork.peakBytes=bytes;
    }
    return scan->ready && scan->source==module->callSites && scan->count==module->callSiteCount ? scan : NULL;
failed:
    xrtArrayUnit(&scan->calls); xrtArrayUnit(&scan->positions); return NULL;
}
/* An admitted index supplies the first physical record for each origin.
 * The direct array stores one-based positions so zero still means absent. */
static inline size_t xlsIrIndexedFirstCall(const xls_ir_call_scan* scan,XL6_IrNodeId origin)
{
    ++xlsIrCallWork.queries;
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
    if(scan->first.Data){
        ++xlsIrCallWork.directQueries;
        if(origin>=scan->first.Count)return scan->count;
        size_t first=((const size_t*)scan->first.Data)[origin];
        if(!first)return scan->count;
        ++xlsIrCallWork.indexedVisits;return first-1;
    }
#endif
    const xls_ir_plan_candidate* entries=(const xls_ir_plan_candidate*)scan->calls.Data;
    size_t low=0,high=scan->count;
    while(low<high) {
        size_t mid=low+(high-low)/2;
        XL6_IrNodeId value=scan->ordered ? scan->source[mid].origin : entries[mid].origin;
        if(value<origin)low=mid+1;else high=mid;
    }
    if(low==scan->count || (scan->ordered ? scan->source[low].origin : entries[low].origin)!=origin)return scan->count;
    ++xlsIrCallWork.indexedVisits;return scan->ordered ? low : entries[low].index;
}
static size_t xlsIrFirstCallCandidate(const XL6_IrModule* module,XL6_IrNodeId origin)
{
    const xls_ir_call_scan* scan=xlsIrCallScan(module);
    if(scan)return xlsIrIndexedFirstCall(scan,origin);
    ++xlsIrCallWork.queries;
    if(module->callSiteCount)++xlsIrCallWork.linearVisits;
    return 0;
}
static size_t xlsIrNextCallCandidate(const XL6_IrModule* module,XL6_IrNodeId origin,size_t current)
{
    const xls_ir_call_scan* scan=xlsIrCallScan(module);
    if(!scan) { if(current+1<module->callSiteCount) ++xlsIrCallWork.linearVisits; return current+1; }
    if(scan->ordered){
        size_t next=current+1;
        if(next>=scan->count || scan->source[next].origin!=origin)return scan->count;
        ++xlsIrCallWork.indexedVisits;return next;
    }
    const size_t* position=xrtArrayConstGet(&scan->positions,current);
    const xls_ir_plan_candidate* item=position ? xrtArrayConstGet(&scan->calls,*position+1) : NULL;
    if(!item || item->origin!=origin) return module->callSiteCount;
    ++xlsIrCallWork.indexedVisits; return item->index;
}
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
static inline const XL6_IrCallSite* xlsIrCallSiteLookup(const XL6_IrModule* module,
                                                      XL6_IrNodeId origin,int cVarargOnly)
{
    /* Both indexes retain physical ordinals,so duplicate origins still
     * select the first original record. ABI/argument fields remain live. */
    if(!module || !origin || !module->callSiteCount)return NULL;
    const xls_ir_call_scan* scan=xlsIrCallScan(module);
    if(!scan)return xlsIrCallSiteGetOriginal(module,origin);
#ifdef XLS_NATIVE_IR_C_VARARG_SCAN
    /* The admitted table is stable within this native phase. An absent C
     * variadic ABI needs no origin lookup. When present, retain the first
     * physical descriptor, including duplicates with a different ABI. */
    if(cVarargOnly && !scan->hasCVarargs)return NULL;
#else
    (void)cVarargOnly;
#endif
    size_t first=xlsIrIndexedFirstCall(scan,origin);
    return first<scan->count ? &scan->source[first] : NULL;
}
const XL6_IrCallSite* xl6IrCallSiteGet(const XL6_IrModule* module,XL6_IrNodeId origin)
{return xlsIrCallSiteLookup(module,origin,0);}
#ifdef XLS_NATIVE_IR_MEMBER_ABI_CANDIDATES
static int xlsIrBuildMemberAbisWithSelection(XL6_IrModule* module,xls_ir_build_selection selected)
{
    xls_ir_call_scan scan;xlsIrCallScanBegin(&scan,module,XLS_IR_CALL_BYTES);
    int okay=xlsIrBuildMemberAbisOriginal(module,selected);xlsIrCallScanDone(&scan);return okay;
}
static int xlsIrBuildFreshMemberAbis(XL6_IrModule* module)
{
    xls_ir_build_selection selected=xlsIrBuildSelect(module,XLS_IR_BUILD_MEMBERS);
    if(xlsFrontendCancelObserved())return 0;
    return xlsIrBuildMemberAbisWithSelection(module,selected);
}
static int xl6IrBuildMemberAbis(XL6_IrModule* module)
{
    xls_ir_build_selection all={NULL,module ? module->nodeCount : 0};
    return xlsIrBuildMemberAbisWithSelection(module,all);
}
#else
static int xl6IrBuildMemberAbis(XL6_IrModule* module)
{
    xls_ir_call_scan scan;xlsIrCallScanBegin(&scan,module,XLS_IR_CALL_BYTES);
    int okay=xlsIrBuildMemberAbisOriginal(module);xlsIrCallScanDone(&scan);return okay;
}
#endif
int xl6IrRefreshLoopAbis(XL6_IrModule* module)
{
    xls_ir_call_scan scan;xlsIrCallScanBegin(&scan,module,XLS_IR_CALL_BYTES);
    int okay=xlsIrRefreshLoopAbisOriginal(module);xlsIrCallScanDone(&scan);return okay;
}
#endif
int xlsFrontendIrConversionBudget(XL6_IrModule* module,size_t bytes)
{
    xls_ir_call_scan scan; xlsIrCallScanBegin(&scan,module,bytes);
    int okay=xlsIrBuildImplicitConversionAbisOriginal(module); xlsIrCallScanDone(&scan); return okay;
}
static int xl6IrBuildImplicitConversionAbis(XL6_IrModule* module)
{ return xlsFrontendIrConversionBudget(module,XLS_IR_CALL_BYTES); }
void xlsFrontendIrCallScanReset(void) { memset(&xlsIrCallWork,0,sizeof(xlsIrCallWork)); }
xls_ir_call_scan_work xlsFrontendIrCallScanWork(void) { return xlsIrCallWork; }
int xlsFrontendIrReferenceConversions(XL6_IrModule* module)
{
    xls_ir_scan reference={.previous=xlsActiveIrScan,.originalClassifiers=1};
    xlsActiveIrScan=&reference;
    xls_ir_call_scan* previous=xlsActiveCallScan; xlsActiveCallScan=NULL;
    int okay=xlsIrBuildImplicitConversionAbisOriginal(module); xlsActiveCallScan=previous;
    xlsActiveIrScan=reference.previous;return okay;
}

static int xlsIrCandidateCompare(const void* a,const void* b)
{
    const xls_ir_candidate *left=a,*right=b;
    if(left->owner!=right->owner) return left->owner<right->owner ? -1 : 1;
    return left->node<right->node ? -1 : left->node!=right->node;
}
static void xlsIrScanBegin(xls_ir_scan* scan)
{
    memset(scan,0,sizeof(*scan));scan->previous=xlsActiveIrScan;
    scan->originalClassifiers=scan->previous && scan->previous->originalClassifiers;
    scan->regionBudget=XLS_IR_REGION_BYTES;
}
#ifdef XLS_NATIVE_IR_EMPTY_FOREIGN_CONTRACTS
static int xlsIrForeignTablesEmpty(const XL6_IrModule* module)
{
    return !module->foreignOwnedOutputsCount && !module->foreignOutputCount &&
        !module->foreignOutputRecordCount && !module->foreignOutputFieldCount &&
        !module->foreignOutputSizeCount && !module->foreignOutputViewCount &&
        !module->foreignRegionCount && !module->foreignRegionObserverCount &&
        !module->foreignPackCount && !module->foreignPackFieldCount && !module->foreignFixedInputCount &&
        !module->foreignArrayGroupCount && !module->foreignArrayFieldCount && !module->foreignArrayInputCount &&
        !module->foreignParameterCount && !module->foreignFieldLengthCount &&
        !module->foreignStorageCount && !module->foreignRetainCount && !module->foreignCallbackSpanCount;
}

static int xlsIrForeignContractsAbsent(const XL6_IrModule* module)
{
    const xls_ir_scan* scan=xlsActiveIrScan;
    return scan && scan->verifying && scan->topology && scan->module==module &&
        scan->nodes==module->nodes && scan->count==module->nodeCount && scan->foreignContractsAbsent;
}
#endif
static void xlsIrScanBuildValidated(xls_ir_scan* scan,const XL6_IrModule* module)
{
    scan->topology=1; scan->module=module; scan->nodes=module->nodes; scan->count=module->nodeCount;
    size_t count=0;
    int countNodes=1;
#ifdef XLS_NATIVE_IR_BUILD_CANDIDATES
    xls_ir_build_selection cleanup={.count=module->nodeCount};
    if(!scan->originalClassifiers)cleanup=xlsIrBuildCleanupSelect(module,&count);
    countNodes=!cleanup.mask;
#endif
#ifdef XLS_NATIVE_IR_EMPTY_FOREIGN_CONTRACTS
    const int observeForeign=scan->verifying && !scan->originalClassifiers && xlsIrForeignTablesEmpty(module);
    uint64_t foreignFacts=0;
#else
    const int observeForeign=0;
#endif
    if(countNodes || observeForeign) {
        for(size_t i=0;i<module->nodeCount;++i) {
            const XL6_IrNode* node=&module->nodes[i];
            if(countNodes)count+=node->kind==XL6_IR_NODE_VALUE_DECL || node->kind==XL6_IR_NODE_PATTERN;
#ifdef XLS_NATIVE_IR_EMPTY_FOREIGN_CONTRACTS
            if(observeForeign) {
                const XL6_ForeignCallFacts* facts=&node->foreignCall;
                foreignFacts|=facts->valueOutput | facts->inputMappingFacts | facts->borrowedViewResult |
                    facts->inplaceOutput | facts->spanPrefixCount | facts->physicalPairs | facts->retainedCallbacks;
            }
#endif
        }
    }
#ifdef XLS_NATIVE_IR_EMPTY_FOREIGN_CONTRACTS
    /* Zero rows alone cannot authenticate a missing foreign contract.
     * Inspect every admitted node, including non-declarations in malformed IR. */
    scan->foreignContractsAbsent=observeForeign && !foreignFacts;
#endif
    /* XRT's geometric capacities can reserve up to twice the requested
     * count. A failed optional index always uses the original linear scan. */
    if(count>XLS_IR_SCAN_BYTES/(2*(sizeof(XL6_IrNodeId)+sizeof(xls_ir_candidate))) ||
       !xrtArrayInit(&scan->all,sizeof(XL6_IrNodeId)) || !xrtArrayInit(&scan->routed,sizeof(xls_ir_candidate)) ||
       !xrtArrayReserve(&scan->all,count) || !xrtArrayReserve(&scan->routed,count)) return;
    for(size_t i=0;i<module->nodeCount;++i) {
#ifdef XLS_NATIVE_IR_BUILD_CANDIDATES
        if(cleanup.mask) {
            i=xlsIrBuildNext(cleanup,i);
            if(i==module->nodeCount)break;
        } else
#endif
        if(module->nodes[i].kind!=XL6_IR_NODE_VALUE_DECL && module->nodes[i].kind!=XL6_IR_NODE_PATTERN) continue;
        XL6_IrNodeId id=(XL6_IrNodeId)(i+1);
        xls_ir_candidate candidate={xl6IrCleanupEnclosingCallable(module,id),id};
        if(!xrtArrayPush(&scan->all,&id) || !xrtArrayPush(&scan->routed,&candidate)) return;
    }
    if(!xrtArraySort(&scan->routed,xlsIrCandidateCompare)) return;
    scan->module=module; scan->nodes=module->nodes; scan->count=module->nodeCount; scan->ready=1;
    ++xlsIrScanWork.indexes; xlsIrScanWork.candidates+=count;
    uint64_t bytes=(uint64_t)scan->all.Capacity*sizeof(XL6_IrNodeId)+(uint64_t)scan->routed.Capacity*sizeof(xls_ir_candidate);
    if(bytes>xlsIrScanWork.peakBytes) xlsIrScanWork.peakBytes=bytes;
}
static void xlsIrScanInit(xls_ir_scan* scan,const XL6_IrModule* module)
{
    xlsIrScanBegin(scan);
    if(!module || !module->nodes || !module->nodeCount || !module->root || module->root>module->nodeCount ||
       module->nodeCount>UINT32_MAX)return;
    /* Exit-plan production needs its own rooted-tree admission. */
    if(!xl6IrVerifyNodeTopology(module,NULL))return;
    xlsIrScanBuildValidated(scan,module);
}
#ifdef XLS_NATIVE_IR_TOPOLOGY_OBSERVER
/* Called only after the unchanged native verifier accepted its own topology.
 * No arena is touched before the original cancellation/initialization guards;
 * native validation still runs once on every attempt,including failures. */
static void xlsIrScanVerifyTopologyReady(const XL6_IrModule* module)
{
    xls_ir_scan* scan=xlsActiveIrScan;
    if(!scan || !scan->verifying || !scan->topologyPending || scan->module!=module)return;
    scan->topologyPending=0;
    if(!module || !module->nodes || !module->nodeCount || !module->root || module->root>module->nodeCount ||
       module->nodeCount>UINT32_MAX)return;
    xlsIrScanBuildValidated(scan,module);
}
#endif

static void xlsIrScanDone(xls_ir_scan* scan)
{
    xlsActiveIrScan=scan->previous; xrtArrayUnit(&scan->all); xrtArrayUnit(&scan->routed);
    xrtArrayUnit(&scan->plans); xrtArrayUnit(&scan->positions);
    xrtArrayUnit(&scan->scopeProof);
    xlsIrPlanDirectClear(&scan->directPlans);
    xlsIrRegionClear(&scan->regions);
}
static size_t xlsIrScopeProofSlot(xls_ir_scan* scan,const XL6_IrModule* module,const XL6_IrExitPlan* plan)
{
    if(!scan || !scan->verifying || !scan->topology || scan->module!=module || !plan ||
       scan->nodes!=module->nodes || scan->count!=module->nodeCount || !module->exitPlans ||
       !module->exitPlanCount || module->exitPlanCount>module->exitPlanCapacity) return SIZE_MAX;
    /* Only physical arena entries qualify. Local/temporary plans still run
     * the original rule. Integer offsets avoid unrelated-pointer arithmetic. */
    uintptr_t base=(uintptr_t)module->exitPlans,at=(uintptr_t)plan;
    if(at<base || (at-base)%sizeof(*plan)) return SIZE_MAX;
    uintptr_t offset=(at-base)/sizeof(*plan);
    if(offset>=module->exitPlanCount) return SIZE_MAX;
    if(!scan->scopeAttempted) {
        scan->scopeAttempted=1;
        size_t limit=scan->planBudget<XLS_IR_SCOPE_BYTES ? scan->planBudget : XLS_IR_SCOPE_BYTES;
        if(module->exitPlanCount>limit/2 || !xrtArrayInit(&scan->scopeProof,sizeof(unsigned char)) ||
           !xrtArrayResize(&scan->scopeProof,module->exitPlanCount) || scan->scopeProof.Capacity>limit) {
            xrtArrayUnit(&scan->scopeProof); return SIZE_MAX;
        }
        scan->scopeSource=module->exitPlans; scan->scopeCount=module->exitPlanCount; scan->scopeReady=1;
        ++xlsIrScopeWork.indexes;
        if(scan->scopeProof.Capacity>xlsIrScopeWork.peakBytes) xlsIrScopeWork.peakBytes=scan->scopeProof.Capacity;
    }
    return scan->scopeReady && scan->scopeSource==module->exitPlans && scan->scopeCount==module->exitPlanCount ? (size_t)offset : SIZE_MAX;
}
static int xl6IrVerifyScopeExitActions(const XL6_IrModule* module,const XL6_IrExitPlan* plan)
{
    ++xlsIrScopeWork.requests;
    xls_ir_scan* scan=xlsActiveIrScan;
    size_t slot=xlsIrScopeProofSlot(scan,module,plan);
    if(slot!=SIZE_MAX && scan->scopeProof.Data[slot]) { ++xlsIrScopeWork.hits; return 1; }
    ++xlsIrScopeWork.checks;
    int okay=xlsIrVerifyScopeExitActionsOriginal(module,plan);
    /* The shared pure check has run on the same immutable module/plan. Only
     * success is remembered, within this Verify call; route walking and all
     * other verification remain independent and unchanged. */
    if(okay && slot!=SIZE_MAX) scan->scopeProof.Data[slot]=1;
    return okay;
}
static int xlsIrPlanCompare(const void* a,const void* b)
{
    const xls_ir_plan_candidate *left=a,*right=b;
    if(left->origin!=right->origin) return left->origin<right->origin ? -1 : 1;
    return left->index<right->index ? -1 : left->index!=right->index;
}
static void xlsIrPlanScanInit(xls_ir_scan* scan,const XL6_IrModule* module,size_t bytes)
{
    /* Build only for the const verification phase, after the shared rooted
     * topology check. Reject inconsistent arena bounds before reading it.
     * Invalid origins remain present; the original verifier diagnoses them. */
    if(bytes>XLS_IR_PLAN_BYTES) bytes=XLS_IR_PLAN_BYTES;
    if(!bytes || !scan->topology || !module || module->exitPlanCount>module->exitPlanCapacity ||
       (module->exitPlanCount && !module->exitPlans)) return;
    size_t directBytes=scan->directPlanBudget<bytes ? scan->directPlanBudget : bytes;
    if(xlsIrPlanDirectBuild(&scan->directPlans,module,directBytes)) {
        scan->planSource=module->exitPlans;scan->planCount=module->exitPlanCount;scan->plansReady=1;
        ++xlsIrPlanWork.indexes;++xlsIrPlanWork.directIndexes;xlsIrPlanWork.records+=module->exitPlanCount;
        if(scan->directPlans.bytes>xlsIrPlanWork.peakBytes)xlsIrPlanWork.peakBytes=scan->directPlans.bytes;
        return;
    }
    if(module->exitPlanCount>bytes/(2*(sizeof(xls_ir_plan_candidate)+sizeof(size_t)))) return;
    if(!xrtArrayInit(&scan->plans,sizeof(xls_ir_plan_candidate)) ||
       !xrtArrayInit(&scan->positions,sizeof(size_t)) ||
       !xrtArrayReserve(&scan->plans,module->exitPlanCount) ||
       !xrtArrayResize(&scan->positions,module->exitPlanCount)) goto failed;
    uint64_t owned=(uint64_t)scan->plans.Capacity*sizeof(xls_ir_plan_candidate)+(uint64_t)scan->positions.Capacity*sizeof(size_t);
    if(owned>bytes) goto failed;
    for(size_t i=0;i<module->exitPlanCount;++i) {
        xls_ir_plan_candidate candidate={module->exitPlans[i].origin,i};
        if(!xrtArrayPush(&scan->plans,&candidate)) goto failed;
    }
    if(!xrtArraySort(&scan->plans,xlsIrPlanCompare)) goto failed;
    for(size_t i=0;i<scan->plans.Count;++i) {
        const xls_ir_plan_candidate* candidate=xrtArrayConstGet(&scan->plans,i);
        *(size_t*)xrtArrayGet(&scan->positions,candidate->index)=i;
    }
    scan->planSource=module->exitPlans; scan->planCount=module->exitPlanCount; scan->plansReady=1;
    ++xlsIrPlanWork.indexes; xlsIrPlanWork.records+=module->exitPlanCount;
    if(owned>xlsIrPlanWork.peakBytes) xlsIrPlanWork.peakBytes=owned;
    return;
failed:
    xrtArrayUnit(&scan->plans); xrtArrayUnit(&scan->positions);
}
static const xls_ir_scan* xlsIrPlanScan(const XL6_IrModule* module)
{
    const xls_ir_scan* scan=xlsActiveIrScan;
    return scan && scan->plansReady && scan->module==module && scan->nodes==module->nodes &&
        scan->count==module->nodeCount && scan->planSource==module->exitPlans && scan->planCount==module->exitPlanCount ? scan : NULL;
}
static void xlsIrEnsurePlanScan(const XL6_IrModule* module)
{
    xls_ir_scan* scan=xlsActiveIrScan;
    if(!scan || scan->plansAttempted || !scan->topology || scan->module!=module ||
       scan->nodes!=module->nodes || scan->count!=module->nodeCount) return;
    /* Lazy construction starts only at the original plan enumeration, after
     * all preceding validation. A rejected module must not make the index
     * read arenas which the original verifier would never inspect. */
    scan->plansAttempted=1; xlsIrPlanScanInit(scan,module,scan->planBudget);
}
static size_t xlsIrFirstPlanCandidate(const XL6_IrModule* module,XL6_IrNodeId origin,size_t limit)
{
    ++xlsIrPlanWork.queries;
    xlsIrEnsurePlanScan(module);
    const xls_ir_scan* scan=xlsIrPlanScan(module);
    if(!scan) { if(limit) ++xlsIrPlanWork.linearVisits; return 0; }
    if(scan->directPlans.heads.Data) {
        ++xlsIrPlanWork.directQueries;size_t at=xlsIrPlanDirectFirst(&scan->directPlans,origin,limit);
        if(at<limit)++xlsIrPlanWork.indexedVisits;
        return at;
    }
    size_t low=0,high=scan->plans.Count;
    while(low<high) {
        size_t mid=low+(high-low)/2;
        const xls_ir_plan_candidate* candidate=xrtArrayConstGet(&scan->plans,mid);
        if(candidate->origin<origin) low=mid+1; else high=mid;
    }
    const xls_ir_plan_candidate* candidate=xrtArrayConstGet(&scan->plans,low);
    if(!candidate || candidate->origin!=origin || candidate->index>=limit) return limit;
    ++xlsIrPlanWork.indexedVisits; return candidate->index;
}
static size_t xlsIrNextPlanCandidate(const XL6_IrModule* module,XL6_IrNodeId origin,size_t current,size_t limit)
{
    ++xlsIrPlanWork.queries;
    const xls_ir_scan* scan=xlsIrPlanScan(module);
    if(!scan) { if(current+1<limit) ++xlsIrPlanWork.linearVisits; return current+1; }
    if(scan->directPlans.heads.Data) {
        ++xlsIrPlanWork.directQueries;size_t at=xlsIrPlanDirectNext(&scan->directPlans,current,limit);
        if(at<limit)++xlsIrPlanWork.indexedVisits;
        return at;
    }
    const size_t* position=xrtArrayConstGet(&scan->positions,current);
    const xls_ir_plan_candidate* candidate=position ? xrtArrayConstGet(&scan->plans,*position+1) : NULL;
    if(!candidate || candidate->origin!=origin || candidate->index>=limit) return limit;
    ++xlsIrPlanWork.indexedVisits; return candidate->index;
}
static XL6_IrNodeId xlsIrPreviousCandidate(const XL6_IrModule* module,
    XL6_IrNodeId owner,XL6_IrNodeId before,int routed)
{
    ++xlsIrScanWork.queries;
    xls_ir_scan* scan=xlsActiveIrScan;
    if(!scan || !scan->ready || scan->module!=module || scan->nodes!=module->nodes || scan->count!=module->nodeCount) {
        if(before>1) ++xlsIrScanWork.linearVisits;
        return before ? before-1 : 0;
    }
    /* Each sorted index contains a node at most once. A reverse walk feeds
     * the last result back as its exclusive bound. Recheck the full key in
     * the current index so interleaved walks can only lose the shortcut. */
    size_t last=scan->previousSlot,low=0;
    XL6_IrNodeId result=0;
    if(routed) {
        const xls_ir_candidate* rows=(const xls_ir_candidate*)scan->routed.Data;
        size_t high=scan->routed.Count;
        if(last && last<=high && rows[last-1].owner==owner && rows[last-1].node==before)low=last-1;
        else while(low<high) {
            size_t mid=low+(high-low)/2;
            if(rows[mid].owner<owner || (rows[mid].owner==owner && rows[mid].node<before))low=mid+1;
            else high=mid;
        }
        if(low && rows[low-1].owner==owner)result=rows[low-1].node;
    } else {
        const XL6_IrNodeId* ids=(const XL6_IrNodeId*)scan->all.Data;
        size_t high=scan->all.Count;
        if(last && last<=high && ids[last-1]==before)low=last-1;
        else while(low<high) {
            size_t mid=low+(high-low)/2;
            if(ids[mid]<before)low=mid+1;
            else high=mid;
        }
        if(low)result=ids[low-1];
    }
    scan->previousSlot=result ? low : 0;
    if(result) ++xlsIrScanWork.indexedVisits;
    return result;
}
int xl6IrRefreshExitPlans(XL6_IrModule* module)
{ return xlsFrontendIrRefreshRegionBudget(module,XLS_IR_REGION_BYTES); }
#if XLS_EXPERIMENTAL_IR_EXIT_REUSE
static int xlsIrRefreshRegionNative(XL6_IrModule* module,size_t bytes)
#else
int xlsFrontendIrRefreshRegionBudget(XL6_IrModule* module,size_t bytes)
#endif
{
#if XLS_EXPERIMENTAL_IR_FUNCTION_EXITS
    if(xlsFnExitTry(module))return 1;
#endif
    xls_ir_initializer_scope initializers;xlsFrontendIrInitializerBegin(&initializers,module);
    xls_ir_call_scan calls; xlsIrCallScanBegin(&calls,module,XLS_IR_CALL_BYTES);
    xls_ir_scan scan; xlsIrScanInit(&scan,module); scan.regionBudget=bytes; xlsActiveIrScan=&scan;
    int okay=xlsIrRefreshExitPlansOriginal(module);xlsIrScanDone(&scan); xlsIrCallScanDone(&calls);
    xlsFrontendIrInitializerEnd(&initializers);
    return okay;
}
#if XLS_EXPERIMENTAL_IR_EXIT_REUSE
#if defined(_MSC_VER)
#define XLS_IR_EXIT_NOINLINE __declspec(noinline)
#elif defined(__GNUC__) || defined(__clang__)
#define XLS_IR_EXIT_NOINLINE __attribute__((noinline))
#else
#define XLS_IR_EXIT_NOINLINE
#endif
static XLS_IR_EXIT_NOINLINE int xlsIrRefreshRegionCached(XL6_IrModule* module,size_t bytes)
{
    xls_exit_pending pending={0};if(xlsExitTry(module,&pending))return 1;
    int okay=xlsIrRefreshRegionNative(module,bytes);xlsExitFinish(module,&pending,okay);return okay;
}
#undef XLS_IR_EXIT_NOINLINE
int xlsFrontendIrRefreshRegionBudget(XL6_IrModule* module,size_t bytes)
{
    if(xlsExitEnabled())return xlsIrRefreshRegionCached(module,bytes);
    return xlsIrRefreshRegionNative(module,bytes);
}
#endif
static int xlsIrVerifyBudgets(const XL6_IrModule* module,XL6_DiagList* diags,size_t bytes,size_t regionBytes,size_t directBytes)
{
    xls_ir_initializer_scope initializers;xlsFrontendIrInitializerBegin(&initializers,module);
    initializers.allowed=0;
    xls_ir_call_scan calls; xlsIrCallScanBegin(&calls,module,bytes);
    xls_ir_scan scan;
#ifdef XLS_NATIVE_IR_TOPOLOGY_OBSERVER
    xlsIrScanBegin(&scan);scan.module=module;scan.topologyPending=1;
#else
    xlsIrScanInit(&scan,module);
#endif
    scan.planBudget=bytes;scan.directPlanBudget=directBytes;scan.regionBudget=regionBytes;scan.verifying=1;xlsActiveIrScan=&scan;
    int okay=xlsIrVerifyModuleOriginal(module,diags); xlsIrScanDone(&scan); xlsIrCallScanDone(&calls);
    xlsFrontendIrInitializerEnd(&initializers);return okay;
}
int xlsFrontendIrVerifyPlanBudget(const XL6_IrModule* module,XL6_DiagList* diags,size_t bytes)
{ return xlsIrVerifyBudgets(module,diags,bytes,XLS_IR_REGION_BYTES,bytes); }
int xlsFrontendIrVerifyRegionBudget(const XL6_IrModule* module,XL6_DiagList* diags,size_t bytes)
{ return xlsIrVerifyBudgets(module,diags,XLS_IR_PLAN_BYTES,bytes,XLS_IR_PLAN_BYTES); }
/* Private resource/reference control;all other verifier budgets/rules stay
 * fixed. Zero keeps the previous sorted plan index for independent A/B QA. */
int xlsFrontendIrVerifyPlanDirectBudget(const XL6_IrModule* module,XL6_DiagList* diags,size_t bytes)
{ return xlsIrVerifyBudgets(module,diags,XLS_IR_PLAN_BYTES,XLS_IR_REGION_BYTES,bytes); }
int xl6IrVerifyModule(const XL6_IrModule* module,XL6_DiagList* diags)
{ return xlsFrontendIrVerifyPlanBudget(module,diags,XLS_IR_PLAN_BYTES); }
void xlsFrontendIrScanReset(void) { memset(&xlsIrScanWork,0,sizeof(xlsIrScanWork)); }
xls_ir_scan_work xlsFrontendIrScanWork(void) { return xlsIrScanWork; }
void xlsFrontendIrPlanScanReset(void) { memset(&xlsIrPlanWork,0,sizeof(xlsIrPlanWork)); }
xls_ir_plan_scan_work xlsFrontendIrPlanScanWork(void) { return xlsIrPlanWork; }
void xlsFrontendIrScopeProofReset(void) { memset(&xlsIrScopeWork,0,sizeof(xlsIrScopeWork)); }
xls_ir_scope_proof_work xlsFrontendIrScopeProofWork(void) { return xlsIrScopeWork; }
int xlsFrontendIrReferenceRefresh(XL6_IrModule* module)
{
    xls_ir_initializer_scope* oldInitializers=xlsActiveInitializers;xlsActiveInitializers=NULL;
    xls_ir_call_scan* previousCalls=xlsActiveCallScan; xlsActiveCallScan=NULL;
    xls_ir_scan* prior=xlsActiveIrScan;
    xls_ir_scan reference={.originalClassifiers=1};xlsActiveIrScan=&reference;
    int okay=xlsIrRefreshExitPlansOriginal(module); xlsActiveIrScan=prior; xlsActiveCallScan=previousCalls;
    xlsActiveInitializers=oldInitializers;return okay;
}
int xlsFrontendIrReferenceVerify(const XL6_IrModule* module,XL6_DiagList* diags)
{
    xls_ir_initializer_scope* oldInitializers=xlsActiveInitializers;xlsActiveInitializers=NULL;
    xls_ir_call_scan* previousCalls=xlsActiveCallScan; xlsActiveCallScan=NULL;
    xls_ir_scan* prior=xlsActiveIrScan;
    xls_ir_scan reference={.originalClassifiers=1};xlsActiveIrScan=&reference;
    int okay=xlsIrVerifyModuleOriginal(module,diags); xlsActiveIrScan=prior; xlsActiveCallScan=previousCalls;
    xlsActiveInitializers=oldInitializers;return okay;
}
