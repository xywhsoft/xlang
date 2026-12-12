/* Immutable finalized typed-module assets. Exact positions may retain a
 * certified node arena. Position changes keep independent nodes and the
 * established verification path. Neither asset retains the previous result. */
#define XLS_IR_PERSISTENT_BYTES (32u*1024u*1024u)
#include "analysis/typed_module_internal.h"
typedef struct xls_ir_persistent_segment {
    xstrbuf key;
    xls_typed_input_identity* functionOwner;
    size_t functionSlot;
    size_t positionCount;
    int positionDelta;
} xls_ir_persistent_segment;
typedef struct xls_ir_persistent_keys {xarray segments;size_t size,bytes;} xls_ir_persistent_keys;
typedef struct xls_ir_persistent_match {
    const xls_ir_persistent_keys* previous;
    size_t equalSegments;
    xstrbuf firstDifference;
} xls_ir_persistent_match;
static void xlsIrPersistentKeysFree(xls_ir_persistent_keys* keys)
{
    for(size_t i=0;i<keys->segments.Count;++i){
        xls_ir_persistent_segment* segment=xrtArrayGet(&keys->segments,i);
        xrtStrBufFree(&segment->key);
        xlsTypedInputIdentityRelease(segment->functionOwner);
    }
    xrtArrayUnit(&keys->segments);*keys=(xls_ir_persistent_keys){0};
}
static int xlsIrPersistentKeyEncode(xstrbuf* segment,const XL6_AstNode* root,
    const XL6_AstNode* envelope,size_t slot,size_t limit)
{
    return !xlsFrontendCancelPoint(XLS_CANCEL_IR_PHASE,1) &&
        xlsFrontendIrAstKey(segment,slot ? root->children[slot-1] : envelope,XLS_IR_KEY_EXACT) &&
        (slot || xlsIrMemoNumber(segment,root->childCount,limit)) && segment->Capacity<=limit;
}
static int xlsIrPersistentSameFunction(const xls_ir_persistent_segment* cached,
    const xls_typed_module* input,size_t index)
{
    if(!input || !cached->functionOwner)return 0;
    size_t slot;
    xls_typed_input_identity* owner=xlsTypedModuleFunctionIdentity(input,index,&slot);
    return owner==cached->functionOwner && slot==cached->functionSlot;
}
static xls_ir_persistent_match xlsIrPersistentKeysMatch(const xls_ir_persistent_keys* previous,
    const XL6_AstNode* root,const xls_typed_module* input,size_t limit)
{
    xls_ir_persistent_match match={0};
    if(!previous->segments.Count || previous->segments.Count-1!=root->childCount ||
       (root->childCount && !root->children))return match;
    XL6_AstNode envelope=*root;envelope.children=NULL;envelope.childCount=envelope.childCapacity=0;
    xstrbuf scratch={0};
    for(size_t i=0;i<previous->segments.Count;++i){
        const xls_ir_persistent_segment* cached=xrtArrayConstGet(&previous->segments,i);
        if(i && xlsIrPersistentSameFunction(cached,input,i-1)){
            if(!xlsFrontendCancelPoint(XLS_CANCEL_IR_PHASE,1))continue;
            xrtStrBufFree(&scratch);return (xls_ir_persistent_match){0};
        }
        if(!xlsIrPersistentKeyEncode(&scratch,root,&envelope,i,limit)){
            xrtStrBufFree(&scratch);return (xls_ir_persistent_match){0};
        }
        if(!xlsIrMemoEqual(&scratch,&cached->key))
            return (xls_ir_persistent_match){.previous=previous,.equalSegments=i,.firstDifference=scratch};
        scratch.Size=0;scratch.Data[0]=0;
    }
    xrtStrBufFree(&scratch);
    return (xls_ir_persistent_match){.previous=previous,.equalSegments=previous->segments.Count};
}
static int xlsIrPersistentKeysBuild(xls_ir_persistent_keys* keys,const XL6_AstNode* root,size_t limit,
    xls_ir_persistent_match* match)
{
    if(!root || root->childCount==SIZE_MAX || (root->childCount && !root->children) ||
       root->childCount+1>limit/sizeof(xls_ir_persistent_segment) ||
       !xrtArrayInit(&keys->segments,sizeof(xls_ir_persistent_segment)) ||
       !xrtArrayResize(&keys->segments,root->childCount+1) ||
       keys->segments.Capacity>limit/sizeof(xls_ir_persistent_segment))return 0;
    keys->bytes=keys->segments.Capacity*sizeof(xls_ir_persistent_segment);
    /* The matching prefix is byte-identical to the previous keys. Copy it
     * into the new owner and adopt the private encoding of the changed slot. */
    int hasDifference=match && match->firstDifference.Size;
    if(hasDifference){
        xls_ir_persistent_segment* segment=xrtArrayGet(&keys->segments,match->equalSegments);
        if(match->firstDifference.Capacity>limit-keys->bytes)return 0;
        segment->key=match->firstDifference;match->firstDifference=(xstrbuf){0};
        keys->bytes+=segment->key.Capacity;keys->size+=segment->key.Size;
    }
    XL6_AstNode envelope=*root;envelope.children=NULL;envelope.childCount=envelope.childCapacity=0;
    for(size_t i=0;i<keys->segments.Count;++i){
        if(hasDifference && i==match->equalSegments)continue;
        xls_ir_persistent_segment* segment=xrtArrayGet(&keys->segments,i);
        if(match && i<match->equalSegments){
            const xls_ir_persistent_segment* prefix=xrtArrayConstGet(&match->previous->segments,i);
            if(xlsFrontendCancelPoint(XLS_CANCEL_IR_PHASE,1) ||
               !xlsIrMemoData(&segment->key,prefix->key.Data,prefix->key.Size,limit-keys->bytes))return 0;
        }else if(!xlsIrPersistentKeyEncode(&segment->key,root,&envelope,i,limit-keys->bytes))return 0;
        keys->bytes+=segment->key.Capacity;keys->size+=segment->key.Size;
    }
    return 1;
}
static size_t xlsIrPersistentBindKeys(xls_ir_persistent_keys* keys,const xls_typed_module* input,size_t available)
{
    if(!input)return 0;
    size_t charged=0;
    /* Retain only the immutable-tree tokens, within the existing key budget. */
    for(size_t i=1;i<keys->segments.Count;++i){
        size_t slot;
        xls_typed_input_identity* owner=xlsTypedModuleFunctionIdentity(input,i-1,&slot);
        if(!owner)continue;
        size_t bytes=xlsTypedInputIdentityOwnedBytes(owner);
        if(bytes>available-charged)break;
        xls_ir_persistent_segment* segment=xrtArrayGet(&keys->segments,i);
        segment->functionOwner=xlsTypedInputIdentityRetain(owner);
        segment->functionSlot=slot;
        charged+=bytes;
    }
    keys->bytes+=charged;
    return charged;
}
/* Only the current checked frontend supplies the ownership proofs used
 * below. The optional exit and node-view profiles keep their own paths. */
#if defined(XLS_NATIVE_CURRENT_CORE) && defined(XLS_NATIVE_AST_PACKAGE_FIELDS) && defined(XLS_NATIVE_FINAL_INTEROP) && \
    !XLS_EXPERIMENTAL_IR_FUNCTION_EXITS && !XLS_EXPERIMENTAL_IR_EXIT_REUSE && !XLS_EXPERIMENTAL_IR_NODE_VIEWS
#define XLS_IR_EXPRESSION_TABLES 1
#else
#define XLS_IR_EXPRESSION_TABLES 0
#endif
struct xls_ir_persistent_storage {
    xatomic32 references;
    XL6_IrModule tables; /* original destructor owns everything except nodes */
    xarray texts,fragments;
    xls_ir_persistent_keys key;
    size_t metadataBytes;
    uint64_t textNodes,textBytes;
#if XLS_IR_EXPRESSION_TABLES
    /* Overlays pin one original table owner. Never retain an overlay. */
    struct xls_ir_persistent_storage* backing;
    xarray replacements;
#endif
};
static xls_ir_persistent_storage* xlsIrPersistentReady(const xls_ir_result* result)
{return result && xrtAtomic32Load(&result->persistentState,XMEMORY_ACQUIRE)==2 ? result->persistent : NULL;}
static xls_ir_persistent_storage* xlsIrPersistentRetain(xls_ir_persistent_storage* value)
{if(value)xrtAtomic32FetchAdd(&value->references,1,XMEMORY_RELAXED);return value;}
static xls_ir_node_storage* xlsIrNodesRetain(xls_ir_node_storage* value)
{if(value)xrtAtomic32FetchAdd(&value->references,1,XMEMORY_RELAXED);return value;}
static void xlsIrNodesRelease(xls_ir_node_storage* value)
{if(value && xrtAtomic32FetchSub(&value->references,1,XMEMORY_ACQ_REL)==1){xrtFree(value->nodes);xrtFree(value);}}

static void xlsIrPersistentOwnNodes(xls_ir_result* result,size_t available,int positionsMatchKey)
{
    if(!result->module.nodeCount || available<sizeof(xls_ir_node_storage))return;
    xls_ir_node_storage* owner=xrtMalloc(sizeof(*owner));
    if(!owner)return;
    xrtAtomic32Init(&owner->references,1);
    owner->positionsMatchKey=positionsMatchKey;
    owner->nodes=result->module.nodes;
    owner->count=result->module.nodeCount;
    owner->capacity=result->module.nodeCapacity;
    result->nodeStorage=owner;
}
static void xlsIrPersistentRelease(xls_ir_persistent_storage* value)
{
    if(!value || xrtAtomic32FetchSub(&value->references,1,XMEMORY_ACQ_REL)!=1)return;
#if XLS_IR_EXPRESSION_TABLES
    if(value->backing){
        /* Unmodified key buffers belong to the original owner. Tokens
         * are retained separately for the current immutable functions. */
        for(size_t i=0;i<value->key.segments.Count;++i){
            xls_ir_persistent_segment* item=xrtArrayGet(&value->key.segments,i);
            const xls_ir_persistent_segment* original=xrtArrayConstGet(&value->backing->key.segments,i);
            if(item->key.Data==original->key.Data)item->key=(xstrbuf){0};
        }
        xrtArrayUnit(&value->replacements);
        xlsIrPersistentRelease(value->backing);
    }else
#endif
        xl6IrModuleFree(&value->tables);
    for(size_t i=0;i<value->texts.Count;++i)xrtFree(*(void**)xrtArrayGet(&value->texts,i));
    for(size_t i=0;i<value->fragments.Count;++i)xlsIrUnitRelease(*(xls_ir_unit**)xrtArrayGet(&value->fragments,i));
    xrtArrayUnit(&value->texts);xrtArrayUnit(&value->fragments);xlsIrPersistentKeysFree(&value->key);xrtFree(value);
}
static int xlsIrPersistentNodePosition(const XL6_IrModule* module,const XL6_AstNode* node,size_t* at,int apply,int delta)
{
    if(*at>=module->nodeCount || (node->childCount && !node->children) ||
       xlsFrontendCancelPoint(XLS_CANCEL_IR_NODE,0))return 0;
    XL6_IrNode* ir=&module->nodes[(*at)++];
    if(ir->sourceKind!=node->kind)return 0;
    int line=node->line ? node->line+delta : 0;
    if(apply){ir->span.line=line;ir->span.column=node->column;}
    else if(ir->span.line!=line || ir->span.column!=node->column)return 0;
    return 1;
}
static int xlsIrPersistentPositions(const XL6_IrModule* module,const XL6_AstNode* node,size_t* at,size_t depth,int apply,int delta)
{
    if(!node)return 1;
    if(depth>512 || !xlsIrPersistentNodePosition(module,node,at,apply,delta))return 0;
    for(size_t i=0;i<node->childCount;++i)
        if(!xlsIrPersistentPositions(module,node->children[i],at,depth+1,apply,delta))return 0;
    return 1;
}
static int xlsIrPersistentModulePositions(const XL6_IrModule* module,const XL6_AstNode* root,int apply,
    const int* lineOffsets,const xls_typed_module* input,const xls_ir_persistent_keys* certified,xls_ir_persistent_keys* capture)
{
    size_t at=0;
    if(!xlsIrPersistentNodePosition(module,root,&at,apply,0))return 0;
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
    if(!lineOffsets && xlsActiveIrInput && xlsActiveIrInput->root==root)
        lineOffsets=xlsActiveIrInput->lineOffsets;
#endif
    for(size_t i=0;i<root->childCount;++i){
        int delta=lineOffsets ? lineOffsets[i] : 0;
        if(certified){
            const xls_ir_persistent_segment* slot=xrtArrayConstGet(&certified->segments,i+1);
            /* Capture checked this exact immutable subtree with this offset.
             * Relocated node arrays never carry the capture certificate. */
            if(slot->positionDelta==delta && xlsIrPersistentSameFunction(slot,input,i)){
                if(slot->positionCount>module->nodeCount-at || xlsFrontendCancelPoint(XLS_CANCEL_IR_NODE,0))return 0;
                at+=slot->positionCount;continue;
            }
        }
        size_t first=at;
        if(!xlsIrPersistentPositions(module,root->children[i],&at,1,apply,delta))return 0;
        if(capture){
            xls_ir_persistent_segment* slot=xrtArrayGet(&capture->segments,i+1);
            slot->positionCount=at-first;slot->positionDelta=delta;
        }
    }
    return at==module->nodeCount;
}
static int xlsIrPersistentCapture(xls_ir_result* result,const XL6_AstNode* root,const xls_typed_module* keyInput,
    xls_ir_persistent_keys* key,size_t limit,int record)
{
#ifdef XLS_NATIVE_FINAL_INTEROP
    if(!xlsFinalIrTablesEmpty(&result->module) || xlsFinalIrForeignAst(root,0))return 0;
#endif
    /* Lowered instructions have their own sourceSpan mapping and are outside
     * this typed-AST owner. Never reuse their coordinates without that proof. */
    if(!key->size || !result->module.ready || result->module.instructionCount || result->persistent ||
       limit<sizeof(xls_ir_persistent_storage) || key->bytes>limit-sizeof(xls_ir_persistent_storage))return 0;
    if(!xlsIrPersistentModulePositions(&result->module,root,0,result->lineOffsets,NULL,NULL,key))return 0;
    xls_ir_persistent_storage* value=xrtCalloc(1,sizeof(*value));if(!value)return 0;
    size_t bytes=sizeof(*value)+key->bytes;
    if(result->fragments.Capacity>(limit-bytes)/sizeof(xls_ir_unit*) || !xrtArrayInit(&value->texts,sizeof(void*)))goto failed;
    bytes+=result->fragments.Capacity*sizeof(xls_ir_unit*);
    for(size_t i=0;i<result->module.nodeCount;++i){
        const XL6_IrNode* node=&result->module.nodes[i];
        if(xlsFrontendCancelPoint(XLS_CANCEL_IR_NODE,0))goto failed;
        int borrowed=i/8<result->borrowed.Count && (((const unsigned char*)result->borrowed.Data)[i/8]&(1u<<(i%8)));
        if(node->text || node->literalData)++value->textNodes;
        if(node->text)value->textBytes+=strlen(node->text)+1;
        if(node->literalData)value->textBytes+=node->literalSize+1;
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
        if(node->compiledPackageLink){value->textBytes+=strlen(node->compiledPackageLink)+1;if(!node->text && !node->literalData)++value->textNodes;}
#endif
        void* payloads[]={node->text,node->literalData
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
            ,node->compiledPackageLink
#endif
        };
        if(!borrowed)for(size_t j=0;j<sizeof(payloads)/sizeof(*payloads);++j)if(payloads[j]){
            if(value->texts.Count>=(limit-bytes)/sizeof(void*) || !xrtArrayPush(&value->texts,&payloads[j]) ||
               value->texts.Capacity>(limit-bytes)/sizeof(void*))goto failed;
        }
    }
    bytes+=value->texts.Capacity*sizeof(void*);
    bytes+=xlsIrPersistentBindKeys(key,keyInput,limit-bytes);
    /* All fallible operations completed. Transfer original table/payload
     * ownership atomically; neither the IR values nor old owners change. */
    xrtAtomic32Init(&value->references,1);value->metadataBytes=bytes;
    value->tables=result->module;value->tables.nodes=NULL;value->tables.nodeCount=value->tables.nodeCapacity=0;
    value->fragments=result->fragments;result->fragments=(xarray){0};
    value->key=*key;*key=(xls_ir_persistent_keys){0};xrtArrayUnit(&result->borrowed);
    xls_typed_module* input=result->input;
    result->nodeStorage=NULL;
    result->persistent=value;
    if(result->persistentWork.verified)xlsIrPersistentOwnNodes(result,limit-bytes,1);
    if(record){
        result->persistentWork.captured=1;
        result->persistentWork.metadataBytes=bytes+(result->nodeStorage ? sizeof(*result->nodeStorage) : 0);
    }
    xlsTypedModuleRelease(input);
    xrtFree(result->lineOffsets);result->lineOffsets=NULL;
    xrtAtomic32Store(&result->persistentState,2,XMEMORY_RELEASE);
    return 1;
failed:
    /* Text entries are still borrowed from the ordinary result until commit. */
    xrtArrayUnit(&value->texts);xrtFree(value);return 0;
}
static xls_ir_memo* xlsIrPersistentMemo(const xls_ir_memo* previous,const XL6_AstNode* root,size_t bytes)
{
    if(!previous || !bytes)return NULL;
    if(bytes>XLS_IR_MEMO_BYTES)bytes=XLS_IR_MEMO_BYTES;
    const xls_entity_view* entities=xlsActiveIrEntities && xlsActiveIrEntities->root==root ? xlsActiveIrEntities->entities : NULL;
    if((!entities)!=(!previous->entities) || (entities &&
       (xlsEntityViewStore(entities)!=xlsEntityViewStore(previous->entities) ||
        xlsEntityViewInfo(entities).domain!=xlsEntityViewInfo(previous->entities).domain)))return NULL;
    xls_ir_memo* memo=xrtCalloc(1,sizeof(*memo));if(!memo)return NULL;
    if(sizeof(*memo)>bytes || !xlsIrMemoData(&memo->context,previous->context.Data,previous->context.Size,bytes-sizeof(*memo)) ||
       memo->context.Capacity>bytes-sizeof(*memo) ||
       previous->entries.Count>(bytes-sizeof(*memo)-memo->context.Capacity)/sizeof(xls_ir_unit*) ||
       !xrtArrayInit(&memo->entries,sizeof(xls_ir_unit*)) || !xrtArrayResize(&memo->entries,previous->entries.Count) ||
       memo->entries.Capacity>(bytes-sizeof(*memo)-memo->context.Capacity)/sizeof(xls_ir_unit*))goto failed;
    memo->bytes=sizeof(*memo)+memo->context.Capacity+memo->entries.Capacity*sizeof(xls_ir_unit*);
    for(size_t i=0;i<previous->entries.Count;++i){
        xls_ir_unit* unit=*(xls_ir_unit* const*)xrtArrayConstGet(&previous->entries,i);
        if(unit){if(unit->bytes>bytes-memo->bytes)goto failed;memo->bytes+=unit->bytes;}
        *(xls_ir_unit**)xrtArrayGet(&memo->entries,i)=xlsIrUnitRetain(unit);
    }
#ifdef XLS_NATIVE_IR_DERIVED_PHASES
    /* The retained raw slots are identical. The next native build will
     * still check the retained contexts, raw units and input projections. */
    if(previous->derived && previous->derivedWork.bytes<=bytes-memo->bytes){
        memo->derived=xlsIrDerivedRetain(previous->derived);
        memo->derivedWork.bytes=previous->derivedWork.bytes;
        memo->bytes+=memo->derivedWork.bytes;
    }
#endif
    /* Exact reuse keeps the raw-unit slot order. The next build still checks
     * the typed identity, lexical order and current entity resolutions. */
    xlsIrInputCloneMemo(memo,previous,bytes-memo->bytes);
#if XLS_EXPERIMENTAL_IR_EXIT_REUSE
    xlsExitCloneMemo(memo,previous,root);
#endif
    memo->entities=xlsEntityViewRetain((xls_entity_view*)entities);return memo;
failed:xlsFrontendIrMemoDestroy(memo);return NULL;
}
/* Called only after all exact segments match. Capture excluded foreign ASTs,
 * and the match preserves the kinds, flags, text and shape that exclusion
 * reads. Source positions need their separate check below. */
static xls_ir_result* xlsIrPersistentCloneMatched(const xls_ir_result* previous,const XL6_AstNode* root,
    const xls_typed_module* input,size_t rawBytes,size_t limit)
{
#ifdef XLS_NATIVE_FINAL_INTEROP
    if(previous && !xlsFinalIrTablesEmpty(&previous->module))return NULL;
#endif
    xls_ir_persistent_storage* storage=xlsIrPersistentReady(previous);
    if(!storage || storage->metadataBytes>limit || previous->module.nodeCount>SIZE_MAX/sizeof(XL6_IrNode))return NULL;
    xls_ir_result* result=xrtCalloc(1,sizeof(*result));if(!result)return NULL;
    xrtAtomic32Init(&result->persistentState,2);
    result->module=storage->tables;result->module.nodes=NULL;
    result->persistent=xlsIrPersistentRetain(storage);
    size_t count=previous->module.nodeCount,capacity=previous->module.nodeCapacity;
    if(capacity<count || capacity>SIZE_MAX/sizeof(XL6_IrNode))goto failed;
    const size_t available=limit-storage->metadataBytes;
    int shared=available>=sizeof(xls_ir_node_storage) && previous->nodeStorage &&
        previous->nodeStorage->nodes==previous->module.nodes &&
        previous->nodeStorage->count==count && previous->nodeStorage->capacity==capacity &&
        xlsIrPersistentModulePositions(&previous->module,root,0,NULL,input,
            previous->nodeStorage->positionsMatchKey && input ? &storage->key : NULL,NULL);
    if(xlsFrontendCancelObserved())goto failed;
    int verified=0;
    if(shared){
        if(xlsFrontendCancelPoint(XLS_CANCEL_IR_VERIFY,1))goto failed;
        result->nodeStorage=xlsIrNodesRetain(previous->nodeStorage);
        result->module.nodes=result->nodeStorage->nodes;
        result->module.nodeCount=count;result->module.nodeCapacity=capacity;
    }else{
        if(capacity){result->module.nodes=xrtMalloc(capacity*sizeof(XL6_IrNode));if(!result->module.nodes)goto failed;}
        if(count)memcpy(result->module.nodes,previous->module.nodes,count*sizeof(XL6_IrNode));
        result->module.nodeCount=count;result->module.nodeCapacity=capacity;
        if(!xlsIrPersistentModulePositions(&result->module,root,1,NULL,NULL,NULL,NULL))goto failed;
        verified=1;
#if defined(XLS_IR_TYPED_COORDINATE_CERTIFICATE) && defined(XLS_NATIVE_IR_TOPOLOGY_OBSERVER) && !XLS_EXPERIMENTAL_IR_NODE_VIEWS
        /* The audited typed verifier uses coordinates only for diagnostics. */
        verified=result->module.stage!=XL6_IR_STAGE_TYPED || result->module.instructionCount!=0;
#endif
        if(verified){
            XL6_DiagList attempted;xl6DiagInit(&attempted);
            int okay=xl6IrVerifyModule(&result->module,&attempted) && !attempted.count;xl6DiagFree(&attempted);
            if(!okay || xlsFrontendCancelObserved())goto failed;
        }else if(xlsFrontendCancelPoint(XLS_CANCEL_IR_VERIFY,1))goto failed;
        xlsIrPersistentOwnNodes(result,available,0);
    }
    result->memo=xlsIrPersistentMemo(previous->memo,root,rawBytes);
    result->work.bytes=result->memo ? result->memo->bytes : 0;
    result->work.textNodes=storage->textNodes;result->work.textBytes=storage->textBytes;
    result->persistentWork=(xls_ir_persistent_work){.reused=1,.verified=verified,.nodesCopied=shared ? 0 : count,.tablesShared=1,
#if XLS_EXPERIMENTAL_IR_NODE_VIEWS
        .nodesShared=shared ? count : 0,.certificatesReused=shared ? 1 : 0,
#endif
        .metadataBytes=storage->metadataBytes+(result->nodeStorage ? sizeof(*result->nodeStorage) : 0),.keyBytes=storage->key.size};
    return result;
failed:xlsFrontendIrResultDestroy(result);return NULL;
}
static xls_ir_result* xlsIrResultBuildPersistent(const XL6_AstNode* root,const xls_typed_module* input,XL6_DiagList* diags,
    const xls_ir_result* previous,size_t rawBytes,size_t ownerBytes,size_t persistentBytes)
{
    size_t limit=persistentBytes<XLS_IR_PERSISTENT_BYTES ? persistentBytes : XLS_IR_PERSISTENT_BYTES;
    int canKey=root && (!diags || !diags->count) && limit>=sizeof(xls_ir_persistent_storage);
    xls_ir_persistent_storage* ready=xlsIrPersistentReady(previous);
    xls_ir_persistent_match match=canKey && ready && ready->metadataBytes<=limit ?
        xlsIrPersistentKeysMatch(&ready->key,root,input,limit-sizeof(xls_ir_persistent_storage)) : (xls_ir_persistent_match){0};
    if(match.previous && match.equalSegments==match.previous->segments.Count){
        xls_ir_result* result=xlsIrPersistentCloneMatched(previous,root,input,rawBytes,limit);
        if(result)return result;
    }
    xls_ir_persistent_keys key={0};
    int keyed=canKey && !xlsFrontendCancelObserved() &&
        xlsIrPersistentKeysBuild(&key,root,limit-sizeof(xls_ir_persistent_storage),&match);
    xrtStrBufFree(&match.firstDifference);
    if(xlsFrontendCancelObserved()){xlsIrPersistentKeysFree(&key);return NULL;}
    if(!keyed)xlsIrPersistentKeysFree(&key);
    xls_ir_result* result=xlsFrontendIrResultBuildWithStorage(root,diags,previous,rawBytes,ownerBytes);
    if(result){result->persistentWork.built=1;result->persistentWork.verified=1;result->persistentWork.keyBytes=key.size;
        if(!keyed || !xlsIrPersistentCapture(result,root,input,&key,limit,1))result->persistentWork.declined=1;}
    xlsIrPersistentKeysFree(&key);
    if(xlsFrontendCancelObserved()){xlsFrontendIrResultDestroy(result);return NULL;}
    return result;
}
xls_ir_result* xlsFrontendIrResultBuildPersistent(const XL6_AstNode* root,XL6_DiagList* diags,
    const xls_ir_result* previous,size_t rawBytes,size_t ownerBytes,size_t persistentBytes)
{
    return xlsIrResultBuildPersistent(root,NULL,diags,previous,rawBytes,ownerBytes,persistentBytes);
}
xls_ir_persistent_work xlsFrontendIrResultPersistentWork(const xls_ir_result* result)
{return result ? result->persistentWork : (xls_ir_persistent_work){0};}
static xls_ir_result* xlsIrResultBuildEntitiesPersistent(const XL6_AstNode* root,const xls_typed_module* input,XL6_DiagList* diags,
    const xls_ir_result* previous,size_t bytes,const xls_entity_view* entities,size_t persistentBytes)
{
    xls_ir_entity_scope scope={xlsActiveIrEntities,root,entities};xlsActiveIrEntities=&scope;
    xls_ir_result* result=xlsIrResultBuildPersistent(root,input,diags,previous,bytes,128u*1024u,persistentBytes);
    xlsActiveIrEntities=scope.previous;return result;
}
xls_ir_result* xlsFrontendIrResultBuildEntitiesPersistent(const XL6_AstNode* root,XL6_DiagList* diags,
    const xls_ir_result* previous,size_t bytes,const xls_entity_view* entities,size_t persistentBytes)
{
    return xlsIrResultBuildEntitiesPersistent(root,NULL,diags,previous,bytes,entities,persistentBytes);
}
int xlsFrontendIrResultPreparePersistent(xls_ir_result* result,size_t persistentBytes)
{
    if(!result || !persistentBytes)return 0;
    size_t limit=persistentBytes<XLS_IR_PERSISTENT_BYTES ? persistentBytes : XLS_IR_PERSISTENT_BYTES;
    xls_ir_persistent_storage* ready=xlsIrPersistentReady(result);
    if(ready)return ready->metadataBytes<=limit;
    uint32 expected=0;
    if(!xrtAtomic32CompareExchange(&result->persistentState,&expected,1,XMEMORY_ACQ_REL,XMEMORY_ACQUIRE))return 0;
    const XL6_AstNode* root=xlsTypedModuleRoot(result->input);xls_ir_persistent_keys key={0};
    int okay=root && limit>sizeof(xls_ir_persistent_storage) &&
        xlsIrPersistentKeysBuild(&key,root,limit-sizeof(xls_ir_persistent_storage),NULL) &&
        !xlsFrontendCancelObserved() && xlsIrPersistentCapture(result,root,result->input,&key,limit,0);
    xlsIrPersistentKeysFree(&key);
    if(!okay)xrtAtomic32Store(&result->persistentState,0,XMEMORY_RELEASE);
    return okay ? 2 : 0;
}
xls_ir_result* xlsFrontendIrResultBuildTyped(xls_typed_module* input,XL6_DiagList* diags,
    const xls_ir_result* previous,size_t rawBytes,const xls_entity_view* entities,size_t persistentBytes)
{
    const XL6_AstNode* root=xlsTypedModuleRoot(input);if(!root)return NULL;
    xls_ir_result* result=persistentBytes ? xlsIrResultBuildEntitiesPersistent(root,input,diags,previous,rawBytes,entities,persistentBytes) :
        xlsFrontendIrResultBuildEntities(root,diags,previous,rawBytes,entities);
    if(result && !xlsIrPersistentReady(result))result->input=xlsTypedModuleRetain(input);
    return result;
}
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
#if XLS_IR_EXPRESSION_TABLES
#include "analysis/frontend_ir_expressions.inc"
#endif
xls_ir_result* xlsFrontendIrResultBuildTypedChecked(xls_typed_module* input,XL6_DiagList* diags,
    const xls_ir_result* previous,size_t rawBytes,const xls_entity_view* entities,size_t persistentBytes,xls_sem_memo* semantic)
{
    int bound=xlsFrontendSemMemoBindIrInput(semantic,input);
    const XL6_AstNode* root=xlsTypedModuleRoot(input);
    int* lineOffsets=NULL;
    if(xlsFrontendSemMemoHasLineOffsets(semantic)){
        if(!bound || !root || !root->childCount)return NULL;
        lineOffsets=xrtCalloc(root->childCount,sizeof(*lineOffsets));
        if(!lineOffsets)return NULL;
        for(size_t i=0;i<root->childCount;++i){
            if((i&63u)==0 && xlsFrontendCancelPoll()){xrtFree(lineOffsets);return NULL;}
            lineOffsets[i]=xlsFrontendSemMemoLineOffset(semantic,root,i);
        }
    }
    xls_ir_input_scope scope={.previous=xlsActiveIrInput,.semantic=bound ? semantic : NULL,
        .input=input,.root=root,.lineOffsets=lineOffsets};
    xlsActiveIrInput=&scope;
    xls_ir_result* result=NULL;
#if XLS_IR_EXPRESSION_TABLES
    if(bound && !persistentBytes && previous && (!diags || !diags->count) && rawBytes &&
       root && root->childCount && xlsFrontendSemMemoNativeWork(semantic).reused>root->childCount/2 &&
       xlsIrExpressionCandidate(previous,root,input))
        result=xlsIrExpressionBuild(input,previous,rawBytes,entities);
#endif
    if(!result)result=xlsFrontendIrResultBuildTyped(input,diags,previous,rawBytes,entities,persistentBytes);
    xlsActiveIrInput=scope.previous;
    if(result && !xlsIrPersistentReady(result))result->lineOffsets=lineOffsets;
    else xrtFree(lineOffsets);
    return result;
}
xls_ir_input_work xlsFrontendIrResultInputWork(const xls_ir_result* result)
{return result && result->memo ? result->memo->inputWork : (xls_ir_input_work){0};}
#endif

#if defined(XLS_NATIVE_AST_PACKAGE_FIELDS) && XLS_EXPERIMENTAL_IR_EXIT_REUSE
xls_ir_result* xlsFrontendIrResultBuildTypedCheckedExits(xls_typed_module* input,XL6_DiagList* diags,const xls_ir_result* previous,size_t rawBytes,const xls_entity_view* entities,size_t persistentBytes,xls_sem_memo* semantic,size_t exitBytes)
{
 size_t before=exitLimit;const XL6_AstNode* oldRoot=exitRoot;exitRoot=xlsTypedModuleRoot(input);exitLimit=exitBytes<8u*1024u*1024u?exitBytes:8u*1024u*1024u;xls_ir_result* result=xlsFrontendIrResultBuildTypedChecked(input,diags,previous,rawBytes,entities,persistentBytes,semantic);exitLimit=before;exitRoot=oldRoot;return result;
}
#endif
