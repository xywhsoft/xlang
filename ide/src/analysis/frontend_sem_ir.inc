/* Current-cohort only. Compare final typed outputs against the independently
 * owned pre-finalization facts,after all original native passes have run.
 * Receipts are exact local deltas,not hashes,AST ownership or freshness. */
#include "analysis/frontend_ir_shift.h"
struct xls_sem_ir_receipt {
    xatomic32 references;
    xstrbuf data;
    xls_typed_input_identity* identity;
    size_t bytes,nodes,types;
};
typedef struct xls_sem_ir_scope {
    struct xls_sem_ir_scope* previous;
    const XL6_AstNode* root;
    size_t bytes;
} xls_sem_ir_scope;
static _Thread_local xls_sem_ir_scope* xlsSemIrFinalScope;
static xls_sem_ir_receipt* xlsSemIrReceiptRetain(xls_sem_ir_receipt* receipt)
{if(receipt)xrtAtomic32FetchAdd(&receipt->references,1,XMEMORY_RELAXED);return receipt;}
static void xlsSemIrReceiptRelease(xls_sem_ir_receipt* receipt)
{
    if(!receipt || xrtAtomic32FetchSub(&receipt->references,1,XMEMORY_ACQ_REL)!=1)return;
    xrtStrBufFree(&receipt->data);xlsTypedInputIdentityRelease(receipt->identity);xrtFree(receipt);
}
typedef struct xls_sem_ir_writer {
    const xls_sem_ir_receipt* old;
    xstrbuf data;
    size_t at,limit,nodes,types,visits;
    int changed;
    int cOwnedWrites;
} xls_sem_ir_writer;
static int xlsSemIrMaterialize(xls_sem_ir_writer* writer)
{
    if(writer->changed)return 1;
    writer->changed=1;
    if(writer->at && (!writer->old || writer->at>writer->old->data.Size ||
       !xlsSemKeyBytes(&writer->data,writer->old->data.Data,writer->at)))return 0;
    return writer->data.Capacity<=writer->limit;
}
static int xlsSemIrWrite(xls_sem_ir_writer* writer,const void* data,size_t size)
{
    if(writer->at>writer->limit || size>writer->limit-writer->at)return 0;
    if(!writer->changed && writer->old && writer->at<=writer->old->data.Size &&
       size<=writer->old->data.Size-writer->at &&
       (!size || !memcmp(writer->old->data.Data+writer->at,data,size))){
        writer->at+=size;return 1;
    }
    if(!xlsSemIrMaterialize(writer) || !xlsSemKeyBytes(&writer->data,data,size) ||
       writer->data.Capacity>writer->limit)return 0;
    writer->at+=size;return 1;
}
/* Field order is private,process-local and padding-free. ABI is the sole64-bit
 * scalar;32-bit bit patterns exactly retain signed enum/package values too. */
#define XLS_SEM_IR_FIELDS 18u
#define XLS_SEM_IR_U32(field) _Static_assert(sizeof(((XL6_AstNode*)0)->field)<=sizeof(uint32_t),"audit final scalar width: " #field)
XLS_SEM_IR_U32(flags);XLS_SEM_IR_U32(semanticTypeId);
XLS_SEM_IR_U32(semanticSymbolId);XLS_SEM_IR_U32(semanticDeclaredSymbolId);
XLS_SEM_IR_U32(semanticTargetSymbolId);XLS_SEM_IR_U32(semanticCompoundOperatorSymbolId);
XLS_SEM_IR_U32(semanticCallKind);XLS_SEM_IR_U32(semanticLvalueKind);
XLS_SEM_IR_U32(semanticOwnership);XLS_SEM_IR_U32(semanticExitKind);
XLS_SEM_IR_U32(semanticScopeDepth);XLS_SEM_IR_U32(semanticTargetScopeDepth);
XLS_SEM_IR_U32(semanticRegionId);XLS_SEM_IR_U32(semanticTargetRegionId);
XLS_SEM_IR_U32(semanticReceiverSymbolId);XLS_SEM_IR_U32(compiledPackageError);
XLS_SEM_IR_U32(compiledPackageRoot);
#undef XLS_SEM_IR_U32
_Static_assert(sizeof(((XL6_AstNode*)0)->semanticTypeAbiId)==sizeof(uint64_t),"audit final ABI width");
static void xlsSemIrNodeFields(const XL6_AstNode* n,uint64_t out[XLS_SEM_IR_FIELDS])
{
    uint64_t fields[]={(uint32_t)n->flags,n->semanticTypeId,n->semanticTypeAbiId,
        n->semanticSymbolId,n->semanticDeclaredSymbolId,n->semanticTargetSymbolId,
        n->semanticCompoundOperatorSymbolId,(uint32_t)n->semanticCallKind,
        (uint32_t)n->semanticLvalueKind,(uint32_t)n->semanticOwnership,
        (uint32_t)n->semanticExitKind,n->semanticScopeDepth,n->semanticTargetScopeDepth,
        n->semanticRegionId,n->semanticTargetRegionId,n->semanticReceiverSymbolId,
        n->compiledPackageError,(uint32_t)n->compiledPackageRoot};
    _Static_assert(sizeof(fields)/sizeof(*fields)==XLS_SEM_IR_FIELDS,"audit final typed-output fields");
    memcpy(out,fields,sizeof(fields));
}
static void xlsSemIrFactFields(const xls_sem_fact* f,uint64_t out[XLS_SEM_IR_FIELDS])
{
    uint64_t fields[]={(uint32_t)f->flags,f->type,f->abi,f->symbol,f->declared,
        f->target,f->compound,(uint32_t)f->call,(uint32_t)f->lvalue,
        (uint32_t)f->ownership,(uint32_t)f->exit,f->scope,f->targetScope,
        f->region,f->targetRegion,f->receiver,f->packageError,(uint32_t)f->packageRoot};
    memcpy(out,fields,sizeof(fields));
}
static int xlsSemIrRecord(xls_sem_ir_writer* writer,const XL6_AstNode* node,
    const uint64_t* before,const char* previousLink)
{
    if((++writer->visits&63u)==0 && xlsFrontendCancelPoll())return 0;
    if(node->source && node->source->completionQuery)return 0;
    uint64_t current[XLS_SEM_IR_FIELDS];xlsSemIrNodeFields(node,current);
    unsigned char packed[4+8+4*(XLS_SEM_IR_FIELDS-1)];uint32_t mask=0;size_t used=4;
    for(size_t i=0;i<XLS_SEM_IR_FIELDS;++i)if(current[i]!=before[i]){
        mask|=UINT32_C(1)<<i;
        if(i==2){memcpy(packed+used,&current[i],8);used+=8;}
        else{uint32_t value=(uint32_t)current[i];memcpy(packed+used,&value,4);used+=4;}
    }
    const char* link=node->compiledPackageLink;
    int sameLink=link==previousLink || (link && previousLink && !strcmp(link,previousLink));
    if(!sameLink)mask|=UINT32_C(1)<<XLS_SEM_IR_FIELDS;
    memcpy(packed,&mask,sizeof(mask));
    if(!xlsSemIrWrite(writer,packed,used))return 0;
    if(!sameLink){
        size_t size=link ? strlen(link) : 0;if(size>UINT32_MAX)return 0;
        uint32_t header[2]={link!=NULL,(uint32_t)size};
        if(!xlsSemIrWrite(writer,header,sizeof(header)) ||
           (size && !xlsSemIrWrite(writer,link,size)))return 0;
    }
    return 1;
}
static int xlsSemIrTypes(xls_sem_ir_writer* writer,const XL6_AstNode* node,
    const XL6_AstNode* before,size_t depth)
{
    if(!node || !before)return node==before;
    if(depth>512 || node->kind!=before->kind || node->childCount!=before->childCount ||
       (node->childCount && (!node->children || !before->children)) ||
       (before->source && before->source->completionQuery))return 0;
    uint64_t fields[XLS_SEM_IR_FIELDS];xlsSemIrNodeFields(before,fields);
    if(!xlsSemIrRecord(writer,node,fields,before->compiledPackageLink))return 0;
    ++writer->types;
    if(!xlsSemIrTypes(writer,node->inferredType,before->inferredType,depth+1) ||
       !xlsSemIrTypes(writer,node->semanticDeclaredType,before->semanticDeclaredType,depth+1))return 0;
    for(size_t i=0;i<node->childCount;++i)
        if(!xlsSemIrTypes(writer,node->children[i],before->children[i],depth+1))return 0;
    return 1;
}
static int xlsSemIrNodes(xls_sem_ir_writer* writer,const XL6_AstNode* node,
    const xls_sem_unit* unit,size_t depth)
{
    if(!node)return 1;
    if(depth>512 || writer->nodes>=unit->facts.Count || (node->childCount && !node->children))return 0;
    /* The C-owned validator walks only structural children. Its extern and
     * marker writes have the same conservative exclusion as native borrowing. */
    if(!writer->cOwnedWrites && (node->kind==XL6_AST_EXTERN_FUNC || node->kind==XL6_AST_NATIVE_EXTERN_FUNC ||
       node->kind==XL6_AST_NATIVE_EXTERN_SPECIAL || xl6COwnedBaseName(node->text)))writer->cOwnedWrites=1;
    const xls_sem_fact* fact=xrtArrayConstGet(&unit->facts,writer->nodes++);
    uint64_t fields[XLS_SEM_IR_FIELDS];xlsSemIrFactFields(fact,fields);
    if(!xlsSemIrRecord(writer,node,fields,fact->packageLink) ||
       !xlsSemIrTypes(writer,node->inferredType,fact->inferred,depth+1) ||
       !xlsSemIrTypes(writer,node->semanticDeclaredType,fact->declaredType,depth+1))return 0;
    for(size_t i=0;i<node->childCount;++i)
        if(!xlsSemIrNodes(writer,node->children[i],unit,depth+1))return 0;
    return 1;
}
static xls_sem_ir_receipt* xlsSemIrReceipt(const XL6_AstNode* node,
    const xls_sem_unit* unit,const xls_sem_ir_receipt* old,size_t budget,int* readOnly)
{
    if(!unit || unit->cursor.path || !unit->facts.Count ||
       budget<=sizeof(xls_sem_ir_receipt) || xlsFrontendCancelObserved())return NULL;
    size_t limit=budget-sizeof(xls_sem_ir_receipt);
    if(limit>XLS_SEM_KEY_BYTES)limit=XLS_SEM_KEY_BYTES;
    xls_sem_ir_writer writer={.old=old,.limit=limit};
    xls_sem_ir_receipt* result=NULL;
    if(!xlsSemIrNodes(&writer,node,unit,0) || writer.nodes!=unit->facts.Count ||
       xlsFrontendCancelObserved())goto done;
    if(old && !writer.changed && writer.at==old->data.Size && writer.nodes==old->nodes &&
       writer.types==old->types && old->bytes<=budget){
        result=xlsSemIrReceiptRetain((xls_sem_ir_receipt*)old);goto done;
    }
    if(!xlsSemIrMaterialize(&writer))goto done;
    result=xrtCalloc(1,sizeof(*result));if(!result)goto done;
    xrtAtomic32Init(&result->references,1);
    result->identity=xlsTypedInputIdentityCreate();
    if(!result->identity){xlsSemIrReceiptRelease(result);result=NULL;goto done;}
    size_t fixed=sizeof(*result)+xlsTypedInputIdentityOwnedBytes(result->identity);
    if(fixed>budget || writer.data.Capacity>budget-fixed){xlsSemIrReceiptRelease(result);result=NULL;goto done;}
    result->data=writer.data;writer.data=(xstrbuf){0};
    result->bytes=fixed+result->data.Capacity;result->nodes=writer.nodes;result->types=writer.types;
done:
    if(result)*readOnly=!writer.cOwnedWrites;
    xrtStrBufFree(&writer.data);return result;
}
static void xlsSemIrFinalizeMemo(xls_sem_memo* memo,const XL6_AstNode* root,
    const xls_sem_memo* previous,size_t budget)
{
    if(!budget || !root || root->childCount!=memo->entries.Count ||
       (root->childCount && !root->children))return;
    if(budget>XLS_SEM_MEMO_BYTES)budget=XLS_SEM_MEMO_BYTES;
    size_t retained=0;
    for(size_t i=0;i<memo->entries.Count;++i){
        xls_sem_entry* entry=xrtArrayGet(&memo->entries,i);
        if(!entry->unit || !xlsSemFunction(root->children[i]))continue;
        if(xlsFrontendCancelPoll())return;
        const xls_sem_entry* old=previous ? xrtArrayConstGet(&previous->entries,i) : NULL;
        const xls_sem_ir_receipt* before=old && old->unit==entry->unit ? old->finalInput : NULL;
        size_t left=memo->bytes<=XLS_SEM_MEMO_BYTES ? XLS_SEM_MEMO_BYTES-memo->bytes : 0;
        if(left>budget-retained)left=budget-retained;
        if(entry->nativePlaced && before && before->bytes<=left && root->children[i]==xlsTypedFunctionRoot(entry->native)){
            entry->finalInput=xlsSemIrReceiptRetain((xls_sem_ir_receipt*)before);
            entry->nativeReadOnly=old->nativeReadOnly;
        }else entry->finalInput=xlsSemIrReceipt(root->children[i],entry->unit,before,left,&entry->nativeReadOnly);
        if(entry->finalInput){memo->bytes+=entry->finalInput->bytes;retained+=entry->finalInput->bytes;}
    }
    if(!xlsFrontendCancelObserved())memo->finalizedRoot=root;
}
int xlsFrontendSemMemoBindIrInput(xls_sem_memo* memo,const xls_typed_module* input)
{
    xls_typed_input_identity* owner=xlsTypedModuleIdentity(input);
    if(!memo || !owner || !memo->finalizedRoot || memo->finalizedRoot!=xlsTypedModuleRoot(input))return 0;
    if(memo->inputOwner)return memo->inputOwner==owner;
    memo->inputOwner=xlsTypedInputIdentityRetain(owner);return 1;
}
static const xls_sem_entry* xlsSemIndexEntry(const xls_sem_memo* memo,const XL6_AstNode* root,size_t slot)
{
    if(!memo || !root || !root->children || !memo->trackInputs || memo->finalizedRoot!=root || !memo->finalContext ||
       slot>=root->childCount || slot>=memo->entries.Count || !xlsSemFunction(root->children[slot]))return NULL;
    const xls_sem_entry* entry=xrtArrayConstGet(&memo->entries,slot);
    if(!entry->unit || entry->unit->cursor.path || !entry->finalInput ||
       entry->finalInput->nodes!=entry->unit->facts.Count)return NULL;
    return entry;
}
static const xls_sem_entry* xlsSemIndexPeer(const xls_sem_memo* memo,const XL6_AstNode* root,
    const xls_sem_memo* previous,const XL6_AstNode* previousRoot,size_t slot)
{
    if(!previous || !previousRoot || previous->finalContext!=memo->finalContext ||
       previous->entries.Count!=memo->entries.Count || previousRoot->childCount!=root->childCount)return NULL;
    return xlsSemIndexEntry(previous,previousRoot,slot);
}
int xlsFrontendSemMemoIndexEquivalent(const xls_sem_memo* memo,const XL6_AstNode* root,
    const xls_sem_memo* previous,const XL6_AstNode* previousRoot,size_t slot,size_t* count)
{
    if(count)*count=0;
    if(!count || (!previous && previousRoot))return 0;
    const xls_sem_entry* entry=xlsSemIndexEntry(memo,root,slot);
    if(!entry)return 0;
    if(previous){
        const xls_sem_entry* old=xlsSemIndexPeer(memo,root,previous,previousRoot,slot);
        if(!old || !entry->finalCandidate || !entry->finalReplayed ||
           entry->unit!=old->unit || entry->finalInput!=old->finalInput || entry->start!=old->start ||
           entry->end!=old->end || entry->typeStart!=old->typeStart || entry->typeEnd!=old->typeEnd)return 0;
    }
    *count=entry->unit->facts.Count;return *count!=0;
}
int xlsFrontendSemMemoIndexShifted(const xls_sem_memo* memo,const XL6_AstNode* root,
    const xls_sem_memo* previous,const XL6_AstNode* previousRoot,size_t slot)
{
    const xls_sem_entry* entry=xlsSemIndexEntry(memo,root,slot);
    if(!entry || !entry->finalCandidate)return 0;
    const xls_sem_entry* old=xlsSemIndexPeer(memo,root,previous,previousRoot,slot);
    if(!old || entry->unit!=old->unit || !entry->unit->symbols.local || entry->start==old->start ||
       entry->typeStart!=old->typeStart || entry->typeEnd!=old->typeEnd)return 0;
    const xls_sem_symbol_span* span=&entry->unit->symbols;
    XL6_SymbolId oldEnd,currentEnd;
    return old->start>=span->floor && entry->start>=span->floor &&
        xlsSemSymbolsLimit(span,old->start,&oldEnd) && oldEnd==old->end &&
        xlsSemSymbolsLimit(span,entry->start,&currentEnd) && currentEnd==entry->end;
}
xls_typed_input_identity* xlsFrontendSemMemoIrIdentity(
    const xls_sem_memo* memo,const xls_typed_module* input,size_t index)
{
    if(!memo || !memo->inputOwner || memo->inputOwner!=xlsTypedModuleIdentity(input) ||
       memo->finalizedRoot!=xlsTypedModuleRoot(input))return NULL;
    const xls_sem_entry* entry=xrtArrayConstGet(&memo->entries,index);
    return entry && entry->finalInput ? entry->finalInput->identity : NULL;
}

/* Compare two already recorded deltas against their common immutable facts.
 * A changed link or unsupported mask falls back to full key construction.
 * Neither side needs to be at the original allocation origin. */
_Static_assert(XLS_SEM_IR_FIELDS==18,"audit shifted receipt fields and ABI width");
typedef struct xls_ir_shift_rows {
    const unsigned char* next;
    size_t left;
} xls_ir_shift_rows;
static int xlsIrShiftRow(xls_ir_shift_rows* rows,uint32_t* mask,const unsigned char** values,size_t* size)
{
    if(rows->left<4)return 0;
    memcpy(mask,rows->next,4);
    if(*mask>>XLS_SEM_IR_FIELDS)return 0;
    uint32_t bits=*mask;
    size_t bytes=(bits&4u) ? 4 : 0; /* ABI occupies two words. */
    while(bits){bits&=bits-1;bytes+=4;}
    if(bytes>rows->left-4)return 0;
    *values=rows->next+4;*size=bytes;
    rows->next+=4+bytes;rows->left-=4+bytes;
    return 1;
}
static int xlsIrShiftTypes(const XL6_AstNode* node,xls_ir_shift_rows* a,xls_ir_shift_rows* b,
    size_t depth,size_t* types)
{
    if(!node)return 1;
    if(depth>512 || !*types || (node->childCount && !node->children) ||
       ((*types&63u)==0 && xlsFrontendCancelPoll()))return 0;
    --*types;
    uint32_t ma,mb;const unsigned char *va,*vb;size_t na,nb;
    if(!xlsIrShiftRow(a,&ma,&va,&na) || !xlsIrShiftRow(b,&mb,&vb,&nb) ||
       ma!=mb || na!=nb || (na && memcmp(va,vb,na)))return 0;
    if(!xlsIrShiftTypes(node->inferredType,a,b,depth+1,types) ||
       !xlsIrShiftTypes(node->semanticDeclaredType,a,b,depth+1,types))return 0;
    for(size_t i=0;i<node->childCount;++i)
        if(!xlsIrShiftTypes(node->children[i],a,b,depth+1,types))return 0;
    return 1;
}
static int xlsIrShiftLexical(const xls_sem_fact* fact,const xls_sem_symbol_span* span,
    XL6_SymbolId previous,XL6_SymbolId start,xls_ir_shift_rows* a,xls_ir_shift_rows* b)
{
    uint32_t ma,mb;const unsigned char *va,*vb;size_t na,nb;
    if(!xlsIrShiftRow(a,&ma,&va,&na) || !xlsIrShiftRow(b,&mb,&vb,&nb))return 0;
    /* Only these five lexical symbol fields may differ. A field omitted
     * from a delta still carries its original value, not necessarily zero. */
    const uint32_t symbols=(15u<<3)|(1u<<15);
    if((ma^mb)&~symbols)return 0;
    if(!((ma|mb)&symbols)){
        return fact->symbol<span->floor && fact->declared<span->floor && fact->target<span->floor &&
            fact->compound<span->floor && fact->receiver<span->floor && na==nb && (!na || !memcmp(va,vb,na));
    }
    uint64_t fields[XLS_SEM_IR_FIELDS];xlsSemIrFactFields(fact,fields);
    for(unsigned i=0;i<XLS_SEM_IR_FIELDS;++i){
        uint32_t bit=1u<<i;
        if(symbols&bit){
            XL6_SymbolId oldId=(XL6_SymbolId)fields[i],newId=oldId;
            if(!xlsSemSymbolsBind(span,previous,1,&oldId) || !xlsSemSymbolsBind(span,start,1,&newId))return 0;
            if(ma&bit){if(memcmp(va,&oldId,4))return 0;va+=4;}
            else if(oldId!=fields[i])return 0;
            if(mb&bit){if(memcmp(vb,&newId,4))return 0;vb+=4;}
            else if(newId!=fields[i])return 0;
        }else if(ma&bit){
            size_t bytes=i==2 ? 8 : 4;
            if(memcmp(va,vb,bytes))return 0;
            va+=bytes;vb+=bytes;
        }
    }
    return 1;
}
static int xlsIrShiftDeltas(const xls_sem_unit* unit,const xls_sem_ir_receipt* old,
    const xls_sem_ir_receipt* current,XL6_SymbolId previous,XL6_SymbolId start)
{
    if(old->types!=current->types || old->nodes!=unit->facts.Count ||
       current->nodes!=old->nodes || !old->data.Data || !current->data.Data)return 0;
    xls_ir_shift_rows a={(const unsigned char*)old->data.Data,old->data.Size};
    xls_ir_shift_rows b={(const unsigned char*)current->data.Data,current->data.Size};
    size_t types=old->types;
    for(size_t i=0;i<unit->facts.Count;++i){
        if((i&63u)==0 && xlsFrontendCancelPoll())return 0;
        const xls_sem_fact* f=xrtArrayConstGet(&unit->facts,i);
        if(!xlsIrShiftLexical(f,&unit->symbols,previous,start,&a,&b) ||
           !xlsIrShiftTypes(f->inferred,&a,&b,0,&types) ||
           !xlsIrShiftTypes(f->declaredType,&a,&b,0,&types))return 0;
    }
    return !types && !a.left && !b.left;
}
static int xlsIrShiftOrder(const xarray* old,const xls_lexical_symbols* current,
    XL6_SymbolId previous,XL6_SymbolId start,size_t count)
{
    /* Sorted IDs must cover the entire allocation span exactly once. Each
     * ID must map to the same declaration slot, even for non-monotonic
     * lexical order. The caller already checked both allocation endpoints. */
    if(!count || !current->ready || old->Count!=count || current->order.Count!=count ||
       current->sorted.Count!=count)return 0;
    for(size_t i=0;i<count;++i){
        if((i&63u)==0 && xlsFrontendCancelPoll())return 0;
        const xls_lexical_symbol* row=xrtArrayConstGet(&current->sorted,i);
        if(row->symbol!=start+i || !row->slot || row->slot>count)return 0;
        const xls_lexical_symbol* a=xrtArrayConstGet(old,row->slot-1);
        const xls_lexical_symbol* b=xrtArrayConstGet(&current->order,row->slot-1);
        if(a->slot!=row->slot || b->slot!=row->slot || a->symbol!=previous+i || b->symbol!=row->symbol)return 0;
    }
    return 1;
}
int xlsFrontendSemIrShiftMatches(const xls_sem_memo* memo,const xls_typed_module* input,size_t slot,
    const xls_typed_input_identity* previous,const xarray* priorOrder,const xls_lexical_symbols* current)
{
    const xls_raw_scope* raw=xlsRawBodyScopeCurrent();
    if(!raw || !raw->ordinary || !raw->nativeSource || !raw->baseline || !previous ||
       !xlsFrontendSemMemoIrIdentity(memo,input,slot) ||
       previous!=xlsFrontendSemMemoIrIdentity(raw->baseline,raw->nativeSource,slot) ||
       !xlsFrontendSemMemoIndexShifted(memo,xlsTypedModuleRoot(input),raw->baseline,
           xlsTypedModuleRoot(raw->nativeSource),slot))return 0;
    const xls_sem_memo* baseline=raw->baseline;
    const xls_sem_entry* old=xrtArrayConstGet(&baseline->entries,slot);
    const xls_sem_entry* entry=xrtArrayConstGet(&memo->entries,slot);
    return current->root==memo->finalizedRoot->children[slot] &&
        xlsIrShiftOrder(priorOrder,current,old->start,entry->start,entry->end-entry->start) &&
        xlsIrShiftDeltas(entry->unit,old->finalInput,entry->finalInput,old->start,entry->start);
}
