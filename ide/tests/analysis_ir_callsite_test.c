#include "analysis/frontend_ir.h"
#include <stdio.h>
#include <string.h>
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
static unsigned checks,denyReserve,reserveFailures,denyResize,resizeFailures,oversizedResize;
#define CHECK(v) do{++checks;if(!(v)){fprintf(stderr,"analysis_ir_callsite_test:%d: %s\n",__LINE__,#v);return 0;}}while(0)
bool __real_xrtArrayReserve(xarray*,size_t);
bool __wrap_xrtArrayReserve(xarray* array,size_t count)
{if(denyReserve){denyReserve=0;++reserveFailures;return false;}return __real_xrtArrayReserve(array,count);}
bool __real_xrtArrayResize(xarray*,size_t);
bool __wrap_xrtArrayResize(xarray* array,size_t count)
{
    /* Reject and record an actual over-budget request before an erroneous
     * uint32 sparse-domain implementation could attempt a multi-GiB array. */
    if(count>8u*1024u*1024u/sizeof(size_t)){++oversizedResize;return false;}
    if(denyResize && !--denyResize){++resizeFailures;return false;}
    return __real_xrtArrayResize(array,count);
}
static int phase(int members,unsigned mode)
{
    enum {NODES=4096,SITES=2048};
    XL6_IrNode* nodes=xrtCalloc(NODES,sizeof(*nodes));
    XL6_IrNode* original=xrtCalloc(NODES,sizeof(*original));
    XL6_IrNode* reference=xrtCalloc(NODES,sizeof(*reference));
    XL6_IrCallSite* sites=xrtCalloc(SITES,sizeof(*sites));
    CHECK(nodes && original && reference && sites);
    XL6_IrType types[2]={{.cAbi=XL6_IR_C_ABI_MANAGED_STRING},{.cAbi=XL6_IR_C_ABI_I64,.ownershipAbi=XL6_IR_OWNERSHIP_ABI_TRIVIAL}};
    XL6_IrCallArgument argument={.expression=1};
    for(size_t i=0;i<NODES;++i){nodes[i].kind=XL6_IR_NODE_LITERAL;nodes[i].sourceKind=XL6_AST_INT;nodes[i].storageType=i ? 2 : 1;}
    for(size_t i=0;i<SITES;++i)sites[i]=(XL6_IrCallSite){.origin=(XL6_IrNodeId)(1+(i*37)%NODES),
        .variadicAbi=i%7==0 ? XL6_IR_CALL_VARIADIC_C : XL6_IR_CALL_VARIADIC_NONE,.argumentCount=1};
    sites[0].variadicAbi=mode==4 ? XL6_IR_CALL_VARIADIC_C : XL6_IR_CALL_VARIADIC_NONE;
    sites[2].origin=0;sites[SITES-1].origin=sites[0].origin;sites[SITES-1].variadicAbi=XL6_IR_CALL_VARIADIC_C;
    if(mode==5)sites[SITES-2].origin=UINT32_MAX;
    if(mode==6)for(size_t i=0;i<SITES;++i)sites[i].origin=0;
    if(mode>=7){
        for(size_t i=0;i<SITES;++i)sites[i].origin=(XL6_IrNodeId)(1+i/2);
        sites[1].variadicAbi=XL6_IR_CALL_VARIADIC_C;
        if(mode==8)sites[SITES-1].origin=UINT32_MAX;
    }
    XL6_IrModule module={.nodes=nodes,.nodeCount=NODES,.nodeCapacity=NODES,.types={.items=types,.count=2,.capacity=2},
        .callSites=sites,.callSiteCount=SITES,.callSiteCapacity=SITES,.callArguments=&argument,.callArgumentCount=1,.callArgumentCapacity=1};
    if(mode==1)module.callArguments=NULL;
    if(mode==2)module.callArgumentCapacity=0;
    if(mode==3)--module.callSiteCapacity;
    CHECK(!xl6IrCallSiteGet(NULL,1) && !xl6IrCallSiteGet(&module,0));
    CHECK(xl6IrCallSiteGet(&module,sites[0].origin)==(mode==6 ? NULL : sites));
    CHECK(!xl6IrCallSiteGet(&module,NODES+1));
    if(mode==5)CHECK(xl6IrCallSiteGet(&module,UINT32_MAX)==sites+SITES-2);
    if(mode==8)CHECK(xl6IrCallSiteGet(&module,UINT32_MAX)==sites+SITES-1);
    memcpy(original,nodes,NODES*sizeof(*nodes));
    /* Unordered records fall back if their optional index allocation fails.
     * Physically ordered records never request that allocation. */
    xlsFrontendIrCallScanReset();denyReserve=1;reserveFailures=0;
    CHECK(members ? xl6IrRefreshMemberAbis(&module) : xl6IrRefreshLoopAbis(&module));
    denyReserve=0;xls_ir_call_scan_work slow=xlsFrontendIrCallScanWork();
    if(mode>=6)CHECK(slow.indexes==1 && !reserveFailures && !slow.linearVisits);
    else CHECK(!slow.indexes && !slow.indexedVisits && reserveFailures==(mode==3 ? 0u : 1u));
    memcpy(reference,nodes,NODES*sizeof(*nodes));memcpy(nodes,original,NODES*sizeof(*nodes));
    xlsFrontendIrCallScanReset();
    CHECK(members ? xl6IrRefreshMemberAbis(&module) : xl6IrRefreshLoopAbis(&module));
    xls_ir_call_scan_work fast=xlsFrontendIrCallScanWork();
    CHECK(!memcmp(nodes,reference,NODES*sizeof(*nodes)));
    if(mode==3)CHECK(!fast.indexes && !fast.indexedVisits && !fast.directIndexes && !fast.directQueries);
    else {
        CHECK(fast.indexes==1 && fast.records==SITES && fast.queries>=NODES && !fast.linearVisits && fast.peakBytes<=8u*1024u*1024u);
        CHECK(mode==6 ? !fast.indexedVisits : fast.indexedVisits>0);
        if(mode==5 || mode==8){
            CHECK(!fast.directIndexes && !fast.directQueries);
            if(mode==8)CHECK(!fast.peakBytes);
        }
        else {
            CHECK(fast.directIndexes==1 && fast.directQueries==fast.queries);
            /* Fail the optional direct array, which follows the positions
             * array only on the unordered path. Both binary searches must
             * retain the first physical match without that direct array. */
            memcpy(nodes,original,NODES*sizeof(*nodes));xlsFrontendIrCallScanReset();denyResize=mode>=6 ? 1u : 2u;resizeFailures=0;
            CHECK(members ? xl6IrRefreshMemberAbis(&module) : xl6IrRefreshLoopAbis(&module));
            denyResize=0;xls_ir_call_scan_work fallback=xlsFrontendIrCallScanWork();
            CHECK(resizeFailures==1 && fallback.indexes==1 && !fallback.directIndexes && !fallback.directQueries);
            CHECK(!fallback.linearVisits && fallback.queries==fast.queries && fallback.indexedVisits==fast.indexedVisits);
            CHECK(fallback.peakBytes<fast.peakBytes && !memcmp(nodes,reference,NODES*sizeof(*nodes)));
            if(mode>=6)CHECK(!fallback.peakBytes);
        }
    }
    CHECK(nodes[0].constructionErrorAbi==((mode==4) ? XL6_IR_ERROR_ABI_MAY_RAISE : XL6_IR_ERROR_ABI_INVALID));
    if(mode==1 || mode==2 || mode==3)for(size_t i=0;i<NODES;++i)CHECK(nodes[i].constructionErrorAbi==XL6_IR_ERROR_ABI_INVALID);
    CHECK(!oversizedResize);
    /* Scope teardown must restore ordinary first-match access. */
    xlsFrontendIrCallScanReset();CHECK(xl6IrCallSiteGet(&module,1)==(mode==6 ? NULL : sites));CHECK(!xlsFrontendIrCallScanWork().indexes);
    xrtFree(sites);xrtFree(reference);xrtFree(original);xrtFree(nodes);return 1;
}
int main(void)
{
    for(unsigned mode=0;mode<9;++mode)if(!phase(0,mode) || !phase(1,mode))return 1;
    printf("analysis_ir_callsite_test passed: %u checks; original phase/annotation parity,physical and indexed order,duplicate-first origins,zero and sparse uint32 domains,live metadata,invalid arenas and actual index allocation failures\n",checks);return 0;
}
#else
int main(void){puts("analysis_ir_callsite_test passed: legacy cohort retains its original accessor");return 0;}
#endif
