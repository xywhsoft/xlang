/* Included in the shared import TU after its original member rewrite helper.
 * It supplies real public export spellings to the existing semantic candidate
 * checker, without a second namespace lookup or type/signature algorithm. */
#include "analysis/frontend_namespace_cursor.h"


/* Capture actual visible type spellings before the import table is freed.
 * Source overlays for dependencies share the query, not its namespace. */
#include "analysis/frontend_cancel.h"
static int xlsImportsCaptureTypeLabels(const XL6_ImportSymbolTable* symbols,const char* path,
    const XL6_SourceOverlay* overlay)
{
    if(!overlay || !overlay->completionQuery || !xlsFrontendNamespaceReady() ||
       !xl6CompletionTarget(overlay->completionQuery,path))return 1;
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
        if(visible && !xlsFrontendTypeLabel(symbol->internalName,symbol->ns,symbol->name))return 0;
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
