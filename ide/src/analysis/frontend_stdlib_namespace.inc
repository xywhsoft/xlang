/* Included after the shared standard-library member rewrite helper. */
#include "analysis/frontend_context.h"
#include "analysis/frontend_namespace_cursor.h"

#include "analysis/frontend_string_methods.h"
#include "analysis/frontend_channel_methods.h"

const char* xlsFrontendChannelMethodNext(size_t* cursor)
{
    while(*cursor<sizeof(xl6StdlibImplicitMethods)/sizeof(*xl6StdlibImplicitMethods)){
        const XL6_StdlibImplicitMethod* method=&xl6StdlibImplicitMethods[(*cursor)++];
        if(xl6StdlibTextEquals(method->typeName,"channel"))return method->methodName;
    }
    return NULL;
}

int xlsFrontendStringMethodNext(size_t* cursor,const char** name,const char** internal,const char** source)
{
    while(*cursor<sizeof(xl6StdlibImplicitMethods)/sizeof(*xl6StdlibImplicitMethods)){
        const XL6_StdlibImplicitMethod* method=&xl6StdlibImplicitMethods[(*cursor)++];
        if(!xl6StdlibTextEquals(method->typeName,"string"))continue;
        const XL6_StdlibFunc* fn=xl6StdlibFindFunc(method->typeName,method->functionName,NULL);
        *name=method->methodName;
        *internal=fn ? fn->internalName : NULL;
        *source=fn ? fn->sourceBody : NULL;
        return 1;
    }
    return 0;
}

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
    xls_stdlib_completion_scope* scope=&xlsActiveStdlibScan->completionScope;
    scope->prefixBound=length!=0;
    for(size_t i=0;i<XL6_STDLIB_FUNC_COUNT;++i) {
        const XL6_StdlibFunc* function=&xl6StdlibFuncs[i];
        if(!xl6StdlibTextEquals(function->ns,namespaceName)) continue;
        scope->namespaceName=function->ns;
        if(length && strncmp(function->name,prefix,length)) continue;
        if(!xlsFrontendNamespaceAdd(function->internalName,function->name)) return 0;
        xl6StdlibMarkFuncUsed(used,namespaceName,function->name);
    }
    if(!scope->namespaceName) {
        for(size_t i=0;i<XL6_STDLIB_CONST_COUNT;++i) {
            if(xl6StdlibTextEquals(xl6StdlibConsts[i].ns,namespaceName)) {
                scope->namespaceName=xl6StdlibConsts[i].ns;
                break;
            }
        }
    }
    xl6StdlibRewriteMemberToName(node,XL6_COMPLETION_MARKER);
    return node->text!=NULL;
}

void xlsFrontendStdlibCompleteConstants(XL6_CompletionQuery* query,const char* namespaceName)
{
    const char* prefix=query->prefix;
    size_t length=prefix ? strlen(prefix) : 0;
    for(size_t i=0;i<XL6_STDLIB_CONST_COUNT;++i) {
        const XL6_StdlibConst* constant=&xl6StdlibConsts[i];
        if(!xl6StdlibTextEquals(constant->ns,namespaceName) ||
           (length && strncmp(constant->name,prefix,length)))continue;
        const char* type=xlsFrontendBuiltinLiteralType(constant->kind);
        char* canonical=type ? xrtStrDup(type) : NULL;
        if(!canonical) {
            query->error="cannot retain built-in constant completion type";
            return;
        }
        if(!xlsFrontendCompletionAddBuiltinConstant(query,constant->name,canonical))return;
    }
}
