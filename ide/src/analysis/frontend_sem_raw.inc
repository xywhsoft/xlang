/* Optional independent raw-function provenance. Native original facts,
 * context,read/source/type/symbol proof remain authoritative. A missing
 * admission for an omitted body rejects the whole private query attempt. */
#define XLS_RAW_MEMO_BYTES (32u*1024u*1024u)
static int xl6SemNodeHasEntityIdentity(const XL6_AstNode*);
typedef struct xls_raw_fact {
    xatomic32 references;
    xls_raw_unit* unit;
    xstrbuf header;
    size_t functionBytes,count,body,end,prefixPositions,bodyPositions,totalPositions,bytes,rawBytes;
} xls_raw_fact;
typedef struct xls_raw_memo {
    xatomic32 references;
    xarray entries,prefixUnits;
    xmap owners;
    xstrbuf preprocess;
    size_t bytes;
} xls_raw_memo;
static xls_raw_fact* xlsRawFactRetain(xls_raw_fact* fact)
{if(fact)xrtAtomic32FetchAdd(&fact->references,1,XMEMORY_RELAXED);return fact;}
static void xlsRawFactRelease(xls_raw_fact* fact)
{if(fact && xrtAtomic32FetchSub(&fact->references,1,XMEMORY_ACQ_REL)==1){xlsRawUnitRelease(fact->unit);xrtStrBufFree(&fact->header);xrtFree(fact);}}
static xls_raw_memo* xlsRawMemoRetain(xls_raw_memo* memo)
{if(memo)xrtAtomic32FetchAdd(&memo->references,1,XMEMORY_RELAXED);return memo;}
static void xlsRawMemoDestroy(xls_raw_memo* memo)
{
    if(!memo || xrtAtomic32FetchSub(&memo->references,1,XMEMORY_ACQ_REL)!=1)return;
    for(size_t i=0;i<memo->entries.Count;++i)xlsRawFactRelease(*(xls_raw_fact**)xrtArrayGet(&memo->entries,i));
    for(size_t i=0;i<memo->prefixUnits.Count;++i)xlsRawUnitRelease(*(xls_raw_unit**)xrtArrayGet(&memo->prefixUnits,i));
    xrtArrayUnit(&memo->prefixUnits);xrtArrayUnit(&memo->entries);xrtMapUnit(&memo->owners);xrtStrBufFree(&memo->preprocess);xrtFree(memo);
}
int xlsRawBodyEnvironmentKey(const XL6_AstNode* root,xstrbuf* out)
{return root && root->kind==XL6_AST_MODULE && out && !out->Size && xlsSemKeyNode(out,root,0,1);}
/* The complete already-audited input encoder is included after the raw
 * module environment registry. Source freshness remains a separate original
 * report validation before publication and every later public read. */
#include "analysis/frontend_raw_preprocess.inc"
int xlsRawBodyMemoPreprocessEqual(const void* opaque,const xstrbuf* key)
{
    const xls_sem_memo* memo=opaque;return memo && memo->raw && key && xlsSemEqualKey(&memo->raw->preprocess,key);
}
static const xls_raw_fact* xlsRawMemoFind(const xls_raw_memo* memo,xls_raw_unit* unit,size_t* slot)
{
    if(!memo || !unit)return NULL;
    const size_t* found=xrtMapConstGet(&memo->owners,(xbytesview){(const unsigned char*)&unit,sizeof(unit)});
    if(!found || *found==SIZE_MAX)return NULL;
    if(slot)*slot=*found;
    return *(xls_raw_fact* const*)xrtArrayConstGet(&memo->entries,*found);
}
static int xlsRawRangeEqual(XL6_AstRange a,XL6_AstRange b)
{return a.known==b.known && a.startOffset==b.startOffset && a.endOffset==b.endOffset && a.startLine==b.startLine && a.startColumn==b.startColumn && a.endLine==b.endLine && a.endColumn==b.endColumn;}
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
#include "analysis/frontend_overlay_lookup.h"
static int xlsRawUnchangedPrefix(xls_model_source_control* control,const char* path,size_t bytes)
{
    if(!bytes)return 1;
    if(!control || !control->previousOverlay || !control->prefixSyntax)return 0;
    if(!control->currentText){
        const xls_text* syntaxText=xlsSyntaxText(control->prefixSyntax);
        const XL6_SourceOverlayItem* old=NULL;
        if(!syntaxText || strcmp(path,xlsSyntaxPath(control->prefixSyntax)) ||
           xlsFrontendOverlayLookup(control->previousOverlay,path,&old)!=1 || strcmp(path,old->path)){
            control->prefixSyntax=NULL;return 0;
        }
        const char* text=xlsTextData(syntaxText);size_t len=xlsTextSize(syntaxText);
        size_t bom=len>=3 && !memcmp(text,"\xef\xbb\xbf",3) ? 3u : 0u;
        control->previousText=old->text;control->currentText=text+bom;
        len-=bom;control->prefixLimit=old->size<len ? old->size : len;
    }
    if(bytes>control->prefixLimit)return 0;
    size_t first=control->prefixVerified;
    if(bytes<=first)return 1;
    if(memcmp(control->previousText+first,control->currentText+first,bytes-first)){
        for(size_t i=first;i<bytes;++i){
            if(control->previousText[i]!=control->currentText[i]){
                control->prefixLimit=i;
                control->prefixVerified=i;
                break;
            }
        }
        return 0;
    }
    control->prefixVerified=bytes;
    return 1;
}
static int xlsRawTranslatedShape(XL6_AstRange old,XL6_AstRange current)
{
    if(old.startLine<=0 || current.startLine<=0)return 0;
    const int lines=current.startLine-old.startLine;
    /* Keep the typed index fact at its original size. */
    if(lines<-(1<<28) || lines>=(1<<28))return 0;
    return old.known && current.known &&
        (old.startOffset!=current.startOffset || lines) &&
        old.endOffset>=old.startOffset && current.endOffset>=current.startOffset &&
        old.endOffset-old.startOffset==current.endOffset-current.startOffset &&
        old.endLine>=old.startLine && current.endLine>=current.startLine &&
        old.endLine-old.startLine==current.endLine-current.startLine &&
        old.startColumn==current.startColumn && old.endColumn==current.endColumn;
}
static int xlsRawOffsetPlacement(const xls_sem_moves* moves,const char* path,XL6_AstRange old,XL6_AstRange current)
{
    const xls_sem_move* move=&moves->only;
    if(moves->changed!=1 || !path || strcmp(path,move->path) || move->oldSkip!=move->newSkip ||
       !xlsRawTranslatedShape(old,current) || old.endOffset>xlsTextSize(move->oldText)-move->oldSkip ||
       current.endOffset>xlsTextSize(move->newText)-move->newSkip)return 0;
    /* A single source diff can span several actual edits. The immutable raw
     * unit proves grammar and ownership; prove its entire relocated byte
     * slice independently of that diff's middle. The checked start anchors
     * every scalar column in the equal slice, including its first line. */
    int line,column;
    size_t before=move->oldSkip+old.startOffset,after=move->newSkip+current.startOffset;
    return xlsTextCompilerPosition(move->oldText,before,&line,&column) && line==old.startLine && column==old.startColumn &&
        xlsTextCompilerPosition(move->newText,after,&line,&column) && line==current.startLine && column==current.startColumn &&
        (old.startLine==current.startLine ||
         (xlsTextCompilerPosition(move->oldText,move->oldSkip+old.endOffset,&line,&column) && line==old.endLine && column==old.endColumn &&
          xlsTextCompilerPosition(move->newText,move->newSkip+current.endOffset,&line,&column) && line==current.endLine && column==current.endColumn)) &&
        !memcmp(xlsTextData(move->oldText)+before,xlsTextData(move->newText)+after,old.endOffset-old.startOffset);
}
static int xlsRawLocalRange(XL6_AstRange range,XL6_AstRange lexical)
{
    return !range.known || (xlsSemInsideRange(range,lexical) && range.startLine>=lexical.startLine &&
        range.endLine>=range.startLine && range.endLine<=lexical.endLine);
}
static int xlsRawLocalCoordinates(const XL6_AstNode* node,const char* path,XL6_AstRange lexical)
{
    if(!node->line && !node->column && !node->range.known && !node->tokenRange.known)return 1;
    const char* source=xl6AstSourcePath(node);
    return source && !strcmp(source,path) && xlsRawLocalRange(node->range,lexical) &&
        xlsRawLocalRange(node->tokenRange,lexical) &&
        ((!node->line && !node->column) || (node->line>=lexical.startLine && node->line<=lexical.endLine));
}
static int xlsRawEarlierType(const XL6_AstNode* node,const char* path,XL6_AstRange lexical,size_t* prefix)
{
    XL6_AstRange a=node->range,b=node->tokenRange;
    const char* source=xl6AstSourcePath(node);
    if(!source || strcmp(source,path) || (!a.known && !b.known) ||
       ((node->line || node->column) && (node->line<1 || node->line>=lexical.startLine || node->column<1)))return 0;
    if((a.known && (a.endOffset<a.startOffset || a.endOffset>=lexical.startOffset ||
                    a.startLine<1 || a.endLine<a.startLine || a.endLine>=lexical.startLine)) ||
       (b.known && (b.endOffset<b.startOffset || b.endOffset>=lexical.startOffset ||
                    b.startLine<1 || b.endLine<b.startLine || b.endLine>=lexical.startLine)))return 0;
    size_t end=a.known ? a.endOffset : 0;
    if(b.known && b.endOffset>end)end=b.endOffset;
    if(prefix && end+1>*prefix)*prefix=end+1;
    return 1;
}
static int xlsRawLocalTree(const XL6_AstNode* node,const char* path,XL6_AstRange lexical,size_t depth,
    size_t* visited,size_t* prefix,int type)
{
    if(!node)return 1;
    if(depth>512 || (node->childCount && !node->children) ||
       ((++*visited&63u)==0 && xlsFrontendCancelPoll()))return 0;
    if(!xlsRawLocalCoordinates(node,path,lexical) &&
       (!type || !xlsRawEarlierType(node,path,lexical,prefix)))return 0;
    if(!xlsRawLocalTree(node->inferredType,path,lexical,depth+1,visited,prefix,1) ||
       !xlsRawLocalTree(node->semanticDeclaredType,path,lexical,depth+1,visited,prefix,1))return 0;
    for(size_t i=0;i<node->childCount;++i)
        if(!xlsRawLocalTree(node->children[i],path,lexical,depth+1,visited,prefix,type))return 0;
    return 1;
}
static int xlsRawOffsetPrefix(xls_typed_function* function,const XL6_AstNode* root,const char* path,size_t* bytes)
{
    const char* source=xl6AstSourcePath(root);
    if(!source || strcmp(source,path))return 0;
    if(xlsTypedFunctionOffsetPrefix(function,bytes))return 1;
    size_t visited=0,extent=0;
    if(!xlsRawLocalTree(root,path,root->range,0,&visited,&extent,0))return 0;
    xlsTypedFunctionRememberOffsetPrefix(function,extent);
    *bytes=extent;
    return 1;
}
#endif
int xlsRawBodyMemoSize(const void* opaque,xls_raw_unit* unit,const char* path,size_t* bytes)
{
    const xls_sem_memo* memo=opaque;const xls_raw_fact* fact=memo ? xlsRawMemoFind(memo->raw,unit,NULL) : NULL;
    const XL6_AstNode* raw=fact ? xlsRawUnitNode(unit) : NULL;
    if(!fact || !raw || !path || !bytes || !xl6AstSourcePath(raw) || strcmp(path,xl6AstSourcePath(raw)))return 0;
    *bytes=fact->rawBytes;return 1;
}
/* The projection cache intentionally has no body facts for small/non-inert
 * functions. Keep their immutable syntax identity separately within the SAME
 * raw-memo budget so an unchanged eager predecessor need not block all later
 * work. This is only a preflight: no semantic result is admitted by this map. */
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
static int xlsRawPrefixSlot(const xls_raw_memo* memo,xls_raw_unit* unit,size_t* slot)
{
    if(!memo || !unit || !slot)return 0;
    const size_t* found=xrtMapConstGet(&memo->owners,(xbytesview){(const unsigned char*)&unit,sizeof(unit)});
    if(!found || *found==SIZE_MAX || *found>=memo->entries.Count)return 0;
    *slot=*found;return 1;
}
static void xlsRawPrefixCapture(xls_sem_memo* owner,const XL6_AstNode* root)
{
    xls_raw_memo* memo=owner ? owner->raw : NULL;
    if(!memo || !root || root->childCount!=memo->entries.Count)return;
    for(size_t i=0;i<root->childCount;++i){
        if((i&63u)==0 && xlsFrontendCancelPoll())return;
        xls_raw_binding* binding=xlsRawBodyBinding(root->children[i]);
        if(!binding || binding->deferred)continue;
        xbytesview key={(const unsigned char*)&binding->unit,sizeof(binding->unit)};
        const size_t* found=xrtMapConstGet(&memo->owners,key);
        if(found){if(*found!=i)*(size_t*)xrtMapGet(&memo->owners,key)=SIZE_MAX;continue;}
        if(!memo->prefixUnits.Count){
            xarray units={0};
            if(!xrtArrayInit(&units,sizeof(xls_raw_unit*)) || !xrtArrayResize(&units,root->childCount) ||
               memo->bytes>XLS_RAW_MEMO_BYTES || units.Capacity>(XLS_RAW_MEMO_BYTES-memo->bytes)/sizeof(xls_raw_unit*)){
                xrtArrayUnit(&units);return;
            }
            memo->bytes+=units.Capacity*sizeof(xls_raw_unit*);memo->prefixUnits=units;
        }
        size_t bytes=binding->bytes;
        if(memo->bytes>XLS_RAW_MEMO_BYTES || bytes>XLS_RAW_MEMO_BYTES-memo->bytes ||
           128>XLS_RAW_MEMO_BYTES-memo->bytes-bytes || !xrtMapSet(&memo->owners,key,&i))return;
        *(xls_raw_unit**)xrtArrayGet(&memo->prefixUnits,i)=xlsRawUnitRetain(binding->unit);memo->bytes+=bytes+128;
    }
}

static size_t xlsRawDirectDeclarationCount(const XL6_AstNode* function)
{
    if(!function || function->childCount<4 || !function->children[3])return SIZE_MAX;
    const XL6_AstNode* body=function->children[3];
    if(body->kind!=XL6_AST_BLOCK || body->childCount>512 || (body->childCount && !body->children))return SIZE_MAX;
    size_t count=0;
    for(size_t i=0;i<body->childCount;++i){
        const XL6_AstNode* statement=body->children[i];
        if(!statement)return SIZE_MAX;
        if(statement->kind==XL6_AST_VAR_DECL)++count;
    }
    return count;
}

static const XL6_AstNode* xlsRawPredecessorNode(const xls_raw_memo* memo,size_t slot)
{
    const xls_raw_fact* fact=*(xls_raw_fact* const*)xrtArrayConstGet(&memo->entries,slot);
    xls_raw_unit* unit=slot<memo->prefixUnits.Count ? *(xls_raw_unit* const*)xrtArrayConstGet(&memo->prefixUnits,slot) : NULL;
    if(!unit && fact)unit=fact->unit;
    return xlsRawUnitNode(unit);
}

/* A changed predecessor can shift IDs in subsequent functions. Use the
 * parsed declaration count only to keep those bodies eager, never to prove
 * that two allocation intervals or semantic results are interchangeable. */
static int xlsRawPredecessorDeclarationsChanged(const xls_raw_scope* scope,const xls_raw_memo* memo,size_t slot)
{
    const XL6_AstNode* before=xlsRawPredecessorNode(memo,slot);
    if(!before)return 0;
    const char* name=xl6SemFuncName(before);
    const char* path=xl6AstSourcePath(before);
    size_t beforeCount=xlsRawDirectDeclarationCount(before);
    if(!name || !path || beforeCount==SIZE_MAX)return 0;
    for(size_t i=0;i<scope->bindings.Count;++i){
        if((i&63u)==0 && xlsFrontendCancelPoll())return 0;
        const xls_raw_binding* binding=xrtArrayConstGet(&scope->bindings,i);
        const XL6_AstNode* after=xlsRawUnitNode(binding->unit);
        if(!after || after==before || after->kind!=before->kind)continue;
        const char* afterName=xl6SemFuncName(after);
        const char* afterPath=xl6AstSourcePath(after);
        if(afterName && afterPath && !strcmp(name,afterName) && !strcmp(path,afterPath)){
            size_t afterCount=xlsRawDirectDeclarationCount(after);
            if(afterCount!=SIZE_MAX && afterCount!=beforeCount)return 1;
        }
    }
    return 0;
}

/* The current projection has syntax units but no registered bindings for its
 * own changed functions yet. Ambiguous overloads keep the original deferred admission. */
static int xlsRawSourceDeclarationsChanged(const xls_raw_memo* memo,size_t slot,const xls_syntax* syntax)
{
    const XL6_AstNode* before=xlsRawPredecessorNode(memo,slot);
    const char* name=before ? xl6SemFuncName(before) : NULL;
    size_t original=xlsRawDirectDeclarationCount(before);
    if(!name || original==SIZE_MAX)return 0;
    const XL6_AstNode* match=NULL;
    for(size_t i=0;i<xlsRawBodySyntaxUnitCount(syntax);++i){
        if((i&63u)==0 && xlsFrontendCancelPoll())return 0;
        const XL6_AstNode* node=xlsRawUnitNode(xlsRawBodySyntaxUnitAt(syntax,i));
        if(!node || node->kind!=before->kind)continue;
        const char* candidate=xl6SemFuncName(node);
        if(!candidate || strcmp(name,candidate))continue;
        if(match)return 0;
        match=node;
    }
    size_t current=xlsRawDirectDeclarationCount(match);
    return current!=SIZE_MAX && current!=original;
}

typedef struct xls_raw_source_match {
    const XL6_AstNode* functions[3];
    unsigned seen;
} xls_raw_source_match;

static unsigned xlsRawSourceKind(const XL6_AstNode* node)
{return node->kind==XL6_AST_FUNC ? 0u : node->kind==XL6_AST_ASYNC_FUNC ? 1u : 2u;}

/* Build the lookup only when checking a second changed function.
 * Known raw identities already have their old slots, even for overloads. */
static int xlsRawSourceReplacements(const xls_raw_memo* memo,const xls_syntax* syntax,xmap* names,size_t budget)
{
    if(!xrtMapInit(names,sizeof(xls_raw_source_match)))return 0;
    for(size_t i=0;i<xlsRawBodySyntaxUnitCount(syntax);++i){
        if((i&63u)==0 && xlsFrontendCancelPoll())return 0;
        xls_raw_unit* unit=xlsRawBodySyntaxUnitAt(syntax,i);
        const XL6_AstNode* node=xlsRawUnitNode(unit);
        size_t slot=SIZE_MAX;
        if(!xlsSemFunction(node) || xlsRawPrefixSlot(memo,unit,&slot))continue;
        const char* name=xl6SemFuncName(node);
        if(!name)continue;
        xbytesview key={(const unsigned char*)name,strlen(name)};
        unsigned kind=xlsRawSourceKind(node),bit=1u<<kind;
        xls_raw_source_match* match=xrtMapGet(names,key);
        if(match){
            match->functions[kind]=match->seen&bit ? NULL : node;
            match->seen|=bit;
        }else{
            /* Include the owned key, entry header, and spare hash buckets. */
            const size_t overhead=sizeof(xls_raw_source_match)+128u;
            if(key.Size>budget || overhead>budget-key.Size)return 0;
            xls_raw_source_match first={.seen=bit};first.functions[kind]=node;
            if(!xrtMapSet(names,key,&first))return 0;
            budget-=key.Size+overhead;
        }
    }
    return 1;
}

static int xlsRawReplacementDeclarationsChanged(const xls_raw_memo* memo,size_t slot,const xmap* names)
{
    const XL6_AstNode* before=xlsRawPredecessorNode(memo,slot);
    const char* name=xlsSemFunction(before) ? xl6SemFuncName(before) : NULL;
    if(!name)return 0;
    const xls_raw_source_match* match=xrtMapConstGet(names,(xbytesview){(const unsigned char*)name,strlen(name)});
    if(!match)return 0;
    size_t oldCount=xlsRawDirectDeclarationCount(before);
    size_t newCount=xlsRawDirectDeclarationCount(match->functions[xlsRawSourceKind(before)]);
    return oldCount!=SIZE_MAX && newCount!=SIZE_MAX && oldCount!=newCount;
}

/* Avoid omitting a newly leased body before earlier inputs are available.
 * Such a function may allocate symbols/types and force the original whole
 * attempt to retry. This is a conservative work preflight,not freshness or
 * semantic admission. All original IDs/environment/final checks still run. */
size_t xlsRawBodyModelPrefix(const xls_raw_scope* scope,const xls_syntax* syntax,int* limitNative,int* eagerEntry)
{
    if(limitNative)*limitNative=0;
    if(eagerEntry)*eagerEntry=0;
    xls_model_source_control* control=scope ? scope->modelSource : NULL;
    const xls_sem_memo* memo=control ? control->memo : NULL;
    const XL6_AstNode* root=scope && scope->nativeSource ? xlsTypedModuleRoot(scope->nativeSource) : NULL;
    if(!scope || !scope->ordinary || !scope->ready || scope->failed || !memo || memo!=scope->baseline || !memo->raw ||
       !root || root!=memo->finalizedRoot || root->childCount!=memo->entries.Count || !memo->entries.Count ||
       memo->entries.Count>65536 || scope->unitBytes>scope->limit || memo->entries.Count>scope->limit-scope->unitBytes ||
       xlsRawBodySyntaxUnitCount(syntax)>65536)return 0;
    size_t count=memo->entries.Count,end=0;unsigned char* seen=xrtCalloc(count,1);if(!seen)return 0;
    xmap replacements={0};
    for(size_t i=0;i<scope->bindings.Count;++i){
        if((i&63u)==0 && xlsFrontendCancelPoll())goto done;
        const xls_raw_binding* binding=xrtArrayConstGet(&scope->bindings,i);size_t slot=SIZE_MAX;
        if(xlsRawPrefixSlot(memo->raw,binding->unit,&slot) && slot<count)seen[slot]=1;
    }
    for(size_t i=0;i<xlsRawBodySyntaxUnitCount(syntax);++i){
        if((i&63u)==0 && xlsFrontendCancelPoll())goto done;
        size_t slot=SIZE_MAX;if(xlsRawPrefixSlot(memo->raw,xlsRawBodySyntaxUnitAt(syntax,i),&slot) && slot<count)seen[slot]=1;
    }
    /* Earlier inputs have not been analyzed when the entry is projected.
     * Keep its uncached body eager until their immutable raw identities are
     * present. Changes inside the current input still go through the complete
     * existing semantic/ID/coordinate guards and original retry path. This
     * preflight is deliberately not a claim about allocation equivalence. */
    const char* currentPath=xlsSyntaxPath(syntax);
    int checkedSource=0,indexed=0,earlierSourceFunction=0;
    for(;end<count;++end){
        const XL6_AstNode* node=root->children[end];const char* path=xl6AstSourcePath(node);
        if(!xlsSemFunction(node))continue;
        if(seen[end]){
            if(currentPath && path && !strcmp(path,currentPath))earlierSourceFunction=1;
            continue;
        }
        if(!currentPath || !path || strcmp(path,currentPath)){
            if(limitNative)*limitNative=xlsRawPredecessorDeclarationsChanged(scope,memo->raw,end);
            break;
        }
        int changed;
        if(!checkedSource++)changed=xlsRawSourceDeclarationsChanged(memo->raw,end,syntax);
        else{
            if(checkedSource==2)indexed=xlsRawSourceReplacements(memo->raw,syntax,&replacements,
                scope->limit-scope->unitBytes-count);
            changed=indexed && xlsRawReplacementDeclarationsChanged(memo->raw,end,&replacements);
        }
        if(changed){
            if(end<control->changedDeclarationSlot)control->changedDeclarationSlot=end;
            if(limitNative)*limitNative=1;
            if(eagerEntry)*eagerEntry=!earlierSourceFunction && memo->path && !strcmp(currentPath,memo->path);
            break;
        }
    }
done:xrtMapUnit(&replacements);xrtFree(seen);return end;
}
#else
size_t xlsRawBodyModelPrefix(const xls_raw_scope* scope,const xls_syntax* syntax,int* limitNative,int* eagerEntry)
{(void)scope;(void)syntax;if(limitNative)*limitNative=0;if(eagerEntry)*eagerEntry=0;return 0;}
#endif
int xlsRawBodyMemoAdmit(const void* opaque,xls_raw_unit* unit,const char* path,const XL6_AstRange* range,size_t* bytes)
{
    const xls_sem_memo* memo=opaque;size_t slot=0;
    const xls_raw_fact* fact=memo ? xlsRawMemoFind(memo->raw,unit,&slot) : NULL;
    const XL6_AstNode* raw=xlsRawUnitNode(unit);
    const xls_sem_entry* old=fact ? xrtArrayConstGet(&memo->entries,slot) : NULL;
    if(!fact || !old || !old->unit || !old->unit->proof || !path || !range || !range->known ||
       !raw || !xl6AstSourcePath(raw) || strcmp(path,xl6AstSourcePath(raw)) || !xlsSemTailAllowsBodies() ||
       xlsSemBodyBudget()<sizeof(xls_sem_view) || old->unit->bytes>xlsSemBodyBudget()-sizeof(xls_sem_view))return 0;
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
    xls_raw_scope* scope=xlsRawBodyScopeCurrent();
    if(scope && scope->ordinary){
        xls_model_source_control* control=scope->modelSource;
        if(control && slot>=control->changedDeclarationSlot)return 0;
        /* The entry is copied before imported predecessor bodies arrive. */
        int requirePrefix=!old->native || (control && control->prefixActive &&
            (control->limitNative || (memo->path && !strcmp(path,memo->path))));
        if(requirePrefix && (!control || control->memo!=memo || !control->prefixActive || slot>=control->prefixEnd))return 0;
        if(!old->finalInput || !old->finalPlanValid || !memo->finalContext ||
           (!xlsRawRangeEqual(*range,old->lexicalRange) && !xlsRawTranslatedShape(old->lexicalRange,*range)))return 0;
        int modelLease=0;xls_typed_function* function=xlsSemNativeAcquire(memo,slot,&modelLease);
        int accepted=function && xlsRawRangeEqual(old->lexicalRange,xlsTypedFunctionRoot(function)->range);
        const XL6_AstNode* stored=function ? xlsTypedFunctionRoot(function) : NULL;
        if(stored && old->offsetView && xlsRawTranslatedShape(stored->range,old->lexicalRange))accepted=1;
        if(accepted && (!xlsRawRangeEqual(*range,stored->range) || old->offsetView)){
            /* Nonlocal inferred type locations can be held at their original
             * offsets only when their entire preceding byte prefix is proved. */
            size_t extent=0;
            accepted=xlsRawOffsetPrefix(function,stored,path,&extent) && xlsRawUnchangedPrefix(control,path,extent);
        }
        xlsTypedFunctionRelease(function);if(!accepted)return 0;
    }
#endif
    *bytes=fact->rawBytes;return 1;
}
static xls_raw_memo* xlsRawMemoCreate(size_t count)
{
    xls_raw_scope* s=xlsRawBodyScopeCurrent();if(!s || !s->ready || !s->preprocessValid || !s->preprocess.Size)return NULL;
    xls_raw_memo* memo=xrtCalloc(1,sizeof(*memo));if(!memo)return NULL;
    xrtAtomic32Init(&memo->references,1);
    if(!xrtArrayInit(&memo->entries,sizeof(xls_raw_fact*)) || !xrtArrayResize(&memo->entries,count) ||
       !xrtMapInit(&memo->owners,sizeof(size_t)) || !xlsSemKeyBytes(&memo->preprocess,s->preprocess.Data,s->preprocess.Size) ||
       memo->entries.Capacity>(XLS_RAW_MEMO_BYTES-sizeof(*memo))/sizeof(xls_raw_fact*))goto failed;
    memo->bytes=sizeof(*memo)+memo->entries.Capacity*sizeof(xls_raw_fact*);
    if(memo->preprocess.Capacity>XLS_RAW_MEMO_BYTES-memo->bytes)goto failed;
    memo->bytes+=memo->preprocess.Capacity;return memo;
failed:xlsRawMemoDestroy(memo);return NULL;
}
static int xlsRawMemoAdd(xls_sem_memo* owner,size_t slot,xls_raw_fact* fact)
{
    xls_raw_memo* memo=owner->raw;if(!memo || slot>=memo->entries.Count || !fact || fact->bytes>XLS_RAW_MEMO_BYTES-memo->bytes ||
       128>XLS_RAW_MEMO_BYTES-memo->bytes-fact->bytes || *(xls_raw_fact**)xrtArrayGet(&memo->entries,slot))return 0;
    xbytesview key={(const unsigned char*)&fact->unit,sizeof(fact->unit)};
    size_t* existing=xrtMapGet(&memo->owners,key);
    if(existing)*existing=SIZE_MAX; /* Ambiguity cannot depend on allocation. */
    else if(!xrtMapSet(&memo->owners,key,&slot))return 0;
    *(xls_raw_fact**)xrtArrayGet(&memo->entries,slot)=xlsRawFactRetain(fact);memo->bytes+=fact->bytes+128;return 1;
}
typedef struct xls_raw_capture {
    xls_raw_binding* binding;
    xstrbuf header;
    size_t functionBytes,body,end;
    int inert;
} xls_raw_capture;
static int xlsRawFunctionKey(xls_sem_entry* entry,XL6_AstNode* node,xls_raw_binding* b,xls_raw_capture* capture,xarray* raw)
{
    int okay=xlsSemKeyNodeRaw(&entry->key,node,raw);capture->functionBytes=okay ? entry->key.Size : 0;
    if(b && !b->deferred && b->stdlibVisited && !b->stdlibMarks && node->kind==XL6_AST_FUNC &&
       node->childCount>=4 && node->children[2] && node->children[2]->childCount &&
       (node->childCount<=4 || !node->children[4] || !node->children[4]->childCount) &&
       xlsSemKeyNode(&capture->header,node,0,2))capture->binding=b;
    return okay;
}
static void xlsRawCapturePrepare(xls_raw_capture* capture,const xarray* raw,const XL6_AstNode* function)
{
    if(!capture->binding || function->childCount<4)return;
    size_t body=0,end=raw->Count;
    while(body<raw->Count && ((const xls_sem_raw*)xrtArrayConstGet(raw,body))->node!=function->children[3])++body;
    if(!body || body==raw->Count)return;
    if(function->childCount>4){end=body+1;while(end<raw->Count && ((const xls_sem_raw*)xrtArrayConstGet(raw,end))->node!=function->children[4])++end;if(end==raw->Count)return;}
    for(size_t i=body;i<end;++i){const XL6_AstNode* n=((const xls_sem_raw*)xrtArrayConstGet(raw,i))->node;
        if(xl6SemNodeHasEntityIdentity(n) || n->kind==XL6_AST_YIELD || xlsRawBodyFeatureSpelling(n->text))return;
    }
    capture->body=body;capture->end=end;capture->inert=1;
}
static void xlsRawCaptureCommit(xls_sem_memo* memo,size_t slot,const xls_sem_entry* entry,const xarray* raw,xls_raw_capture* capture)
{
    if(!memo->raw || !capture->binding || !capture->inert || !entry->unit || !entry->unit->proof ||
       entry->unit->facts.Count!=raw->Count || !capture->functionBytes || capture->functionBytes>entry->key.Size)return;
    /* The ordinary source report and relocation map use their exact XRT
     * identities. A closed entry can retain the configured spelling in its
     * original parser AST. Keep that function eager when its raw source has
     * no exact report identity: the original coordinate proof would reject
     * it after any source edit. Do not omit it and force a whole-query retry,
     * or relax the original source/coordinate predicate. */
    const char* path=xl6AstSourcePath(xlsRawUnitNode(capture->binding->unit));
    if(!path || !xlsRawBodyEnvironmentHasPath(path))return;
    xls_raw_fact* fact=xrtCalloc(1,sizeof(*fact));if(!fact)return;
    xrtAtomic32Init(&fact->references,1);fact->unit=xlsRawUnitRetain(capture->binding->unit);
    fact->rawBytes=capture->binding->bytes;fact->header=capture->header;capture->header=(xstrbuf){0};
    fact->functionBytes=capture->functionBytes;fact->count=raw->Count;fact->body=capture->body;fact->end=capture->end;
    /* The original immutable proof already enumerated every located type
     * edge in exact clone order. Count the sparse header with the unchanged
     * predicate,then derive its omitted body's complement from that complete
     * proof. Do not walk the entire certified body a second time. */
    int okay=entry->unit->proof->facts==entry->unit->facts.Count;
    fact->totalPositions=entry->unit->proof->located.Count;size_t headerPositions=0;
    for(size_t i=0;okay && i<entry->unit->facts.Count;){
        if(i==fact->body){i=fact->end;continue;}
        const xls_sem_fact* f=xrtArrayConstGet(&entry->unit->facts,i);size_t count=0;
        if(!xlsSemBodyPositionCount(f->inferred,0,&count) || !xlsSemBodyPositionCount(f->declaredType,0,&count) ||
           headerPositions>fact->totalPositions || count>fact->totalPositions-headerPositions){okay=0;break;}
        headerPositions+=count;if(i<fact->body)fact->prefixPositions+=count;++i;
    }
    if(okay)fact->bodyPositions=fact->totalPositions-headerPositions;
    if(fact->rawBytes>XLS_RAW_MEMO_BYTES-sizeof(*fact) || fact->header.Capacity>XLS_RAW_MEMO_BYTES-sizeof(*fact)-fact->rawBytes)okay=0;
    if(okay){fact->bytes=sizeof(*fact)+fact->rawBytes+fact->header.Capacity;xlsRawMemoAdd(memo,slot,fact);}
    xlsRawFactRelease(fact);
}
static int xlsRawSparseHeader(const xls_raw_fact* raw,const xls_sem_view* view,const xarray* nodes,const xmap* sources,
    const XL6_AstNode* function,const xls_sem_cursor* cursor,XL6_SymbolId start,int shifted)
{
    xarray selected={0},facts={0},positions={0},copied={0};xls_sem_moves unchanged={0};int okay=0;
    if(!raw || raw->end<=raw->body || raw->end>raw->count || nodes->Count!=raw->count-(raw->end-raw->body)+1 ||
       view->unit->facts.Count!=raw->count || (view->positions.Count && view->positions.Count!=raw->totalPositions) ||
       !xrtArrayInit(&selected,sizeof(xls_sem_raw)) || !xrtArrayInit(&facts,sizeof(xls_sem_fact)) ||
       !xrtArrayInit(&positions,sizeof(xls_sem_position)) || !xrtMapInit(&unchanged.paths,sizeof(xls_sem_move)))goto done;
    size_t located=0;
    for(size_t i=0;i<raw->count;){
        if(i==raw->body){i=raw->end;located=raw->prefixPositions+raw->bodyPositions;continue;}
        size_t at=i<raw->body ? i : i-(raw->end-raw->body)+1;
        const xls_sem_raw* node=xrtArrayConstGet(nodes,at);const xls_sem_fact* fact=xrtArrayConstGet(&view->unit->facts,i);size_t count=0;
        if(!node || !fact || !xrtArrayPush(&selected,node) || !xrtArrayPush(&facts,fact))goto done;
        if(view->positions.Count){
            if(!xlsSemBodyPositionCount(fact->inferred,0,&count) || !xlsSemBodyPositionCount(fact->declaredType,0,&count))goto done;
            for(size_t j=0;j<count;++j){const xls_sem_position* position=xrtArrayConstGet(&view->positions,located+j);if(!position || !xrtArrayPush(&positions,position))goto done;}
        }
        located+=count;++i;
    }
    if(view->positions.Count && located!=view->positions.Count)goto done;
    xls_sem_unit unit={.symbols=view->unit->symbols,.facts=facts,.cursor=view->unit->cursor};
    xls_sem_entry header={.unit=&unit,.positions=positions,.lexicalRange=function->range};
    okay=xlsSemApplyFacts(&header,&selected,&unchanged,sources,&copied,function,cursor,start,shifted,NULL);
done:xrtArrayUnit(&selected);xrtArrayUnit(&facts);xrtArrayUnit(&positions);xrtArrayUnit(&copied);xrtMapUnit(&unchanged.paths);return okay;
}
static int xlsSemRawCheckFunc(XL6_SemContext* ctx,XL6_AstNode* node,xls_raw_binding* binding)
{
    xls_sem_build* build=xlsActiveSemBuild;xls_raw_scope* scope=xlsRawBodyScopeCurrent();int okay=0;
    xstrbuf state={0},header={0};xarray nodes={0},positions={0};xls_sem_view* view=NULL;
    size_t* slot=build && build->enabled ? xrtMapGet(&build->slots,(xbytesview){(const unsigned char*)&node,sizeof(node)}) : NULL;
    const xls_sem_entry* old=slot && build->baseline && xlsSemReadCompatible(build) ? xrtArrayConstGet(&build->baseline->entries,*slot) : NULL;
    size_t oldSlot=SIZE_MAX;const xls_raw_fact* raw=old ? xlsRawMemoFind(build->baseline->raw,binding->unit,&oldSlot) : NULL;
    xls_sem_memo* m=build ? build->memo : NULL;xls_sem_entry* entry=slot ? xrtArrayGet(&m->entries,*slot) : NULL;
    int ordinary=scope && scope->ordinary;
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
    xls_typed_function* native=NULL;int modelLease=0;
    int relocate=0;
#endif
    if(!scope || !scope->preprocessValid || scope->failed || !raw || !build->compatible || oldSlot!=*slot || !old->unit || !old->unit->proof ||
       binding->consumed || binding->stdlibMarks || !binding->stdlibVisited || ctx->currentClass || ctx->currentFunction ||
       ctx->typeParams || ctx->captureBoundary || ctx->currentReturns || (!ordinary && (!build->deferred || !build->deferredQuery)) ||
       !xlsSemTailAllowsBodies() || xlsSemQueryErrors(ctx) || !m->raw || node->childCount<4 ||
       !node->children[3] || node->children[3]->kind!=XL6_AST_BLOCK || node->children[3]->childCount ||
       !xlsSemQueryNeutral(node,0,&build->queryCursor) || !xlsSemKeyNode(&header,node,0,2) || !xlsSemEqualKey(&header,&raw->header))goto done;
    if(!ordinary && build->baseline->cursorSeed && !xlsSemEffectsAdmit(build,old))goto done;
    binding->consumed=1;
    entry->start=ctx->nextSymbolId;entry->typeStart=ctx->types.nextId;entry->lexicalRange=node->range;
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
    if(ordinary)native=xlsSemNativeAcquire(build->baseline,*slot,&modelLease);
    if(ordinary && native){
        if(!xlsRawRangeEqual(entry->lexicalRange,old->lexicalRange) &&
           !xlsRawOffsetPlacement(&build->moves,xl6AstSourcePath(node),old->lexicalRange,entry->lexicalRange))goto done;
        const XL6_AstNode* stored=xlsTypedFunctionRoot(native);
        relocate=!xlsRawRangeEqual(entry->lexicalRange,stored->range);
        if(relocate && !xlsRawTranslatedShape(stored->range,entry->lexicalRange))goto done;
    }
    if(ordinary && (!native || entry->start!=old->start || entry->typeStart!=old->typeStart ||
       !xlsSemEffectsAdmit(build,old)))goto done;
#else
    if(ordinary)goto done;
#endif
    if(entry->start!=old->start)build->symbolsShifted=1;
    if(xlsSemReadCompatible(build) && build->symbolsShifted){
        if(!build->symbolsSeen)xlsSemReadDisable(build);
        for(size_t i=build->symbolCursor;xlsSemReadCompatible(build) && i<*slot;++i)
            if(!xlsSemFunction(ctx->root->children[i]) && ctx->root->children[i]->kind!=XL6_AST_IMPORT)xlsSemReadDisable(build);
    }
    build->symbolsSeen=1;build->symbolCursor=*slot+1;
    if(entry->typeStart!=old->typeStart)xlsSemReadDisable(build);
    XL6_SymbolId symbolEnd=0;int shifted=build->symbolsShifted || entry->start!=old->unit->symbols.start;
    if(!xlsSemReadCompatible(build) || ctx->queryTypeNodes>65536u || ctx->queryTypeBytes>4u*1024u*1024u ||
       !xlsSemGlobalState(ctx,&state) || !raw->functionBytes || raw->functionBytes>old->key.Size ||
       !xlsSemKeyBytes(&entry->key,old->key.Data,raw->functionBytes) || !xlsSemKeyBytes(&entry->key,state.Data,state.Size) ||
       !xlsSemEqualKey(&entry->key,&old->key) || (!build->compatible && !xlsSemReadMatch(build,ctx,old->unit->reads,*slot)) ||
       old->unit->symbols.floor!=m->symbolFloor || !xlsSemSymbolsLimit(&old->unit->symbols,entry->start,&symbolEnd) ||
       old->end<old->start || old->end-old->start!=old->unit->symbols.end-old->unit->symbols.start ||
       (shifted && !old->unit->symbols.local) || old->typeNodes>65536u-ctx->queryTypeNodes || old->typeBytes>4u*1024u*1024u-ctx->queryTypeBytes ||
       !xrtArrayInit(&nodes,sizeof(xls_sem_raw)) || !xlsSemRawNodes(node,&nodes,0))goto done;
    uint64_t certified=0;
    if(!xlsSemBodyPrepareCount(old,raw->count,&build->moves,&build->sources,&positions,node,&build->queryCursor,entry->start,shifted,&certified))goto done;
    if(ordinary && symbolEnd!=old->end)goto done;
    if(ordinary
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
       && !relocate && xlsRawRangeEqual(entry->lexicalRange,old->lexicalRange)
#endif
    ){
        if(positions.Count!=old->positions.Count)goto done;
        for(size_t i=0;i<positions.Count;++i){const xls_sem_position* a=xrtArrayConstGet(&positions,i),*b=xrtArrayConstGet(&old->positions,i);
            if(a->line!=b->line || a->column!=b->column || !xlsRawRangeEqual(a->range,b->range) || !xlsRawRangeEqual(a->token,b->token))goto done;
        }
    }
    size_t limit=xlsSemBodyBudget();
    view=xlsSemViewCreate(old->unit,&positions,limit);
    if(!view || entry->key.Capacity>XLS_SEM_MEMO_BYTES-m->bytes || view->bytes>XLS_SEM_MEMO_BYTES-m->bytes-entry->key.Capacity ||
       !xlsRawMemoAdd(m,*slot,(xls_raw_fact*)raw) ||
       !xlsRawSparseHeader(raw,view,&nodes,&build->sources,node,&build->queryCursor,entry->start,shifted))goto done;
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
    if(ordinary){
        if(modelLease){entry->native=xlsTypedFunctionRetain(native);entry->nativeModelLease=1;}
        else if(!xlsSemNativeRetain(m,entry,native))goto done;
        entry->offsetView=relocate;
    }
    if(ordinary)entry->effectCount=old->effectCount;
#endif
    entry->view=view;entry->unit=view->unit;entry->positions=view->positions;view=NULL;
    m->bytes+=entry->key.Capacity+entry->view->bytes;
    ctx->nextSymbolId=symbolEnd;ctx->types.nextId=old->typeEnd;ctx->queryTypeNodes+=old->typeNodes;ctx->queryTypeBytes+=old->typeBytes;
    entry->end=symbolEnd;entry->typeEnd=old->typeEnd;entry->typeNodes=old->typeNodes;entry->typeBytes=old->typeBytes;
    if(entry->end!=old->end)build->symbolsShifted=1;
    if(entry->typeEnd!=old->typeEnd)xlsSemReadDisable(build);
    ++build->work.reused;if(!build->compatible)++m->readWork.reused;xlsSemReadOwnChanged(build,node);
    if(certified){++build->work.proofHits;build->work.proofNodes+=certified;}
    ++scope->consumed;okay=1;
done:
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
    xlsTypedFunctionRelease(native);
#endif
    xrtStrBufFree(&state);xrtStrBufFree(&header);xrtArrayUnit(&nodes);xrtArrayUnit(&positions);xlsSemViewRelease(view);
    if(!okay){if(build)build->bodyFailure=1;if(scope)scope->failed=1;}
    return okay;
}

size_t xlsFrontendSemRawMemoBytes(const xls_sem_memo* memo)
{return memo && memo->raw ? memo->raw->bytes : 0;}
