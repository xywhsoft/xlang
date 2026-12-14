/* Included in the shared import TU after its original member rewrite helper.
 * It supplies real public export spellings to the existing semantic candidate
 * checker, without a second namespace lookup or type/signature algorithm. */
#include "analysis/frontend_namespace_cursor.h"


/* Capture actual visible type spellings before the import table is freed.
 * Source overlays for dependencies share the query, not its namespace. */
#include "analysis/frontend_cancel.h"
static int xlsImportsCaptureTypeLabels(const XL6_ImportSymbolTable* symbols,const char* path,
    const XL6_SourceOverlay* overlay,const XL6_ImportNameMap* direct)
{
    int cursor=overlay && overlay->completionQuery;
    if(cursor ? !xlsFrontendNamespaceReady() || !xl6CompletionTarget(overlay->completionQuery,path) :
                !xlsModuleGraphWantsLabels())return 1;
    /* The compiler has already validated the selected names. A direct
       spelling, including an alias, takes precedence over a qualified one.
       Builtin module aliases have no internal import symbol. */
    for(size_t i=0;i<direct->count;++i){
        if(!(i%64) && xlsFrontendCancelPoint(XLS_CANCEL_SEM_MODULE,1))return 0;
        const XL6_ImportNameMapItem* item=&direct->items[i];
        if(!xl6ImportsIsInternalImportName(item->internalName) || !item->name)continue;
        if(!cursor)xlsModuleGraphTypeLabel(path,item->internalName,"",item->name);
        else if(!xlsFrontendTypeLabel(item->internalName,"",item->name))return 0;
    }
    const char* previous=NULL;
    int visible=0;
    for(size_t i=0;i<symbols->count;++i){
        if(!(i%64) && xlsFrontendCancelPoint(XLS_CANCEL_SEM_MODULE,1))return 0;
        const XL6_ImportSymbol* symbol=&symbols->items[i];
        if(!symbol->supported || !xl6ImportsSymbolIsType(symbol) ||
           !symbol->internalName || !symbol->ns || !symbol->name)continue;
        if(!previous || strcmp(previous,symbol->ns)){
            previous=symbol->ns;
            visible=xl6ImportsNamespaceIsPublic(symbols,previous);
        }
        if(!visible)continue;
        if(!cursor)xlsModuleGraphTypeLabel(path,symbol->internalName,symbol->ns,symbol->name);
        else if(!xlsFrontendTypeLabel(symbol->internalName,symbol->ns,symbol->name))return 0;
    }
    return 1;
}

static int xlsImportsNamespaceCursor(const XL6_AstNode* node)
{
    return xlsFrontendNamespaceReady() && node && xlsFrontendNamespaceCursor(node);
}
static int xlsImportsCaptureNamespace(XL6_AstNode* node,const XL6_ImportSymbolTable* symbols,const char* ns)
{
    if(!xlsFrontendNamespaceStart()) return 0;
    for(size_t i=0;i<symbols->count;++i) {
        const XL6_ImportSymbol* symbol=&symbols->items[i];
        if(symbol->supported && xl6ImportsTextEquals(symbol->ns,ns) &&
            !xlsFrontendNamespaceAdd(symbol->internalName,symbol->name)) return 0;
    }
    xl6ImportsRewriteMemberToName(node,XL6_COMPLETION_MARKER);
    return node->text!=NULL;
}
