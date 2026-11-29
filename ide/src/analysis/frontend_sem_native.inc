#define XLS_NATIVE_RETAIN_BYTES (32u*1024u*1024u)
static _Thread_local xls_sem_native_control* xlsActiveNativeControl;
size_t xlsFrontendSemNativeBudget(void)
{return xlsActiveNativeControl ? xlsActiveNativeControl->bytes : XLS_NATIVE_RETAIN_BYTES;}
void xlsFrontendSemNativeBegin(xls_sem_native_control* control,size_t bytes)
{if(control){size_t limit=xlsFrontendSemNativeBudget();*control=(xls_sem_native_control){xlsActiveNativeControl,bytes<limit ? bytes : limit};xlsActiveNativeControl=control;}}
void xlsFrontendSemNativeEnd(xls_sem_native_control* control)
{if(control && xlsActiveNativeControl==control)xlsActiveNativeControl=control->previous;}
static int xlsSemNativeRetain(xls_sem_memo* memo,xls_sem_entry* entry,xls_typed_function* function)
{
    if(entry->native)return entry->native==function;
    size_t known=xlsTypedFunctionKnownBytes(function),limit=xlsFrontendSemNativeBudget();
    const void* owner=xlsTypedFunctionMetadataOwner(function);
    if(!known || !owner || memo->nativeWork.bytes>limit)return 0;
    if(!memo->nativeOwnersReady){
        if(!xrtMapInit(&memo->nativeOwners,sizeof(unsigned char)))return 0;
        memo->nativeOwnersReady=1;
    }
    xbytesview key={(const unsigned char*)&owner,sizeof(owner)};
    if(!xrtMapHas(&memo->nativeOwners,key)){
        unsigned char yes=1;
        if(known>limit-memo->nativeWork.bytes || 128>limit-memo->nativeWork.bytes-known ||
           !xrtMapSet(&memo->nativeOwners,key,&yes))return 0;
        memo->nativeWork.bytes+=known+128;++memo->nativeWork.owners;
    }
    entry->native=xlsTypedFunctionRetain(function);++memo->nativeWork.retained;return 1;
}
void xlsFrontendSemMemoDetachNative(xls_sem_memo* memo,XL6_AstNode* root)
{
    if(!memo || !root || root->childCount!=memo->entries.Count)return;
    for(size_t i=0;i<memo->entries.Count;++i){xls_sem_entry* entry=xrtArrayGet(&memo->entries,i);
        if(entry->nativePlaced && root->children[i]==xlsTypedFunctionRoot(entry->native))root->children[i]=NULL;
    }
}
xls_typed_module* xlsFrontendSemMemoTakeModule(xls_sem_memo* memo,XL6_AstNode* root)
{
    if(!memo || !memo->nativeWork.reused)return xlsTypedModuleTake(root);
    if(!root || root->childCount!=memo->entries.Count)return NULL;
    xls_typed_function** owners=xrtCalloc(root->childCount,sizeof(*owners));if(!owners)return NULL;
    for(size_t i=0;i<root->childCount;++i){const xls_sem_entry* entry=xrtArrayConstGet(&memo->entries,i);if(entry->nativePlaced)owners[i]=entry->native;}
    xls_typed_module* result=xlsTypedModuleTakeBorrowed(root,owners,root->childCount);xrtFree(owners);
    if(result){
        /* The composed module now owns the function references. Release the
         * temporary memo references and their construction charges before
         * allocating the completed memo's retention budget. */
        for(size_t i=0;i<memo->entries.Count;++i){
            xls_sem_entry* entry=xrtArrayGet(&memo->entries,i);
            xlsTypedFunctionRelease(entry->native);entry->native=NULL;
            entry->nativeModelLease=entry->nativePlaced=0;
        }
        xrtMapUnit(&memo->nativeOwners);memo->nativeOwnersReady=0;
        memo->nativeWork.bytes=memo->nativeWork.owners=memo->nativeWork.retained=0;
    }
    return result;
}
static int xlsSemNativeCancelled(void* unused){(void)unused;return xlsFrontendCancelPoll();}
/* One owned reference. An uncached function is leased only from the exact
 * already-owned typed module of this synchronous previous check. It is not
 * retained as another optional cached payload after the new model commits. */
static xls_typed_function* xlsSemNativeAcquire(const xls_sem_memo* memo,size_t slot,int* modelLease)
{
    if(modelLease)*modelLease=0;
    const xls_sem_entry* entry=memo && slot<memo->entries.Count ? xrtArrayConstGet(&memo->entries,slot) : NULL;
    if(!entry || !entry->nativeReadOnly)return NULL;
    if(entry->native)return xlsTypedFunctionRetain(entry->native);
    const xls_raw_scope* scope=xlsRawBodyScopeCurrent();
    const xls_model_source_control* source=scope ? scope->modelSource : NULL;
    if(!modelLease || !scope || !scope->ordinary || !source || source->memo!=memo || !scope->nativeSource ||
       !memo->finalContext || !entry->finalInput || !entry->finalPlanValid)return NULL;
    const XL6_AstNode* root=xlsTypedModuleRoot(scope->nativeSource);
    if(!root || root!=memo->finalizedRoot || root->childCount!=memo->entries.Count || slot>=root->childCount ||
       memo->inputOwner!=xlsTypedModuleIdentity(scope->nativeSource))return NULL;
    xls_typed_function* value=xlsTypedModuleFunction(scope->nativeSource,slot);
    if(!value || xlsTypedFunctionRoot(value)!=root->children[slot] || xlsFrontendCancelPoll()){
        xlsTypedFunctionRelease(value);return NULL;
    }
    *modelLease=1;return value;
}
void xlsFrontendSemMemoBindFunctions(xls_sem_memo* memo,xls_typed_module* module)
{
    if(!memo || !memo->raw || !memo->finalContext || memo->finalizedRoot!=xlsTypedModuleRoot(module))return;
    xlsRawPrefixCapture(memo,xlsTypedModuleRoot(module));
    int candidate=0;
    for(size_t i=0;i<memo->entries.Count && !candidate;++i){const xls_sem_entry* entry=xrtArrayConstGet(&memo->entries,i);
        candidate=entry->unit && entry->unit->proof && entry->finalInput && entry->finalPlanValid;
    }
    size_t limit=xlsFrontendSemNativeBudget(),left=memo->nativeWork.bytes<=limit ? limit-memo->nativeWork.bytes : 0;
    /* Existing owners have already consumed their union cost. Reserve the
     * new forest's ledger before measuring;never certify a prefix that cannot
     * be retained,or charge a shared pool as just its visible live nodes. */
    if(candidate && left>128){
        int measured=xlsTypedModuleMeasureFunctions(module,left-128,xlsSemNativeCancelled,NULL);
        /* A borrowed forest is already owned by the current typed module.
         * Charge newly produced functions first, then use spare capacity for
         * earlier forests. Each forest still receives its full union charge. */
        for(int borrowed=0;borrowed<=1 && !xlsFrontendCancelPoll();++borrowed){
            if(!borrowed && !measured)continue;
            for(size_t i=0;i<memo->entries.Count;++i){xls_sem_entry* entry=xrtArrayGet(&memo->entries,i);
                if((i&63u)==0 && xlsFrontendCancelPoll())break;
                if(entry->native || !entry->unit || !entry->unit->proof || !entry->finalInput || !entry->finalPlanValid ||
                   i>=memo->raw->entries.Count || !*(xls_raw_fact* const*)xrtArrayConstGet(&memo->raw->entries,i) ||
                   xlsTypedModuleBorrowsFunction(module,i)!=borrowed)continue;
                xls_typed_function* function=xlsTypedModuleFunction(module,i);
                if(function){
                    if(xlsTypedFunctionKnownBytes(function)){
                        if(entry->nativeReadOnly && !xlsFrontendCancelPoll())xlsSemNativeRetain(memo,entry,function);
                        else ++memo->nativeWork.readonlyDeclined;
                    }
                    xlsTypedFunctionRelease(function);
                }
            }
        }
    }
    xrtMapUnit(&memo->nativeOwners);memo->nativeOwnersReady=0;
}
xls_sem_native_work xlsFrontendSemMemoNativeWork(const xls_sem_memo* memo)
{return memo ? memo->nativeWork : (xls_sem_native_work){0};}
