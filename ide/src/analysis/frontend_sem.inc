/* Included after the shared XL6_SemContext definition. The build overlay
 * retains the original checker body and every language rule. */
#include "analysis/frontend_sem.h"
#include "analysis/ast_clone.h"
#include "analysis/ast_package_fields.h"
#include "analysis/frontend_cancel.h"
#include "analysis/index_entities.h"
#include "analysis/frontend_raw_body.h"
#include "analysis/frontend_model_source.h"
#include "analysis/frontend_overlay.h"
static const char* xl6SemFuncName(const XL6_AstNode*);
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
#include "analysis/typed_module_internal.h"
typedef struct xls_sem_ir_receipt xls_sem_ir_receipt;
typedef struct xls_sem_final_context {
    xatomic32 references;xstrbuf key;size_t bytes;
} xls_sem_final_context;
static void xlsSemFinalContextRelease(xls_sem_final_context* context)
{if(context && xrtAtomic32FetchSub(&context->references,1,XMEMORY_ACQ_REL)==1){xrtStrBufFree(&context->key);xrtFree(context);}}
static _Thread_local xls_sem_final_control* xlsActiveFinalControl;
void xlsFrontendSemFinalBegin(xls_sem_final_control* control,size_t bytes)
{if(control){size_t limit=xlsActiveFinalControl ? xlsActiveFinalControl->bytes : 8u*1024u*1024u;*control=(xls_sem_final_control){xlsActiveFinalControl,bytes<limit ? bytes : limit};xlsActiveFinalControl=control;}}
void xlsFrontendSemFinalEnd(xls_sem_final_control* control)
{if(control && xlsActiveFinalControl==control)xlsActiveFinalControl=control->previous;}
#endif
struct xls_raw_memo;
static struct xls_raw_memo* xlsRawMemoCreate(size_t);
#define XLS_SEM_MEMO_BYTES (64u*1024u*1024u)
#define XLS_SEM_KEY_BYTES (8u*1024u*1024u)
static _Thread_local xls_sem_storage_control* xlsActiveStorage;
static _Thread_local xls_sem_tree_control* xlsActiveTrees;
void xlsFrontendSemTreesBegin(xls_sem_tree_control* control,int enabled)
{
    if(!control)return;
    *control=(xls_sem_tree_control){.previous=xlsActiveTrees,.enabled=enabled && (!xlsActiveTrees || xlsActiveTrees->enabled)};
    xlsActiveTrees=control;
}
static void xlsSemTreeWorkAdd(xls_sem_tree_work* target,const xls_sem_tree_work* work)
{
    target->calls+=work->calls;target->fallbacks+=work->fallbacks;target->sharedRoots+=work->sharedRoots;
    target->certifiedNodes+=work->certifiedNodes;target->clonedNodes+=work->clonedNodes;target->cloneBytes+=work->cloneBytes;
}
void xlsFrontendSemTreesEnd(xls_sem_tree_control* control,xls_sem_tree_work* work)
{
    if(work)*work=(xls_sem_tree_work){0};
    if(!control || xlsActiveTrees!=control)return;
    if(work)*work=control->work;
    xlsActiveTrees=control->previous;
    if(xlsActiveTrees)xlsSemTreeWorkAdd(&xlsActiveTrees->work,&control->work);
}
size_t xlsFrontendSemStorageBudget(void)
{return xlsActiveStorage ? xlsActiveStorage->budget-(size_t)xlsActiveStorage->work.chargedBytes : 64u*1024u*1024u;}
void xlsFrontendSemStorageBegin(xls_sem_storage_control* control,size_t bytes)
{
    if(!control)return;
    size_t available=xlsFrontendSemStorageBudget();if(bytes>available)bytes=available;
    *control=(xls_sem_storage_control){.previous=xlsActiveStorage,.budget=bytes};xlsActiveStorage=control;
}
void xlsFrontendSemStorageEnd(xls_sem_storage_control* control,xls_sem_storage_work* work)
{
    if(work)*work=(xls_sem_storage_work){0};
    if(!control || xlsActiveStorage!=control)return;
    if(work)*work=control->work;
    xlsActiveStorage=control->previous;
    if(xlsActiveStorage){
        xlsActiveStorage->work.nodes+=control->work.nodes;xlsActiveStorage->work.pages+=control->work.pages;
        xlsActiveStorage->work.chargedBytes+=control->work.chargedBytes;xlsActiveStorage->work.heapFallbacks+=control->work.heapFallbacks;
    }
}
#include "analysis/frontend_sem_symbols.inc"
typedef struct xls_sem_fact {
    unsigned flags;
    uint32 type,symbol,declared,target,compound;
    uint64 abi;
    XL6_SemCallKind call;
    XL6_SemLvalueKind lvalue;
    XL6_SemOwnershipAction ownership;
    XL6_SemExitKind exit;
    uint32 scope,targetScope,region,targetRegion;
    XL6_AstNode *inferred,*declaredType;
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
    uint32 receiver,packageError;
    int packageRoot;
    char* packageLink;
#endif
} xls_sem_fact;
typedef struct xls_sem_raw {
    XL6_AstNode* node;
    XL6_AstKind kind;
    const char* text;
    XL6_AstNode** children;
    size_t count;
    size_t textOffset,textSize;
} xls_sem_raw;

#include "analysis/frontend_sem_package.inc"
typedef struct xls_sem_cursor {
    const char* path;
    size_t start,end;
} xls_sem_cursor;
typedef struct xls_sem_reads xls_sem_reads;
typedef struct xls_sem_read_context xls_sem_read_context;
typedef struct xls_sem_location {const XL6_AstNode* node;XL6_SymbolId header;} xls_sem_location;
typedef struct xls_sem_proof {
    xarray sources; /* borrowed from this owning immutable unit */
    xarray located; /* every type edge and its own certified producer */
    size_t bytes,cloneBytes,facts;
    uint64_t nodes;
    size_t maxLocationEnd;
    int shiftSafe,hasSourcelessLocations,prefixSafe;
} xls_sem_proof;
typedef struct xls_sem_unit {
    xatomic32 references;
    xls_sem_symbol_span symbols; /* immutable allocation origin,not current view */
    xarray facts;
    size_t bytes;
    xls_sem_cursor cursor;
    /* Cursor facts own the original marker path. Static facts have no cursor
     * path and can instead own a type forest in the same payload slot. The
     * existing cursor.path distinguishes these roles. With no marker,types
     * is active (possibly NULL for independent facts);with a marker the
     * cursorPath member is active. The extra read snapshot stays NULL for
     * cursor units; their payload role and independent fact route stay. */
    union {char* cursorPath;xls_ast_intern* types;};
    xls_sem_reads* reads;
    xls_sem_proof* proof;
} xls_sem_unit;
typedef struct xls_sem_position { XL6_AstRange range,token; int line,column; } xls_sem_position;
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
static int xl6SemFuncIsGeneric(const XL6_AstNode*);
#include "analysis/frontend_sem_geometry.inc"
#endif

/* One immutable coordinate view owns its unit independently of any result or
 * earlier memo. Entry aliases below never own the view's unit/array twice. */
typedef struct xls_sem_view {
    xatomic32 references;
    xls_sem_unit* unit;
    xarray positions;
    size_t bytes;
} xls_sem_view;
typedef struct xls_sem_entry {
    xstrbuf key;
    XL6_AstRange lexicalRange;
    xls_sem_unit* unit;
    xarray positions;
    XL6_SymbolId start,end;
    XL6_TypeId typeStart,typeEnd;
    size_t typeNodes,typeBytes;
    xls_sem_view* view;
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
    size_t effectCount;
    xls_sem_ir_receipt* finalInput;
    uint32_t finalRegionStart,finalRegionEnd,finalPredictedStart,finalPredictedEnd;
    unsigned finalPlanValid,finalCandidate,finalReplayed;
    xls_typed_function* native;
    XL6_AstNode* nativeStub;
    int nativePlaced,nativeModelLease,nativeReadOnly,offsetView;
#endif
} xls_sem_entry;

typedef struct xls_sem_body_job {
    xls_sem_view* view;
    XL6_AstNode* function; /* same private result, never an old result */
    XL6_AstRange lexicalRange;
    XL6_SymbolId start;
    int shifted;
} xls_sem_body_job;
struct xls_sem_memo {
    xatomic32 references;
    char* path;
    xstrbuf context;
    xarray entries;
    size_t bytes;
    xls_ast_intern_work typeWork;
    XL6_SymbolId symbolFloor;
    xls_sem_read_context* readContext;
    xls_sem_read_work readWork;
    struct xls_raw_memo* raw;
    int trackInputs,inputSame,cursorSeed,indexedCursor;
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
    xarray effects; /* owned exact declaration snapshots in emission order */
    int effectsComplete;
    const XL6_AstNode* finalizedRoot; /* borrowed;owner binding is separate */
    xls_typed_input_identity* inputOwner;
    xls_sem_final_context* finalContext;
    xls_sem_final_work finalWork;
    int finalPrepared;
    xmap nativeOwners;int nativeOwnersReady,nativeFinalPrepared;
    xls_sem_native_work nativeWork;
    xls_sem_geometry* geometry;
    xls_sem_geometry_work geometryWork;
    size_t offsetViews,lineViews;
#endif
};
typedef struct xls_sem_move {
    const xls_text *oldText,*newText;
    const char* path;
    size_t start,end,oldSkip,newSkip;
    int64_t delta;
    int changed;
} xls_sem_move;
typedef struct xls_sem_moves {
    xmap paths;
    xarray changedSources;
    xls_sem_move only;
    size_t changed;
} xls_sem_moves;
typedef struct xls_sem_function_scratch {
    xstrbuf state,after;
    xarray raw,types,slots,staged;
} xls_sem_function_scratch;

static void xlsSemFunctionScratchReset(xls_sem_function_scratch* scratch,size_t retainBytes)
{
    xstrbuf* keys[]={&scratch->state,&scratch->after};
    for(size_t i=0;i<sizeof(keys)/sizeof(*keys);++i){
        if(keys[i]->Capacity>retainBytes)xrtStrBufFree(keys[i]);
        else xrtStrBufClear(keys[i]);
    }
    xarray* arrays[]={&scratch->raw,&scratch->types,&scratch->slots,&scratch->staged};
    for(size_t i=0;i<sizeof(arrays)/sizeof(*arrays);++i){
        xarray* array=arrays[i];
        if(array->ItemSize && array->Capacity>retainBytes/array->ItemSize)xrtArrayUnit(array);
        else array->Count=0;
    }
}

typedef struct xls_sem_build {
    struct xls_sem_build* previous;
    xarray bodyJobs;
    size_t bodyBytes;
    int bodyFailure;
    size_t isolatedBodyDiagnostics;
    const xls_sem_memo* baseline;
    xls_sem_memo* memo;
    xmap slots,sources;
    xls_sem_work work;
    xls_sem_moves moves;
    xls_sem_function_scratch functionScratch;
    int functionScratchBusy;
    const xarray* proofRaw;
    xls_sem_cursor queryCursor;
    xls_sem_tail** deferred;
    const XL6_AstNode* deferredRoot;
    const XL6_CompletionQuery* deferredQuery;
    int capturedSignature;
    size_t cursor,symbolCursor;
    int symbolsSeen,symbolsShifted;
    int begun,enabled,compatible;
    int readCompatible,readCacheReady;
    size_t readCursor,readCacheBytes;
    uint64_t readEpoch;
    xmap readCache;
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
    XL6_SemContext* effectContext;
    size_t effectPending;
    int effectsCompatible;
#endif
} xls_sem_build;
static _Thread_local xls_sem_build* xlsActiveSemBuild;
static int xlsSemHasCapturedSignature(const xls_sem_build* build,const XL6_CompletionQuery* query)
{
    return build && build->capturedSignature && query && build->deferredQuery==query &&
        query->parsed==1 && query->reached==1 && query->available && !query->error;
}
static int xlsSemCheckFuncOriginal(XL6_SemContext*,XL6_AstNode*);
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
struct XL6_SemPlanWalkState;
static void xlsSemFinalBegin(XL6_SemContext*,XL6_AstNode*);
static int xlsSemFinalTypeApply(XL6_SemContext*,size_t);
static int xlsSemFinalPlanBefore(XL6_SemContext*,size_t,const struct XL6_SemPlanWalkState*);
static void xlsSemFinalPlanAfter(XL6_SemContext*,size_t,const struct XL6_SemPlanWalkState*);
#endif

static int xlsSemKeyBytes(xstrbuf* key,const void* data,size_t size)
{
    /* Every source is a scalar stack buffer,AST-owned storage or independent state buffer;never a
     * view into this private key. Keep XRT allocation/growth but avoid its
     * general self-append alias checks for each tiny encoded field. */
    if(key->Size>XLS_SEM_KEY_BYTES || size>XLS_SEM_KEY_BYTES-key->Size)return 0;
    if(!size)return 1;
    size_t end=key->Size+size;
    if(end>key->Capacity && !xrtStrBufReserve(key,end))return 0;
    memcpy(key->Data+key->Size,data,size);key->Size=end;key->Data[end]=0;return 1;
}
enum { XLS_SEM_KEY_NUMBER_BYTES=10 };
static inline unsigned char* xlsSemEncodeNumber(unsigned char* out,uint64_t value)
{
    do { unsigned char byte=(unsigned char)(value&127u); value>>=7; *out++=(unsigned char)(byte|(value ? 128u : 0u)); } while(value);
    return out;
}
static int xlsSemKeyNumber(xstrbuf* key,uint64_t value)
{
    unsigned char bytes[XLS_SEM_KEY_NUMBER_BYTES];
    return xlsSemKeyBytes(key,bytes,(size_t)(xlsSemEncodeNumber(bytes,value)-bytes));
}
static int xlsSemKeyText(xstrbuf* key,const char* value)
{
    size_t size=value ? strlen(value) : 0;
    return xlsSemKeyNumber(key,value!=NULL) && xlsSemKeyNumber(key,size) && (!size || xlsSemKeyBytes(key,value,size));
}
static int xlsSemKeyTextAt(xstrbuf* key,const char* value,xls_sem_raw* raw)
{
    size_t size=value ? strlen(value) : 0;
    if(!xlsSemKeyNumber(key,value!=NULL) || !xlsSemKeyNumber(key,size))return 0;
    if(raw){raw->textOffset=key->Size;raw->textSize=size;}
    return !size || xlsSemKeyBytes(key,value,size);
}
static int xlsSemFunction(const XL6_AstNode* node)
{ return node && (node->kind==XL6_AST_FUNC || node->kind==XL6_AST_ASYNC_FUNC || node->kind==XL6_AST_EXPORT_FUNC); }
static int xlsSemWorthMemo(const XL6_AstNode* node,size_t* nodes,size_t depth)
{
    if(!node || depth>512) return 0;
    /* Small, straight-line functions are cheaper to check than to restore.
     * Calls, generic declarations and control-flow ownership are less local;
     * retain those, or bodies with at least 64 lexical nodes. This gate is
     * deterministic; every excluded function still runs the real checker. */
    if(++*nodes>=64 || node->kind==XL6_AST_CALL || node->kind==XL6_AST_ANON_FUNC ||
       node->kind==XL6_AST_TRY || node->kind==XL6_AST_YIELD || node->kind==XL6_AST_IF ||
       node->kind==XL6_AST_WHILE || node->kind==XL6_AST_FOR || node->kind==XL6_AST_MATCH ||
       (node->kind==XL6_AST_TYPE_PARAMS && node->childCount)) return 1;
    for(size_t i=0;i<node->childCount;++i) if(xlsSemWorthMemo(node->children[i],nodes,depth+1)) return 1;
    return 0;
}
static int xlsSemCandidate(const XL6_AstNode* node)
{ size_t nodes=0; return xlsSemFunction(node) && xlsSemWorthMemo(node,&nodes,0); }
static int xlsSemCursorSource(const XL6_AstSource* source,const xls_sem_cursor* cursor)
{
    return source && source->completionQuery==1 && cursor->path && source->path &&
        !strcmp(source->path,cursor->path) && source->completionStart==cursor->start && source->completionEnd==cursor->end;
}
static int xlsSemCursorOverlap(XL6_AstRange range,const xls_sem_cursor* cursor)
{
    if(!range.known) return 0;
    if(range.endOffset<range.startOffset) return 1;
    if(cursor->start==cursor->end) return range.startOffset<=cursor->start && cursor->start<range.endOffset;
    if(range.startOffset==range.endOffset) return cursor->start<=range.startOffset && range.startOffset<cursor->end;
    return range.startOffset<cursor->end && cursor->start<range.endOffset;
}
static int xlsSemQueryNeutral(const XL6_AstNode* node,size_t depth,const xls_sem_cursor* cursor)
{
    if(!node) return 1;
    if(depth>512 || (node->text && !strcmp(node->text,XL6_COMPLETION_MARKER))) return 0;
    if(node->source && node->source->completionQuery && xlsSemFunction(node) &&
       (!node->range.known || node->range.endOffset<=node->range.startOffset)) return 0;
    if(node->source && node->source->completionQuery &&
       (!xlsSemCursorSource(node->source,cursor) || xlsSemCursorOverlap(node->range,cursor) || xlsSemCursorOverlap(node->tokenRange,cursor))) return 0;
    if(!xlsSemQueryNeutral(node->inferredType,depth+1,cursor) || !xlsSemQueryNeutral(node->semanticDeclaredType,depth+1,cursor)) return 0;
    for(size_t i=0;i<node->childCount;++i) if(!xlsSemQueryNeutral(node->children[i],depth+1,cursor)) return 0;
    return 1;
}
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
#define XLS_SEM_KEY_FIELDS 23
#define XLS_SEM_RECEIVER_KEY_FIELD 20
#else
#define XLS_SEM_KEY_FIELDS 20
#endif
static inline void xlsSemKeyScalars(const XL6_AstNode* node,uint64_t* fields)
{
    uint64_t values[]={node->kind,node->flags,node->literalSize,node->literalScalar,node->literalDecoded,
        node->semanticTypeId,node->semanticTypeAbiId,node->semanticSymbolId,node->semanticDeclaredSymbolId,
        node->semanticTargetSymbolId,node->semanticCompoundOperatorSymbolId,node->semanticCallKind,node->semanticLvalueKind,
        node->semanticOwnership,node->semanticExitKind,node->semanticScopeDepth,node->semanticTargetScopeDepth,
        node->semanticRegionId,node->semanticTargetRegionId,node->childCount
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
        ,node->semanticReceiverSymbolId,node->compiledPackageError,(uint64_t)node->compiledPackageRoot
#endif
    };
    _Static_assert(sizeof(values)/sizeof(*values)==XLS_SEM_KEY_FIELDS,"audit complete AST scalar identity");
    memcpy(fields,values,sizeof(values));
}
static int xlsSemKeyNodeScalars(xstrbuf* key,const XL6_AstNode* node)
{
    enum { maskBytes=(XLS_SEM_KEY_FIELDS+6)/7 };
    unsigned char bytes[1+maskBytes+XLS_SEM_KEY_FIELDS*XLS_SEM_KEY_NUMBER_BYTES];
    unsigned char* values=bytes+1+maskBytes;
    unsigned char* end=values;
    uint64_t fields[XLS_SEM_KEY_FIELDS],present=0;
    xlsSemKeyScalars(node,fields);
    for(size_t i=0;i<XLS_SEM_KEY_FIELDS;++i)if(fields[i]){
        present|=UINT64_C(1)<<i;
        end=xlsSemEncodeNumber(end,fields[i]);
    }

    /* Fill the prefix after encoding the values so each scalar is read once. */
    unsigned char mask[maskBytes];
    size_t maskSize=(size_t)(xlsSemEncodeNumber(mask,present)-mask);
    unsigned char* prefix=values-maskSize-1;
    *prefix=1;
    memcpy(prefix+1,mask,maskSize);
    return xlsSemKeyBytes(key,prefix,(size_t)(end-prefix));
}
typedef struct xls_key_path_dictionary {
    xmap map;
    xbytesview first;
    size_t count;
    int mapReady;
} xls_key_path_dictionary;

static int xlsKeyPathMapInit(xls_key_path_dictionary* paths)
{
    paths->mapReady=xrtMapInit(&paths->map,sizeof(size_t));
    return paths->mapReady;
}

static void xlsKeyPathMapRelease(xls_key_path_dictionary* paths)
{
    if(paths->mapReady)xrtMapUnit(&paths->map);
}

static int xlsKeyPathIntern(xls_key_path_dictionary* paths,xbytesview path,size_t* id,int* added)
{
    *added=0;
    if(!paths->mapReady){
        /* Most function keys have one source. Its immutable bytes already
         * live for the duration of this synchronous walk. */
        if(!paths->first.Data){
            paths->first=path;
            *id=paths->count=1;
            *added=1;
            return 1;
        }
        if(path.Size==paths->first.Size && !memcmp(path.Data,paths->first.Data,path.Size)){
            *id=1;
            return 1;
        }
        size_t firstId=1;
        if(!xlsKeyPathMapInit(paths) || !xrtMapSet(&paths->map,paths->first,&firstId))return 0;
    }
    size_t* known=xrtMapGet(&paths->map,path);
    if(known){
        *id=*known;
        return 1;
    }
    *id=paths->count+1;
    if(!xrtMapSet(&paths->map,path,id))return 0;
    paths->count=*id;
    *added=1;
    return 1;
}

typedef struct xls_sem_key_paths { xls_key_path_dictionary paths; size_t lastId; const char* last;xarray* raw;
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
    xls_sem_geometry_capture* geometry;
#endif
} xls_sem_key_paths;
enum { XLS_SEM_KEY_FINAL_MODULE=3 };
static int xlsSemKeySource(xstrbuf* key,const char* path,xls_sem_key_paths* paths)
{
    if(!path) return xlsSemKeyNumber(key,0) && xlsSemKeyNumber(key,0);
    if(path==paths->last) return xlsSemKeyNumber(key,0) && xlsSemKeyNumber(key,paths->lastId);
    xbytesview name={(const unsigned char*)path,strlen(path)};
    size_t id;int added;
    if(!xlsKeyPathIntern(&paths->paths,name,&id,&added))return 0;
    paths->last=path; paths->lastId=id;
    if(!added)return xlsSemKeyNumber(key,0) && xlsSemKeyNumber(key,id);
    if(!xlsSemKeyNumber(key,1) || !xlsSemKeyNumber(key,id) || !xlsSemKeyText(key,path))return 0;
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
    if(paths->geometry)xlsSemGeometryPath(paths->geometry,path,id);
#endif
    return 1;
}
static int xlsSemKeyNodePaths(xstrbuf* key,const XL6_AstNode* node,size_t depth,int module,xls_sem_key_paths* paths,int lexical)
{
    if(depth>512)return 0;
    if(!node)return xlsSemKeyNumber(key,0);
    if(!xlsSemKeyNodeScalars(key,node))return 0;
    xls_sem_raw* raw=NULL;
    if(paths->raw && lexical){
        xls_sem_raw value={(XL6_AstNode*)node,node->kind,node->text,node->children,node->childCount,0,0};
        if(!xrtArrayPush(paths->raw,&value))return 0;
        raw=xrtArrayGet(paths->raw,paths->raw->Count-1);
    }
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
    if(!xlsSemKeyText(key,node->compiledPackageLink))return 0;
#endif
    if(!xlsSemKeyTextAt(key,node->text,raw) || !xlsSemKeyText(key,node->doc) ||
       !xlsSemKeySource(key,xl6AstSourcePath(node),paths) || !xlsSemKeyNumber(key,node->literalData!=NULL) ||
       (node->literalData && !xlsSemKeyBytes(key,node->literalData,node->literalSize)))return 0;
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
    if(paths->geometry){
        XL6_SymbolId callable=0;
        if(module==1 && depth==1 && lexical){
            paths->geometry->owner=xlsSemFunction(node) ? node->semanticSymbolId : 0;
            if((node->kind==XL6_AST_FUNC || node->kind==XL6_AST_EXPORT_FUNC) && !xl6SemFuncIsGeneric(node))callable=node->semanticSymbolId;
        }
        xlsSemGeometryRecord(paths->geometry,node,xl6AstSourcePath(node) ? paths->lastId : 0,callable);
    }
#endif
    if(!xlsSemKeyNodePaths(key,node->inferredType,depth+1,0,paths,0) || !xlsSemKeyNodePaths(key,node->semanticDeclaredType,depth+1,0,paths,0))return 0;
    for(size_t i=0;i<node->childCount;++i) {
        if(module==XLS_SEM_KEY_FINAL_MODULE && !depth && xlsSemFunction(node->children[i])){
            const XL6_AstNode* function=node->children[i];
            if(!xlsSemKeyNumber(key,UINT64_MAX) || !xlsSemKeyNumber(key,function->kind) ||
               !xlsSemKeyNumber(key,function->semanticSymbolId) || !xlsSemKeyText(key,xl6SemFuncName(function)))return 0;
            continue;
        }
        /* Only direct module functions omit their bodies in this environment
         * key. Classes, aliases, globals and default expressions stay exact. */
        if(((module==1 && depth==1) || (module==2 && depth==0)) && xlsSemFunction(node) && i==3) { if(!xlsSemKeyNumber(key,0)) return 0; }
        else if(!xlsSemKeyNodePaths(key,node->children[i],depth+1,module,paths,lexical)) return 0;
    }
    return 1;
}
static int xlsSemKeyNode(xstrbuf* key,const XL6_AstNode* node,size_t depth,int module)
{
    xls_sem_key_paths paths={0};
    int okay=xlsSemKeyNodePaths(key,node,depth,module,&paths,1);
    xlsKeyPathMapRelease(&paths.paths);
    return okay;
}
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
static int xlsSemKeyGeometry(xls_sem_memo* memo,const XL6_AstNode* root,const xls_sem_memo* previous,int enabled)
{
    size_t limit=enabled ? xlsSemGeometryBudget() : 0;
    if(limit<sizeof(xls_sem_geometry))return xlsSemKeyNode(&memo->context,root,0,1);
    xls_sem_geometry_capture capture={.previous=previous ? previous->geometry : NULL,.limit=limit,.pathsSame=1};
    xls_sem_key_paths paths={.geometry=&capture};
    if(!xlsKeyPathMapInit(&paths.paths))return 0;
    int okay=xlsSemKeyNodePaths(&memo->context,root,0,1,&paths,1);
    if(okay)memo->geometry=xlsSemGeometryFinish(&capture,&paths.paths.map,paths.paths.count);
    else xlsSemGeometryRelease(capture.fresh);
    xlsKeyPathMapRelease(&paths.paths);
    if(memo->geometry){memo->geometryWork.bytes=memo->geometry->bytes;
        if(previous && memo->geometry==previous->geometry)++memo->geometryWork.reused;else ++memo->geometryWork.captured;
    }else ++memo->geometryWork.declined;
    return okay;
}
#endif
static int xlsSemKeyNodeRaw(xstrbuf* key,const XL6_AstNode* node,xarray* raw)
{
    xls_sem_key_paths paths={.raw=raw};
    int okay=xlsSemKeyNodePaths(key,node,0,0,&paths,1);
    xlsKeyPathMapRelease(&paths.paths);
    return okay;
}
/* IR keys retain the same complete non-coordinate facts,but pack each
 * node envelope once. Missing type trees are in the envelope;no repeated
 * tiny presence/length encodings or extra AST traversal are needed. */
typedef struct xls_ir_path_slot {const char* path;size_t id;} xls_ir_path_slot;
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
typedef struct xls_ir_key_observer_scope {
    struct xls_ir_key_observer_scope* previous;const XL6_AstNode* root;
    xls_ir_key_entity_observer observe;void* user;
    int dependenciesOnly;
} xls_ir_key_observer_scope;
typedef struct xls_ir_key_entity_slot {
    XL6_SymbolId symbol;
    uint64_t identity;
} xls_ir_key_entity_slot;
static _Thread_local xls_ir_key_observer_scope* xlsActiveIrKeyObserver;
#endif
typedef struct xls_ir_key_paths {
    xls_key_path_dictionary paths;size_t recent,visited;xls_ir_path_slot slots[4];
    xls_ir_key_mode mode;uint32_t regionBase;
    const xls_lexical_symbols* symbols;
    const xls_entity_view* entities;
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
    xls_ir_key_entity_observer observe;void* observerUser;
    int dependenciesOnly;
    xls_ir_key_entity_slot entitySlots[8];
#endif
} xls_ir_key_paths;
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
static uint64_t xlsIrKeyEntity(xls_ir_key_paths* paths,XL6_SymbolId symbol)
{
    if(!symbol){
        if(paths->observe && !paths->dependenciesOnly)paths->observe(paths->observerUser,0,0);
        return 0;
    }
    /* The view is immutable for this encoding. Keep recent hits and misses
     * by native symbol, including an identity of zero. Every dependency is
     * observed on admission; an eviction only repeats that notification. */
    xls_ir_key_entity_slot* slot=&paths->entitySlots[symbol%8];
    int hit=slot->symbol==symbol;
    if(!hit)*slot=(xls_ir_key_entity_slot){symbol,xlsEntityViewSymbol(paths->entities,symbol)};
    if(paths->observe && (!paths->dependenciesOnly || !hit))
        paths->observe(paths->observerUser,symbol,slot->identity);
    return slot->identity;
}
#endif
static int xlsIrKeyPath(xls_ir_key_paths* paths,const char* path,size_t* id,size_t* bytes,int* added)
{
    *id=*bytes=0;*added=0;if(!path)return 1;
    /* Addresses accelerate only this synchronous read of immutable strings.
     * Full path bytes still define the canonical dictionary identity. */
    for(size_t i=0;i<4;++i)if(paths->slots[i].path==path){*id=paths->slots[i].id;return 1;}
    xbytesview key={(const unsigned char*)path,strlen(path)};
    if(!xlsKeyPathIntern(&paths->paths,key,id,added))return 0;
    if(*added)*bytes=key.Size;
    paths->slots[paths->recent++%4]=(xls_ir_path_slot){path,*id};return 1;
}
static inline int xlsIrKeyAppend(xstrbuf* key,const uint64_t* packed,size_t bytes,
    const XL6_AstNode* node,size_t textBytes,size_t docBytes,const char* path,size_t pathBytes)
{
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
    /* Ordinary nodes carry only the scalar batch, an optional spelling and
     * two zero varints (absent package link, length zero). Use existing
     * capacity only. Growth still follows the individual writes below. */
    size_t limit=key->Capacity<XLS_SEM_KEY_BYTES ? key->Capacity : XLS_SEM_KEY_BYTES;
    if(!node->compiledPackageLink && !docBytes && !pathBytes && !node->literalData &&
       key->Size<=limit && bytes+2<=limit-key->Size && textBytes<=limit-key->Size-bytes-2){
        char* dst=key->Data+key->Size;
        memcpy(dst,packed,bytes);
        if(textBytes)memcpy(dst+bytes,node->text,textBytes);
        key->Size+=bytes+textBytes+2;
        /* XRT reserves the terminator separately from the payload. */
        memset(key->Data+key->Size-2,0,3);
        return 1;
    }
#endif
    if(!xlsSemKeyBytes(key,packed,bytes) ||
       (textBytes && !xlsSemKeyBytes(key,node->text,textBytes)) || (docBytes && !xlsSemKeyBytes(key,node->doc,docBytes)) ||
       (pathBytes && !xlsSemKeyBytes(key,path,pathBytes)) ||
       (node->literalData && !xlsSemKeyBytes(key,node->literalData,node->literalSize)))return 0;
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
    if(!xlsSemKeyText(key,node->compiledPackageLink))return 0;
#endif
    return 1;
}
static int xlsIrKeyNode(xstrbuf* key,const XL6_AstNode* node,size_t depth,int lexical,xls_ir_key_paths* paths)
{
    if(depth>512 || ((++paths->visited&63u)==0 && xlsFrontendCancelPoint(XLS_CANCEL_IR_NODE,1)))return 0;
    if(!node){uint64_t absent=0;return xlsSemKeyBytes(key,&absent,sizeof(absent));}
    if(node->source && node->source->completionQuery)return 0;
    uint64_t fields[XLS_SEM_KEY_FIELDS+4],packed[1+XLS_SEM_KEY_FIELDS+4];
    xlsSemKeyScalars(node,fields);size_t id,pathBytes,textBytes=node->text ? strlen(node->text) : 0,docBytes=node->doc ? strlen(node->doc) : 0;int added;
    if(lexical && (paths->mode==XLS_IR_KEY_FUNCTION || paths->mode==XLS_IR_KEY_ENVIRONMENT)){
        /* Slots17/18 are the two explicitly listed execution-region fields
         * in xlsSemKeyScalars. No other semantic annotation is normalized.
         * Zero is an absent target,distinct from the callable's own region. */
        for(size_t i=17;i<=18;++i){
            if(paths->mode==XLS_IR_KEY_ENVIRONMENT)fields[i]=0;
            else if(fields[i]){
                if(fields[i]<paths->regionBase)return 0;
                fields[i]=fields[i]-paths->regionBase+1;
            }
        }
    }
    const char* path=xl6AstSourcePath(node);if(!xlsIrKeyPath(paths,path,&id,&pathBytes,&added))return 0;
    fields[XLS_SEM_KEY_FIELDS]=textBytes;fields[XLS_SEM_KEY_FIELDS+1]=docBytes;
    fields[XLS_SEM_KEY_FIELDS+2]=id;fields[XLS_SEM_KEY_FIELDS+3]=pathBytes;
    uint64_t envelope=UINT64_C(1)<<63;
    if(lexical && paths->mode==XLS_IR_KEY_FUNCTION){
        /* Explicit declaration slots and absolute IDs are separate domains.
         * Fact-type subtrees keep their complete original symbol identity. */
        for(size_t i=7;i<=10;++i)if(fields[i]){
            int local=0;fields[i]=xlsLexicalSymbolKey(paths->symbols,(XL6_SymbolId)fields[i],&local);
            if(local)envelope|=UINT64_C(1)<<(40+i-7);
        }
    }
    if(paths->mode==XLS_IR_KEY_FUNCTION && paths->entities){
        for(size_t i=7;i<=10;++i){
            if(lexical && (envelope&(UINT64_C(1)<<(40+i-7))))continue;
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
            uint64_t identity=xlsIrKeyEntity(paths,(XL6_SymbolId)fields[i]);
#else
            uint64_t identity=fields[i] ? xlsEntityViewSymbol(paths->entities,(XL6_SymbolId)fields[i]) : 0;
#endif
            if(identity){fields[i]=identity;envelope|=UINT64_C(1)<<(44+i-7);}
        }
    }
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
    if(lexical && paths->mode==XLS_IR_KEY_FUNCTION && fields[XLS_SEM_RECEIVER_KEY_FIELD]){
        int local=0;fields[XLS_SEM_RECEIVER_KEY_FIELD]=xlsLexicalSymbolKey(paths->symbols,(XL6_SymbolId)fields[XLS_SEM_RECEIVER_KEY_FIELD],&local);
        if(local)envelope|=UINT64_C(1)<<48;
    }
    if(paths->mode==XLS_IR_KEY_FUNCTION && paths->entities && !(envelope&(UINT64_C(1)<<48))){
        uint64_t identity=xlsIrKeyEntity(paths,(XL6_SymbolId)fields[XLS_SEM_RECEIVER_KEY_FIELD]);
        if(identity){fields[XLS_SEM_RECEIVER_KEY_FIELD]=identity;envelope|=UINT64_C(1)<<49;}
    }
#endif
    if(node->text)envelope|=UINT64_C(1)<<32;
    if(node->doc)envelope|=UINT64_C(1)<<33;
    if(node->literalData)envelope|=UINT64_C(1)<<34;
    if(node->inferredType)envelope|=UINT64_C(1)<<35;
    if(node->semanticDeclaredType)envelope|=UINT64_C(1)<<36;
    if(added)envelope|=UINT64_C(1)<<37;
    size_t count=1;
    /* Each field has a different presence pattern. Give the branch
     * predictor a separate site per field in the low 32 envelope bits. */
    _Static_assert(XLS_SEM_KEY_FIELDS+4<=32,"IR scalar bits overlap presence flags");
#if defined(__clang__)
#pragma clang loop unroll(full)
#elif defined(__GNUC__) && __GNUC__ >= 8
#pragma GCC unroll 32
#endif
    for(size_t i=0;i<sizeof(fields)/sizeof(*fields);++i)if(fields[i]){envelope|=UINT64_C(1)<<i;packed[count++]=fields[i];}
    packed[0]=envelope;
    if(!xlsIrKeyAppend(key,packed,count*sizeof(*packed),node,textBytes,docBytes,path,pathBytes))return 0;
    if((node->inferredType && !xlsIrKeyNode(key,node->inferredType,depth+1,0,paths)) ||
       (node->semanticDeclaredType && !xlsIrKeyNode(key,node->semanticDeclaredType,depth+1,0,paths)))return 0;
    for(size_t i=0;i<node->childCount;++i){
        const XL6_AstNode* child=paths->mode==XLS_IR_KEY_MODULE && depth==1 && xlsSemFunction(node) && i==3 ? NULL : node->children[i];
        if(!xlsIrKeyNode(key,child,depth+1,lexical,paths))return 0;
    }
    return 1;
}
static int xlsIrAstKey(xstrbuf* key,const XL6_AstNode* node,xls_ir_key_mode mode,const xls_lexical_symbols* symbols,const xls_entity_view* entities)
{
    if(!key || mode<XLS_IR_KEY_EXACT || mode>XLS_IR_KEY_ENVIRONMENT || xlsFrontendCancelObserved())return 0;
    if(mode==XLS_IR_KEY_FUNCTION && (!xlsSemFunction(node) || !node->semanticRegionId))return 0;
    xls_ir_key_paths paths={.mode=mode,.regionBase=mode==XLS_IR_KEY_FUNCTION ? node->semanticRegionId : 0,.symbols=symbols,.entities=entities};
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
    if(xlsActiveIrKeyObserver && xlsActiveIrKeyObserver->root==node){
        paths.observe=xlsActiveIrKeyObserver->observe;paths.observerUser=xlsActiveIrKeyObserver->user;
        paths.dependenciesOnly=xlsActiveIrKeyObserver->dependenciesOnly;
    }
#endif
    int okay=xlsSemKeyNumber(key,mode) && xlsIrKeyNode(key,node,0,1,&paths);
    xlsKeyPathMapRelease(&paths.paths);
    return okay;
}
int xlsFrontendIrAstKeySymbols(xstrbuf* key,const XL6_AstNode* node,const xls_lexical_symbols* symbols)
{
    return symbols && symbols->ready && symbols->root==node && xlsIrAstKey(key,node,XLS_IR_KEY_FUNCTION,symbols,NULL);
}
int xlsFrontendIrAstKeyEntities(xstrbuf* key,const XL6_AstNode* node,const xls_lexical_symbols* symbols,const xls_entity_view* entities)
{return symbols && symbols->ready && symbols->root==node && xlsIrAstKey(key,node,XLS_IR_KEY_FUNCTION,symbols,entities);}
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
static int xlsIrAstKeyObserve(xstrbuf* key,const XL6_AstNode* node,
    const xls_lexical_symbols* symbols,const xls_entity_view* entities,
    xls_ir_key_entity_observer observe,void* user,int dependenciesOnly)
{
    xls_ir_key_observer_scope scope={xlsActiveIrKeyObserver,node,observe,user,dependenciesOnly};
    xlsActiveIrKeyObserver=&scope;
    int okay=xlsFrontendIrAstKeyEntities(key,node,symbols,entities);
    xlsActiveIrKeyObserver=scope.previous;return okay;
}
int xlsFrontendIrAstKeyEntitiesObserved(xstrbuf* key,const XL6_AstNode* node,
    const xls_lexical_symbols* symbols,const xls_entity_view* entities,
    xls_ir_key_entity_observer observe,void* user)
{return xlsIrAstKeyObserve(key,node,symbols,entities,observe,user,0);}

int xlsFrontendIrAstKeyEntityDependencies(xstrbuf* key,const XL6_AstNode* node,
    const xls_lexical_symbols* symbols,const xls_entity_view* entities,
    xls_ir_key_entity_observer observe,void* user)
{return xlsIrAstKeyObserve(key,node,symbols,entities,observe,user,1);}
#endif
int xlsFrontendIrAstKey(xstrbuf* key,const XL6_AstNode* node,xls_ir_key_mode mode)
{
    if(mode!=XLS_IR_KEY_FUNCTION)return xlsIrAstKey(key,node,mode,NULL,NULL);
    xls_lexical_symbols symbols={0};
    int okay=xlsLexicalSymbolsBuild(&symbols,node,XLS_LEXICAL_SYMBOL_BYTES) && xlsFrontendIrAstKeySymbols(key,node,&symbols);
    xlsLexicalSymbolsClear(&symbols);return okay;
}
static int xlsSemEqualKey(const xstrbuf* a,const xstrbuf* b)
{ return a->Size==b->Size && (!a->Size || !memcmp(a->Data,b->Data,a->Size)); }
static int xlsSemGlobalState(XL6_SemContext* ctx,xstrbuf* key)
{
    if(!ctx->scope || ctx->scope->parent || ctx->flowFactCount) return 0;
    uint64_t state[]={ctx->currentReturnTypesValid,ctx->captureBoundaryAllowsCapture,ctx->inClassCreate,
        ctx->loopDepth,ctx->catchDepth,ctx->generatorDepth,ctx->suppressDefiniteAssignment};
    if(!xlsSemKeyBytes(key,state,sizeof(state)) || !xlsSemKeyText(key,ctx->implicitSelfName) ||
       !xlsSemKeyNumber(key,ctx->types.count) || ctx->directCallCallee) return 0;
    /* These leading entries would all take the FUNC continue below. */
    size_t first=0;
#ifdef XLS_SEM_FUNCTION_PREFIX
    first=ctx->scope->xlsFunctionPrefix;
#endif
    for(size_t i=first;i<ctx->scope->count;++i) {
        const XL6_Symbol* symbol=&ctx->scope->items[i];
        if(symbol->kind==XL6_SYM_FUNC) continue;
        if(!xlsSemKeyText(key,symbol->name) || !xlsSemKeyNumber(key,symbol->id) ||
           !xlsSemKeyNumber(key,symbol->kind) || !xlsSemKeyNumber(key,symbol->definitelyAssigned) ||
           !xlsSemKeyNode(key,symbol->type,0,0)) return 0;
    }
    return 1;
}
#include "analysis/frontend_sem_reads.inc"
#include "analysis/frontend_sem_effects.inc"
static int xlsSemSourcePoolVisit(const XL6_AstNode* node,xmap* sources,const XL6_AstSource** last,size_t depth)
{
    if(!node || depth>512) return 0;
    const XL6_AstSource* source=node->source;
    if(source && source!=*last){
        /* A source object keeps its path for the entire walk. A different
         * object still goes through the exact path map so its first pin wins. */
        const char* path=xl6AstSourcePath(node);
        if(path){
            xbytesview key={(const unsigned char*)path,strlen(path)};
            if(!xrtMapHas(sources,key)){
                XL6_AstNode* pin=xl6AstNew(XL6_AST_MODULE,NULL); if(!pin) return 0;
                xl6AstCopySource(pin,node);
                if(!xrtMapSet(sources,key,&pin)){xl6AstFree(pin);return 0;}
            }
        }
        *last=source;
    }
    for(size_t i=0;i<node->childCount;++i) if(!xlsSemSourcePoolVisit(node->children[i],sources,last,depth+1)) return 0;
    return 1;
}
static int xlsSemSourcePool(const XL6_AstNode* root,xmap* sources)
{
    const XL6_AstSource* last=NULL;
    return xlsSemSourcePoolVisit(root,sources,&last,0);
}
static void xlsSemSourceUnpin(xbytesview key,void* value,void* user)
{ (void)key; (void)user; xl6AstFree(*(XL6_AstNode**)value); }
static void xlsSemMemoBegin(XL6_SemContext* ctx)
{
    xls_sem_build* build=xlsActiveSemBuild;
    if(!build) return;
    build->begun=1;
    if(!build->memo || (ctx->diags && ctx->diags->count)) return;
    int candidate=0;
    for(size_t i=0;i<ctx->root->childCount && !candidate;++i) candidate=xlsSemCandidate(ctx->root->children[i]) || (xlsRawBodyBinding(ctx->root->children[i]) && xlsRawBodyBinding(ctx->root->children[i])->deferred);
    if(!candidate) return;
    xls_sem_memo* m=build->memo;
    m->symbolFloor=ctx->nextSymbolId;
    if(!xrtArrayResize(&m->entries,ctx->root->childCount) || m->entries.Capacity>XLS_SEM_MEMO_BYTES/sizeof(xls_sem_entry)) return;
    m->bytes=m->entries.Capacity*sizeof(xls_sem_entry);
    if(!xlsSemKeyText(&m->context,ctx->moduleName) || !xlsSemKeyNumber(&m->context,ctx->captureIndex) ||
       !xlsSemKeyNumber(&m->context,ctx->nextSymbolId) || !xlsSemKeyNumber(&m->context,ctx->types.nextId) ||
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
       !xlsSemKeyGeometry(m,ctx->root,build->baseline,!ctx->completionQuery && !build->deferredQuery) ||
#else
       !xlsSemKeyNode(&m->context,ctx->root,0,1) ||
#endif
       !xlsSemGlobalState(ctx,&m->context))return;
    size_t cursorPrefix=m->context.Size;
    if(!xlsSemKeyNumber(&m->context,ctx->completionQuery!=NULL) ||
       (ctx->completionQuery && !xlsSemKeyText(&m->context,ctx->completionQuery->path)) ||
       m->context.Capacity>XLS_SEM_MEMO_BYTES-m->bytes) return;
    m->bytes+=m->context.Capacity;
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
    if(m->geometry){
        if(m->geometry->bytes<=XLS_SEM_MEMO_BYTES-m->bytes)m->bytes+=m->geometry->bytes;
        else{xlsSemGeometryRelease(m->geometry);m->geometry=NULL;m->geometryWork.bytes=0;++m->geometryWork.declined;}
    }
#endif
    if(!xlsSemSourcePool(ctx->root,&build->sources)) return;
    if(ctx->completionQuery && ctx->completionQuery->parsed==1 && ctx->completionQuery->replacement.known &&
       ctx->completionQuery->replacement.endOffset>=ctx->completionQuery->replacement.startOffset) {
        const XL6_CompletionQuery* query=ctx->completionQuery;
        xls_sem_cursor cursor={query->path,query->replacement.startOffset,query->replacement.endOffset};
        XL6_AstNode* const* pin=query->path ? xrtMapConstGet(&build->sources,(xbytesview){(const unsigned char*)query->path,strlen(query->path)}) : NULL;
        if(pin && xlsSemCursorSource((*pin)->source,&cursor)) build->queryCursor=cursor;
    }
    for(size_t i=0;i<ctx->root->childCount;++i) {
        const XL6_AstNode* node=ctx->root->children[i]; if(!xlsSemFunction(node)) continue;
        if(!xrtMapSet(&build->slots,(xbytesview){(const unsigned char*)&node,sizeof(node)},&i)) return;
    }
    build->enabled=1;
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
    build->effectContext=ctx;build->effectsCompatible=!build->baseline || build->baseline->effectsComplete;
#endif
    build->compatible=build->baseline && !strcmp(m->path,build->baseline->path) &&
        xlsSemEqualKey(&m->context,&build->baseline->context) && m->entries.Count==build->baseline->entries.Count;
    if(ctx->completionQuery && build->baseline && build->baseline->cursorSeed){
        /* Match the ordinary context including mode and types. Only the
         * cursor-specific suffix has no counterpart in the ordinary memo. */
        const xstrbuf* key=&build->baseline->context;
        build->compatible=key->Size==cursorPrefix+1 && key->Data[cursorPrefix]==0 &&
            !memcmp(key->Data,m->context.Data,cursorPrefix) && !strcmp(m->path,build->baseline->path) &&
            m->entries.Count==build->baseline->entries.Count;
    }
    if(build->compatible) ++build->work.contextHits;
    m->trackInputs=!ctx->completionQuery && !build->deferredQuery;
    m->inputSame=m->trackInputs && build->compatible;
    m->indexedCursor=ctx->completionQuery && ctx->captureIndex;
    xlsSemReadContextBegin(build,ctx);
    if(build->deferredQuery || (xlsRawBodyScopeCurrent() && xlsRawBodyScopeCurrent()->ordinary))m->raw=xlsRawMemoCreate(m->entries.Count);
}
static size_t xlsSemBom(const xls_text* text)
{ return xlsTextSize(text)>=3 && !memcmp(xlsTextData(text),"\xef\xbb\xbf",3) ? 3 : 0; }
static int xlsSemMovePoint(const xls_sem_move* move,size_t input,int ending,size_t* output,int* line,int* column)
{
    if(input>xlsTextSize(move->oldText)-move->oldSkip) return 0;
    size_t raw=input+move->oldSkip;
    if(move->changed) {
        if(raw>move->start && raw<move->end) return 0;
        if(raw>=move->end && !(ending && raw==move->start && move->start==move->end)) raw=(size_t)((int64_t)raw+move->delta);
    }
    if(raw<move->newSkip || !xlsTextCompilerPosition(move->newText,raw,line,column)) return 0;
    *output=raw-move->newSkip; return 1;
}
static int xlsSemMoveRange(const xls_sem_move* move,XL6_AstRange input,XL6_AstRange* output)
{
    *output=input;
    if(!input.known || !move->changed || (move->oldSkip==move->newSkip && input.endOffset+move->oldSkip<move->start)) return 1;
    if(move->changed && input.startOffset==input.endOffset && input.startOffset+move->oldSkip==move->start) return 0;
    return xlsSemMovePoint(move,input.startOffset,0,&output->startOffset,&output->startLine,&output->startColumn) &&
        xlsSemMovePoint(move,input.endOffset,1,&output->endOffset,&output->endLine,&output->endColumn);
}
static int xlsSemMoveNode(const XL6_AstNode* in,XL6_AstNode* out,void* user)
{
    const xls_sem_move* move=user; const char* path=xl6AstSourcePath(in);
    if(!path || strcmp(path,move->path)) return 1;
    if(!xlsSemMoveRange(move,in->range,&out->range) || !xlsSemMoveRange(move,in->tokenRange,&out->tokenRange)) return 0;
    if(in->line) {
        if(!in->tokenRange.known || in->line!=in->tokenRange.startLine || in->column!=in->tokenRange.startColumn) return 0;
        out->line=out->tokenRange.startLine; out->column=out->tokenRange.startColumn;
    }
    return 1;
}
static int xlsSemRawNodes(XL6_AstNode* node,xarray* nodes,size_t depth)
{
    if(!node || depth>512) return 0;
    xls_sem_raw raw={node,node->kind,node->text,node->children,node->childCount,0,0};
    if(!xrtArrayPush(nodes,&raw)) return 0;
    for(size_t i=0;i<node->childCount;++i) if(!xlsSemRawNodes(node->children[i],nodes,depth+1)) return 0;
    return 1;
}
static int xlsSemShapeNode(const XL6_AstNode* node,const xarray* nodes,const xstrbuf* key,size_t* at,size_t depth)
{
    if(!node || depth>512) return 0;
    const xls_sem_raw* raw=xrtArrayConstGet(nodes,(*at)++);
    /* The real checker can replace/free a lexical child (implicit stdlib
     * methods, typed literals). Walk only the current tree. Never inspect
     * the old pointers before proving they still name the current node. */
    if(!raw || node!=raw->node || node->kind!=raw->kind || node->text!=raw->text || node->children!=raw->children || node->childCount!=raw->count) return 0;
    /* The checker may free and replace text at the SAME allocator address.
     * Read only current text and the already owned pre-check key bytes. Raw
     * offsets survive key growth;no old freed pointer is dereferenced. */
    if(!key || raw->textOffset>key->Size || raw->textSize>key->Size-raw->textOffset ||
       (node->text && (strlen(node->text)!=raw->textSize || memcmp(node->text,key->Data+raw->textOffset,raw->textSize))))return 0;
    for(size_t i=0;i<node->childCount;++i) if(!xlsSemShapeNode(node->children[i],nodes,key,at,depth+1)) return 0;
    return 1;
}
static int xlsSemSameShape(const XL6_AstNode* node,const xarray* nodes,const xstrbuf* key)
{ size_t at=0; return xlsSemShapeNode(node,nodes,key,&at,0) && at==nodes->Count; }
static void xlsSemFactsFree(xarray* facts)
{
    xlsSemPackageFactsFree(facts);
    for(size_t i=0;i<facts->Count;++i) { xls_sem_fact* fact=xrtArrayGet(facts,i); xl6AstFree(fact->inferred); xl6AstFree(fact->declaredType); }
    xrtArrayUnit(facts);
}
static xls_sem_unit* xlsSemUnitRetain(xls_sem_unit* unit)
{ if(unit) xrtAtomic32FetchAdd(&unit->references,1,XMEMORY_RELAXED); return unit; }
static void xlsSemProofDestroy(xls_sem_proof* proof);
static void xlsSemUnitRelease(xls_sem_unit* unit)
{
    if(unit && xrtAtomic32FetchSub(&unit->references,1,XMEMORY_ACQ_REL)==1){
        xlsSemProofDestroy(unit->proof);
        if(!unit->cursor.path && unit->types){xlsSemPackageFactsFree(&unit->facts);xrtArrayUnit(&unit->facts);xlsAstInternDestroy(unit->types);}
        else{xlsSemFactsFree(&unit->facts);if(unit->cursor.path)xrtFree(unit->cursorPath);}
        xlsSemReadsDestroy(unit->reads);
        xrtFree(unit);
    }
}

#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
#include "analysis/frontend_sem_ir.inc"
#else
int xlsFrontendSemMemoIndexEquivalent(const xls_sem_memo* memo,const XL6_AstNode* root,
    const xls_sem_memo* previous,const XL6_AstNode* previousRoot,size_t slot,size_t* count)
{(void)memo;(void)root;(void)previous;(void)previousRoot;(void)slot;if(count)*count=0;return 0;}
int xlsFrontendSemMemoIndexShifted(const xls_sem_memo* memo,const XL6_AstNode* root,
    const xls_sem_memo* previous,const XL6_AstNode* previousRoot,size_t slot)
{(void)memo;(void)root;(void)previous;(void)previousRoot;(void)slot;return 0;}
int xlsFrontendSemMemoHasOffsetViews(const xls_sem_memo* memo)
{(void)memo;return 0;}
int64_t xlsFrontendSemMemoByteOffset(const xls_sem_memo* memo,const XL6_AstNode* root,size_t slot)
{(void)memo;(void)root;(void)slot;return 0;}
int xlsFrontendSemMemoLineOffset(const xls_sem_memo* memo,const XL6_AstNode* root,size_t slot)
{(void)memo;(void)root;(void)slot;return 0;}
int xlsFrontendSemMemoHasLineOffsets(const xls_sem_memo* memo)
{(void)memo;return 0;}
XL6_AstNode* xlsFrontendSemMemoAbsoluteAst(const xls_sem_memo* memo,const XL6_AstNode* root)
{(void)memo;(void)root;return NULL;}
#endif
#include "analysis/frontend_sem_view.inc"
typedef struct xls_sem_type_copy {
    const XL6_AstNode* root;
    xls_ast_clone_options options;
} xls_sem_type_copy;
static int xlsSemTypeTransform(const XL6_AstNode* in,XL6_AstNode* out,void* user)
{
    xls_sem_type_copy* copy=user;
    return in==copy->root || !copy->options.transform || copy->options.transform(in,out,copy->options.user);
}
static XL6_AstSource* xlsSemTypeSource(const XL6_AstSource* in,void* user)
{ xls_sem_type_copy* copy=user; return copy->options.targetSource(in,copy->options.user); }
static size_t xlsSemTypeProjectionMark(void* user);
static int xlsSemTypeProjectionReplay(void* user,size_t begin,size_t count);
static const xls_ast_tree_projection xlsSemTypeProjection={xlsSemTypeProjectionMark,xlsSemTypeProjectionReplay};
static int xlsSemCopyFactTypesWithCursor(xarray* facts,const xls_ast_clone_options* options,
    xls_ast_cursor_source_policy policy,void* policyUser,size_t* bytes,int pooled,int* attempted,int shareLeaves,
    xls_ast_tree_work* treeWork,xls_sem_function_scratch* scratch)
{
    if(attempted)*attempted=0;
    if(treeWork)*treeWork=(xls_ast_tree_work){0};
    /* Borrow input type pointers only while gathering. Clear them before any
     * failure can make the caller destroy this output array. One clone owns
     * every copied type, sharing its source map across the whole function. */
    xarray localTypes={0},localSlots={0};
    xarray* types=scratch ? &scratch->types : &localTypes;
    xarray* slots=scratch ? &scratch->slots : &localSlots;
    int okay=(types->ItemSize || xrtArrayInit(types,sizeof(XL6_AstNode*))) &&
        (slots->ItemSize || xrtArrayInit(slots,sizeof(XL6_AstNode**)));
    for(size_t i=0;i<facts->Count;++i) {
        xls_sem_fact* fact=xrtArrayGet(facts,i);
        XL6_AstNode** fields[]={&fact->inferred,&fact->declaredType};
        for(size_t j=0;okay && j<2;++j) if(*fields[j]) okay=xrtArrayPush(types,fields[j]) && xrtArrayPush(slots,&fields[j]);
    }
    for(size_t i=0;i<facts->Count;++i) { xls_sem_fact* f=xrtArrayGet(facts,i); f->inferred=f->declaredType=NULL; }
    *bytes=0;
    size_t packageBytes=0;
    int copied=0;
    if(!okay){xlsSemPackageFactsForget(facts);goto done;}
    if(!xlsSemPackageFactsCopy(facts,options->bytes,&packageBytes))goto done;
    if(!types->Count){copied=1;goto done;}
    XL6_AstNode root={.kind=XL6_AST_MODULE,.children=(XL6_AstNode**)types->Data,.childCount=types->Count};
    xls_sem_type_copy copy={&root,*options};
    xls_ast_clone_options cloneOptions={xlsSemTypeTransform,&copy,options->bytes-packageBytes,0,options->targetSource ? xlsSemTypeSource : NULL};
    XL6_AstNode* owned=NULL;int triedPool=0;xls_ast_tree_work trees={0};
    if(shareLeaves>1 && attempted)*attempted=1;
    if(cloneOptions.bytes && pooled && xlsActiveStorage){
        size_t budget=xlsFrontendSemStorageBudget();xls_ast_pool_work work={0};
        if(budget){
            triedPool=1;if(attempted)*attempted=1;
            owned=shareLeaves>1 ? xlsAstCloneFactTrees(&root,&cloneOptions,&xlsSemTypeProjection,budget,&work,&trees,bytes) : shareLeaves ? xlsAstCloneFactTypes(&root,&cloneOptions,policy,policyUser,budget,&work,NULL,bytes) :
                xlsAstClonePooled(&root,&cloneOptions,policy,policyUser,budget,&work,bytes);
        }
        if(owned){xlsActiveStorage->work.nodes+=work.nodes;xlsActiveStorage->work.pages+=work.pages;xlsActiveStorage->work.chargedBytes+=work.bytes;}
        else ++xlsActiveStorage->work.heapFallbacks;
    }
    if(cloneOptions.bytes && !owned && !triedPool)owned=shareLeaves>1 ? xlsAstCloneFactTrees(&root,&cloneOptions,&xlsSemTypeProjection,0,NULL,&trees,bytes) : shareLeaves ?
        xlsAstCloneFactTypes(&root,&cloneOptions,policy,policyUser,0,NULL,NULL,bytes) :
        xlsAstCloneWithCursorSource(&root,&cloneOptions,policy,policyUser,bytes);
    copied=owned!=NULL;
    if(copied && shareLeaves>1 && treeWork)*treeWork=trees;
    if(owned) {
        for(size_t i=0;i<slots->Count;++i) {
            XL6_AstNode** field=*(XL6_AstNode***)xrtArrayGet(slots,i); *field=owned->children[i];
        }
        owned->childCount=0; xl6AstFree(owned);
    }
    if(!copied)xlsSemPackageFactsFree(facts);
done:
    if(copied)*bytes+=packageBytes;
    if(scratch){types->Count=0;slots->Count=0;}
    else{xrtArrayUnit(types);xrtArrayUnit(slots);}
    return copied;
}
static int xlsSemCaptureTypes(xls_sem_unit* unit,size_t limit,size_t* bytes,xls_sem_function_scratch* scratch)
{
    xarray *types=&scratch->types,*slots=&scratch->slots,*facts=&unit->facts;
    *bytes=0;
    int okay=(types->ItemSize || xrtArrayInit(types,sizeof(const XL6_AstNode*))) &&
        (slots->ItemSize || xrtArrayInit(slots,sizeof(XL6_AstNode**)));
    for(size_t i=0;okay && i<facts->Count;++i){
        xls_sem_fact* f=xrtArrayGet(facts,i);XL6_AstNode** fields[]={&f->inferred,&f->declaredType};
        for(size_t j=0;okay && j<2;++j)if(*fields[j])okay=xrtArrayPush(types,fields[j]) && xrtArrayPush(slots,&fields[j]);
    }
    /* Unit facts borrow captured roots;only the immutable forest owns them.
     * Clear borrowed compiler inputs even if gathering or capture failed. */
    for(size_t i=0;i<facts->Count;++i){xls_sem_fact* f=xrtArrayGet(facts,i);f->inferred=f->declaredType=NULL;}
    if(okay && types->Count){
        xls_ast_intern_work work;
        unit->types=xlsAstInternCapture((const XL6_AstNode**)types->Data,types->Count,limit,1024u*1024u,&work);
        okay=unit->types!=NULL;
        if(okay){
            *bytes=(size_t)work.treeBytes;
            for(size_t i=0;i<slots->Count;++i)**(XL6_AstNode***)xrtArrayGet(slots,i)=(XL6_AstNode*)*(const XL6_AstNode**)xrtArrayGet(types,i);
        }
    }
    return okay;
}
static int xlsSemCaptureFacts(const xarray* nodes,xls_sem_unit* unit,size_t limit,size_t* bytes,int shareTypes,
    xls_sem_function_scratch* scratch)
{
    xarray* facts=&unit->facts;
    *bytes=0;
    if(!xrtArrayInit(facts,sizeof(xls_sem_fact)) || nodes->Count>limit/sizeof(xls_sem_fact) ||
       !xrtArrayResize(facts,nodes->Count) || facts->Capacity>limit/sizeof(xls_sem_fact)) return 0;
    *bytes=facts->Capacity*sizeof(xls_sem_fact);
    for(size_t i=0;i<nodes->Count;++i) {
        const XL6_AstNode* n=((const xls_sem_raw*)xrtArrayConstGet(nodes,i))->node;
        xls_sem_fact* f=xrtArrayGet(facts,i);
        *f=(xls_sem_fact){n->flags,n->semanticTypeId,n->semanticSymbolId,n->semanticDeclaredSymbolId,n->semanticTargetSymbolId,
            n->semanticCompoundOperatorSymbolId,n->semanticTypeAbiId,n->semanticCallKind,n->semanticLvalueKind,n->semanticOwnership,
            n->semanticExitKind,n->semanticScopeDepth,n->semanticTargetScopeDepth,n->semanticRegionId,n->semanticTargetRegionId,n->inferredType,n->semanticDeclaredType
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
            ,n->semanticReceiverSymbolId,n->compiledPackageError,n->compiledPackageRoot,NULL
#endif
        };
    }
    /* Foreground cursor/signature memos keep the original independent fact
     * representation. Static checks can retain the resource-saving forest.
     * No language,source,coordinate or private restoration rules differ. */
    size_t owned=0; int okay=shareTypes ? xlsSemCaptureTypes(unit,limit-*bytes,&owned,scratch) :
        xlsSemCopyFactTypesWithCursor(facts,&(xls_ast_clone_options){.bytes=limit-*bytes},
            NULL,NULL,&owned,0,NULL,0,NULL,scratch);
    *bytes+=owned;
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
    if(okay){size_t packages=0;okay=xlsSemPackageFactsCapture(nodes,facts,limit-*bytes,&packages);*bytes+=packages;}
#endif
    return okay;
}

#include "analysis/frontend_sem_proof.inc"

typedef struct xls_sem_apply {
    const xls_sem_moves* moves;
    xls_sem_move anchor;
    XL6_AstRange anchoredRange;
    const xarray* previous;
    xarray* positions;
    const xmap* sources;
    xls_sem_cursor previousCursor,currentCursor;
    size_t visited;
    int different;
    const xls_sem_symbol_span* symbols;
    XL6_SymbolId symbolStart;
    int symbolsChanged;
    XL6_SymbolId geometryOrigin;
} xls_sem_apply;
static int xlsSemInsideRange(XL6_AstRange range,XL6_AstRange outer)
{ return !range.known || (range.startOffset>=outer.startOffset && range.endOffset>=range.startOffset && range.endOffset<=outer.endOffset); }
static int xlsSemSameRange(XL6_AstRange a,XL6_AstRange b)
{ return a.known==b.known && a.startOffset==b.startOffset && a.endOffset==b.endOffset && a.startLine==b.startLine && a.endLine==b.endLine && a.startColumn==b.startColumn && a.endColumn==b.endColumn; }
static int xlsSemUnchangedUnlocated(const XL6_AstNode* node,const xls_sem_move* move)
{
    /* Synthetic types sometimes have only a call-site line/column. Without
     * provenance, leave them intact only if every coordinate precedes the
     * edit. Moving such a coordinate would require guessing its source. */
    if(!move->changed) return 1;
    if((node->range.known && node->range.endOffset+move->oldSkip>=move->start) ||
       (node->tokenRange.known && node->tokenRange.endOffset+move->oldSkip>=move->start)) return 0;
    if(node->line || node->column) {
        size_t at=0;
        if(node->line<1 || node->column<1 || !xlsTextOffset(move->oldText,(xls_position){(size_t)node->line-1,0},&at)) return 0;
        if(node->line==1) at=xlsSemBom(move->oldText);
        for(int column=1;column<node->column;++column) {
            uint32 scalar; size_t read;
            if(at>=xlsTextSize(move->oldText) || xrtUtf8Decode((xstrview){xlsTextData(move->oldText)+at,xlsTextSize(move->oldText)-at},&scalar,&read)!=XUTF_OK || scalar=='\r' || scalar=='\n') return 0;
            at+=read;
        }
        if(at>=move->start) return 0;
    }
    return 1;
}
static int xlsSemApplyPosition(const XL6_AstNode* in,XL6_AstNode* out,void* user)
{
    xls_sem_apply* apply=user; XL6_AstNode positioned=*in;
    if(apply->symbolsChanged){
        XL6_SymbolId* symbols[]={&out->semanticSymbolId,&out->semanticDeclaredSymbolId,&out->semanticTargetSymbolId,&out->semanticCompoundOperatorSymbolId};
        for(size_t i=0;i<4;++i)if(!xlsSemSymbolsBind(apply->symbols,apply->symbolStart,1,symbols[i]))return 0;
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
        if(!xlsSemSymbolsBind(apply->symbols,apply->symbolStart,1,&out->semanticReceiverSymbolId))return 0;
#endif
    }
    /* Most inferred primitive types have no coordinates. They cannot move,
     * so keep them out of the per-version coordinate table entirely. */
    if(!in->line && !in->column && !in->range.known && !in->tokenRange.known) return 1;
    if(apply->previous->Count) {
        const xls_sem_position* old=xrtArrayConstGet(apply->previous,apply->visited); if(!old) return 0;
        positioned.range=old->range; positioned.tokenRange=old->token; positioned.line=old->line; positioned.column=old->column;
    }
    out->range=positioned.range; out->tokenRange=positioned.tokenRange; out->line=positioned.line; out->column=positioned.column;
    const char* path=xl6AstSourcePath(&positioned);
    if(!path) {
        /* An unlocated type can remain unchanged only when its coordinates
         * precede every changed source's edit. Never guess which file owns
         * it or relocate it using a coincidentally matching line number. */
        if(apply->moves->changed==1 && !xlsSemUnchangedUnlocated(&positioned,&apply->moves->only)) return 0;
        if(apply->moves->changed>1) for(size_t i=0;i<apply->moves->changedSources.Count;++i)
            if(!xlsSemUnchangedUnlocated(&positioned,xrtArrayConstGet(&apply->moves->changedSources,i))) return 0;
    } else {
        const xls_sem_move* move=xrtMapConstGet(&apply->moves->paths,(xbytesview){(const unsigned char*)path,strlen(path)});
        if(!move) { if(apply->moves->changed) return 0; }
        else if(move->changed) {
            if(apply->anchor.path && !strcmp(path,apply->anchor.path) &&
               (positioned.range.known || positioned.tokenRange.known) &&
               xlsSemInsideRange(positioned.range,apply->anchoredRange) && xlsSemInsideRange(positioned.tokenRange,apply->anchoredRange)) move=&apply->anchor;
            if(!xlsSemMoveNode(&positioned,out,(void*)move)){
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
                xls_sem_build* build=xlsActiveSemBuild;xls_sem_position mapped;
                /* The same original context encoder proves ALL header values
                 * and traversal ordering. Geometry alone proves no semantic
                 * identity. The old type's full tuple must name an unambiguous
                 * lexical header origin,including source and native kind. */
                if(!build || !build->compatible || !build->memo->trackInputs || !build->baseline || !apply->geometryOrigin ||
                   !xlsSemGeometryPosition(build->baseline->geometry,build->memo->geometry,&positioned,apply->geometryOrigin,&mapped))return 0;
                out->range=mapped.range;out->tokenRange=mapped.token;out->line=mapped.line;out->column=mapped.column;
                ++build->memo->geometryWork.mapped;
#else
                return 0;
#endif
            }
        }
    }
    xls_sem_position next={out->range,out->tokenRange,out->line,out->column};
    if(!xlsSemSameRange(in->range,next.range) || !xlsSemSameRange(in->tokenRange,next.token) || in->line!=next.line || in->column!=next.column) apply->different=1;
    ++apply->visited;
    return apply->positions->Count<XLS_SEM_MEMO_BYTES/sizeof(next) && xrtArrayPush(apply->positions,&next);
}
static XL6_AstSource* xlsSemApplySource(const XL6_AstSource* source,void* user)
{
    xls_sem_apply* apply=user; if(!source->path) return NULL;
    XL6_AstNode* const* found=xrtMapConstGet(apply->sources,(xbytesview){(const unsigned char*)source->path,strlen(source->path)});
#ifdef XLS_NATIVE_AST_IMPORT_NAMESPACE
    /* The path index is for geometry. It may name another import instance. */
    if(found && !xlsAstSourceSameNamespace(source,(*found)->source))found=NULL;
#endif
    /* A cursor source cannot be silently copied with stale metadata when its
     * current private destination is missing. The clone rejects a self target. */
    return found ? (*found)->source : source->completionQuery ? (XL6_AstSource*)source : NULL;
}
static int xlsSemApplyCursorSource(const XL6_AstSource* in,const XL6_AstSource* target,void* user)
{
    const xls_sem_apply* apply=user;
    return apply->previousCursor.path && apply->currentCursor.path &&
        !strcmp(apply->previousCursor.path,apply->currentCursor.path) &&
        xlsSemCursorSource(in,&apply->previousCursor) && xlsSemCursorSource(target,&apply->currentCursor);
}
static xls_sem_apply xlsSemApplyBegin(const xls_sem_entry* entry,const xls_sem_moves* moves,const xmap* sources,
    xarray* positions,const XL6_AstNode* function,const xls_sem_cursor* cursor,XL6_SymbolId symbolStart,int symbolsChanged)
{
    xls_sem_apply apply={.moves=moves,.previous=&entry->positions,.positions=positions,.sources=sources,
        .previousCursor=entry->unit->cursor,.currentCursor=*cursor,.symbols=&entry->unit->symbols,
        .symbolStart=symbolStart,.symbolsChanged=symbolsChanged};
    const char* path=xl6AstSourcePath(function);
    const xls_sem_move* move=path ? xrtMapConstGet(&moves->paths,(xbytesview){(const unsigned char*)path,strlen(path)}) : NULL;
    XL6_AstRange before=entry->lexicalRange,after=function->range;
    /* A single source diff can span several independent edits. Within an
     * unchanged function, prove the complete original byte slice equal and
     * use its current lexical range as a local coordinate anchor. References
     * to types outside that function still need the ordinary source mapping. */
    if(move && move->changed && before.known && after.known && before.endOffset>=before.startOffset && after.endOffset>=after.startOffset &&
       before.endOffset<=xlsTextSize(move->oldText)-move->oldSkip && after.endOffset<=xlsTextSize(move->newText)-move->newSkip &&
       /* The ordinary mapping already preserves a function strictly inside
        * the identical prefix. A local anchor would turn that no-op into
        * repeated offset/line/scalar conversions. Keep ordinary per-type
        * mapping here,including references outside the function. */
       !(move->oldSkip==move->newSkip && before.endOffset+move->oldSkip<move->start) &&
       before.endOffset-before.startOffset==after.endOffset-after.startOffset &&
       !memcmp(xlsTextData(move->oldText)+move->oldSkip+before.startOffset,xlsTextData(move->newText)+move->newSkip+after.startOffset,before.endOffset-before.startOffset)) {
        apply.anchor=*move; apply.anchoredRange=before;
        apply.anchor.start=apply.anchor.end=before.startOffset+move->oldSkip;
        apply.anchor.delta=(int64_t)(after.startOffset+move->newSkip)-(int64_t)apply.anchor.start;
    }
    return apply;
}
static size_t xlsSemTypeProjectionMark(void* user)
{
    const xls_sem_type_copy* copy=user;
    if(copy->options.transform!=xlsSemApplyPosition)return SIZE_MAX;
    const xls_sem_apply* apply=copy->options.user;
    return apply->positions->Count==apply->visited ? apply->visited : SIZE_MAX;
}
static int xlsSemTypeProjectionReplay(void* user,size_t begin,size_t count)
{
    const xls_sem_type_copy* copy=user;
    if(copy->options.transform!=xlsSemApplyPosition)return 0;
    xls_sem_apply* apply=copy->options.user;xarray* positions=apply->positions;
    size_t current=apply->visited,limit=XLS_SEM_MEMO_BYTES/sizeof(xls_sem_position);
    if(current!=positions->Count || begin>current || count>current-begin || current>limit || count>limit-current)return 0;
    if(apply->previous->Count){
        if(current>apply->previous->Count || count>apply->previous->Count-current ||
           begin>apply->previous->Count || count>apply->previous->Count-begin)return 0;
        for(size_t i=0;i<count;++i){
            const xls_sem_position *a=xrtArrayConstGet(apply->previous,begin+i),*b=xrtArrayConstGet(apply->previous,current+i);
            if(!xlsSemSameRange(a->range,b->range) || !xlsSemSameRange(a->token,b->token) || a->line!=b->line || a->column!=b->column)return 0;
        }
    }
    /* Same immutable root and equal effective old-position sequence under one
     * fixed moves/anchor/source/symbol environment yield the same projection.
     * Without a previous sequence,the immutable input itself supplies both.
     * All guards ran for the first copy. Symbol binding has no side effects
     * except its output values;different is already the same monotone OR.
     * Clone-local source targets are fixed too. Publish no edge before this
     * bounded append succeeds;the caller restores all state on any failure. */
    if(count){
        if(!xrtArrayResize(positions,current+count))return 0;
        memcpy((xls_sem_position*)positions->Data+current,(const xls_sem_position*)positions->Data+begin,count*sizeof(xls_sem_position));
    }
    apply->visited=current+count;return 1;
}
static int xlsSemApplyFacts(const xls_sem_entry* entry,const xarray* nodes,const xls_sem_moves* moves,const xmap* sources,
    xarray* positions,const XL6_AstNode* function,const xls_sem_cursor* cursor,XL6_SymbolId symbolStart,int symbolsChanged,
    xls_sem_function_scratch* scratch)
{
    if(!entry->unit || entry->unit->facts.Count!=nodes->Count) return 0;
    xarray localStaged={0};
    xarray* staged=scratch ? &scratch->staged : &localStaged;
    size_t owned=0;xls_ast_tree_work treeWork={0};
    int shared=(!xlsActiveTrees || xlsActiveTrees->enabled) && !entry->unit->cursor.path && entry->unit->types &&
        xlsActiveSemBuild && !xlsActiveSemBuild->deferredQuery;
    xls_sem_apply apply=xlsSemApplyBegin(entry,moves,sources,positions,function,cursor,symbolStart,symbolsChanged);
    if((!staged->ItemSize && !xrtArrayInit(staged,sizeof(xls_sem_fact))) ||
       !xrtArrayReserve(staged,nodes->Count) || !xrtArrayInit(positions,sizeof(xls_sem_position)))goto failed;
    /* Stage every owned type before touching the fresh tree. On resource or
     * coordinate failure the original checker sees its untouched input. */
    size_t factBytes=nodes->Count*sizeof(xls_sem_fact);
    if(factBytes)memcpy(staged->Data,entry->unit->facts.Data,factBytes);
    staged->Count=nodes->Count;
    xls_ast_clone_options options={xlsSemApplyPosition,&apply,XLS_SEM_MEMO_BYTES,0,xlsSemApplySource};
    xls_sem_apply original=apply;size_t positionsBefore=positions->Count;int attempted=0;
    int copied=xlsSemCopyFactTypesWithCursor(staged,&options,xlsSemApplyCursorSource,&apply,&owned,1,&attempted,shared ? 2 : 1,&treeWork,scratch);
    int sharedCopy=shared && copied;
    if(!copied && attempted){
        /* Clone callbacks advance the coordinate cursor and staged positions.
         * The failed tree already released its types/sources. Restore every
         * callback state and borrow the original facts again before a heap
         * retry;never continue from a partially consumed position table. */
        if(shared && xlsActiveTrees)++xlsActiveTrees->work.fallbacks;
        sharedCopy=0;apply=original;positions->Count=positionsBefore;
        if(factBytes)memcpy(staged->Data,entry->unit->facts.Data,factBytes);
        copied=xlsSemCopyFactTypesWithCursor(staged,&options,xlsSemApplyCursorSource,&apply,&owned,0,NULL,1,NULL,scratch);
    }
    if(!copied) goto failed;
    if(entry->positions.Count && entry->positions.Count!=apply.visited) goto failed;
    if(!apply.different) xrtArrayUnit(positions);
    /* Resolve all scalar facts before publishing any fields. Types were
     * cloned and rebound privately;shared unit origins never change. */
    if(symbolsChanged)for(size_t i=0;i<staged->Count;++i){
        xls_sem_fact* f=xrtArrayGet(staged,i);XL6_SymbolId* symbols[]={&f->symbol,&f->declared,&f->target,&f->compound};
        for(size_t j=0;j<4;++j)if(!xlsSemSymbolsBind(apply.symbols,symbolStart,1,symbols[j]))goto failed;
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
        if(!xlsSemSymbolsBind(apply.symbols,symbolStart,1,&f->receiver))goto failed;
#endif
    }
    for(size_t i=0;i<nodes->Count;++i) {
        XL6_AstNode* n=((const xls_sem_raw*)xrtArrayConstGet(nodes,i))->node; xls_sem_fact* f=xrtArrayGet(staged,i);
        n->flags=f->flags; n->semanticTypeId=f->type; n->semanticTypeAbiId=f->abi; n->semanticSymbolId=f->symbol;
        n->semanticDeclaredSymbolId=f->declared; n->semanticTargetSymbolId=f->target; n->semanticCompoundOperatorSymbolId=f->compound;
        n->semanticCallKind=f->call; n->semanticLvalueKind=f->lvalue; n->semanticOwnership=f->ownership; n->semanticExitKind=f->exit;
        n->semanticScopeDepth=f->scope; n->semanticTargetScopeDepth=f->targetScope; n->semanticRegionId=f->region; n->semanticTargetRegionId=f->targetRegion;
        xlsSemPackageFactApply(n,f);
        xl6AstFree(n->inferredType); xl6AstFree(n->semanticDeclaredType);
        n->inferredType=f->inferred; n->semanticDeclaredType=f->declaredType;
    }
    if(sharedCopy && xlsActiveTrees){
        xls_sem_tree_work work={1,0,treeWork.hits,treeWork.certifiedNodes,treeWork.allocatedNodes,owned};
        xlsSemTreeWorkAdd(&xlsActiveTrees->work,&work);
    }
    /* All staged owners moved to the tree. The buffer can be reused without
     * walking the rows again or releasing the newly published types. */
    if(scratch)staged->Count=0;
    else xrtArrayUnit(staged);
    return 1;
failed: xlsSemFactsFree(staged); xrtArrayUnit(positions); return 0;
}
#include "analysis/frontend_sem_body.inc"
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
static int xlsSemNativeRetain(xls_sem_memo*,xls_sem_entry*,xls_typed_function*);
static xls_typed_function* xlsSemNativeAcquire(const xls_sem_memo*,size_t,int*);
#endif
static int xlsSemQueryErrors(const XL6_SemContext*);
#include "analysis/frontend_sem_raw.inc"
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
#include "analysis/frontend_sem_native.inc"
#endif
#include "analysis/frontend_sem_import_errors.inc"
static int xl6SemCheckFunc(XL6_SemContext* ctx,XL6_AstNode* node)
{
    if(xlsFrontendCancelPoint(XLS_CANCEL_SEM_FUNCTION,1))return 0;
    xls_raw_binding* rawBinding=xlsRawBodyBinding(node);
    if(rawBinding && rawBinding->deferred)return xlsSemRawCheckFunc(ctx,node,rawBinding);
    xls_raw_binding* pristine=rawBinding && !rawBinding->consumed ? rawBinding : NULL;
    if(rawBinding)rawBinding->consumed=1;
    xls_sem_build* build=xlsActiveSemBuild;
    size_t* slot=build && build->enabled ? xrtMapGet(&build->slots,(xbytesview){(const unsigned char*)&node,sizeof(node)}) : NULL;
    if(!slot || ctx->currentClass || ctx->currentFunction || ctx->typeParams || ctx->captureBoundary || ctx->currentReturns) {
        if(build && build->memo && build->memo->trackInputs)build->memo->inputSame=0;
        if(build && build->begun && !build->enabled && !ctx->currentClass && !ctx->currentFunction &&
           ctx->scope && !ctx->scope->parent) {
            for(size_t i=build->cursor;i<ctx->root->childCount;++i) if(ctx->root->children[i]==node) {
                ++build->work.checked; build->cursor=i+1; break;
            }
        }
        xlsSemReadInvalidate(build);return xlsSemCheckFuncOriginal(ctx,node);
    }
    xls_sem_memo* m=build->memo;
    xls_sem_entry* entry=xrtArrayGet(&m->entries,*slot);
    const xls_sem_entry* old=xlsSemReadCompatible(build) ? xrtArrayConstGet(&build->baseline->entries,*slot) : NULL;
    entry->start=ctx->nextSymbolId; entry->typeStart=ctx->types.nextId;
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
    entry->effectCount=m->effects.Count;
#endif
    entry->lexicalRange=node->range;
    if(old && entry->start!=old->start)build->symbolsShifted=1;
    if(xlsSemReadCompatible(build) && build->symbolsShifted){
        /* Non-function declarations can assign class/member/extern IDs.
         * Never carry a shifted allocation context across that boundary.
         * Imports are already expanded and skipped by this native phase. */
        if(!build->symbolsSeen)xlsSemReadDisable(build);
        for(size_t i=build->symbolCursor;xlsSemReadCompatible(build) && i<*slot;++i)
            if(!xlsSemFunction(ctx->root->children[i]) && ctx->root->children[i]->kind!=XL6_AST_IMPORT)xlsSemReadDisable(build);
    }
    build->symbolsSeen=1;build->symbolCursor=*slot+1;
    /* The active projection/overlapping functions always use the checker.
     * Other query-source functions require exact current source metadata and
     * range/text exclusion; restoration binds old immutable marker metadata
     * explicitly rather than weakening default AST source equality. */
    if(!xlsSemCandidate(node) || (ctx->completionQuery && !xlsSemQueryNeutral(node,0,&build->queryCursor))) {
        if(m->trackInputs){
            /* The real checker remains cheaper for these small functions.
             * Capture only its original input,not duplicate typed facts. */
            /* Reuse this otherwise unused entry key. Keep the original hot
             * entry layout and distinguish this non-fact input encoding. */
            int keyed=xlsSemKeyNumber(&entry->key,UINT64_MAX) && xlsSemKeyNode(&entry->key,node,0,0) &&
                entry->key.Capacity<=XLS_SEM_MEMO_BYTES-m->bytes;
            if(keyed)m->bytes+=entry->key.Capacity;
            else xrtStrBufFree(&entry->key);
            if(!keyed || !old || !xlsSemEqualKey(&entry->key,&old->key))m->inputSame=0;
        }
        if(old && entry->typeStart!=old->typeStart) xlsSemReadDisable(build);
        ++build->work.checked;xlsSemReadInvalidate(build);int okay=xlsSemCheckFuncOriginal(ctx,node); entry->end=ctx->nextSymbolId;
        entry->typeEnd=ctx->types.nextId;
        if(old && entry->end!=old->end)build->symbolsShifted=1;
        if(old && entry->typeEnd!=old->typeEnd)xlsSemReadDisable(build);
        return okay;
    }
    size_t nodes=ctx->queryTypeNodes,bytes=ctx->queryTypeBytes;
    /* A nested check can borrow its own empty scratch while this function
     * keeps the original pre-check state and lexical facts. */
    xls_sem_function_scratch localScratch;
    int sharedScratch=!build->functionScratchBusy;
    xls_sem_function_scratch* scratch=&build->functionScratch;
    if(sharedScratch)build->functionScratchBusy=1;
    else{localScratch=(xls_sem_function_scratch){0};scratch=&localScratch;}
    xstrbuf *state=&scratch->state,*after=&scratch->after;
    xarray* raw=&scratch->raw;
    xls_raw_capture rawCapture={0};
    int usable=(!ctx->diags || !ctx->diags->count) && xlsSemGlobalState(ctx,state) &&
        (raw->ItemSize || xrtArrayInit(raw,sizeof(xls_sem_raw))) &&
        xlsRawFunctionKey(entry,node,pristine,&rawCapture,raw) && xlsSemKeyBytes(&entry->key,state->Data,state->Size);
    int sameInputKey=m->trackInputs && usable && old && xlsSemEqualKey(&entry->key,&old->key);
    if(m->trackInputs && !sameInputKey)m->inputSame=0;
    if(usable)xlsRawCapturePrepare(&rawCapture,raw,node);
    int okay=0,reused=0;xls_sem_reads* capturedReads=NULL;
    XL6_CompletionQuery beforeQuery={0}; if(ctx->completionQuery) beforeQuery=*ctx->completionQuery;
    /* Type allocation identity remains exact. Proven local symbol intervals
     * can move within a function-only run;foreign dynamic facts must reject. */
    if(old && entry->typeStart!=old->typeStart)xlsSemReadDisable(build);
    XL6_SymbolId symbolEnd=0;
    int symbolsChanged=old && old->unit && (build->symbolsShifted || entry->start!=old->unit->symbols.start);
    if(xlsSemReadCompatible(build) && old && old->unit && old->unit->facts.Count && usable && ctx->queryTypeNodes<=65536u && ctx->queryTypeBytes<=4u*1024u*1024u &&
       (m->trackInputs ? sameInputKey : xlsSemEqualKey(&entry->key,&old->key)) &&
       (build->compatible || xlsSemReadMatch(build,ctx,old->unit->reads,*slot)) &&
       xlsSemEffectsAdmit(build,old) && old->unit->symbols.floor==m->symbolFloor && xlsSemSymbolsLimit(&old->unit->symbols,entry->start,&symbolEnd) &&
       old->end>=old->start && old->end-old->start==old->unit->symbols.end-old->unit->symbols.start &&
       (!symbolsChanged || old->unit->symbols.local) &&
       old->typeNodes<=65536u-ctx->queryTypeNodes && old->typeBytes<=4u*1024u*1024u-ctx->queryTypeBytes) {
        if(xlsSemApplyFactsDemand(old,raw,&build->moves,&build->sources,&entry->positions,node,&build->queryCursor,entry->start,symbolsChanged,scratch)) {
            ctx->nextSymbolId=symbolEnd; ctx->types.nextId=old->typeEnd;
            ctx->queryTypeNodes+=old->typeNodes; ctx->queryTypeBytes+=old->typeBytes;
            okay=reused=1; ++build->work.reused;if(!build->compatible)++m->readWork.reused;xlsSemReadOwnChanged(build,node);
        }
    }
    xls_sem_symbol_span symbols={0};
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
    int pure=1;
#endif
    if(!reused) { xls_sem_symbol_scope scope;xlsSemSymbolsBegin(&scope,ctx,node,m->symbolFloor);
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
        xls_sem_effect_scope effects;xlsSemEffectScopeBegin(&effects,ctx);
#endif
        xls_sem_read_capture reading;xlsSemReadsStart(&reading,build,ctx);
        ++build->work.checked;okay=xlsSemCheckFuncOriginal(ctx,node);capturedReads=xlsSemReadsFinish(&reading);symbols=xlsSemSymbolsEnd(&scope,ctx);
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
        pure=xlsSemEffectScopeEnd(&effects);
#endif
    }
    entry->end=ctx->nextSymbolId; entry->typeNodes=ctx->queryTypeNodes-nodes; entry->typeBytes=ctx->queryTypeBytes-bytes;
    entry->typeEnd=ctx->types.nextId;
    if(old && entry->end!=old->end)build->symbolsShifted=1;
    if(old && entry->typeEnd!=old->typeEnd)xlsSemReadDisable(build);
    int neutral=!ctx->completionQuery || (xlsSemQueryNeutral(node,0,&build->queryCursor) &&
        beforeQuery.reached==ctx->completionQuery->reached && beforeQuery.available==ctx->completionQuery->available &&
        beforeQuery.count==ctx->completionQuery->count && beforeQuery.error==ctx->completionQuery->error);
    /* Eager fact replay restores semantic fields and separate type edges.
     * The lexical children and text still match the pre-checked input key. */
    int eagerReplay=reused && !entry->view;
    if(okay && usable && neutral && xlsSemEffectsCapture(build)
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
       && pure
#endif
       && (!ctx->diags || !ctx->diags->count) && (eagerReplay || xlsSemSameShape(node,raw,&entry->key)) &&
       xlsSemGlobalState(ctx,after) && xlsSemEqualKey(state,after) &&
       entry->key.Capacity<=XLS_SEM_MEMO_BYTES-m->bytes) {
        m->bytes+=entry->key.Capacity; size_t owned=0;
        size_t positions=entry->positions.Capacity*sizeof(xls_sem_position);
        size_t viewBytes=entry->view ? sizeof(xls_sem_view) : 0;
        if(reused && positions<=XLS_SEM_MEMO_BYTES-m->bytes && viewBytes<=XLS_SEM_MEMO_BYTES-m->bytes-positions &&
           old->unit->bytes<=XLS_SEM_MEMO_BYTES-m->bytes-positions-viewBytes) {
            /* Immutable values share across versions; a compact position
             * table carries current coordinates. Neither keeps old text or
             * an old memo/check alive. Published AST types remain private. */
            if(!entry->view)entry->unit=xlsSemUnitRetain(old->unit);
            m->bytes+=old->unit->bytes+positions+viewBytes;
        } else if(entry->view) {
            /* A queued independent view still owns the result's body facts.
             * Do not capture an incomplete body into a replacement unit. */
            xlsSemEntryFactsClear(entry);
        } else if(sizeof(xls_sem_unit)<XLS_SEM_MEMO_BYTES-m->bytes) {
            xrtArrayUnit(&entry->positions);
            xls_sem_unit* unit=xrtCalloc(1,sizeof(*unit));
            if(unit) {
                xrtAtomic32Init(&unit->references,1);
                unit->symbols=reused ? (xls_sem_symbol_span){entry->start,entry->end,m->symbolFloor,old->unit->symbols.local} : symbols;
                size_t markerBytes=build->queryCursor.path ? strlen(build->queryCursor.path)+1 : 0;
                char* marker=NULL;
                if(markerBytes<=XLS_SEM_MEMO_BYTES-m->bytes-sizeof(*unit)) marker=markerBytes ? xrtStrDup(build->queryCursor.path) : NULL;
                unit->cursor=build->queryCursor;unit->cursor.path=marker;
                if(marker)unit->cursorPath=marker;else unit->types=NULL;
                if(markerBytes<=XLS_SEM_MEMO_BYTES-m->bytes-sizeof(*unit) && (!markerBytes || unit->cursor.path) &&
                   xlsSemCaptureFacts(raw,unit,XLS_SEM_MEMO_BYTES-m->bytes-sizeof(*unit)-markerBytes,&owned,build->deferredQuery==NULL,scratch)) {
                    unit->bytes=owned+sizeof(*unit)+markerBytes;
                    if(build->deferredQuery || m->raw){
                        const xarray* savedProofRaw=build->proofRaw;build->proofRaw=raw;
                        unit->proof=xlsSemProofCreate(unit,XLS_SEM_MEMO_BYTES-m->bytes-unit->bytes);
                        build->proofRaw=savedProofRaw;
                        if(unit->proof)unit->bytes+=unit->proof->bytes;
                    }
                    if(capturedReads && capturedReads->complete && capturedReads->bytes<=XLS_SEM_MEMO_BYTES-m->bytes-unit->bytes){unit->reads=capturedReads;unit->bytes+=capturedReads->bytes;capturedReads=NULL;}
                    entry->unit=unit; m->bytes+=unit->bytes;
                } else xlsSemUnitRelease(unit);
            }
        }
        if(!entry->unit) { m->bytes-=entry->key.Capacity; xrtStrBufFree(&entry->key); xlsSemEntryFactsClear(entry); }
    } else { xrtStrBufFree(&entry->key); xlsSemEntryFactsClear(entry); }
    if(okay && entry->unit)xlsRawCaptureCommit(m,*slot,entry,raw,&rawCapture);
    xrtStrBufFree(&rawCapture.header);
    xlsSemReadsDestroy(capturedReads);
    xlsSemFunctionScratchReset(scratch,sharedScratch ? 64u*1024u : 0);
    if(sharedScratch)build->functionScratchBusy=0;
    return okay;
}
void xlsFrontendSemMemoDestroy(xls_sem_memo* memo)
{
    if(!memo || xrtAtomic32FetchSub(&memo->references,1,XMEMORY_ACQ_REL)!=1) return;
    for(size_t i=0;i<memo->entries.Count;++i) { xls_sem_entry* e=xrtArrayGet(&memo->entries,i); xrtStrBufFree(&e->key); xlsSemEntryFactsClear(e);
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
        xl6AstFree(e->nativeStub);xlsTypedFunctionRelease(e->native);
#endif
    }
    xlsSemEffectsFree(memo);
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
    xlsTypedInputIdentityRelease(memo->inputOwner);
    xlsSemFinalContextRelease(memo->finalContext);
    xlsSemGeometryRelease(memo->geometry);
    xrtMapUnit(&memo->nativeOwners);
#endif
    xlsRawMemoDestroy(memo->raw);xrtArrayUnit(&memo->entries); xrtStrBufFree(&memo->context);xlsSemReadContextRelease(memo->readContext);xrtFree(memo->path); xrtFree(memo);
}
xls_sem_memo* xlsFrontendSemMemoRetain(xls_sem_memo* memo)
{if(memo)xrtAtomic32FetchAdd(&memo->references,1,XMEMORY_RELAXED);return memo;}
#include "analysis/frontend_sem_cursor_memo.inc"
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
xls_sem_geometry_work xlsFrontendSemMemoGeometryWork(const xls_sem_memo* memo)
{return memo ? memo->geometryWork : (xls_sem_geometry_work){0};}
#endif
int xlsFrontendSemMemoInputCandidate(const xls_sem_memo* memo)
{return memo && memo->trackInputs && memo->inputSame;}
size_t xlsFrontendSemMemoOwnedBytes(const xls_sem_memo* memo)
{
    if(!memo)return 0;
    size_t bytes=sizeof(*memo),path=memo->path ? strlen(memo->path)+1 : 0,reads=memo->readContext ? memo->readContext->bytes : 0;
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
    size_t owner=xlsTypedInputIdentityOwnedBytes(memo->inputOwner);
    if(owner>SIZE_MAX-bytes)return SIZE_MAX;
    bytes+=owner;
    if(memo->nativeWork.bytes>SIZE_MAX-bytes)return SIZE_MAX;
    bytes+=memo->nativeWork.bytes;
#endif
    if(memo->bytes>SIZE_MAX-bytes || path>SIZE_MAX-bytes-memo->bytes || reads>SIZE_MAX-bytes-memo->bytes-path)return SIZE_MAX;
    size_t raw=memo->raw ? memo->raw->bytes : 0;
    if(raw>SIZE_MAX-bytes-memo->bytes-path-reads)return SIZE_MAX;
    return bytes+memo->bytes+path+reads+raw;
}
xls_ast_intern_work xlsFrontendSemMemoTypes(const xls_sem_memo* memo)
{return memo ? memo->typeWork : (xls_ast_intern_work){0};}
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
xls_sem_final_work xlsFrontendSemMemoFinalWork(const xls_sem_memo* memo)
{return memo ? memo->finalWork : (xls_sem_final_work){0};}
#endif
static void xlsSemMoveFree(xbytesview key,void* value,void* user)
{
    (void)key; (void)user; xls_sem_move* move=value;
    xlsTextRelease((xls_text*)move->oldText); xlsTextRelease((xls_text*)move->newText);
}
static xls_text* xlsSemMoveText(const XL6_SourceReportItem* item,const xls_frontend_overlay_views* inputs)
{
    /* Only an overlay can reuse the editor index. Report coordinates refer to
     * the captured bytes, which may already have had their leading BOM removed. */
    xls_text* retained=NULL;
    if(inputs && !strcmp(item->origin,"overlay"))
        retained=xlsFrontendOverlayRetainMatchingText(inputs,item->path,item->text,item->size);
    return retained ? retained : xlsTextCreate(item->text,item->size,XL6_SOURCE_REPORT_FILE_BYTES,NULL);
}
static int xlsSemMovesBuild(xls_sem_moves* moves,const XL6_SourceReport* old,const XL6_SourceReport* current,
    const xls_frontend_overlay_views* oldInputs,const xls_frontend_overlay_views* currentInputs)
{
    /* Only changed sources need indexed text. References acquired here are
     * owned by the move map and never escape into the semantic memo. */
    if(!old || !current || !old->complete || !current->complete ||
       old->count>XL6_SOURCE_REPORT_FILES || current->count>XL6_SOURCE_REPORT_FILES) return 0;
    xmap paths={0}; size_t before=0,after=0,bytes=0;
    int okay=xrtMapInit(&paths,sizeof(const XL6_SourceReportItem*)) &&
        xrtMapInit(&moves->paths,sizeof(xls_sem_move)) && xrtMapSetDrop(&moves->paths,xlsSemMoveFree,NULL) &&
        xrtArrayInit(&moves->changedSources,sizeof(xls_sem_move));
    for(size_t i=0;okay && i<old->count;++i) {
        const XL6_SourceReportItem* item=&old->items[i];
        if(!(item->kind&XL6_SOURCE_REPORT_SOURCE)) continue;
        xbytesview key={(const unsigned char*)item->path,strlen(item->path)};
        okay=!xrtMapHas(&paths,key) && xrtMapSet(&paths,key,&item); ++before;
    }
    for(size_t i=0;okay && i<current->count;++i) {
        const XL6_SourceReportItem* item=&current->items[i];
        if(!(item->kind&XL6_SOURCE_REPORT_SOURCE)) continue;
        xbytesview key={(const unsigned char*)item->path,strlen(item->path)};
        const XL6_SourceReportItem* const* found=xrtMapConstGet(&paths,key);
        if(!found || xrtMapHas(&moves->paths,key)) { okay=0; break; }
        const XL6_SourceReportItem* previous=*found;
        xls_sem_move move={.path=item->path}; ++after;
        if(item->size!=previous->size || memcmp(item->text,previous->text,item->size)) {
            /* 32 MiB normalized byte allowance for temporary changed-file
             * pairs; XRT buckets and text line indexes are separate. This
             * optimization may decline; the original checker still runs. */
            const size_t limit=32u*1024u*1024u;
            if(item->size>limit-bytes || previous->size>limit-bytes-item->size) { okay=0; break; }
            bytes+=item->size+previous->size;
            move.oldText=xlsSemMoveText(previous,oldInputs);
            move.newText=xlsSemMoveText(item,currentInputs);
            xls_text_edit edit;
            if(!move.oldText || !move.newText || xlsTextDiff(move.oldText,move.newText,&edit)!=1) {
                xlsSemMoveFree(key,&move,NULL); okay=0; break;
            }
            move.changed=1; move.oldSkip=xlsSemBom(move.oldText); move.newSkip=xlsSemBom(move.newText);
            move.start=(size_t)(edit.text-xlsTextData(move.newText));
            move.end=previous->size-(item->size-move.start-edit.length);
            move.delta=(int64_t)item->size-(int64_t)previous->size;
            ++moves->changed; moves->only=move;
        }
        if(!xrtMapSet(&moves->paths,key,&move)) { xlsSemMoveFree(key,&move,NULL); okay=0; }
        else if(move.changed && !xrtArrayPush(&moves->changedSources,&move)) okay=0;
    }
    xrtMapUnit(&paths); return okay && before==after;
}
static int xlsSemCheckMemo(XL6_AstNode* root,XL6_DiagList* diags,const char* module,XL6_CompletionQuery* query,
    int captureIndex,const char* path,const XL6_SourceReport* sources,
    const XL6_SourceReport* previousSources,const xls_sem_memo* previous,xls_sem_memo** result,xls_sem_work* work,xls_sem_tail** deferred,
    const xls_frontend_overlay_views* previousInputs,const xls_frontend_overlay_views* inputs)
{
    if(result) *result=NULL;
    if(deferred) *deferred=NULL;
    if(work) memset(work,0,sizeof(*work));
    xls_sem_build build={.previous=xlsActiveSemBuild,.baseline=previous,.deferred=deferred,
        .deferredRoot=root,.deferredQuery=query};
    xls_sem_memo* memo=path && sources ? xrtCalloc(1,sizeof(*memo)) : NULL;
    if(memo) {
        xrtAtomic32Init(&memo->references,1);
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
        memo->effectsComplete=1;
#endif
        memo->path=xrtStrDup(path);
        if(!memo->path || !xrtArrayInit(&memo->entries,sizeof(xls_sem_entry)) || !xrtMapInit(&build.slots,sizeof(size_t)) ||
           !xrtMapInit(&build.sources,sizeof(XL6_AstNode*)) || !xrtMapSetDrop(&build.sources,xlsSemSourceUnpin,NULL)) {
            xlsFrontendSemMemoDestroy(memo); memo=NULL;
        }
    }
    build.memo=memo; xlsActiveSemBuild=&build;
    if(memo && previous && !xlsSemMovesBuild(&build.moves,previousSources,sources,previousInputs,inputs)) build.baseline=NULL;
    int okay=xl6SemCheckModuleWithQuery(root,diags,module,captureIndex,query);
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
    if(memo && build.effectPending)memo->effectsComplete=0;
#endif
    xls_raw_scope* rawScope=xlsRawBodyScopeCurrent();
    /* Keep diagnostics after a proven signature, with every omitted body
     * still required to pass its own restoration checks. */
    if(rawScope && rawScope->deferred && (rawScope->failed || rawScope->consumed!=rawScope->deferred ||
       (!rawScope->ordinary && (!deferred || !*deferred || !query || !query->available || query->error)) ||
       (diags && diags->count!=(query ? build.isolatedBodyDiagnostics : 0) &&
        !xlsSemHasCapturedSignature(&build,query))))build.bodyFailure=1;
    xlsSemBodyJobsFree(&build.bodyJobs);
    xlsSemFunctionScratchReset(&build.functionScratch,0);
    xlsActiveSemBuild=build.previous; xrtMapUnit(&build.slots); xrtMapUnit(&build.sources);
    xrtMapUnit(&build.readCache);
    xrtMapUnit(&build.moves.paths); xrtArrayUnit(&build.moves.changedSources);
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
    if(memo)for(size_t i=0;i<memo->entries.Count;++i){xls_sem_entry* entry=xrtArrayGet(&memo->entries,i);xl6AstFree(entry->nativeStub);entry->nativeStub=NULL;}
#endif
    if(build.bodyFailure){
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
        xlsFrontendSemMemoDetachNative(memo,root);
#endif
        xlsFrontendSemMemoDestroy(memo);memo=NULL;build.memo=NULL;build.enabled=0;
        okay=-1;
    }
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
    if(memo && build.enabled && okay>0 && !query && xlsSemIrFinalScope &&
       xlsSemIrFinalScope->root==root && !xlsFrontendCancelObserved())
        xlsSemIrFinalizeMemo(memo,root,build.baseline,xlsSemIrFinalScope->bytes);
#endif
    build.work.bytes=memo && build.enabled ? memo->bytes : 0;
    if(memo && build.enabled && !query)for(size_t i=0;i<memo->entries.Count;++i){
        const xls_sem_entry* entry=xrtArrayConstGet(&memo->entries,i);if(!entry->unit)continue;
        xls_ast_intern_work types=xlsAstInternWork(entry->unit->types);
#define XLS_TYPE_ADD(field) memo->typeWork.field+=types.field
        XLS_TYPE_ADD(references);XLS_TYPE_ADD(uniqueRoots);XLS_TYPE_ADD(hits);XLS_TYPE_ADD(treeBytes);XLS_TYPE_ADD(keyBytes);XLS_TYPE_ADD(fallbacks);
#undef XLS_TYPE_ADD
        if(types.peakKeyBytes>memo->typeWork.peakKeyBytes)memo->typeWork.peakKeyBytes=types.peakKeyBytes;
    }
    if(work) *work=build.work;
    if(memo){memo->readWork.bytes=memo->readContext ? memo->readContext->bytes : 0;for(size_t i=0;i<memo->entries.Count;++i){const xls_sem_entry* e=xrtArrayConstGet(&memo->entries,i);if(e->unit && e->unit->reads)memo->readWork.bytes+=e->unit->reads->bytes;}}
    if(result && build.enabled) *result=memo; else {
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
        xlsFrontendSemMemoDetachNative(memo,root);
#endif
        xlsFrontendSemMemoDestroy(memo);
    }
    return okay;
}
int xlsFrontendSemCheckMemo(XL6_AstNode* root,XL6_DiagList* diags,const char* module,
    int captureIndex,const char* path,const XL6_SourceReport* sources,
    const XL6_SourceReport* previousSources,const xls_sem_memo* previous,xls_sem_memo** result,xls_sem_work* work)
{ return xlsSemCheckMemo(root,diags,module,NULL,captureIndex,path,sources,previousSources,previous,result,work,NULL,NULL,NULL); }
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
int xlsFrontendSemCheckMemoFinal(XL6_AstNode* root,XL6_DiagList* diags,const char* module,
    int captureIndex,const char* path,const XL6_SourceReport* sources,
    const XL6_SourceReport* previousSources,const xls_sem_memo* previous,
    xls_sem_memo** result,xls_sem_work* work,size_t bytes)
{
    xls_sem_ir_scope scope={xlsSemIrFinalScope,root,bytes};xlsSemIrFinalScope=&scope;
    int okay=xlsFrontendSemCheckMemo(root,diags,module,captureIndex,path,sources,
        previousSources,previous,result,work);
    xlsSemIrFinalScope=scope.previous;return okay;
}
#endif
int xlsFrontendSemCheckCursorMemo(XL6_AstNode* root,XL6_DiagList* diags,const char* module,
    XL6_CompletionQuery* query,const char* path,const XL6_SourceReport* sources,
    const XL6_SourceReport* previousSources,const xls_sem_memo* previous,xls_sem_memo** result,xls_sem_work* work)
{ return xlsSemCheckMemo(root,diags,module,query,0,path,sources,previousSources,previous,result,work,NULL,NULL,NULL); }
int xlsFrontendSemCheckCursorDeferred(XL6_AstNode* root,XL6_DiagList* diags,const char* module,
    XL6_CompletionQuery* query,int captureIndex,const char* path,const XL6_SourceReport* sources,
    const XL6_SourceReport* previousSources,const xls_sem_memo* previous,xls_sem_memo** result,xls_sem_work* work,xls_sem_tail** tail,
    const xls_frontend_overlay_views* previousInputs,const xls_frontend_overlay_views* inputs)
{ return xlsSemCheckMemo(root,diags,module,query,captureIndex,path,sources,previousSources,previous,result,work,tail,previousInputs,inputs); }
