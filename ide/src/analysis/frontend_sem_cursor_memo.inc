static int cursorMemoCharge(xls_sem_memo* memo,size_t amount,size_t limit)
{if(memo->bytes>limit || amount>limit-memo->bytes)return 0;memo->bytes+=amount;return 1;}

static int cursorMemoCopyKey(xls_sem_memo* memo,xstrbuf* to,const xstrbuf* from,size_t limit)
{
    return from->Size<=limit-memo->bytes && xlsSemKeyBytes(to,from->Data,from->Size) &&
        cursorMemoCharge(memo,to->Capacity,limit);
}

static int cursorMemoCopyEntry(xls_sem_memo* memo,xls_sem_entry* to,const xls_sem_entry* from,size_t limit)
{
    to->lexicalRange=from->lexicalRange;
    to->start=from->start;to->end=from->end;
    to->typeStart=from->typeStart;to->typeEnd=from->typeEnd;
    to->typeNodes=from->typeNodes;to->typeBytes=from->typeBytes;
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
    to->effectCount=from->effectCount;
#endif
    if(!cursorMemoCopyKey(memo,&to->key,&from->key,limit))return 0;
    if(from->view){
        if(!cursorMemoCharge(memo,from->view->bytes,limit))return 0;
        to->view=xlsSemViewRetain(from->view);
        to->unit=to->view->unit;to->positions=to->view->positions;
        return 1;
    }
    if(from->unit){
        if(!cursorMemoCharge(memo,from->unit->bytes,limit))return 0;
        to->unit=xlsSemUnitRetain(from->unit);
    }
    if(!from->positions.Count)return 1;
    if(from->positions.ItemSize!=sizeof(xls_sem_position) ||
       from->positions.Count>(limit-memo->bytes)/sizeof(xls_sem_position) ||
       !xrtArrayInit(&to->positions,sizeof(xls_sem_position)) ||
       !xrtArrayResize(&to->positions,from->positions.Count) ||
       to->positions.Capacity>(limit-memo->bytes)/sizeof(xls_sem_position) ||
       !cursorMemoCharge(memo,to->positions.Capacity*sizeof(xls_sem_position),limit))return 0;
    memcpy(to->positions.Data,from->positions.Data,from->positions.Count*sizeof(xls_sem_position));
    return 1;
}

xls_sem_memo* xlsFrontendSemMemoForCursor(const xls_sem_memo* from,size_t limit,int (*cancelled)(void*),void* user)
{
    if(!from || !from->trackInputs || from->cursorSeed || !from->context.Size || !from->path || !from->raw ||
       !from->readContext || !from->entries.Count || limit<sizeof(*from))return NULL;
    limit-=sizeof(*from);
    size_t pathBytes=strlen(from->path)+1,rawBytes=from->raw->bytes,readBytes=from->readContext->bytes;
    if(pathBytes>limit || rawBytes>limit-pathBytes || readBytes>limit-pathBytes-rawBytes)return NULL;
    limit-=pathBytes+rawBytes+readBytes;
    if(from->entries.Count>limit/sizeof(xls_sem_entry))return NULL;
    xls_sem_memo* to=xrtCalloc(1,sizeof(*to));if(!to)return NULL;
    xrtAtomic32Init(&to->references,1);
    to->symbolFloor=from->symbolFloor;to->trackInputs=1;to->cursorSeed=1;
    to->path=xrtStrDup(from->path);
    if(!to->path || !xrtArrayInit(&to->entries,sizeof(xls_sem_entry)) ||
       !xrtArrayResize(&to->entries,from->entries.Count) || to->entries.Capacity>limit/sizeof(xls_sem_entry) ||
       !cursorMemoCharge(to,to->entries.Capacity*sizeof(xls_sem_entry),limit) ||
       !cursorMemoCopyKey(to,&to->context,&from->context,limit))goto failed;
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
    if(!from->effectsComplete)goto failed;
    if(from->effects.Count){
        if(from->effects.Count>(limit-to->bytes)/sizeof(xstrbuf) ||
           !xrtArrayInit(&to->effects,sizeof(xstrbuf)) || !xrtArrayResize(&to->effects,from->effects.Count) ||
           to->effects.Capacity>(limit-to->bytes)/sizeof(xstrbuf) ||
           !cursorMemoCharge(to,to->effects.Capacity*sizeof(xstrbuf),limit))goto failed;
        for(size_t i=0;i<from->effects.Count;++i){
            if(!(i&63u) && cancelled && cancelled(user))goto failed;
            if(!cursorMemoCopyKey(to,xrtArrayGet(&to->effects,i),xrtArrayConstGet(&from->effects,i),limit))goto failed;
        }
    }
    to->effectsComplete=1;
#endif
    for(size_t i=0;i<from->entries.Count;++i){
        if(!(i&63u) && cancelled && cancelled(user))goto failed;
        if(!cursorMemoCopyEntry(to,xrtArrayGet(&to->entries,i),xrtArrayConstGet(&from->entries,i),limit))goto failed;
    }
    to->raw=xlsRawMemoRetain(from->raw);
    to->readContext=from->readContext;
    xrtAtomic32FetchAdd(&to->readContext->references,1,XMEMORY_RELAXED);
    return to;
failed:xlsFrontendSemMemoDestroy(to);return NULL;
}

const char* xlsFrontendSemIndexedCursorEntry(const xls_sem_memo* memo)
{return memo && memo->indexedCursor ? memo->path : NULL;}
