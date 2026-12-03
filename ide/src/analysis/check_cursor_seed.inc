struct xls_cursor_seed {
    xatomic32 references;
    xls_input_batch* batch;
    xls_sem_memo* memo;
    xls_typed_input_identity* identity;
    xls_input_topology* topology;
    XL6_SourceReport report;
    XL6_SourceOverlay overlay;
    char* path;
    int indexed;
};

static int seedCharge(size_t* bytes,size_t amount,size_t limit)
{if(*bytes>limit || amount>limit-*bytes)return 0;*bytes+=amount;return 1;}

xls_cursor_seed* xlsCursorSeedRetain(xls_cursor_seed* seed)
{if(seed)xrtAtomic32FetchAdd(&seed->references,1,XMEMORY_RELAXED);return seed;}

void xlsCursorSeedRelease(xls_cursor_seed* seed)
{
    if(!seed || xrtAtomic32FetchSub(&seed->references,1,XMEMORY_ACQ_REL)!=1)return;
    xlsFrontendOverlayClear(&seed->overlay,seed->batch);
    xlsInputTopologyDestroy(seed->topology);
    xl6SourceReportFree(&seed->report);
    xlsInputBatchDestroy(seed->batch);
    xlsFrontendSemMemoDestroy(seed->memo);
    xlsTypedInputIdentityRelease(seed->identity);
    xrtFree(seed->path);xrtFree(seed);
}

uint64_t xlsCursorSeedEditor(const xls_cursor_seed* seed)
{return seed ? xlsInputBatchNewestEditor(seed->batch) : 0;}

int xlsCursorSeedSameCheck(const xls_cursor_seed* seed,const xls_semantic_check* check)
{
    return seed && check && seed->identity && seed->identity==xlsTypedModuleIdentity(check->typedModule) &&
        seed->batch==check->inputOwner;
}

xls_cursor_seed* xlsCursorSeedCreate(const xls_semantic_check* check,size_t limit,
    int (*cancelled)(void*),void* user)
{
    if(limit>XLS_CURSOR_SEED_BYTES)limit=XLS_CURSOR_SEED_BYTES;
    size_t bytes=sizeof(xls_cursor_seed);
    XL6_SourceReport source={0};
    if(!check || !check->inputOwner || !check->path || !check->memo || stopped(cancelled,user) ||
       !xlsFrontendSemRawMemoBytes(check->memo) || !xlsFrontendCheckFunctionInputs(check,&source) ||
       !seedCharge(&bytes,xlsInputBatchStorageBytes(check->inputOwner),limit) ||
       !seedCharge(&bytes,strlen(check->path)+1,limit))return NULL;
    xls_typed_input_identity* identity=xlsTypedModuleIdentity(check->typedModule);
    if(!seedCharge(&bytes,xlsTypedInputIdentityOwnedBytes(identity),limit))return NULL;
    xls_cursor_seed* seed=xrtCalloc(1,sizeof(*seed));
    if(!seed)return NULL;
    xrtAtomic32Init(&seed->references,1);
    seed->batch=xlsInputBatchRetain(check->inputOwner);
    seed->identity=xlsTypedInputIdentityRetain(identity);
    seed->indexed=check->captureIndex;
    seed->path=xrtStrDup(check->path);
    if(!seed->path || !xlsInputReportCopy(&source,&seed->report,1,&bytes,limit,cancelled,user) ||
       xlsFrontendOverlayBorrow(&seed->overlay,seed->batch,cancelled,user)!=1)goto failed;
    for(size_t i=0;i<seed->overlay.count;++i)
        if(!seedCharge(&bytes,strlen(seed->overlay.items[i].path)+1,limit))goto failed;
    if(check->topology){
        seed->topology=xlsInputTopologyClone(check->topology,limit-bytes,cancelled,user);
        if(!seed->topology || !seedCharge(&bytes,xlsInputTopologyInfo(seed->topology).bytes,limit))goto failed;
    }
    seed->memo=xlsFrontendSemMemoForCursor(check->memo,limit-bytes,cancelled,user);
    if(!seed->memo || stopped(cancelled,user) || invalid(check))goto failed;
    return seed;
failed:xlsCursorSeedRelease(seed);return NULL;
}

int xlsCursorSeedView(const xls_cursor_seed* seed,const xls_context* context,const char* entry,
    const XL6_SourceOverlay* overlay,const xls_input_batch* batch,xls_cursor_seed_view* view,
    int (*cancelled)(void*),void* user)
{
    if(!seed || !batch || !view || !entry || strcmp(xlsInputBatchEntry(seed->batch),entry) ||
       !xlsFrontendContextsEqual(context,xlsInputBatchContext(seed->batch)) ||
       !xlsInputTopologyOverlayCompatible(seed->topology,&seed->overlay,overlay))return 0;
    size_t i=0;
    for(const xls_analysis_document* next;(next=xlsInputBatchAt(batch,i));++i){
        const xls_analysis_document* old=xlsInputBatchFind(seed->batch,next->key);
        if(!old || next->identity!=old->identity || strcmp(next->path,old->path))return 0;
    }
    if(xlsInputBatchAt(seed->batch,i))return 0;
    /* Source validation only mutates status on this local report descriptor. */
    XL6_SourceReport report=seed->report;
    if(xlsFrontendValidateReport(&report,cancelled,user)<=0){xrtFree(report.errorPath);return 0;}
    *view=(xls_cursor_seed_view){seed->memo,seed->path,seed->indexed,report,{&seed->overlay,seed->batch}};
    return 1;
}
