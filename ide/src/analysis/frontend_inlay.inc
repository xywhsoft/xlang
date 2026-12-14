#include "analysis/index_inlay.h"
#include "analysis/frontend_module_graph.h"
#include "analysis/frontend_cursor_type.h"
#include "analysis/frontend_type_labels.h"

/* Re-render only display-sensitive facts. Do not modify the shared canonical
 * text, even for a function body reused by a later version of this module. */
const char* xlsSemanticIndexInlayType(const xls_semantic_index* index,size_t at,char** owned)
{
    if(!owned)return NULL;
    *owned=NULL;
    if(!index || at>=index->build.count)return NULL;
    const XL6_IndexFact* f=xlsIndexFactAt(&index->build,at);
    const char* type=f->canonical;
    if(!type || !f->type)return NULL;
    int imported=strstr(type,"__xl6_import_") && xlsTypeHasInternalName(type);
    if(!imported && !strstr(type,"__class_handle<"))return type;
    *owned=xlsCursorTypeStringLimited(index->build.root,f->type,8192,128,8192);
    if(imported)*owned=xlsModuleGraphDisplayType(index->modules,f->source,*owned);
    /* A selective import may expose a factory without exposing its
       return type. Suppress that one hint if no public spelling exists. */
    if(imported && *owned && xlsTypeHasInternalName(*owned))return "";
    return *owned;
}
