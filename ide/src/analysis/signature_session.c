#include "analysis/signature_session.h"
#include "analysis/signature_internal.h"
#include "analysis/frontend_cancel.h"
#include "analysis/input_batch.h"
#include "analysis/input_topology.h"
#include "analysis/session_state.h"
#include "analysis/frontend_internal.h"
#include <stdio.h>
#include <string.h>
struct xls_signature_session {
    xls_session_limits limits;xls_input_batch* batch;
    const char* queryKey;size_t offset;xls_signature_help* result;
    xls_entry_cache* entryCache;xls_signature_stats stats;
    uint64_t usedInputs;int usageKnown;
};
xls_signature_session* xlsSignatureSessionCreate(const xls_session_limits* limits)
{
    xls_session_limits chosen;if(!xlsInputLimits(limits,&chosen))return NULL;
    if(chosen.documents>64)chosen.documents=64;
    xls_signature_session* s=xrtCalloc(1,sizeof(*s));if(s)s->limits=chosen;return s;
}
void xlsSignatureSessionDestroy(xls_signature_session* s)
{if(s){xlsSignatureRelease(s->result);xlsInputBatchDestroy(s->batch);xlsEntryCacheDestroy(s->entryCache);xrtFree(s);}}
void xlsSignatureSessionStats(const xls_signature_session* s,xls_signature_stats* stats)
{if(stats)*stats=s ? s->stats : (xls_signature_stats){0};}
xls_session_state xlsSignatureSessionState(const xls_signature_session* s)
{return (xls_session_state){s ? s->batch : NULL,s ? s->queryKey : NULL};}
xls_semantic_checkpoint xlsSignatureSessionCheckpoint(const xls_signature_session* s)
{
    if(!s)return (xls_semantic_checkpoint){0};
    return (xls_semantic_checkpoint){.inputs=xlsInputBatchRetain(s->batch),.signature=xlsSignatureRetain(s->result),.queryKey=s->queryKey,
        .offset=s->offset,.usedInputs=s->usedInputs,.usageKnown=s->usageKnown,.documents=s->stats.documents,.textBytes=s->stats.textBytes};
}
void xlsSignatureSessionRestore(xls_signature_session* s,xls_semantic_checkpoint* old)
{
    if(!s || !old)return;
    xlsInputBatchDestroy(s->batch);xlsSignatureRelease(s->result);s->batch=old->inputs;s->result=old->signature;
    s->queryKey=old->queryKey;s->offset=old->offset;s->usedInputs=old->usedInputs;s->usageKnown=old->usageKnown;
    s->stats.documents=old->documents;s->stats.textBytes=old->textBytes;*old=(xls_semantic_checkpoint){0};
}
xls_signature_help* xlsSignatureSessionQueryWithHistory(xls_signature_session* s,xls_context* context,const xls_input_batch* history,
    const xls_analysis_document* documents,size_t count,const char* entry,const char* queryKey,size_t offset,
    int (*cancelled)(void*),void* user,char* error,size_t capacity)
{
    xls_cancel_latch latch={cancelled,user,0};
    if(cancelled){cancelled=xlsCancelLatched;user=&latch;}
    xls_input_batch* batch=NULL;xls_signature_help* result=NULL;if(error && capacity)*error=0;
    if(!s)goto invalid;
    batch=xlsInputBatchCreateInContext(context,&s->limits,history,documents,count,entry,cancelled,user,error,capacity);if(!batch)goto done;
    const xls_analysis_document* query=xlsInputBatchFind(batch,queryKey);if(!query)goto invalid;
    size_t bytes=xlsTextSize(query->text),bom=bytes>=3 && !memcmp(xlsTextData(query->text),"\xef\xbb\xbf",3) ? 3 : 0;
    if(offset>bytes-bom || (offset<bytes-bom && ((unsigned char)xlsTextData(query->text)[offset+bom]&0xc0)==0x80) ||
       (offset && offset<bytes-bom && xlsTextData(query->text)[offset+bom-1]=='\r' && xlsTextData(query->text)[offset+bom]=='\n'))goto invalid;
    uint64_t remapped=0;int ordinary=s->result && xlsInputBatchEqual(s->batch,batch);
    int used=s->result && s->usageKnown && xlsInputBatchEqualUsed(s->batch,batch,s->usedInputs,queryKey,&remapped);
    if(!used && s->result && s->usageKnown)
        used=xlsInputBatchEqualTopology(s->batch,batch,s->usedInputs,queryKey,xlsSemanticCompletionTopology(xlsSignatureSemantic(s->result)),&remapped);
    int caret=0;int equal=s->result && s->offset==offset && !strcmp(s->queryKey,query->key) && (ordinary || used);
    if(equal && !xlsSignatureValidateCancellable(s->result,cancelled,user)){
        if(cancelled && cancelled(user))goto cancel;
        equal=0;++s->stats.invalidations;
    }
    if(cancelled && cancelled(user))goto cancel;
    if(equal)result=xlsSignatureRetain(s->result);
    else if(s->result && !strcmp(s->queryKey,query->key) && (ordinary || used) &&
            (result=xlsSignatureReposition(s->result,offset,cancelled,user))!=NULL){caret=1;}
    else{
        if(cancelled && cancelled(user))goto cancel;
        ++s->stats.builds;
        const xls_analysis_document* old=xlsInputBatchFind(s->batch,queryKey);
        int sameQuery=s->result && old && s->queryKey && !strcmp(s->queryKey,query->key) &&
            old->identity==query->identity && !strcmp(old->path,query->path);
        int compatible=sameQuery && xlsInputBatchMatchCursorContext(s->batch,batch);
        xls_call_context* index=sameQuery && xlsInputSameBody(old,query) ? xlsSignatureData(s->result)->index : NULL;
        if(!s->entryCache)s->entryCache=xlsEntryCacheCreate(32u*1024u*1024u);
        result=xlsSignatureCreateBatch(s->entryCache,batch,queryKey,offset,index,compatible ? s->result : NULL,cancelled,user,error,capacity);
        if(!result)goto done;
        if(index && xlsSignatureData(result)->index==index)++s->stats.indexHits;else ++s->stats.indexBuilds;
    }
    if(cancelled && cancelled(user)){xlsSignatureRelease(result);result=NULL;goto cancel;}
    if(equal)++s->stats.hits;
    if(caret){++s->stats.caretHits;++s->stats.indexHits;}
    if(equal || caret){if(used && !ordinary)++s->stats.inputScopeHits;s->usageKnown=used;s->usedInputs=remapped;}
    else s->usageKnown=xlsSemanticCompletionInputUsage(xlsSignatureSemantic(result),&s->usedInputs);
    s->queryKey=query->key;s->offset=offset;xlsInputBatchDestroy(s->batch);s->batch=batch;batch=NULL;
    xlsSignatureRelease(s->result);s->result=xlsSignatureRetain(result);s->stats.documents=count;s->stats.textBytes=xlsInputBatchBytes(s->batch);goto done;
invalid:if(error && capacity)snprintf(error,capacity,"invalid signature batch,target or UTF-8 cursor");goto done;
cancel:if(error && capacity)snprintf(error,capacity,"signature query cancelled");
done:xlsInputBatchDestroy(batch);return result;
}
xls_signature_help* xlsSignatureSessionQueryInContext(xls_signature_session* s,xls_context* context,
    const xls_analysis_document* documents,size_t count,const char* entry,const char* queryKey,size_t offset,
    int (*cancelled)(void*),void* user,char* error,size_t capacity)
{return xlsSignatureSessionQueryWithHistory(s,context,s ? s->batch : NULL,documents,count,entry,queryKey,offset,cancelled,user,error,capacity);}
