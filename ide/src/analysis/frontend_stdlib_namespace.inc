/* Included after the shared standard-library member rewrite helper. */
#include "analysis/frontend_context.h"
#include "analysis/frontend_namespace_cursor.h"

static int xlsStdlibNamespaceCursor(const XL6_AstNode* node)
{
    return xlsActiveStdlibScan && xlsActiveStdlibScan->completion &&
        xlsFrontendNamespaceCursor(node);
}

static int xlsStdlibCaptureNamespace(XL6_AstNode* node,const char* namespaceName,int* used)
{
    if(!xlsFrontendNamespaceStart()) return 0;
    const char* prefix=xlsActiveStdlibScan->completion->prefix;
    size_t length=prefix ? strlen(prefix) : 0;
    xlsActiveStdlibScan->prefixBound=length!=0;
    for(size_t i=0;i<XL6_STDLIB_FUNC_COUNT;++i) {
        const XL6_StdlibFunc* function=&xl6StdlibFuncs[i];
        if(!xl6StdlibTextEquals(function->ns,namespaceName) ||
           (length && strncmp(function->name,prefix,length))) continue;
        if(!xlsFrontendNamespaceAdd(function->internalName,function->name)) return 0;
        xl6StdlibMarkFuncUsed(used,namespaceName,function->name);
    }
    xl6StdlibRewriteMemberToName(node,XL6_COMPLETION_MARKER);
    return node->text!=NULL;
}
