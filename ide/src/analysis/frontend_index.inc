/* Included only after the immutable shared sem_index.c by the checked build
 * adapter. Reuses its collector, limits, selection and type-domain rules. */
#include "analysis/frontend_index.h"
#include "analysis/index_modules.h"
#include "analysis/index_entities.h"
#include "analysis/frontend_types.h"
#include "analysis/frontend_sem.h"
struct xls_semantic_index { XL6_IndexBuild build;xls_module_graph* modules;xls_entity_view* entities;xls_index_canonical_work canonicalWork; };
#include "analysis/frontend_entities.inc"

void xlsFrontendIndexDestroy(xls_semantic_index* index)
{
    if(!index) return;
    XL6_IndexBuild* b=&index->build;
    if(b->storage){xlsIndexStorageParentRelease(b->storage);b->facts=NULL;}
    else if(b->facts) for(size_t i=0;i<b->count;++i) xrtFree(b->facts[i].canonical);
    xrtFree(b->facts); xrtFree(b->sources); xlsEntityViewRelease(index->entities);xlsModuleGraphRelease(index->modules);xrtFree(index);
}
void xlsFrontendIndexAttachModules(xls_semantic_index* index,xls_module_graph* graph)
{if(index){xls_module_graph* retained=xlsModuleGraphRetain(graph);xlsModuleGraphRelease(index->modules);index->modules=retained;xlsEntityViewRelease(index->entities);index->entities=xlsIndexEntitiesBuild(&index->build,graph);}}
const xls_entity_view* xlsSemanticIndexEntities(const xls_semantic_index* index)
{return index ? index->entities : NULL;}
int xlsSemanticIndexEntityFact(const xls_semantic_index* index,size_t at,xls_entity_fact* out)
{
    if(out)*out=(xls_entity_fact){0};
    if(!index || !out || at>=index->build.count)return 0;
    const XL6_IndexFact* f=xlsIndexFactAt(&index->build,at);const XL6_AstNode* n=f->node;const xls_entity_view* v=index->entities;
    *out=(xls_entity_fact){xlsEntityViewSymbol(v,n->semanticDeclaredSymbolId),xlsEntityViewSymbol(v,n->semanticSymbolId),xlsEntityViewSymbol(v,n->semanticTargetSymbolId),xlsEntityViewSymbol(v,n->semanticCompoundOperatorSymbolId),xlsEntityViewType(v,f->declaredType),xlsEntityViewType(v,f->referencedType),xlsEntityViewType(v,n->semanticTypeId),xlsEntityViewType(v,f->type ? f->type->semanticTypeId : 0)};return 1;
}
const xls_module_graph* xlsSemanticIndexModules(const xls_semantic_index* index)
{return index ? index->modules : NULL;}
uint64_t xlsSemanticIndexModuleIdentity(const xls_semantic_index* index,size_t source)
{return xlsModuleGraphSource(index ? index->modules : NULL,source);}
static xls_semantic_index* xlsIndexCreate(const XL6_AstNode* root,const XL6_SourceReport* report,
    const xls_sem_memo* memo,const xls_semantic_index* previous,const xls_sem_memo* previousMemo,
    xls_index_canonical_work* discarded,char* error,size_t capacity)
{
    if(error && capacity) *error=0;
    const char* failure="cannot allocate semantic index";
    xls_semantic_index* index=xrtCalloc(1,sizeof(*index));
    if(index) {
        XL6_IndexBuild* b=&index->build;
        b->root=root; b->report=report;
        if(!root || !report || !report->complete) failure="semantic index requires a complete checked source report";
        else {
            if(xl6IndexBudget(b,sizeof(*index)+1024)) {
                    b->storage=xlsIndexStorageCreate(b);
                    if(xlsFrontendSemMemoHasOffsetViews(memo)){
                        if(!b->storage){xlsFrontendIndexDestroy(index);return NULL;}
                        for(size_t i=0;i<root->childCount;++i){
                            b->storage->chunks[i+1].byteOffset=xlsFrontendSemMemoByteOffset(memo,root,i);
                            b->storage->chunks[i+1].lineOffset=xlsFrontendSemMemoLineOffset(memo,root,i);
                        }
                    }
                    xls_type_alias_scope aliases;
                    xlsFrontendTypeAliasBegin(&aliases,root,8u*1024u*1024u);
                    xls_index_canonical_scope canonical={.previous=xlsIndexCanonicalScope,.build=b,
                        .baseline=previous ? previous->build.storage : NULL,.memo=memo,.previousMemo=previousMemo,
                        .previousRoot=previous ? previous->build.root : NULL,.limit=memo ? xlsIndexCanonicalBudget() : 0};
                    xlsIndexCanonicalScope=&canonical;
                    XL6_IndexBuild* previousBuild=xlsTypedIndexBuild; xlsTypedIndexBuild=b;
                    int okay=xl6IndexVisit(b,root,0,1);
                    if(okay)okay=xlsIndexCanonicalSeal(&canonical);
                    xlsTypedIndexBuild=previousBuild;xlsIndexCanonicalScope=canonical.previous;
                    index->canonicalWork=canonical.work;
                    xlsFrontendTypeAliasEnd(&aliases);
                    if(okay) return index;
            }
            if(b->error) failure=b->error;
        }
    }
    if(error && capacity) snprintf(error,capacity,"%s",failure);
    if(discarded && index)*discarded=index->canonicalWork;
    xlsFrontendIndexDestroy(index); return NULL;
}
xls_semantic_index* xlsFrontendIndexCreate(const XL6_AstNode* root,
    const XL6_SourceReport* report,char* error,size_t capacity)
{return xlsIndexCreate(root,report,NULL,NULL,NULL,NULL,error,capacity);}
xls_semantic_index* xlsFrontendIndexCreateCached(const XL6_AstNode* root,const XL6_SourceReport* report,
    const xls_sem_memo* memo,const xls_semantic_index* previous,const xls_sem_memo* previousMemo,char* error,size_t capacity)
{
    if(!memo)return xlsFrontendIndexCreate(root,report,error,capacity);
    xls_index_canonical_work discarded={0};
    xls_semantic_index* index=xlsIndexCreate(root,report,memo,previous,previousMemo,&discarded,error,capacity);
    if(index)return index;
    index=xlsFrontendSemMemoHasOffsetViews(memo) ? xlsIndexCreate(root,report,memo,NULL,NULL,NULL,error,capacity) :
        xlsFrontendIndexCreate(root,report,error,capacity);
    if(index){++index->canonicalWork.fallbacks;index->canonicalWork.calls+=discarded.calls;
        index->canonicalWork.valuesReused+=discarded.valuesReused;index->canonicalWork.declined+=discarded.declined;}
    return index;
}
xls_index_canonical_work xlsFrontendIndexCanonicalWork(const xls_semantic_index* index)
{return index ? index->canonicalWork : (xls_index_canonical_work){0};}
size_t xlsFrontendIndexBudgetUsed(const xls_semantic_index* index)
{ return index ? index->build.budget : 0; }
int xlsFrontendIndexFunctionSpan(const xls_semantic_index* index,const XL6_AstNode* root,size_t* first,size_t* count)
{
    if(first)*first=0;
    if(count)*count=0;
    if(!index || !root || !first || !count)return 0;
    const XL6_IndexBuild* b=&index->build;
    for(size_t i=0;i<b->count;++i)if(xlsIndexFactAt(b,i)->node==root){
        size_t end=i+1;unsigned id=(unsigned)i+1;
        while(end<b->count && xlsIndexFactAt(b,end)->parent>=id){
            if(xlsIndexFactAt(b,end)->parent> end)return 0;
            ++end;
        }
        *first=i;*count=end-i;return 1;
    }
    return 0;
}
size_t xlsSemanticIndexCount(const xls_semantic_index* index)
{ return index ? index->build.count : 0; }
static xls_index_range xlsFrontendRange(const XL6_SourceReport* report,
    unsigned source,const XL6_AstRange* range,int64_t delta,int lines)
{
    xls_index_range out={0};
    /* Same null-range contract as xl6IndexRange in the shared serializer. */
    if(!source || !range || !range->known) return out;
    XL6_AstRange placed;
    if(delta || lines){placed=xlsIndexPlaceRange(*range,delta,lines);range=&placed;}
    const XL6_SourceReportItem* file=&report->items[source-1];
    const unsigned char* text=(const unsigned char*)file->text;
    size_t bom=file->size>=3 && text[0]==0xef && text[1]==0xbb && text[2]==0xbf ? 3 : 0;
    text+=bom; size_t size=file->size-bom;
    if(range->endOffset<range->startOffset || range->endOffset>size ||
       (range->startOffset<size && (text[range->startOffset]&0xc0)==0x80) ||
       (range->endOffset<size && (text[range->endOffset]&0xc0)==0x80)) return out;
    return (xls_index_range){range->startOffset,range->endOffset,range->startLine,
        range->startColumn,range->endLine,range->endColumn,1};
}
static void xlsFrontendFactValues(const XL6_IndexFact* f,unsigned id,xls_index_fact* out)
{
    const XL6_AstNode* n=f->node;
    *out=(xls_index_fact){.kind=xl6AstKindName(n->kind),.canonical=f->canonical,
        .id=id,.parent=f->parent,.source=f->source,.selectionSource=f->selectionSource,
        .declaredSymbol=n->semanticDeclaredSymbolId,.symbol=n->semanticSymbolId,
        .targetSymbol=n->semanticTargetSymbolId,.compoundOperatorSymbol=n->semanticCompoundOperatorSymbolId,
        .declaredType=f->declaredType,.referencedType=f->referencedType,
        .typeId=n->semanticTypeId,.typeAbi=n->semanticTypeAbiId,
        .typeObjectId=f->type ? f->type->semanticTypeId : 0,
        .typeObjectAbi=f->type ? f->type->semanticTypeAbiId : 0,
        .typeOrigin=!f->type ? 0 : n->semanticDeclaredType ? 1 : n->inferredType ? 2 : 3};
}
int xlsSemanticIndexFact(const xls_semantic_index* index,size_t at,xls_index_fact* out)
{
    if(!index || !out || at>=index->build.count)return 0;
    const XL6_IndexBuild* b=&index->build;const XL6_IndexFact* f=xlsIndexFactAt(b,at);const XL6_AstNode* n=f->node;
    xlsFrontendFactValues(f,(unsigned)at+1,out);
    out->range=xlsFrontendRange(b->report,f->source,&n->range,f->byteOffset,f->lineOffset);
    out->tokenRange=xlsFrontendRange(b->report,f->source,&n->tokenRange,f->byteOffset,f->lineOffset);
    out->selectionRange=xlsFrontendRange(b->report,f->selectionSource,
        f->selection ? &f->selection->tokenRange : NULL,f->byteOffset,f->lineOffset);
    return 1;
}
static enum xls_index_point_kind xlsFrontendPointKind(XL6_AstKind kind)
{
    switch(kind){
#define XLS_INDEX_NATIVE_KIND(name,text) case XL6_AST_##name:return XLS_INDEX_POINT_##name;
        XLS_INDEX_POINT_NATIVE_KINDS(XLS_INDEX_NATIVE_KIND)
        XLS_INDEX_POINT_ADDED_NATIVE_KINDS(XLS_INDEX_NATIVE_KIND)
#undef XLS_INDEX_NATIVE_KIND
#define XLS_INDEX_NATIVE_ALIAS(name,text,category) case XL6_AST_##name:return XLS_INDEX_POINT_##category;
        XLS_INDEX_POINT_ALIASES(XLS_INDEX_NATIVE_ALIAS)
#undef XLS_INDEX_NATIVE_ALIAS
#ifdef XLS_NATIVE_AST_C_RECORD
        case XL6_AST_C_RECORD:return XLS_INDEX_POINT_C_RECORD;
#endif
        default:return XLS_INDEX_POINT_OTHER;
    }
}
int xlsSemanticIndexPointFact(const xls_semantic_index* index,size_t at,xls_index_point_fact* out)
{
    if(!out)return 0;
    *out=(xls_index_point_fact){0};
    if(!xlsSemanticIndexFact(index,at,&out->fact))return 0;
    out->kind=xlsFrontendPointKind(xlsIndexFactAt(&index->build,at)->node->kind);
    return 1;
}
#include "analysis/frontend_function_index.inc"
#include "analysis/frontend_declarations.inc"
#include "analysis/frontend_callable_groups.inc"
#include "analysis/frontend_rename_policy.inc"
#include "analysis/frontend_inlay.inc"
