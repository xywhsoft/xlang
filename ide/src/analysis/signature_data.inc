/* Shared production signature component; included in the owning TU. */
#define XLS_SIGNATURE_BYTES (4u*1024u*1024u)
#define XLS_SIGNATURE_ITEMS 256u
void xlsSignatureDataDestroy(xls_signature_data* data)
{
    if(!data)return;
    for(size_t i=0;i<data->records.Count;++i){xls_signature_record* r=xrtArrayGet(&data->records,i);xrtFree(r->label);xrtFree(r->parameters);}
    xrtArrayUnit(&data->records);xlsSyntaxRelease(data->syntax);xlsCallContextRelease(data->index);xrtFree(data->path);xrtFree(data);
}
void xlsSignatureDataResetCaptured(xls_signature_data* data)
{
    if(!data)return;
    for(size_t i=0;i<data->records.Count;++i){xls_signature_record* r=xrtArrayGet(&data->records,i);xrtFree(r->label);xrtFree(r->parameters);}
    data->records.Count=0;data->active=SIZE_MAX;data->error=NULL;data->projected=0;
    data->bytes=sizeof(*data)+data->records.Capacity*sizeof(xls_signature_record);
    xlsSyntaxRelease(data->syntax);data->syntax=NULL;data->parseWork.cacheBytes=0;
}
/* A proven closing delimiter gives us the last top-level argument from
 * the existing token index. The semantic projection intentionally drops
 * everything after the caret, including those later arguments. Never
 * count commas in strings, comments, generic types or nested expressions. */
static int xlsSignaturePrefer(const xls_signature_data* data,const xls_signature_record* old,
    const xls_signature_record* next)
{
    if(old->ranked!=next->ranked)return next->ranked;
    if(!next->ranked)return old->active==SIZE_MAX && next->active!=SIZE_MAX;
    const xls_call_site* site=&data->site;
    int slot=site->argumentKnown && (site->argument || site->namedEnd>site->namedStart);
    if(slot && (next->active==SIZE_MAX)!=(old->active==SIZE_MAX))return next->active!=SIZE_MAX;
    size_t oldLimit=old->count && old->parameters[old->count-1].variadic ? SIZE_MAX : old->count;
    size_t newLimit=next->count && next->parameters[next->count-1].variadic ? SIZE_MAX : next->count;
    if(oldLimit!=newLimit && site->closed && site->argumentKnown && !site->sourceError){
        xls_call_site last;
        if(xlsCallContextLookup(data->index,site->argumentsEnd,&last)==1 &&
           last.argumentsStart==site->argumentsStart && last.argumentKnown && !last.embedded &&
           last.argument>site->argument && (oldLimit>last.argument)!=(newLimit>last.argument))
            return newLimit>last.argument;
    }
    /* Keep the projected expression out of semantic analysis. A complete
     * literal can resolve a tie without overriding earlier arguments. */
    if(next->rank==old->rank && next->count==old->count && next->active==old->active)
        return next->literalMatch>old->literalMatch;
    return next->rank<old->rank;
}
int xlsSignatureAppend(xls_signature_scope* scope,xls_signature_record record)
{
    xls_signature_data* data=scope ? scope->data : NULL;size_t bytes=record.labelCapacity;
    int okay=data && !data->error && record.label && record.count<=128 && record.count<=SIZE_MAX/sizeof(*record.parameters) &&
        record.count*sizeof(*record.parameters)<=XLS_SIGNATURE_BYTES && bytes<=XLS_SIGNATURE_BYTES-record.count*sizeof(*record.parameters);
    if(okay){bytes+=record.count*sizeof(*record.parameters);okay=data->records.Count<XLS_SIGNATURE_ITEMS && data->bytes<=XLS_SIGNATURE_BYTES && bytes<=XLS_SIGNATURE_BYTES-data->bytes && xrtArrayPush(&data->records,&record);}
    if(!okay){xrtFree(record.label);xrtFree(record.parameters);if(data)data->error="signature information exceeds allocation or capacity limit";return 0;}
    size_t at=data->records.Count-1;data->bytes+=bytes;
    if(data->active==SIZE_MAX || xlsSignaturePrefer(data,xrtArrayConstGet(&data->records,data->active),&record))
        data->active=at;
    return 1;
}
