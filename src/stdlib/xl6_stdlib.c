#include "src/stdlib/xl6_stdlib.h"
#include "src/backend/xl6_target_abi.h"
#include "src/stdlib/xl6_stdlib_data.h"

#include "src/common/xl6_common.h"
#include "src/parser/xl6_parser_api.h"

#include <stdio.h>

typedef struct XL6_StdlibTextBuilder {
    char* data;
    size_t len;
    size_t capacity;
    int ok;
} XL6_StdlibTextBuilder;

#define XL6_STDLIB_FUNC_INDEX_CAPACITY 4096u

#include "src/stdlib/xl6_stdlib_deps.inc"
#include "src/stdlib/xl6_stdlib_func_index.inc"

typedef char XL6_StdlibFuncIndexCapacityCheck[
    XL6_STDLIB_FUNC_COUNT * 2u <= XL6_STDLIB_FUNC_INDEX_CAPACITY ? 1 : -1];
typedef char XL6_StdlibFuncIndexWidthCheck[
    XL6_STDLIB_FUNC_COUNT < 65535u ? 1 : -1];

static int xl6StdlibTextEquals(const char* a, const char* b)
{
    return a != NULL && b != NULL && strcmp(a, b) == 0;
}

static char* xl6StdlibDupText(const char* text)
{
    const char* src = text != NULL ? text : "";
    return xrtStrDupN(src, strlen(src));
}

static void xl6StdlibBuilderInit(XL6_StdlibTextBuilder* builder)
{
    memset(builder, 0, sizeof(*builder));
    builder->ok = 1;
}

static void xl6StdlibBuilderFree(XL6_StdlibTextBuilder* builder)
{
    if ( builder == NULL ) {
        return;
    }
    xrtFree(builder->data);
    memset(builder, 0, sizeof(*builder));
}

static int xl6StdlibBuilderGrow(XL6_StdlibTextBuilder* builder, size_t addLen)
{
    char* newData;
    size_t required;
    size_t newCapacity;

    if ( builder == NULL || !builder->ok ) {
        return 0;
    }
    required = builder->len + addLen + 1;
    if ( required <= builder->capacity ) {
        return 1;
    }
    newCapacity = builder->capacity == 0 ? 512 : builder->capacity;
    while ( newCapacity < required ) {
        newCapacity *= 2;
    }
    newData = (char*)xrtRealloc(builder->data, newCapacity);
    if ( newData == NULL ) {
        builder->ok = 0;
        return 0;
    }
    builder->data = newData;
    builder->capacity = newCapacity;
    return 1;
}

static void xl6StdlibBuilderAppendN(XL6_StdlibTextBuilder* builder, const char* text, size_t len)
{
    if ( builder == NULL || text == NULL || !builder->ok ) {
        return;
    }
    if ( !xl6StdlibBuilderGrow(builder, len) ) {
        return;
    }
    memcpy(builder->data + builder->len, text, len);
    builder->len += len;
    builder->data[builder->len] = '\0';
}

static void xl6StdlibBuilderAppend(XL6_StdlibTextBuilder* builder, const char* text)
{
    xl6StdlibBuilderAppendN(builder, text, text != NULL ? strlen(text) : 0);
}

static void xl6StdlibBuilderAppendQuoted(XL6_StdlibTextBuilder* builder, const char* text)
{
    const unsigned char* p;

    xl6StdlibBuilderAppend(builder, "\"");
    if ( text != NULL ) {
        for ( p = (const unsigned char*)text; *p != '\0'; ++p ) {
            char tmp[7];
            if ( *p == '"' || *p == '\\' ) {
                tmp[0] = '\\';
                tmp[1] = (char)*p;
                tmp[2] = '\0';
                xl6StdlibBuilderAppend(builder, tmp);
            } else if ( *p < 0x20 ) {
                snprintf(tmp, sizeof(tmp), "\\x%02X", (unsigned)*p);
                xl6StdlibBuilderAppend(builder, tmp);
            } else {
                xl6StdlibBuilderAppendN(builder, (const char*)p, 1);
            }
        }
    }
    xl6StdlibBuilderAppend(builder, "\"");
}

static unsigned long long xl6StdlibFuncKeyHash(const char* ns, const char* name)
{
    const unsigned char* p;
    unsigned long long hash = 1469598103934665603ULL;

    for ( p = (const unsigned char*)(ns != NULL ? ns : ""); *p != '\0'; ++p ) {
        hash ^= *p;
        hash *= 1099511628211ULL;
    }
    hash ^= 0xFFu;
    hash *= 1099511628211ULL;
    for ( p = (const unsigned char*)(name != NULL ? name : ""); *p != '\0'; ++p ) {
        hash ^= *p;
        hash *= 1099511628211ULL;
    }
    return hash;
}

static const XL6_StdlibFunc* xl6StdlibFindFunc(const char* ns, const char* name, size_t* outIndex)
{
    size_t slot;
    size_t start;

    if ( name == NULL ) {
        return NULL;
    }
    slot = (size_t)(xl6StdlibFuncKeyHash(ns, name) & (XL6_STDLIB_FUNC_INDEX_CAPACITY - 1u));
    start = slot;
    while ( xl6StdlibFuncIndex[slot] != 0 ) {
        size_t index = (size_t)xl6StdlibFuncIndex[slot] - 1u;
        if ( xl6StdlibTextEquals(xl6StdlibFuncs[index].ns, ns) &&
             xl6StdlibTextEquals(xl6StdlibFuncs[index].name, name) ) {
            if ( outIndex != NULL ) {
                *outIndex = index;
            }
            return &xl6StdlibFuncs[index];
        }
        slot = (slot + 1u) & (XL6_STDLIB_FUNC_INDEX_CAPACITY - 1u);
        if ( slot == start ) {
            break;
        }
    }
    return NULL;
}

typedef struct XL6_StdlibImplicitMethod {
    const char* typeName;
    const char* methodName;
    const char* functionName;
    /* Ordinary generic source helper, not a second native implementation. */
    const char* sourceName;
} XL6_StdlibImplicitMethod;

/*
    隐性基础类只复用标准库函数，不另造一套实现。
    表中仅放适合作为实例方法、且第一个参数就是接收者的函数。
*/
static const XL6_StdlibImplicitMethod xl6StdlibImplicitMethods[] = {
    {"string", "byteLen", "byteLen"},
    {"string", "compare", "compare"},
    {"string", "equals", "equals"},
    {"string", "contains", "contains"},
    {"string", "indexOf", "indexOf"},
    {"string", "lastIndexOf", "lastIndexOf"},
    {"string", "count", "count"},
    {"string", "startsWith", "startsWith"},
    {"string", "endsWith", "endsWith"},
    {"string", "hasAny", "hasAny"},
    {"string", "like", "like"},
    {"string", "approx", "approx"},
    {"string", "sim", "sim"},
    {"string", "isUtf8", "isUtf8"},
    {"string", "lower", "lower"},
    {"string", "toLower", "lower"},
    {"string", "upper", "upper"},
    {"string", "toUpper", "upper"},
    {"string", "trim", "trim"},
    {"string", "ltrim", "ltrim"},
    {"string", "rtrim", "rtrim"},
    {"string", "filter", "filter"},
    {"string", "replace", "replace"},
    {"string", "split", "split"},
    {"string", "slice", "slice"},
    {"string", "left", "left"},
    {"string", "right", "right"},
    {"string", "mid", "mid"},
    {"string", "charAt", "charAt"},
    {"string", "byteAt", "byteAt"},
    {"string", "repeat", "repeat"},
    {"channel", "sendAsync", NULL, "__xl_channel_send_async"},
    {"channel", "sendAsyncCancel", NULL, "__xl_channel_send_async_cancel"},
    {"channel", "recvAsync", NULL, "__xl_channel_recv_async"},
    {"channel", "recvAsyncCancel", NULL, "__xl_channel_recv_async_cancel"},
    {"channel", "sendAsyncTimeout", NULL, "__xl_channel_send_async_timeout"},
    {"channel", "sendAsyncUntil", NULL, "__xl_channel_send_async_until"},
    {"channel", "sendAsyncTimeoutCancel", NULL, "__xl_channel_send_async_timeout_cancel"},
    {"channel", "sendAsyncUntilCancel", NULL, "__xl_channel_send_async_until_cancel"},
    {"channel", "recvAsyncTimeout", NULL, "__xl_channel_recv_async_timeout"},
    {"channel", "recvAsyncUntil", NULL, "__xl_channel_recv_async_until"},
    {"channel", "recvAsyncTimeoutCancel", NULL, "__xl_channel_recv_async_timeout_cancel"},
    {"channel", "recvAsyncUntilCancel", NULL, "__xl_channel_recv_async_until_cancel"}
};

static const XL6_StdlibImplicitMethod* xl6StdlibFindImplicitMethod(
    const char* typeName,
    const char* methodName)
{
    size_t i;

    for ( i = 0; i < sizeof(xl6StdlibImplicitMethods) / sizeof(xl6StdlibImplicitMethods[0]); ++i ) {
        if ( xl6StdlibTextEquals(xl6StdlibImplicitMethods[i].typeName, typeName) &&
             xl6StdlibTextEquals(xl6StdlibImplicitMethods[i].methodName, methodName) ) {
            return &xl6StdlibImplicitMethods[i];
        }
    }
    return NULL;
}

const char* xl6StdlibImplicitMethodInternalName(const char* typeName, const char* methodName)
{
    const XL6_StdlibImplicitMethod* method = xl6StdlibFindImplicitMethod(typeName, methodName);
    const XL6_StdlibFunc* func;

    if ( method == NULL ) {
        return NULL;
    }
    if(method->sourceName)return method->sourceName;
    func = xl6StdlibFindFunc(method->typeName, method->functionName, NULL);
    return func != NULL ? func->internalName : NULL;
}

static const XL6_StdlibConst* xl6StdlibFindConst(const char* ns, const char* name)
{
    size_t i;

    for ( i = 0; i < XL6_STDLIB_CONST_COUNT; ++i ) {
        if ( xl6StdlibTextEquals(xl6StdlibConsts[i].ns, ns) &&
             xl6StdlibTextEquals(xl6StdlibConsts[i].name, name) ) {
            return &xl6StdlibConsts[i];
        }
    }
    return NULL;
}

static int xl6StdlibNamespaceExists(const char* ns)
{
    size_t i;

    for ( i = 0; i < XL6_STDLIB_FUNC_COUNT; ++i ) {
        if ( xl6StdlibTextEquals(xl6StdlibFuncs[i].ns, ns) ) {
            return 1;
        }
    }
    for ( i = 0; i < XL6_STDLIB_CONST_COUNT; ++i ) {
        if ( xl6StdlibTextEquals(xl6StdlibConsts[i].ns, ns) ) {
            return 1;
        }
    }
    return 0;
}

static int xl6StdlibMarkFuncUsed(int* used, const char* ns, const char* name)
{
    size_t slot;
    size_t start;
    int changed;

    if ( used == NULL || name == NULL ) {
        return 0;
    }
    changed = 0;
    slot = (size_t)(xl6StdlibFuncKeyHash(ns, name) & (XL6_STDLIB_FUNC_INDEX_CAPACITY - 1u));
    start = slot;
    while ( xl6StdlibFuncIndex[slot] != 0 ) {
        size_t index = (size_t)xl6StdlibFuncIndex[slot] - 1u;
        if ( xl6StdlibTextEquals(xl6StdlibFuncs[index].ns, ns) &&
             xl6StdlibTextEquals(xl6StdlibFuncs[index].name, name) ) {
            /* 同名函数可能有多个重载，名称被使用时必须全部注入。 */
            if ( !used[index] ) {
                used[index] = 1;
                changed = 1;
            }
        }
        slot = (slot + 1u) & (XL6_STDLIB_FUNC_INDEX_CAPACITY - 1u);
        if ( slot == start ) {
            break;
        }
    }
    return changed;
}

static int xl6StdlibFuncUsed(const int* used, const char* ns, const char* name)
{
    size_t slot;
    size_t start;

    if ( used == NULL || name == NULL ) {
        return 0;
    }
    slot = (size_t)(xl6StdlibFuncKeyHash(ns, name) & (XL6_STDLIB_FUNC_INDEX_CAPACITY - 1u));
    start = slot;
    while ( xl6StdlibFuncIndex[slot] != 0 ) {
        size_t index = (size_t)xl6StdlibFuncIndex[slot] - 1u;
        if ( used[index] &&
             xl6StdlibTextEquals(xl6StdlibFuncs[index].ns, ns) &&
             xl6StdlibTextEquals(xl6StdlibFuncs[index].name, name) ) {
            return 1;
        }
        slot = (slot + 1u) & (XL6_STDLIB_FUNC_INDEX_CAPACITY - 1u);
        if ( slot == start ) {
            break;
        }
    }
    return 0;
}

static int xl6StdlibIsCompilerIntrinsicMember(const char* ns, const char* name)
{
    if ( !xl6StdlibTextEquals(ns, "task") ) {
        return 0;
    }
    return xl6StdlibTextEquals(name, "spawn") ||
           xl6StdlibTextEquals(name, "cancel") ||
           xl6StdlibTextEquals(name, "whenAny") ||
           xl6StdlibTextEquals(name, "all") ||
           xl6StdlibTextEquals(name, "race");
}

static void xl6StdlibApplyDeps(int* used)
{
    size_t i;
    int changed;

    if ( used == NULL ) {
        return;
    }

    /*
        依赖关系是有向图，不依赖表项顺序。
        反复传播到固定点后，间接依赖和循环依赖都会得到完整且稳定的结果。
    */
    do {
        changed = 0;
        for ( i = 0; i < XL6_STDLIB_DEPENDENCY_COUNT; ++i ) {
            const XL6_StdlibDependency* dependency = &xl6StdlibDependencies[i];

            if ( xl6StdlibFuncUsed(
                    used,
                    dependency->sourceNamespace,
                    dependency->sourceName) ) {
                changed |= xl6StdlibMarkFuncUsed(
                    used,
                    dependency->targetNamespace,
                    dependency->targetName);
            }
        }
    } while ( changed );
}
static int xl6StdlibAppendPath(char* out, size_t outSize, const char* text)
{
    size_t oldLen;
    size_t addLen;

    if ( out == NULL || outSize == 0 || text == NULL ) {
        return 0;
    }
    oldLen = strlen(out);
    addLen = strlen(text);
    if ( oldLen + addLen + 1 > outSize ) {
        return 0;
    }
    memcpy(out + oldLen, text, addLen + 1);
    return 1;
}

static int xl6StdlibReceiverPath(const XL6_AstNode* node, char* out, size_t outSize)
{
    if ( out == NULL || outSize == 0 || node == NULL ) {
        return 0;
    }
    out[0] = '\0';
    if ( node->kind == XL6_AST_NAME ) {
        return xl6StdlibAppendPath(out, outSize, node->text);
    }
    if ( node->kind == XL6_AST_MEMBER && node->childCount > 0 && node->children[0] != NULL ) {
        if ( !xl6StdlibReceiverPath(node->children[0], out, outSize) ) {
            return 0;
        }
        if ( !xl6StdlibAppendPath(out, outSize, ".") ) {
            return 0;
        }
        return xl6StdlibAppendPath(out, outSize, node->text);
    }
    return 0;
}

static void xl6StdlibRewriteMemberToName(XL6_AstNode* node, const char* name)
{
    size_t i;

    if ( node == NULL || name == NULL ) {
        return;
    }

    /* 释放原成员访问结果，保留节点位置用于诊断。 */
    for ( i = 0; i < node->childCount; ++i ) {
        xl6AstFree(node->children[i]);
    }
    xrtFree(node->children);
    xrtFree(node->text);

    node->kind = XL6_AST_NAME;
    node->children = NULL;
    node->childCount = 0;
    node->childCapacity = 0;
    node->text = xl6StdlibDupText(name);
}

static void xl6StdlibRewriteMemberToLiteral(XL6_AstNode* node, XL6_AstKind kind, const char* value)
{
    size_t i;
    int negativeInt;

    if ( node == NULL || value == NULL ) {
        return;
    }
    negativeInt = kind == XL6_AST_INT && value[0] == '-' && value[1] != '\0';
    for ( i = 0; i < node->childCount; ++i ) {
        xl6AstFree(node->children[i]);
    }
    xrtFree(node->children);
    xrtFree(node->text);

    node->children = NULL;
    node->childCount = 0;
    node->childCapacity = 0;
    if ( negativeInt ) {
        XL6_AstNode* child = xl6AstNewText(XL6_AST_INT, value + 1, strlen(value + 1), NULL);
        if ( child == NULL ) {
            node->kind = kind;
            node->text = NULL;
            return;
        }
        child->line = node->line;
        child->column = node->column;
        node->kind = XL6_AST_UNARY;
        node->text = xl6StdlibDupText("-");
        xl6AstAddChild(node, child);
        return;
    }
    node->kind = kind;
    node->text = xl6StdlibDupText(value);
}

typedef struct XL6_StdlibNameScope {
    const struct XL6_StdlibNameScope* parent;
    const char** names;
    size_t count;
    size_t capacity;
} XL6_StdlibNameScope;

static void xl6StdlibScopeInit(XL6_StdlibNameScope* scope, const XL6_StdlibNameScope* parent)
{
    if ( scope == NULL ) {
        return;
    }
    memset(scope, 0, sizeof(*scope));
    scope->parent = parent;
}

static void xl6StdlibScopeFree(XL6_StdlibNameScope* scope)
{
    if ( scope == NULL ) {
        return;
    }
    xrtFree(scope->names);
    memset(scope, 0, sizeof(*scope));
}

static int xl6StdlibScopeContains(const XL6_StdlibNameScope* scope, const char* name)
{
    size_t i;

    for ( ; scope != NULL; scope = scope->parent ) {
        for ( i = 0; i < scope->count; ++i ) {
            if ( xl6StdlibTextEquals(scope->names[i], name) ) {
                return 1;
            }
        }
    }
    return 0;
}

static int xl6StdlibScopeAdd(XL6_StdlibNameScope* scope, const char* name)
{
    const char** names;
    size_t capacity;

    if ( scope == NULL || name == NULL || name[0] == '\0' || xl6StdlibScopeContains(scope, name) ) {
        return 1;
    }
    if ( scope->count == scope->capacity ) {
        capacity = scope->capacity == 0 ? 8 : scope->capacity * 2;
        names = (const char**)xrtRealloc(scope->names, capacity * sizeof(const char*));
        if ( names == NULL ) {
            return 0;
        }
        scope->names = names;
        scope->capacity = capacity;
    }
    scope->names[scope->count++] = name;
    return 1;
}

static int xl6StdlibScopeAddParams(XL6_StdlibNameScope* scope, const XL6_AstNode* params)
{
    size_t i;

    for ( i = 0; params != NULL && i < params->childCount; ++i ) {
        const XL6_AstNode* param = params->children[i];
        if ( param != NULL && !xl6StdlibScopeAdd(scope, param->text) ) {
            return 0;
        }
    }
    return 1;
}

static int xl6StdlibScopeAddDecl(XL6_StdlibNameScope* scope, const XL6_AstNode* node)
{
    size_t i;

    if ( node == NULL ) {
        return 1;
    }
    if ( node->kind == XL6_AST_VAR_DECL || node->kind == XL6_AST_CONST_DECL ) {
        return xl6StdlibScopeAdd(scope, node->text);
    }
    if ( node->kind == XL6_AST_MULTI_VAR_DECL && node->childCount > 0 ) {
        const XL6_AstNode* names = node->children[0];
        for ( i = 0; names != NULL && i < names->childCount; ++i ) {
            if ( names->children[i] != NULL && !xl6StdlibScopeAdd(scope, names->children[i]->text) ) {
                return 0;
            }
        }
    }
    return 1;
}

static const char* xl6StdlibReceiverRootName(const XL6_AstNode* node)
{
    while ( node != NULL && (node->kind == XL6_AST_MEMBER || node->kind == XL6_AST_SAFE_MEMBER) && node->childCount > 0 ) {
        node = node->children[0];
    }
    return node != NULL && node->kind == XL6_AST_NAME ? node->text : NULL;
}

static const XL6_StdlibFunc* xl6StdlibTextPieceCount(const XL6_AstNode* node,
    const XL6_StdlibNameScope* scope)
{
    if (node->kind != XL6_AST_MEMBER || node->childCount != 1 ||
        !xl6StdlibTextEquals(node->text, "length") ||
        (node->source && node->source->completionQuery)) return NULL;
    const XL6_AstNode* call = node->children[0];
    if (!call || call->kind != XL6_AST_CALL || call->childCount != 2) return NULL;
    const XL6_AstNode* member = call->children[0];
    if (!member || member->kind != XL6_AST_MEMBER || member->childCount != 1) return NULL;
    const XL6_AstNode* owner = member->children[0];
    if (!owner || owner->kind != XL6_AST_NAME || !xl6StdlibTextEquals(owner->text, "string") ||
        xl6StdlibScopeContains(scope, owner->text)) return NULL;
    const char* name = xl6StdlibTextEquals(member->text, "split") ? "stringSplitCount" :
        xl6StdlibTextEquals(member->text, "splitLines") ? "stringLinesCount" :
        xl6StdlibTextEquals(member->text, "fields") ? "stringFieldsCount" : NULL;
    return name ? xl6StdlibFindFunc("__xl_runtime", name, NULL) : NULL;
}

static int xl6StdlibRewriteRefsScoped(
    XL6_AstNode* node,
    int* used,
    XL6_DiagList* diags,
    XL6_StdlibNameScope* scope);

static int xl6StdlibRewriteCallable(
    XL6_AstNode* node,
    const XL6_AstNode* params,
    XL6_AstNode* body,
    int* used,
    XL6_DiagList* diags,
    XL6_StdlibNameScope* scope)
{
    XL6_StdlibNameScope functionScope;
    size_t i;
    int ok;

    xl6StdlibScopeInit(&functionScope, scope);
    ok = xl6StdlibScopeAddParams(&functionScope, params);
    for ( i = 0; ok && i < node->childCount; ++i ) {
        if ( node->children[i] != body &&
             !xl6StdlibRewriteRefsScoped(node->children[i], used, diags, &functionScope) ) {
            ok = 0;
        }
    }
    if ( ok && body != NULL ) {
        ok = xl6StdlibRewriteRefsScoped(body, used, diags, &functionScope);
    }
    xl6StdlibScopeFree(&functionScope);
    return ok;
}

/* Keep the full signature for references to json.quote and for calls with
 * runtime options. A direct call with no options or a literal null needs
 * neither a dynamic argument nor the configured bridge. */
static int xl6StdlibSelectDefaultJsonQuote(XL6_AstNode* args)
{
    if (args == NULL || args->childCount == 0 || args->childCount > 2) return 0;
    XL6_AstNode* text = args->children[0];
    if (args->childCount == 1) {
        return text->kind == XL6_AST_ARG ||
            (text->kind == XL6_AST_NAMED_ARG && xl6StdlibTextEquals(text->text, "text"));
    }

    XL6_AstNode* options = args->children[1];
    if (text->kind == XL6_AST_NAMED_ARG && xl6StdlibTextEquals(text->text, "options") &&
        options->kind == XL6_AST_NAMED_ARG && xl6StdlibTextEquals(options->text, "text")) {
        text = options;
        options = args->children[0];
    }
    if (text->kind != XL6_AST_ARG &&
        (text->kind != XL6_AST_NAMED_ARG || !xl6StdlibTextEquals(text->text, "text"))) return 0;
    if ((options->kind != XL6_AST_NAMED_ARG || !xl6StdlibTextEquals(options->text, "options")) &&
        (text->kind != XL6_AST_ARG || options->kind != XL6_AST_ARG)) return 0;
    if (options->childCount != 1 || options->children[0]->kind != XL6_AST_NULL) return 0;

    xl6AstFree(options);
    args->children[0] = text;
    args->children[1] = NULL;
    args->childCount = 1;
    return 1;
}

static int xl6StdlibHasTwoPathJoinArguments(const XL6_AstNode* args)
{
    if (args == NULL || args->childCount != 2) return 0;
    const XL6_AstNode* first = args->children[0];
    const XL6_AstNode* second = args->children[1];
    if (first->kind == XL6_AST_ARG && second->kind == XL6_AST_ARG) return 1;
    if (second->kind != XL6_AST_NAMED_ARG) return 0;
    if (xl6StdlibTextEquals(second->text, "second"))
        return first->kind == XL6_AST_ARG ||
            (first->kind == XL6_AST_NAMED_ARG && xl6StdlibTextEquals(first->text, "first"));
    return xl6StdlibTextEquals(second->text, "first") &&
        first->kind == XL6_AST_NAMED_ARG && xl6StdlibTextEquals(first->text, "second");
}

static const char* xl6StdlibDirectCallName(
    const char* ns, const char* name, XL6_AstNode* args, int* used)
{
    if (xl6StdlibTextEquals(ns, "json") && xl6StdlibTextEquals(name, "quote") &&
        xl6StdlibSelectDefaultJsonQuote(args)) {
        xl6StdlibMarkFuncUsed(used, ns, name);
        return "__xl_std_json_quote_default";
    }
    if (xl6StdlibTextEquals(ns, "path") && xl6StdlibTextEquals(name, "join") &&
        xl6StdlibHasTwoPathJoinArguments(args)) {
        xl6StdlibMarkFuncUsed(used, "__xl_runtime", "pathJoinTwo");
        return "__xl_std_path_join_two";
    }
    return NULL;
}

static int xl6StdlibRewriteRefsScoped(
    XL6_AstNode* node,
    int* used,
    XL6_DiagList* diags,
    XL6_StdlibNameScope* scope)
{
    char ns[128];
    const char* rootName;
    size_t index;
    size_t i;
    int ok;

    if ( node == NULL ) {
        return 1;
    }

    if ((node->kind==XL6_AST_TYPE || node->kind==XL6_AST_NAME) && node->text &&
        (!strcmp(node->text,"TccContext") || !strcmp(node->text,"XLangContext") ||
         !strcmp(node->text,"TccHandler") || !strcmp(node->text,"XLangHandler")) &&
        !xl6StdlibScopeContains(scope,node->text) && xl6TargetClang()) {
        if (diags) xl6DiagAddFile(diags,xl6AstSourcePath(node),node->line,node->column,
            "embedded compiler type unavailable on Clang AOT. Guard with XL_HAS_EMBEDDED_TCC");
        return 0;
    }
    const XL6_StdlibFunc* count = xl6StdlibTextPieceCount(node, scope);
    if (count) {
        /* The array result is observed only as its length. Keep the original
         * argument nodes for name binding, defaults and evaluation order. */
        XL6_AstNode* call = node->children[0];
        xl6StdlibRewriteMemberToName(call->children[0], count->internalName);
        if (!call->children[0]->text) return 0;
        xl6StdlibMarkFuncUsed(used, count->ns, count->name);
        xrtFree(node->children);
        xrtFree(node->text);
        node->kind = XL6_AST_CALL;
        node->flags = call->flags;
        node->text = NULL;
        node->children = call->children;
        node->childCount = call->childCount;
        node->childCapacity = call->childCapacity;
        call->children = NULL;
        call->childCount = 0;
        xl6AstFree(call);
    }

    if ( node->kind == XL6_AST_MODULE || node->kind == XL6_AST_BLOCK ) {
        XL6_StdlibNameScope blockScope;

        xl6StdlibScopeInit(&blockScope, scope);
        ok = 1;
        if ( node->kind == XL6_AST_MODULE ) {
            for ( i = 0; i < node->childCount; ++i ) {
                const XL6_AstNode* item = node->children[i];
                if ( !xl6StdlibScopeAddDecl(&blockScope, item) ) {
                    ok = 0;
                }
                if ( item != NULL &&
                     (item->kind == XL6_AST_FUNC || item->kind == XL6_AST_ASYNC_FUNC ||
                      item->kind == XL6_AST_EXTERN_FUNC || item->kind == XL6_AST_EXPORT_FUNC) &&
                     item->childCount > 0 && item->children[0] != NULL &&
                     !xl6StdlibScopeAdd(&blockScope, item->children[0]->text) ) {
                    ok = 0;
                }
            }
        }
        for ( i = 0; i < node->childCount; ++i ) {
            if ( !xl6StdlibRewriteRefsScoped(node->children[i], used, diags, &blockScope) ||
                 (node->kind == XL6_AST_BLOCK && !xl6StdlibScopeAddDecl(&blockScope, node->children[i])) ) {
                ok = 0;
            }
        }
        xl6StdlibScopeFree(&blockScope);
        return ok;
    }

    if ( node->kind == XL6_AST_FUNC || node->kind == XL6_AST_ASYNC_FUNC ||
         node->kind == XL6_AST_EXPORT_FUNC || node->kind == XL6_AST_GET || node->kind == XL6_AST_LET ) {
        const XL6_AstNode* params = node->childCount > 1 ? node->children[1] : NULL;
        XL6_AstNode* body = node->childCount > 3 ? node->children[3] : NULL;
        return xl6StdlibRewriteCallable(node, params, body, used, diags, scope);
    }
    if ( node->kind == XL6_AST_ANON_FUNC ) {
        const XL6_AstNode* params = node->childCount > 0 ? node->children[0] : NULL;
        XL6_AstNode* body = node->childCount > 2 ? node->children[2] : NULL;
        return xl6StdlibRewriteCallable(node, params, body, used, diags, scope);
    }
    if ( node->kind == XL6_AST_CREATE ) {
        const XL6_AstNode* params = node->childCount > 0 ? node->children[0] : NULL;
        XL6_AstNode* body = node->childCount > 1 ? node->children[1] : NULL;
        return xl6StdlibRewriteCallable(node, params, body, used, diags, scope);
    }
    if ( node->kind == XL6_AST_CLASS && node->childCount > 1 ) {
        const XL6_AstNode* body = node->children[1];
        XL6_StdlibNameScope classScope;

        xl6StdlibScopeInit(&classScope, scope);
        ok = 1;
        for ( i = 0; body != NULL && i < body->childCount; ++i ) {
            const XL6_AstNode* member = body->children[i];
            if ( member != NULL && member->kind == XL6_AST_FIELD &&
                 !xl6StdlibScopeAdd(&classScope, member->text) ) {
                ok = 0;
            }
        }
        for ( i = 0; ok && i < node->childCount; ++i ) {
            if ( node->children[i] != body &&
                 !xl6StdlibRewriteRefsScoped(node->children[i], used, diags, &classScope) ) {
                ok = 0;
            }
        }
        for ( i = 0; ok && body != NULL && i < body->childCount; ++i ) {
            if ( !xl6StdlibRewriteRefsScoped(body->children[i], used, diags, &classScope) ) {
                ok = 0;
            }
        }
        xl6StdlibScopeFree(&classScope);
        return ok;
    }
    if ( node->kind == XL6_AST_FOR && node->childCount > 2 ) {
        const XL6_AstNode* targets = node->children[0];
        XL6_StdlibNameScope loopScope;

        ok = xl6StdlibRewriteRefsScoped(node->children[1], used, diags, scope);
        xl6StdlibScopeInit(&loopScope, scope);
        for ( i = 0; ok && targets != NULL && i < targets->childCount; ++i ) {
            if ( targets->children[i] != NULL && !xl6StdlibScopeAdd(&loopScope, targets->children[i]->text) ) {
                ok = 0;
            }
        }
        if ( ok ) {
            ok = xl6StdlibRewriteRefsScoped(node->children[2], used, diags, &loopScope);
        }
        xl6StdlibScopeFree(&loopScope);
        return ok;
    }
    if ( node->kind == XL6_AST_CATCH && node->childCount > 1 ) {
        XL6_StdlibNameScope catchScope;
        const XL6_AstNode* catchName;
        XL6_AstNode* catchBlock;

        xl6StdlibScopeInit(&catchScope, scope);
        catchName = node->childCount == 3 ? node->children[1] : node->children[0];
        catchBlock = node->childCount == 3 ? node->children[2] : node->children[1];
        ok = xl6StdlibScopeAdd(&catchScope, catchName != NULL ? catchName->text : NULL) &&
             xl6StdlibRewriteRefsScoped(catchBlock, used, diags, &catchScope);
        xl6StdlibScopeFree(&catchScope);
        return ok;
    }

    if (node->kind == XL6_AST_CALL && node->childCount == 2) {
        XL6_AstNode* callee = node->children[0];
        if (callee->kind == XL6_AST_MEMBER && callee->childCount == 1 &&
            callee->children[0]->kind == XL6_AST_NAME &&
            !xl6StdlibScopeContains(scope, callee->children[0]->text)) {
            const char* owner = callee->children[0]->text;
            const char* direct = xl6StdlibDirectCallName(owner, callee->text, node->children[1], used);
            if (direct != NULL) {
                xl6StdlibRewriteMemberToName(callee, direct);
                if (callee->text == NULL) return 0;
            } else if (xl6StdlibTextEquals(owner, "path") &&
                       xl6StdlibTextEquals(callee->text, "join")) {
                node->flags |= XL6_AST_FLAG_STDLIB_PATH_JOIN;
            } else if (xl6StdlibTextEquals(owner, "string") &&
                       xl6StdlibTextEquals(callee->text, "join")) {
                node->flags |= XL6_AST_FLAG_STDLIB_TEXT_JOIN;
            } else if (xl6StdlibTextEquals(owner, "string") &&
                       (xl6StdlibTextEquals(callee->text, "split") ||
                        xl6StdlibTextEquals(callee->text, "chars") ||
                        xl6StdlibTextEquals(callee->text, "splitLines") ||
                        xl6StdlibTextEquals(callee->text, "fields") ||
                        xl6StdlibTextEquals(callee->text, "splitIter") ||
                        xl6StdlibTextEquals(callee->text, "linesIter") ||
                        xl6StdlibTextEquals(callee->text, "fieldsIter"))) {
                node->flags |= XL6_AST_FLAG_STDLIB_TEXT_PIECES;
            }
        }
    }

    /* 全局标准库函数：print(...) -> __xl_std_print(...)。 */
    if ( node->kind == XL6_AST_CALL && node->childCount > 0 &&
         node->children[0] != NULL && node->children[0]->kind == XL6_AST_NAME ) {
        XL6_AstNode* callee = node->children[0];
        const XL6_StdlibFunc* func = xl6StdlibScopeContains(scope, callee->text) ?
                                    NULL : xl6StdlibFindFunc("", callee->text, &index);
        if ( func != NULL ) {
            xl6StdlibMarkFuncUsed(used, "", callee->text);
            xrtFree(callee->text);
            callee->text = xl6StdlibDupText(func->internalName);
            if ( callee->text == NULL ) {
                return 0;
            }
        }
    }

    /* 标准库命名空间：math.log -> __xl_std_math_log。 */
    if ( node->kind == XL6_AST_MEMBER && node->childCount > 0 && node->children[0] != NULL ) {
        rootName = xl6StdlibReceiverRootName(node->children[0]);
        if ( !xl6StdlibScopeContains(scope, rootName) &&
             xl6StdlibReceiverPath(node->children[0], ns, sizeof(ns)) ) {
            const XL6_StdlibConst* constant = xl6StdlibFindConst(ns, node->text);
            if ( constant != NULL ) {
                xl6StdlibRewriteMemberToLiteral(node, constant->kind, constant->value);
                return node->text != NULL;
            }
            const XL6_StdlibFunc* func = xl6StdlibFindFunc(ns, node->text, &index);
            if ( func != NULL ) {
                const char* requirement=NULL;
                if ((!strcmp(ns,"tcc") || !strcmp(ns,"xlang")) && xl6TargetClang())
                    requirement="requires the embedded compiler. Use native TCC or guard with XL_HAS_EMBEDDED_TCC";
                if (xl6AbiTarget()==XL6_TARGET_ANDROID && !strcmp(func->internalName,"__xl_std_process_open"))
                    requirement="requires a desktop launcher. Use app.openUri with an application host";
                if (requirement) {
                    char message[512];
                    snprintf(message,sizeof(message),"%s.%s unsupported on %s: %s",ns,node->text,xl6TargetName(xl6AbiTarget()),requirement);
                    if (diags) xl6DiagAddFile(diags,xl6AstSourcePath(node),node->line,node->column,message);
                    return 0;
                }
                xl6StdlibMarkFuncUsed(used, ns, node->text);
                xl6StdlibRewriteMemberToName(node, func->internalName);
                return node->text != NULL;
            }
            if ( xl6StdlibNamespaceExists(ns) &&
                 !xl6StdlibIsCompilerIntrinsicMember(ns, node->text) ) {
                if ( diags != NULL ) {
                    xl6DiagAddFile(diags, xl6AstSourcePath(node), node->line, node->column, "standard library namespace has no such symbol");
                }
                return 0;
            }
        }

        /* 接收者类型尚未确定，此处只登记隐性方法所需的标准库实现。 */
        {
            const XL6_StdlibImplicitMethod* method = xl6StdlibFindImplicitMethod("string", node->text);
            if ( method != NULL ) {
                xl6StdlibMarkFuncUsed(used, method->typeName, method->functionName);
            }
        }
    }

    ok = 1;
    for ( i = 0; i < node->childCount; ++i ) {
        if ( !xl6StdlibRewriteRefsScoped(node->children[i], used, diags, scope) ) {
            ok = 0;
        }
    }
    return ok;
}

/* The dependency pass queries hundreds of names after scoped rewriting.
 * Collect exactly the syntactic occurrences it can observe. A spelling may
 * be both a member and a type, but a member alone must never select a type. */
enum { XL6_STDLIB_TYPE_REF = 1, XL6_STDLIB_MEMBER_REF = 2 };

static int xl6StdlibRecordRef(xmap* refs, const char* name, uint8 kind)
{
    bool added;
    if ( !name || !*name ) return 1;
    xbytesview key = {(const uint8*)name, strlen(name)};
    uint8* flags = (uint8*)xrtMapGetOrAdd(refs, key, &added);
    if ( !flags ) return 0;
    *flags = added ? kind : (uint8)(*flags | kind);
    return 1;
}

static int xl6StdlibCollectRefs(xmap* refs, const XL6_AstNode* node)
{
    if ( !node ) return 1;
    if ( node->kind == XL6_AST_TYPE &&
         !xl6StdlibRecordRef(refs, node->text, XL6_STDLIB_TYPE_REF) ) return 0;
    if ( node->kind == XL6_AST_MEMBER &&
         !xl6StdlibRecordRef(refs, node->text, XL6_STDLIB_MEMBER_REF) ) return 0;
    /* Type::<T>(...), Type(...) and Type.member use a NAME as first child. */
    if ( (node->kind == XL6_AST_GENERIC_INSTANT || node->kind == XL6_AST_CALL ||
          node->kind == XL6_AST_MEMBER) && node->childCount && node->children[0] &&
         node->children[0]->kind == XL6_AST_NAME &&
         !xl6StdlibRecordRef(refs, node->children[0]->text, XL6_STDLIB_TYPE_REF) ) return 0;
    for ( size_t i = 0; i < node->childCount; ++i ) {
        if ( !xl6StdlibCollectRefs(refs, node->children[i]) ) return 0;
    }
    return 1;
}

static int xl6StdlibHasRef(const xmap* refs, const char* name, uint8 kind)
{
    xbytesview key = {(const uint8*)name, strlen(name)};
    const uint8* flags = (const uint8*)xrtMapConstGet(refs, key);
    return flags && (*flags & kind);
}

static int xl6StdlibUsesTypeName(const xmap* refs, const char* name)
{
    return xl6StdlibHasRef(refs, name, XL6_STDLIB_TYPE_REF);
}

static int xl6StdlibUsesMemberName(const xmap* refs, const char* name)
{
    return xl6StdlibHasRef(refs, name, XL6_STDLIB_MEMBER_REF);
}

static int xl6StdlibUsesX509Types(const xmap* refs)
{
    static const char* const types[]={"Certificate","CertificateRevocationList","X509Name","X509NameAttribute",
        "X509Extensions","X509Extension","X509Algorithm","X509SignatureInfo","X509PublicKeyInfo",
        "X509SignatureKind","X509Digest","X509KeyKind","X509Curve",
        "X509GeneralNames","X509GeneralName","X509Oids","X509KeyUsage","X509BasicConstraints",
        "X509AuthorityKeyIdentifier","X509DistributionPoints","X509DistributionPoint","X509NameConstraints",
        "X509GeneralSubtrees","X509GeneralSubtree","X509GeneralNameKind","X509KeyUsageFlags",
        "X509ReasonFlags","X509DistributionNameKind",
        "X509CrlEntries","X509CrlEntry","X509IssuingDistributionPoint","X509CrlVersion","X509CrlReason",
        "X509SignatureStatus","X509CrlPolicyFlags","X509RevocationStatus","X509ValidatedCrl",
        "X509CrlSet","X509RevocationResult","X509RevocationCheck","__X509CrlCriticalContext",
        "X509TrustAnchor","X509PathPolicy","X509PathOutcome","X509Path","__X509PathCriticalContext",
        "X509PathFlags","X509ValidationStatus","X509PathReason","TrustStore","TrustStoreSnapshot",
        "TlsIdentity","TlsIdentityKind","TlsVerifier","TlsClientContext","TlsServerContext"};
    for(size_t i=0;i<sizeof(types)/sizeof(*types);++i)if(xl6StdlibUsesTypeName(refs,types[i]))return 1;
    return 0;
}

static int xl6StdlibNeedsX509(const xmap* refs,const int* used)
{
    return xl6StdlibUsesX509Types(refs) ||
        xl6StdlibFuncUsed(used,"x509","parseSubjectKeyId") ||
        xl6StdlibFuncUsed(used,"x509","parseCrlNumber") ||
        xl6StdlibFuncUsed(used,"x509","parseCrlReason") ||
        xl6StdlibFuncUsed(used,"x509","parseInvalidityDate");
}

static int xl6StdlibUsesX509CrlPolicyClasses(const xmap* refs)
{
    static const char* const types[]={"X509ValidatedCrl","X509CrlSet","X509RevocationResult",
        "X509RevocationCheck","__X509CrlCriticalContext"};
    for(size_t i=0;i<sizeof(types)/sizeof(*types);++i)
        if(xl6StdlibUsesTypeName(refs,types[i]))return 1;
    return 0;
}

static int xl6StdlibUsesX509PathClasses(const xmap* refs)
{
    /* Path methods and trust-store projections refer to each other. Inject
     * this declaration island together; runtime components still follow only
     * reachable calls, not the presence of an unused class declaration. */
    static const char* const names[]={"TrustStore","TrustStoreSnapshot","X509TrustAnchor","TlsVerifier","TlsClientContext",
        "X509PathPolicy","X509PathOutcome","X509Path","__X509PathCriticalContext"};
    for(size_t i=0;i<sizeof(names)/sizeof(*names);++i)if(xl6StdlibUsesTypeName(refs,names[i]))return 1;
    return 0;
}

static int xl6StdlibHasMemoryImport(const XL6_AstNode* node)
{
    if (!node) return 0;
    if (node->kind == XL6_AST_IMPORT && node->text &&
        (!strcmp(node->text, "memory") || !strcmp(node->text, "\"memory\""))) return 1;
    for (size_t i=0;i<node->childCount;++i)
        if (xl6StdlibHasMemoryImport(node->children[i])) return 1;
    return 0;
}

static int xl6StdlibHasConcurrentImport(const XL6_AstNode* node)
{
    if (!node) return 0;
    if (node->kind == XL6_AST_IMPORT && node->text &&
        (!strcmp(node->text, "concurrent") || !strcmp(node->text, "\"concurrent\""))) return 1;
    for (size_t i = 0; i < node->childCount; ++i)
        if (xl6StdlibHasConcurrentImport(node->children[i])) return 1;
    return 0;
}

static int xl6StdlibNodeDefinesClass(const XL6_AstNode* node)
{
    size_t i;

    if ( node == NULL ) {
        return 0;
    }
    if ( node->kind == XL6_AST_CLASS ) {
        return 1;
    }
    for ( i = 0; i < node->childCount; ++i ) {
        if ( xl6StdlibNodeDefinesClass(node->children[i]) ) {
            return 1;
        }
    }
    return 0;
}

static int xl6StdlibNeedsRandomClass(const xmap* refs, const int* used)
{
    (void)used;
    return xl6StdlibUsesTypeName(refs, "Random");
}

static int xl6StdlibNeedsBufferClass(const xmap* refs, const int* used)
{
    size_t index;

    if ( xl6StdlibFuncUsed(used, "hash", "u32Buffer") ||
         xl6StdlibFuncUsed(used, "hash", "u32BufferWithSeed") ||
         xl6StdlibFuncUsed(used, "hash", "u64Buffer") ||
         xl6StdlibFuncUsed(used, "hash", "u64BufferWithSeed") ) return 1;
    if ( xl6StdlibFuncUsed(used, "siphash", "hash64Buffer") ) return 1;
    if ( xl6StdlibFuncUsed(used, "random", "fillBytes") ||
         xl6StdlibFuncUsed(used, "random", "shuffleBuffer") ||
         xl6StdlibFuncUsed(used, "crypto", "fillRandomBytes") ) return 1;

    /* Buffer 返回值是标准库公开面的类型依赖，统一从注册表推导。 */
    if ( used != NULL ) {
        for ( index = 0; index < xl6StdlibFuncCount; ++index ) {
            if ( used[index] &&
                 xl6StdlibTextEquals(xl6StdlibFuncs[index].returnType, "Buffer") ) {
                return 1;
            }
        }

    }
    if ( xl6StdlibFindFunc("file", "readBytes", &index) != NULL && used[index] ) {
        return 1;
    }
    if ( xl6StdlibFindFunc("file", "writeBytes", &index) != NULL && used[index] ) {
        return 1;
    }
    if ( xl6StdlibFindFunc("file", "appendBytes", &index) != NULL && used[index] ) {
        return 1;
    }
    return xl6StdlibUsesTypeName(refs, "Buffer");
}

static int xl6StdlibNeedsXidClass(const xmap* refs, const int* used)
{
    static const char* names[] = {"make", "makeMany", "parse", "tryParse", "fromBytes"};
    size_t i;
    size_t index;

    if ( xl6StdlibUsesTypeName(refs, "Xid") ) {
        return 1;
    }
    if ( used == NULL ) {
        return 0;
    }
    for ( i = 0; i < sizeof(names) / sizeof(names[0]); ++i ) {
        if ( xl6StdlibFindFunc("id", names[i], &index) != NULL && used[index] ) {
            return 1;
        }
    }
    return 0;
}

/* 网络类按公开能力分组，避免任一网络类型把完整 TCP、UDP 和 DNS API 注入模块。 */
static int xl6StdlibNeedsNetAddressClass(const xmap* refs, const int* used)
{
    return xl6StdlibUsesTypeName(refs, "NetAddress") ||
           xl6StdlibUsesTypeName(refs, "NetAddressList") ||
           xl6StdlibUsesTypeName(refs, "NetInterface") ||
           xl6StdlibUsesTypeName(refs, "NetInterfaceList") ||
           xl6StdlibUsesTypeName(refs, "NetInterfaceAddress") ||
           xl6StdlibFuncUsed(used, "net", "interfaces") ||
           xl6StdlibFuncUsed(used, "net", "localAddress") ||
           xl6StdlibFuncUsed(used, "net", "resolve") ||
           xl6StdlibFuncUsed(used, "net", "resolveAll") ||
           xl6StdlibFuncUsed(used, "net", "resolveAsync");
}



/* 网络接口快照是独立基础能力，不应隐式引入 DNS、Engine 或 TCP。 */
static int xl6StdlibNeedsNetInterfaceClass(const xmap* refs, const int* used)
{
    return xl6StdlibUsesTypeName(refs, "NetInterfaceList") ||
           xl6StdlibUsesTypeName(refs, "NetInterface") ||
           xl6StdlibUsesTypeName(refs, "NetInterfaceAddress") ||
           xl6StdlibFuncUsed(used, "net", "interfaces");
}



static int xl6StdlibNeedsNetEngineClass(const xmap* refs, const int* used)
{
    return xl6StdlibUsesTypeName(refs, "NetEngine") ||
           xl6StdlibFuncUsed(used, "net", "stats") ||
           xl6StdlibFuncUsed(used, "net", "engine");
}



static int xl6StdlibNeedsNetEngineStatsClass(const xmap* refs, const int* used)
{
    return xl6StdlibUsesTypeName(refs, "NetEngineStats") ||
           xl6StdlibFuncUsed(used, "net", "stats");
}



static int xl6StdlibNeedsNetResolverStatsClass(const xmap* refs, const int* used)
{
    return xl6StdlibUsesTypeName(refs, "NetResolverStats") ||
           xl6StdlibFuncUsed(used, "net", "resolverStats");
}



static int xl6StdlibNeedsNetProxyClass(const xmap* refs, const int* used)
{
    return xl6StdlibUsesTypeName(refs, "NetProxy") ||
           xl6StdlibUsesTypeName(refs, "NetProxyType") ||
           xl6StdlibUsesTypeName(refs, "NetProxyAuth") ||
           xl6StdlibUsesTypeName(refs, "NetProxyHandshakeState") ||
           xl6StdlibFuncUsed(used, "net", "proxy");
}



static int xl6StdlibNeedsTcpStreamClass(const xmap* refs, const int* used)
{
    return xl6StdlibUsesTypeName(refs, "TcpStream") ||
           xl6StdlibFuncUsed(used, "tcp", "connect") ||
           xl6StdlibFuncUsed(used, "tcp", "connectAsync") ||
           xl6StdlibFuncUsed(used, "tcp", "dial") ||
           xl6StdlibFuncUsed(used, "tcp", "dialAsync") ||
           xl6StdlibFuncUsed(used, "tcp", "dialAsyncCancel") ||
           xl6StdlibFuncUsed(used, "tcp", "dialAsyncUntil") ||
           xl6StdlibFuncUsed(used, "tcp", "dialAsyncUntilCancel") ||
           xl6StdlibFuncUsed(used, "tcp", "dialCancel") ||
           xl6StdlibFuncUsed(used, "tcp", "dialUntil") ||
           xl6StdlibFuncUsed(used, "tcp", "dialUntilCancel");
}



/* 分隔帧与长度帧分别裁剪；共同结果类型不自行选择解析策略。 */
static int xl6StdlibNeedsLineFramerClass(const xmap* refs)
{
    return xl6StdlibUsesTypeName(refs, "LineFramer") ||
           xl6StdlibUsesMemberName(refs, "lineFramer");
}



static int xl6StdlibNeedsLengthFramerClass(const xmap* refs)
{
    return xl6StdlibUsesTypeName(refs, "LengthFramer") ||
           xl6StdlibUsesMemberName(refs, "lengthFramer");
}



static int xl6StdlibNeedsTcpListenerClass(const xmap* refs, const int* used)
{
    return xl6StdlibUsesTypeName(refs, "TcpListener") ||
           xl6StdlibFuncUsed(used, "tcp", "listen");
}



static int xl6StdlibNeedsUdpClass(const xmap* refs, const int* used)
{
    return xl6StdlibUsesTypeName(refs, "UdpSocket") ||
           xl6StdlibUsesTypeName(refs, "UdpPacket") ||
           xl6StdlibUsesTypeName(refs, "UdpBatch") ||
           xl6StdlibUsesTypeName(refs, "UdpMessage") ||
           xl6StdlibUsesTypeName(refs, "UdpErrorPacket") ||
           xl6StdlibFuncUsed(used, "udp", "bind") ||
           xl6StdlibFuncUsed(used, "udp", "connect") ||
           xl6StdlibFuncUsed(used, "udp", "open");
}



static int xl6StdlibNeedsUdpConfigClass(const xmap* refs, const int* used)
{
    return xl6StdlibUsesTypeName(refs, "UdpConfig") ||
           xl6StdlibUsesTypeName(refs, "UdpOverflow") ||
           xl6StdlibUsesTypeName(refs, "UdpTruncation") ||
           xl6StdlibFuncUsed(used, "udp", "config");
}

static int xl6StdlibNeedsTlsStreamClass(const xmap* refs, const int* used)
{
    size_t index;

    if ( xl6StdlibUsesTypeName(refs, "TlsStream") ) {
        return 1;
    }
    if ( used == NULL ) {
        return 0;
    }
    if ( xl6StdlibFindFunc("tls", "connect", &index) != NULL && used[index] ) {
        return 1;
    }
    return xl6StdlibFindFunc("tls", "connectAsync", &index) != NULL && used[index];
}

static int xl6StdlibNeedsTlsServerClass(const xmap* refs, const int* used)
{
    size_t index;

    if ( xl6StdlibUsesTypeName(refs, "TlsServer") ||
         xl6StdlibUsesTypeName(refs, "TlsServerStats") ) {
        return 1;
    }
    return used != NULL &&
           xl6StdlibFindFunc("tls", "listen", &index) != NULL &&
           used[index];
}



/* Exact declarations are admitted by referenced public type; provider selection
 * remains reachability-based, so a frame does not link TCP/TLS/DEFLATE. */
static int xl6StdlibNeedsWs(const xmap* refs)
{
#define XL6_WS_TYPE(Name) if(xl6StdlibUsesTypeName(refs,Name))return 1;
#include "src/stdlib/xl6_stdlib_ws_types.inc"
#undef XL6_WS_TYPE
    return 0;
}

static int xl6StdlibNeedsFileClass(const xmap* refs, const int* used)
{
    size_t index;

    if ( xl6StdlibUsesTypeName(refs, "File") ) {
        return 1;
    }
    return xl6StdlibFindFunc("file", "open", &index) != NULL && used[index];
}

static int xl6StdlibNeedsProcessClass(const xmap* refs, const int* used)
{
    size_t index;

    if (xl6StdlibUsesTypeName(refs,"ProcessCommand") ||
        xl6StdlibUsesTypeName(refs,"ProcessRunOptions") ||
        xl6StdlibUsesTypeName(refs,"ProcessResult") ||
        xl6StdlibUsesTypeName(refs,"ProcessExitStatus") ||
        xl6StdlibUsesTypeName(refs,"Process") ||
        xl6StdlibUsesTypeName(refs,"ProcessPipeline") ||
        xl6StdlibUsesTypeName(refs,"ProcessStageResult") ||
        xl6StdlibUsesTypeName(refs,"PipelineResult")) return 1;
    if ( used == NULL ) {
        return 0;
    }
    if ( xl6StdlibFindFunc("process", "run", &index) != NULL && used[index] ) {
        return 1;
    }
    if ( xl6StdlibFindFunc("process", "runFile", &index) != NULL && used[index] ) {
        return 1;
    }
    if ( xl6StdlibFindFunc("process", "cmd", &index) != NULL && used[index] ) {
        return 1;
    }
    if ( xl6StdlibFindFunc("process", "shell", &index) != NULL && used[index] ) {
        return 1;
    }
    if ( xl6StdlibFindFunc("process", "pipeline", &index) != NULL && used[index] ) {
        return 1;
    }
    if ( xl6StdlibFindFunc("process", "start", &index) != NULL && used[index] ) {
        return 1;
    }
    if ( xl6StdlibFindFunc("process", "startFile", &index) != NULL && used[index] ) {
        return 1;
    }
    return 0;
}

static int xl6StdlibNeedsTccClass(const xmap* refs, const int* used)
{
    static const char* names[] = {
        "Context",
        "run",
        "runFile",
        "compile",
        "compileFile",
        "vfsMount",
        "vfsClear"
    };
    size_t i;
    size_t index;

    if ( xl6StdlibUsesTypeName(refs, "TccContext") ||
         xl6StdlibUsesTypeName(refs, "TccHandler") ) {
        return 1;
    }
    for ( i = 0; i < XL6_ARRAY_COUNT(names); ++i ) {
        if ( xl6StdlibFindFunc("tcc", names[i], &index) != NULL && used[index] ) {
            return 1;
        }
    }
    return 0;
}

static int xl6StdlibNeedsXlangClass(const xmap* refs, const int* used)
{
    static const char* names[] = {
        "Context",
        "run",
        "runFile"
    };
    size_t i;
    size_t index;

    if ( xl6StdlibUsesTypeName(refs, "XLangContext") ||
         xl6StdlibUsesTypeName(refs, "XLangHandler") ) {
        return 1;
    }
    for ( i = 0; i < XL6_ARRAY_COUNT(names); ++i ) {
        if ( xl6StdlibFindFunc("xlang", names[i], &index) != NULL && used[index] ) {
            return 1;
        }
    }
    return 0;
}

static int xl6StdlibNeedsLoggerClass(const xmap* refs, const int* used)
{
    size_t index;

    if ( xl6StdlibUsesTypeName(refs, "Logger") ||
         xl6StdlibUsesTypeName(refs, "LogRecord") ||
         xl6StdlibUsesTypeName(refs, "LogFileMode") ||
         xl6StdlibUsesTypeName(refs, "LogFileSync") ||
         xl6StdlibUsesTypeName(refs, "LogQueueFull") ||
         xl6StdlibUsesTypeName(refs, "LogShutdown") ||
         xl6StdlibUsesTypeName(refs, "LogFileOptions") ||
         xl6StdlibUsesTypeName(refs, "LogFileStats") ||
         xl6StdlibUsesTypeName(refs, "LogAsyncOptions") ||
         xl6StdlibUsesTypeName(refs, "LogRingOptions") ||
         xl6StdlibUsesTypeName(refs, "LogQueueStats") ||
         xl6StdlibUsesTypeName(refs, "LogJsonOptions") ||
         xl6StdlibUsesTypeName(refs, "LogJsonFieldStyle") ||
         xl6StdlibUsesTypeName(refs, "LogNonFinite") ||
         xl6StdlibUsesTypeName(refs, "LogSink") ||
         xl6StdlibUsesTypeName(refs, "LogStats") ||
         xl6StdlibUsesTypeName(refs, "LogLevel") ||
         xl6StdlibUsesTypeName(refs, "LogResult") ||
         xl6StdlibUsesTypeName(refs, "LogConsoleOptions") ||
         xl6StdlibUsesTypeName(refs, "LogTextOptions") ||
         xl6StdlibUsesTypeName(refs, "LogTextStyle") ||
         xl6StdlibUsesTypeName(refs, "LogConsoleTarget") ||
         xl6StdlibUsesTypeName(refs, "LogColor") ) {
        return 1;
    }
    if ( used == NULL ) {
        return 0;
    }
    for (index=0;index<XL6_STDLIB_FUNC_COUNT;++index)
        if (used[index] && strcmp(xl6StdlibFuncs[index].ns,"log") == 0) return 1;
    return 0;
}

static int xl6StdlibNeedsSignalHandleClass(const xmap* refs, const int* used)
{
    if ( xl6StdlibUsesTypeName(refs, "SignalHandle") ) {
        return 1;
    }
    return xl6StdlibFuncUsed(used, "signal", "on") ||
           xl6StdlibFuncUsed(used, "signal", "once") ||
           xl6StdlibFuncUsed(used, "signal", "sendTo") ||
           xl6StdlibFuncUsed(used, "signal", "cancelOn");
}

static int xl6StdlibNeedsSignalClass(const xmap* refs, const int* used)
{
    return xl6StdlibUsesTypeName(refs,"SignalSubscription") ||
        xl6StdlibUsesTypeName(refs,"SignalEvent") || xl6StdlibNeedsSignalHandleClass(refs,used);
}

static int xl6StdlibNeedsTemplateClass(const xmap* refs, const int* used)
{
    size_t index;

    if ( xl6StdlibUsesTypeName(refs, "Template") ||
         xl6StdlibUsesTypeName(refs, "TemplateEngine") || xl6StdlibUsesTypeName(refs,"TemplateCall") ||
         xl6StdlibUsesTypeName(refs,"TemplateNode") || xl6StdlibUsesTypeName(refs,"TemplateArgument") ||
         xl6StdlibUsesTypeName(refs,"TemplateCompileOptions") || xl6StdlibUsesTypeName(refs,"TemplateRenderOptions") ||
         xl6StdlibUsesTypeName(refs,"TemplateLocation") || xl6StdlibFuncUsed(used,"template","errorLocation") ||
         xl6StdlibFuncUsed(used,"template","compileFileIn") || xl6StdlibFuncUsed(used,"template","renderFileIn") ) {
        return 1;
    }
    if ( used == NULL ) {
        return 0;
    }
    if ( xl6StdlibFindFunc("template", "compile", &index) != NULL && used[index] ) {
        return 1;
    }
    if ( xl6StdlibFindFunc("template", "engine", &index) != NULL && used[index] ) {
        return 1;
    }
    if ( xl6StdlibFindFunc("template", "compileFile", &index) != NULL && used[index] ) {
        return 1;
    }
    if ( xl6StdlibFindFunc("template", "render", &index) != NULL && used[index] ) {
        return 1;
    }
    if ( xl6StdlibFindFunc("template", "renderFile", &index) != NULL && used[index] ) {
        return 1;
    }
    return 0;
}

static int xl6StdlibNeedsCryptoClass(const xmap* refs, const int* used)
{
    size_t index;

    if ( xl6StdlibUsesTypeName(refs, "AesGcm") ||
         xl6StdlibUsesTypeName(refs, "ChaCha20Poly1305") ||
         xl6StdlibUsesTypeName(refs, "LegacyMd5") ||
         xl6StdlibUsesTypeName(refs, "LegacySha1") ||
         xl6StdlibUsesTypeName(refs, "Sha224") ||
         xl6StdlibUsesTypeName(refs, "Sha256") ||
         xl6StdlibUsesTypeName(refs, "Sha384") ||
         xl6StdlibUsesTypeName(refs, "Sha512") ||
         xl6StdlibUsesTypeName(refs, "Sha512_256") ||
         xl6StdlibUsesTypeName(refs, "HmacSha256") ||
         xl6StdlibUsesTypeName(refs, "HmacSha384") ||
         xl6StdlibUsesTypeName(refs, "HmacSha512") ||
         (xl6StdlibFindFunc("cryptoLegacy", "md5Stream", &index) != NULL && used[index]) ||
         (xl6StdlibFindFunc("cryptoLegacy", "sha1Stream", &index) != NULL && used[index]) ||
         (xl6StdlibFindFunc("crypto", "sha224Stream", &index) != NULL && used[index]) ||
         (xl6StdlibFindFunc("crypto", "sha256Stream", &index) != NULL && used[index]) ||
         (xl6StdlibFindFunc("crypto", "sha384Stream", &index) != NULL && used[index]) ||
         (xl6StdlibFindFunc("crypto", "sha512Stream", &index) != NULL && used[index]) ||
         (xl6StdlibFindFunc("crypto", "sha512_256Stream", &index) != NULL && used[index]) ||
         (xl6StdlibFindFunc("crypto", "hmacSha256Stream", &index) != NULL && used[index]) ||
         (xl6StdlibFindFunc("crypto", "hmacSha384Stream", &index) != NULL && used[index]) ||
         (xl6StdlibFindFunc("crypto", "hmacSha512Stream", &index) != NULL && used[index]) ) return 1;
    return 0;
}

static int xl6StdlibNeedsTaskGroupClass(const xmap* refs, const int* used)
{
    size_t index;

    if ( xl6StdlibUsesTypeName(refs, "TaskGroup") ||
         xl6StdlibUsesTypeName(refs, "TaskGroupSnapshot") ) {
        return 1;
    }
    return used != NULL &&
           xl6StdlibFindFunc("task", "group", &index) != NULL &&
           used[index];
}

static int xl6StdlibNeedsJsonClass(const xmap* refs, const int* used)
{
    size_t index;

    if ( xl6StdlibUsesTypeName(refs, "JsonWriter") ||
         xl6StdlibUsesTypeName(refs, "XlonWriter") ||
         xl6StdlibUsesTypeName(refs, "XlonOptions") ) {
        return 1;
    }
    if ( used == NULL ) {
        return 0;
    }
    if ( xl6StdlibFuncUsed(used, "xlon", "parse") ||
         xl6StdlibFuncUsed(used, "xlon", "valid") ||
         xl6StdlibFuncUsed(used, "xlon", "read") ||
         xl6StdlibFuncUsed(used, "xlon", "stringify") ||
         xl6StdlibFuncUsed(used, "xlon", "write") ||
         xl6StdlibFuncUsed(used, "xlon", "writer") ||
         xl6StdlibFuncUsed(used, "xlon", "visit") ) {
        /* All overloads are declared together, including XlonOptions forms.
         * Their type dependencies do not depend on the selected overload. */
        return 1;
    }
    if ( xl6StdlibFindFunc("json", "writer", &index) != NULL && used[index] ) {
        return 1;
    }
    if ( xl6StdlibFindFunc("xlon", "options", &index) != NULL && used[index] ) {
        return 1;
    }
    return 0;
}

static int xl6StdlibNeedsAsyncFileClass(const xmap* refs, const int* used)
{
    size_t index;

    if ( xl6StdlibUsesTypeName(refs, "AsyncFile") ) {
        return 1;
    }
    return (xl6StdlibFindFunc("file", "openAsync", &index) != NULL && used[index]) ||
        (xl6StdlibFindFunc("file", "takeAsync", &index) != NULL && used[index]);
}

static const XL6_StdlibForeignContract* xl6StdlibForeignContract(const XL6_StdlibFunc* func)
{
    size_t i;

    if ( func == NULL || func->internalName == NULL || func->cSymbol == NULL ) {
        return NULL;
    }
    for ( i = 0; i < xl6StdlibForeignContractCount; ++i ) {
        const XL6_StdlibForeignContract* contract = &xl6StdlibForeignContracts[i];
        if ( strcmp(contract->internalName, func->internalName) == 0 &&
             strcmp(contract->cSymbol, func->cSymbol) == 0 ) {
            return contract;
        }
    }
    return NULL;
}

static void xl6StdlibAppendFuncDecl(XL6_StdlibTextBuilder* builder, const XL6_StdlibFunc* func)
{
    size_t i;
    unsigned int effects;
    const XL6_StdlibForeignContract* contract;

    if ( builder == NULL || func == NULL ) {
        return;
    }

    if ( func->sourceBody != NULL ) {
        xl6StdlibBuilderAppend(builder, func->sourceBody);
        return;
    }

    xl6StdlibBuilderAppend(builder, "extern ");
    xl6StdlibBuilderAppendQuoted(builder, func->cSymbol);
    contract = xl6StdlibForeignContract(func);
    effects = contract != NULL ? contract->effects : XL6_STDLIB_FOREIGN_EFFECT_NONE;
    if ( contract != NULL && contract->header != NULL ) {
        xl6StdlibBuilderAppend(builder, " @header(");
        xl6StdlibBuilderAppendQuoted(builder, contract->header);
        xl6StdlibBuilderAppend(builder, ")");
    }
    if ( (effects & XL6_STDLIB_FOREIGN_EFFECT_PURE) != 0 ) {
        xl6StdlibBuilderAppend(builder, " @pure");
    }
    if ( (effects & XL6_STDLIB_FOREIGN_EFFECT_NO_RAISE) != 0 ) {
        xl6StdlibBuilderAppend(builder, " @no_raise");
    }
    if ( (effects & XL6_STDLIB_FOREIGN_EFFECT_NONBLOCKING) != 0 ) {
        xl6StdlibBuilderAppend(builder, " @nonblocking");
    }
    xl6StdlibBuilderAppend(builder, " func ");
    xl6StdlibBuilderAppend(builder, func->internalName);
    xl6StdlibBuilderAppend(builder, "(");
    for ( i = 0; i < func->paramCount; ++i ) {
        if ( i > 0 ) {
            xl6StdlibBuilderAppend(builder, ", ");
        }
        xl6StdlibBuilderAppend(builder, func->params[i].type);
        xl6StdlibBuilderAppend(builder, " ");
        xl6StdlibBuilderAppend(builder, func->params[i].name);
    }
    xl6StdlibBuilderAppend(builder, ")");
    if ( func->returnType != NULL && func->returnType[0] != '\0' ) {
        xl6StdlibBuilderAppend(builder, " as ");
        xl6StdlibBuilderAppend(builder, func->returnType);
    }
    xl6StdlibBuilderAppend(builder, "\n");
}

/* These private CRT functions have a scalar C output pointer.  Keep their
 * physical ABI in the standard-library catalog; source-level parameter
 * modifiers are not part of xlang's public grammar. */
typedef struct XL6_StdlibCOutputPointer {
    const char* nativeName;
    const char* wrapperName;
    size_t parameterIndex;
} XL6_StdlibCOutputPointer;

static const XL6_StdlibCOutputPointer xl6StdlibCOutputPointers[] = {
    {"__xl_std_math_frexp_native", "__xl_std_math_frexp", 1},
    {"__xl_std_math_modf_native", "__xl_std_math_modf", 1},
    {"__xl_std_math_rem_quo_native", "__xl_std_math_rem_quo", 2}
};

static size_t xl6StdlibMarkCOutputCalls(XL6_AstNode* node,
                                         const XL6_StdlibCOutputPointer* contract)
{
    size_t i;
    size_t marked = 0;
    if ( node == NULL ) return 0;
    if ( node->kind == XL6_AST_CALL && node->childCount >= 2 &&
         node->children[0] != NULL && node->children[0]->kind == XL6_AST_NAME &&
         xl6StdlibTextEquals(node->children[0]->text, contract->nativeName) &&
         node->children[1] != NULL &&
         node->children[1]->childCount > contract->parameterIndex &&
         node->children[1]->children[contract->parameterIndex] != NULL &&
         node->children[1]->children[contract->parameterIndex]->kind == XL6_AST_ARG ) {
        node->children[1]->children[contract->parameterIndex]->flags |= XL6_AST_FLAG_OUT;
        ++marked;
    }
    for ( i = 0; i < node->childCount; ++i ) {
        marked += xl6StdlibMarkCOutputCalls(node->children[i], contract);
    }
    return marked;
}

static int xl6StdlibApplyCOutputPointers(XL6_AstNode* generated,
                                          XL6_DiagList* diags)
{
    size_t c;
    for ( c = 0; c < sizeof(xl6StdlibCOutputPointers) /
                     sizeof(xl6StdlibCOutputPointers[0]); ++c ) {
        const XL6_StdlibCOutputPointer* contract = &xl6StdlibCOutputPointers[c];
        XL6_AstNode* native = NULL;
        XL6_AstNode* wrapper = NULL;
        XL6_AstNode* params;
        XL6_AstNode* param;
        size_t i;
        for ( i = 0; i < generated->childCount; ++i ) {
            XL6_AstNode* item = generated->children[i];
            if ( item == NULL || item->childCount == 0 || item->children[0] == NULL )
                continue;
            if ( item->kind == XL6_AST_EXTERN_FUNC &&
                 xl6StdlibTextEquals(item->children[0]->text, contract->nativeName) )
                native = item;
            if ( item->kind == XL6_AST_FUNC &&
                 xl6StdlibTextEquals(item->children[0]->text, contract->wrapperName) )
                wrapper = item;
        }
        if ( native == NULL && wrapper == NULL ) continue;
        params = native != NULL && native->childCount > 1 ? native->children[1] : NULL;
        param = params != NULL && params->childCount > contract->parameterIndex
            ? params->children[contract->parameterIndex] : NULL;
        if ( wrapper == NULL || param == NULL || param->kind != XL6_AST_PARAM ||
             param->childCount == 0 || param->children[0] == NULL ||
             xl6StdlibMarkCOutputCalls(wrapper, contract) != 1 ) {
            if ( diags != NULL )
                xl6DiagAdd(diags, 1, 1, "invalid private CRT output-pointer contract");
            return 0;
        }
        param->flags |= XL6_AST_FLAG_OUT;
        param->children[0]->flags |= XL6_AST_FLAG_OUT;
    }
    return 1;
}

static void xl6StdlibMarkSpecializationDeclarations(XL6_AstNode* root)
{
    for (size_t i = 0; i < root->childCount; ++i) {
        XL6_AstNode* declaration = root->children[i];
        if (declaration->kind == XL6_AST_CLASS &&
            xl6StdlibTextEquals(declaration->text, "StringIterator")) {
            declaration->flags |= XL6_AST_FLAG_STDLIB_TEXT_ITERATOR;
        } else if (declaration->kind == XL6_AST_CLASS &&
            (xl6StdlibTextEquals(declaration->text, "IoWriter") ||
             xl6StdlibTextEquals(declaration->text, "IoReader") ||
             xl6StdlibTextEquals(declaration->text, "IoLineReader") ||
             xl6StdlibTextEquals(declaration->text, "Random") ||
             xl6StdlibTextEquals(declaration->text, "SipHasher64") ||
#define XL6_DIGEST(Bit, Class, Factory, ...) xl6StdlibTextEquals(declaration->text, #Class) ||
#include "src/stdlib/xl6_digest_streams.inc"
#undef XL6_DIGEST
             xl6StdlibTextEquals(declaration->text, "Xid") ||
             xl6StdlibTextEquals(declaration->text, "PathParts") ||
             xl6StdlibTextEquals(declaration->text, "PathIterator") ||
             xl6StdlibTextEquals(declaration->text, "FileRoot") ||
             xl6StdlibTextEquals(declaration->text, "File") ||
             xl6StdlibTextEquals(declaration->text, "FileStat") ||
             xl6StdlibTextEquals(declaration->text, "DirectoryIterator") ||
             xl6StdlibTextEquals(declaration->text, "NetAddress") ||
             xl6StdlibTextEquals(declaration->text, "NetAddressList") ||
             xl6StdlibTextEquals(declaration->text, "NetInterfaceList") ||
             xl6StdlibTextEquals(declaration->text, "NetInterface") ||
             xl6StdlibTextEquals(declaration->text, "NetInterfaceAddress") ||
             xl6StdlibTextEquals(declaration->text, "PathComponent") ||
             xl6StdlibTextEquals(declaration->text, "DateTime") ||
             xl6StdlibTextEquals(declaration->text, "Regex") ||
             xl6StdlibTextEquals(declaration->text, "RegexMatch") ||
             xl6StdlibTextEquals(declaration->text, "Pattern") ||
             xl6StdlibTextEquals(declaration->text, "PatternOptions") ||
             xl6StdlibTextEquals(declaration->text, "Buffer") ||
             xl6StdlibTextEquals(declaration->text, "Utf8Validator"))) {
            declaration->flags |= XL6_AST_FLAG_STDLIB_LOCAL_OWNER;
        } else if (declaration->kind == XL6_AST_FUNC && declaration->childCount) {
            const char* name = declaration->children[0]->text;
            if (xl6StdlibTextEquals(name, "__xl_std_string_splitIter") ||
                xl6StdlibTextEquals(name, "__xl_std_string_linesIter") ||
                xl6StdlibTextEquals(name, "__xl_std_string_fieldsIter"))
                declaration->flags |= XL6_AST_FLAG_STDLIB_TEXT_ITERATOR;
            if (xl6StdlibTextEquals(name, "__xl_std_io_openWriter") || xl6StdlibTextEquals(name, "__xl_std_io_openReader") ||
#define XL6_DIGEST(Bit, Class, Factory, ...) xl6StdlibTextEquals(name, "__xl_std_" #Factory) ||
#include "src/stdlib/xl6_digest_streams.inc"
#undef XL6_DIGEST
                xl6StdlibTextEquals(name, "__xl_std_io_fromBytes") || xl6StdlibTextEquals(name, "__xl_std_io_fromBuffer") ||
                xl6StdlibTextEquals(name, "__xl_std_file_read_bytes") ||
                xl6StdlibTextEquals(name, "__xl_std_io_stdin") || xl6StdlibTextEquals(name, "__xl_std_io_stdout") ||
                xl6StdlibTextEquals(name, "__xl_std_io_stderr") || xl6StdlibTextEquals(name, "__xl_std_io_discardWriter") ||
                xl6StdlibTextEquals(name, "__xl_std_io_bufferWriter") ||
                xl6StdlibTextEquals(name, "__xl_std_io_write_file") ||
                xl6StdlibTextEquals(name, "__xl_std_io_lines") ||
                xl6StdlibTextEquals(name, "__xl_std_io_copy") || xl6StdlibTextEquals(name, "__xl_std_io_copyExact") ||
                xl6StdlibTextEquals(name, "__xl_std_io_copyUpTo") ||
                xl6StdlibTextEquals(name, "__xl_std_time_split") || xl6StdlibTextEquals(name, "__xl_std_time_local") ||
                xl6StdlibTextEquals(name, "__xl_std_time_utc_to_local") ||
                xl6StdlibTextEquals(name, "__xl_std_time_from_local") || xl6StdlibTextEquals(name, "__xl_std_time_local_to_utc") ||
                xl6StdlibTextEquals(name, "__xl_std_time_parse_fields") || xl6StdlibTextEquals(name, "__xl_std_regex_compile") ||
                xl6StdlibTextEquals(name, "__xl_std_pattern_compile") ||
                xl6StdlibTextEquals(name, "__xl_std_path_parse") ||
                xl6StdlibTextEquals(name, "__xl_std_path_components") ||
                xl6StdlibTextEquals(name, "__xl_std_file_root") ||
                xl6StdlibTextEquals(name, "__xl_std_file_open") ||
                xl6StdlibTextEquals(name, "__xl_std_file_temp") ||
                xl6StdlibTextEquals(name, "__xl_std_file_stat") ||
                xl6StdlibTextEquals(name, "__xl_std_file_info") ||
                xl6StdlibTextEquals(name, "__xl_std_dir_open") ||
                xl6StdlibTextEquals(name, "__xl_std_net_resolve_all") ||
                xl6StdlibTextEquals(name, "__xl_std_crc32_checksum") ||
                xl6StdlibTextEquals(name, "__xl_std_crc32_update") ||
                xl6StdlibTextEquals(name, "__xl_std_crc32_checksum_buffer") ||
                xl6StdlibTextEquals(name, "__xl_std_crc32_update_buffer") ||
                xl6StdlibTextEquals(name, "__xl_std_hash_u32") ||
                xl6StdlibTextEquals(name, "__xl_std_hash_u32_with_seed") ||
                xl6StdlibTextEquals(name, "__xl_std_hash_u32_buffer") ||
                xl6StdlibTextEquals(name, "__xl_std_hash_u32_buffer_with_seed") ||
                xl6StdlibTextEquals(name, "__xl_std_hash_u64") ||
                xl6StdlibTextEquals(name, "__xl_std_hash_u64_with_seed") ||
                xl6StdlibTextEquals(name, "__xl_std_hash_u64_buffer") ||
                xl6StdlibTextEquals(name, "__xl_std_hash_u64_buffer_with_seed") ||
                xl6StdlibTextEquals(name, "__xl_std_siphash64") ||
                xl6StdlibTextEquals(name, "__xl_std_siphash64_buffer") ||
                xl6StdlibTextEquals(name, "__xl_std_siphasher64") ||
                xl6StdlibTextEquals(name, "__xl_std_id_try_parse") ||
                xl6StdlibTextEquals(name, "__xl_std_compress_encode") ||
                xl6StdlibTextEquals(name, "__xl_std_compress_encodeBuffer") ||
                xl6StdlibTextEquals(name, "__xl_std_compress_decode") ||
                xl6StdlibTextEquals(name, "__xl_std_compress_decodeBuffer") ||
                xl6StdlibTextEquals(name, "__xl_std_unicode_validator"))
                declaration->flags |= XL6_AST_FLAG_STDLIB_LOCAL_OWNER;
        }
    }
}

static int xl6StdlibMergeGeneratedDecls(XL6_AstNode* root, const char* generated, XL6_DiagList* diags)
{
    XL6_ParseResult result;
    int ok;

    if ( generated == NULL || generated[0] == '\0' ) {
        return 1;
    }

    xl6ParseResultInit(&result);
    ok = xl6ParseSource(generated, "<stdlib>", &result);
    if ( !ok ) {
        if ( diags != NULL && result.diags.count > 0 ) {
            size_t i;
            for ( i = 0; i < result.diags.count; ++i ) {
                xl6DiagAdd(diags, result.diags.items[i].line, result.diags.items[i].column, result.diags.items[i].message);
            }
        } else if ( diags != NULL ) {
            xl6DiagAdd(diags, 1, 1, "standard library generated invalid extern declarations");
        }
        xl6ParseResultFree(&result);
        return 0;
    }
    if ( result.root != NULL && !xl6StdlibApplyCOutputPointers(result.root, diags) ) {
        xl6ParseResultFree(&result);
        return 0;
    }
    if ( result.root != NULL ) {
        size_t originalCount=root->childCount, preludeCount=0;
        xl6StdlibMarkSpecializationDeclarations(result.root);
        xl6AstMoveChildren(root, result.root);
        /* Library-owned state is a normal module global, initialized before
         * user statements and destroyed after them. Keep function/type
         * declarations in their established order; no backend special case. */
        for (size_t i=originalCount;i<root->childCount;++i) {
            if (root->children[i]->kind==XL6_AST_VAR_DECL) {
                XL6_AstNode* state=root->children[i];
                memmove(root->children+preludeCount+1,root->children+preludeCount,
                    (i-preludeCount)*sizeof(*root->children));
                root->children[preludeCount++]=state;
            }
        }
    }
    xl6ParseResultFree(&result);
    return 1;
}

static int xl6StdlibExpandReferences(XL6_AstNode* root, XL6_DiagList* diags,
                                     int* used, const xmap* refs)
{
    XL6_StdlibTextBuilder builder;
    size_t i;
    int needsRandomClass;
    int needsRandomBufferMethods;
    int needsSipHasher64Class;
    int needsSipHasher64BufferMethod;
    int needsXidClass;
    int needsBufferClass;
    int needsNetAddressClass;
    int needsNetAddressListClass;
    int needsNetResolverClass;
    int needsNetResolverOptionsClass;
    int needsNetDefaultResolver;
    int needsNetBuffer;
    int needsNetFrameResult;
    int needsNetLineFramer;
    int needsNetLengthFramer;
    int needsNetSocketClass;
    int needsNetInterfaceClass;
    int needsNetBytesClass;
    int needsNetEngineStatsClass;
    int needsNetResolverStatsClass;
    int needsNetProxyClass;
    int needsNetProxyHandshake;
    int needsTcpStreamOptions,needsTcpDialOptions,needsTcpListenOptions;
    int needsTcpProxyDial,needsTcpProxyDialOptions;
    int needsNetEngineClass;
    int needsNetFileClass;
    int needsTcpStreamStatsClass;
    int needsTcpListenerStatsClass;
    int needsTcpStreamClass;
    int needsTcpListenerClass;
    int needsTcpServerClass,needsTcpServerOptions,needsTcpServerStats;
    int needsUdpStatsClass;
    int needsUdpClass;
    int needsUdpConfigClass;
    int needsNetRuntime;
    int needsTlsManagedSession,needsTlsMetadata;
    int needsTlsStreamClass;
    int needsTlsServerClass;
    int needsHttp1Class;
    int needsWsProtocols;
    int needsWsUpgrade;
    int needsWsStream;
    int needsHttpTcpTransport,needsHttpTlsTransport,needsHttpLimits;
    int needsFileClass;
    int needsAsyncFileClass;
    int needsJsonClass;
    int needsProcessClass;
    int needsPipelineClass;
    int needsLiveProcessClass;
    int needsProcessStreams;
    int needsTaskGroupClass;
    int needsLoggerClass;
    int needsSignalClass;
    int needsSignalHandleClass;
    int needsTemplateClass;
    int needsTemplateEngine, needsTemplateFile, needsTemplateVfs, needsTemplateBuffer, needsTemplateWriter;
    int needsCompress, needsDeflater, needsInflater;
    int needsCryptoClass;
    int needsCryptoAdvancedClass;
    int needsEd25519Class;
    int needsNistClass;
    int needsRsaPublicClass, needsRsaPrivateClass;
    int needsTlsIdentity, needsTlsParameters, needsTlsVerifier, needsTlsVerificationPolicy, needsTlsVerifiedPeer;
    int needsTlsClientContext,needsTlsServerContext,needsTlsSelector,needsTlsResume,needsTlsResumeRequest;
    int needsTccClass;
    int needsXlangClass;
    int needsCoreClass;
    int needsIoReader, needsIoWriter, needsIoLines, needsIoProtocols, needsIoBuffer;
    int needsStringIterator, needsUtf8Validator, needsRegex, needsRegexSet, needsRegexBuffer;
    int needsPattern;
    int needsDateTime;
    int needsVfs,needsX509PathIsland,needsX509Island;
    int needsMemory, needsMemorySnapshots, needsObjectPools;
    int needsConsoleSession, needsConsoleOptions;
    int ok;

    needsMemory = xl6StdlibHasMemoryImport(root);
    needsMemorySnapshots = needsMemory && (xl6StdlibFuncUsed(used,"memory","stats") ||
        xl6StdlibFuncUsed(used,"memory","debugSnapshot") || xl6StdlibUsesTypeName(refs,"MemoryStats") ||
        xl6StdlibUsesTypeName(refs,"MemoryDebugSnapshot"));
    needsObjectPools = needsMemory && (xl6StdlibUsesTypeName(refs,"ObjectPool") ||
        xl6StdlibUsesTypeName(refs,"ObjectArena"));
    if (!needsMemory) {
        for (size_t n=0;n<XL6_STDLIB_FUNC_COUNT;++n) {
            if (used[n] && !strcmp(xl6StdlibFuncs[n].ns,"memory")) {
                xl6DiagAdd(diags,1,1,"memory diagnostics require explicit import memory");
                return 0;
            }
        }
    }
    xl6StdlibApplyDeps(used);
    /* Resolve the whole declaration island before deriving X.509 and network
     * dependencies. Declaring a transport never selects a legacy runtime. */
    needsHttpTcpTransport=xl6StdlibUsesTypeName(refs,"Http1TcpTransport")||xl6StdlibUsesTypeName(refs,"Http1TcpTransportHandoff");
    needsHttpTlsTransport=xl6StdlibUsesTypeName(refs,"Http1TlsTransport")||xl6StdlibUsesTypeName(refs,"Http1TlsTransportHandoff");
    needsHttpLimits=needsHttpTcpTransport||needsHttpTlsTransport||xl6StdlibUsesTypeName(refs,"Http1Limits")||xl6StdlibUsesTypeName(refs,"Http1TransportState");
    needsWsStream=xl6StdlibUsesTypeName(refs,"WsStream")||xl6StdlibUsesTypeName(refs,"WsEvent")||xl6StdlibUsesMemberName(refs,"webSocketAsync");
    needsTlsStreamClass=needsWsStream||needsHttpTlsTransport||xl6StdlibNeedsTlsStreamClass(refs,used);
    needsTlsServerClass=xl6StdlibNeedsTlsServerClass(refs,used);
    needsTlsMetadata=needsTlsStreamClass||needsTlsServerClass||
        xl6StdlibUsesTypeName(refs,"TlsConnectionInfo")||xl6StdlibUsesTypeName(refs,"TlsServerStats")||
        xl6StdlibUsesTypeName(refs,"TlsStreamState")||xl6StdlibUsesTypeName(refs,"TlsListenerState");
    needsTlsManagedSession=needsTlsMetadata||
        xl6StdlibUsesTypeName(refs,"TlsSession")||xl6StdlibUsesTypeName(refs,"TlsTicketResult")||
        xl6StdlibUsesTypeName(refs,"TlsRole")||xl6StdlibUsesTypeName(refs,"TlsState")||
        xl6StdlibUsesTypeName(refs,"TlsWait")||xl6StdlibUsesTypeName(refs,"TlsResult");
    /* Both managed role constructors share the session declaration. Close
     * its transitive declaration island once, before VFS and type injection;
     * an unused declaration still does not select executable runtime code. */
    needsX509PathIsland=needsTlsManagedSession||xl6StdlibUsesX509PathClasses(refs)||
        xl6StdlibUsesX509CrlPolicyClasses(refs)||xl6StdlibUsesTypeName(refs,"TlsRevocationPolicy")||
        xl6StdlibUsesTypeName(refs,"TlsRevocationRequest");
    needsCoreClass = xl6StdlibNodeDefinesClass(root) ||
        xl6StdlibUsesTypeName(refs, "object") ||
        xl6StdlibUsesTypeName(refs, "DynamicFields");
    needsIoLines = xl6StdlibFuncUsed(used, "io", "lines") || xl6StdlibUsesTypeName(refs, "IoLineReader");
    needsStringIterator = xl6StdlibFuncUsed(used, "string", "splitIter") ||
        xl6StdlibFuncUsed(used, "string", "linesIter") || xl6StdlibFuncUsed(used, "string", "fieldsIter") ||
        xl6StdlibUsesTypeName(refs, "StringIterator");
    needsUtf8Validator = xl6StdlibFuncUsed(used, "unicode", "validator") ||
        xl6StdlibUsesTypeName(refs, "Utf8Validator");
    needsRegex = xl6StdlibFuncUsed(used, "regex", "compile") ||
        xl6StdlibUsesTypeName(refs, "Regex") || xl6StdlibUsesTypeName(refs, "RegexMatch") ||
        xl6StdlibUsesTypeName(refs, "RegexIterator") || xl6StdlibUsesTypeName(refs, "RegexSplitIterator") ||
        xl6StdlibUsesTypeName(refs, "RegexSplitPart");
    needsRegexSet = xl6StdlibFuncUsed(used, "regex", "set") || xl6StdlibUsesTypeName(refs, "RegexSet");
    needsPattern = xl6StdlibFuncUsed(used, "pattern", "compile") ||
        xl6StdlibUsesTypeName(refs, "Pattern") || xl6StdlibUsesTypeName(refs, "PatternOptions") ||
        xl6StdlibUsesTypeName(refs, "PatternMatch") || xl6StdlibUsesTypeName(refs, "PatternBuilder") ||
        xl6StdlibUsesTypeName(refs, "PatternKey") || xl6StdlibUsesTypeName(refs, "PatternSpec");
    needsDateTime = xl6StdlibUsesTypeName(refs, "DateTime") ||
        xl6StdlibFuncUsed(used, "time", "split") || xl6StdlibFuncUsed(used, "time", "local") ||
        xl6StdlibFuncUsed(used, "time", "fromLocal") || xl6StdlibFuncUsed(used, "time", "utcToLocal") ||
        xl6StdlibFuncUsed(used, "time", "localToUTC") || xl6StdlibFuncUsed(used, "time", "parseFields");
    needsRegexBuffer = needsRegex && (xl6StdlibUsesMemberName(refs, "replaceTo") ||
        xl6StdlibUsesMemberName(refs, "replaceWithTo"));
    needsConsoleSession = xl6StdlibFuncUsed(used, "console", "openSession") ||
        xl6StdlibUsesTypeName(refs, "ConsoleSession") || xl6StdlibUsesTypeName(refs, "ConsoleEvent");
    needsConsoleOptions = needsConsoleSession || xl6StdlibUsesTypeName(refs, "ConsoleOptions") ||
        xl6StdlibUsesTypeName(refs, "ConsoleStyle") || xl6StdlibFuncUsed(used, "console", "writeStyled") ||
        xl6StdlibFuncUsed(used, "console", "errorStyled");
    needsIoProtocols = xl6StdlibFuncUsed(used, "io", "copy") || xl6StdlibFuncUsed(used, "io", "copyExact") ||
        xl6StdlibFuncUsed(used, "io", "copyUpTo") || xl6StdlibUsesTypeName(refs, "IoReadable") ||
        xl6StdlibUsesTypeName(refs, "IoWritable");
    needsIoReader = needsIoLines || needsIoProtocols || xl6StdlibUsesTypeName(refs, "IoReader") ||
        xl6StdlibFuncUsed(used, "io", "openReader") || xl6StdlibFuncUsed(used, "io", "fromBytes") ||
        xl6StdlibFuncUsed(used, "io", "fromBuffer") || xl6StdlibFuncUsed(used, "io", "stdin");
    needsIoWriter = needsIoProtocols || xl6StdlibUsesTypeName(refs, "IoWriter") ||
        xl6StdlibFuncUsed(used, "io", "openWriter") || xl6StdlibFuncUsed(used, "io", "bufferWriter") ||
        xl6StdlibFuncUsed(used, "io", "discardWriter") || xl6StdlibFuncUsed(used, "io", "stdout") ||
        xl6StdlibFuncUsed(used, "io", "stderr");
    needsIoBuffer = xl6StdlibUsesTypeName(refs, "Buffer") || xl6StdlibFuncUsed(used, "io", "fromBuffer") ||
        xl6StdlibUsesMemberName(refs, "readInto");
    needsRandomClass = xl6StdlibNeedsRandomClass(refs, used);
    needsVfs = xl6StdlibFuncUsed(used, "vfs", "create") || xl6StdlibFuncUsed(used, "vfs", "memory") ||
        xl6StdlibFuncUsed(used, "vfs", "disk") || xl6StdlibFuncUsed(used, "vfs", "pack") ||
        xl6StdlibFuncUsed(used, "vfs", "packOptions") || xl6StdlibFuncUsed(used, "vfs", "takePack") ||
        xl6StdlibUsesTypeName(refs, "PackOptions") || xl6StdlibUsesTypeName(refs, "PackStats") ||
        xl6StdlibUsesTypeName(refs, "Vfs") || xl6StdlibUsesTypeName(refs, "MemoryFS") ||
        xl6StdlibUsesTypeName(refs, "DiskFS") || xl6StdlibUsesTypeName(refs, "PackFS") ||
        xl6StdlibUsesTypeName(refs, "VfsMount") || needsX509PathIsland;
    needsRandomBufferMethods = needsRandomClass &&
        (xl6StdlibUsesMemberName(refs, "fillBytes") ||
         xl6StdlibUsesMemberName(refs, "shuffleBuffer"));
    needsSipHasher64Class =
        xl6StdlibFuncUsed(used, "siphash", "hasher") ||
        xl6StdlibUsesTypeName(refs, "SipHasher64");
    needsSipHasher64BufferMethod = needsSipHasher64Class &&
        xl6StdlibUsesMemberName(refs, "updateBuffer");
    needsXidClass = xl6StdlibNeedsXidClass(refs, used);
    needsTlsStreamClass = needsHttpTlsTransport||xl6StdlibNeedsTlsStreamClass(refs, used);
    needsTlsServerClass = xl6StdlibNeedsTlsServerClass(refs, used);
    needsHttp1Class = 0;
#define XL6_HTTP_TYPE(Name) if(xl6StdlibUsesTypeName(refs,Name)) needsHttp1Class=2;
#include "src/stdlib/xl6_stdlib_http_types.inc"
#undef XL6_HTTP_TYPE
    for(size_t httpIndex=0;httpIndex<XL6_STDLIB_FUNC_COUNT;++httpIndex)
        if(used[httpIndex] && (!strcmp(xl6StdlibFuncs[httpIndex].ns,"http") || !strcmp(xl6StdlibFuncs[httpIndex].ns,"http1"))) needsHttp1Class=2;
    needsWsProtocols = xl6StdlibNeedsWs(refs);
    needsWsUpgrade = xl6StdlibUsesTypeName(refs,"WsUpgrade") ||
        xl6StdlibUsesTypeName(refs,"WsClientOptions") ||
        xl6StdlibUsesTypeName(refs,"WsServerOptions");
    needsWsStream=xl6StdlibUsesTypeName(refs,"WsStream")||xl6StdlibUsesTypeName(refs,"WsEvent")||xl6StdlibUsesMemberName(refs,"webSocketAsync");
    if(needsWsStream){needsWsUpgrade=1;needsTlsStreamClass=1;}
    if(needsWsUpgrade)needsHttp1Class=2;
    if ( needsTlsServerClass ) {
        needsTlsStreamClass = 1;
    }
    needsTcpProxyDial=xl6StdlibUsesMemberName(refs,"dialProxy")||
        xl6StdlibUsesMemberName(refs,"dialProxyAsync")||
        xl6StdlibUsesMemberName(refs,"dialProxyCancel")||
        xl6StdlibUsesMemberName(refs,"dialProxyUntil")||
        xl6StdlibUsesMemberName(refs,"dialProxyUntilCancel")||
        xl6StdlibUsesMemberName(refs,"dialProxyAsyncCancel")||
        xl6StdlibUsesMemberName(refs,"dialProxyAsyncUntil")||
        xl6StdlibUsesMemberName(refs,"dialProxyAsyncUntilCancel");
    needsTcpProxyDialOptions=needsTcpProxyDial||xl6StdlibUsesTypeName(refs,"TcpProxyDialOptions");
    needsTcpDialOptions=needsTlsStreamClass||needsTcpProxyDialOptions||xl6StdlibUsesTypeName(refs,"TcpDialOptions")||
        xl6StdlibUsesTypeName(refs,"TlsDialOptions");
    needsTcpServerClass=xl6StdlibUsesTypeName(refs,"TcpServer")||xl6StdlibFuncUsed(used,"tcp","server");
    needsTcpServerOptions=needsTcpServerClass||xl6StdlibUsesTypeName(refs,"TcpServerOptions")||xl6StdlibUsesTypeName(refs,"TcpServerMode");
    needsTcpServerStats=needsTcpServerClass||xl6StdlibUsesTypeName(refs,"TcpServerStats")||xl6StdlibUsesTypeName(refs,"TcpServerState");
    needsTcpListenOptions=needsTlsServerClass||needsTcpServerOptions||xl6StdlibUsesTypeName(refs,"TcpListenOptions")||xl6StdlibUsesTypeName(refs,"TcpAcceptDistribution");
    needsTcpStreamOptions=needsTcpDialOptions||needsTcpListenOptions||xl6StdlibUsesTypeName(refs,"TcpStreamOptions")||xl6StdlibUsesTypeName(refs,"TcpReadMode");
    needsNetAddressClass = needsTcpListenOptions || xl6StdlibNeedsNetAddressClass(refs, used);
    needsNetDefaultResolver=xl6StdlibFuncUsed(used,"net","resolveAsync")||xl6StdlibFuncUsed(used,"net","resolverStats");
    needsNetProxyHandshake=xl6StdlibUsesTypeName(refs,"NetProxyHandshake");
    if(needsNetProxyHandshake)needsNetAddressClass=1;
    needsNetLineFramer=xl6StdlibUsesTypeName(refs,"NetLineFramer");
    needsNetLengthFramer=xl6StdlibUsesTypeName(refs,"NetLengthFramer");
    needsNetFrameResult=needsNetLineFramer||needsNetLengthFramer||xl6StdlibUsesTypeName(refs,"NetFrameResult")||xl6StdlibUsesTypeName(refs,"NetFrameStatus");
    needsNetBuffer=needsWsStream||needsHttpTcpTransport||needsHttpTlsTransport||needsTlsManagedSession||needsNetProxyHandshake||needsNetLineFramer||needsNetLengthFramer||xl6StdlibUsesTypeName(refs,"NetBuffer");
    needsNetResolverClass=needsTlsStreamClass||needsNetDefaultResolver||xl6StdlibUsesTypeName(refs,"NetResolver")||
        xl6StdlibUsesTypeName(refs,"NetResolveOperation");
    needsNetResolverOptionsClass=needsNetResolverClass||xl6StdlibUsesTypeName(refs,"NetResolverOptions");
    needsNetAddressListClass=needsNetResolverClass||xl6StdlibUsesTypeName(refs,"NetAddressList")||
        xl6StdlibFuncUsed(used,"net","resolveAll");
    if(needsNetAddressListClass)needsNetAddressClass=1;
    needsNetSocketClass=xl6StdlibUsesTypeName(refs,"NetSocket")||
        xl6StdlibUsesTypeName(refs,"NetSocketKind")||xl6StdlibUsesTypeName(refs,"NetSocketOption")||
        xl6StdlibUsesTypeName(refs,"NetShutdown")||xl6StdlibUsesTypeName(refs,"NetDatagramInfo")||
        xl6StdlibUsesTypeName(refs,"NetDatagramControl")||xl6StdlibUsesTypeName(refs,"NetDatagramMetadata")||
        xl6StdlibUsesTypeName(refs,"NetDatagramControlFlags")||xl6StdlibUsesTypeName(refs,"NetDatagramCapabilities")||
        xl6StdlibUsesTypeName(refs,"NetDatagramErrorInfo")||xl6StdlibUsesTypeName(refs,"NetDatagramErrorFlags")||
        xl6StdlibUsesTypeName(refs,"NetDatagramErrorOrigin")||xl6StdlibUsesTypeName(refs,"NetPathMtuMode")||
        xl6StdlibUsesTypeName(refs,"NetDatagramPacket")||xl6StdlibUsesTypeName(refs,"NetBatchProgress");
    if(needsNetSocketClass)needsNetAddressClass=1;
    needsNetInterfaceClass = xl6StdlibNeedsNetInterfaceClass(refs, used);
    needsNetBytesClass = needsWsStream||xl6StdlibUsesTypeName(refs, "NetBytes") || xl6StdlibUsesMemberName(refs,"sendRef") ||
        xl6StdlibUsesMemberName(refs,"sendRefs");
    /* Framer declarations include appendRef(NetBytes) even when that member
     * is not called. Complete their type closure before semantic checking;
     * unused native implementations remain subject to ordinary pruning. */
    needsNetBytesClass=needsNetBytesClass||needsNetLineFramer||needsNetLengthFramer||
        xl6StdlibUsesMemberName(refs,"appendRef");
    needsNetBytesClass = needsNetBytesClass||xl6StdlibUsesMemberName(refs,"recvOwned")||
        xl6StdlibUsesMemberName(refs,"recvOwnedCancel")||xl6StdlibUsesMemberName(refs,"recvOwnedUntil")||
        xl6StdlibUsesMemberName(refs,"recvOwnedUntilCancel")||xl6StdlibUsesMemberName(refs,"recvOwnedAsync")||
        xl6StdlibUsesMemberName(refs,"recvOwnedAsyncCancel")||xl6StdlibUsesMemberName(refs,"recvOwnedAsyncUntil")||
        xl6StdlibUsesMemberName(refs,"recvOwnedAsyncUntilCancel");
    needsNetEngineStatsClass = xl6StdlibNeedsNetEngineStatsClass(refs, used);
    needsNetResolverStatsClass = xl6StdlibNeedsNetResolverStatsClass(refs, used);
    needsNetResolverStatsClass=needsNetResolverStatsClass||needsNetResolverClass;
    needsNetProxyClass = needsTlsStreamClass || needsNetProxyHandshake || xl6StdlibNeedsNetProxyClass(refs, used);
    needsNetFileClass = xl6StdlibUsesTypeName(refs,"NetFile");
    needsNetEngineClass = needsTlsStreamClass || needsNetFileClass || xl6StdlibNeedsNetEngineClass(refs, used);
    needsTcpStreamStatsClass = xl6StdlibUsesTypeName(refs, "TcpStreamStats");
    needsTcpListenerStatsClass = xl6StdlibUsesTypeName(refs, "TcpListenerStats");
    needsTcpStreamClass = needsWsStream||needsHttpTcpTransport||xl6StdlibNeedsTcpStreamClass(refs, used);
    needsTcpListenerClass = xl6StdlibNeedsTcpListenerClass(refs, used);
    needsUdpStatsClass = xl6StdlibUsesTypeName(refs, "UdpStats")||
        xl6StdlibUsesTypeName(refs,"UdpState")||xl6StdlibUsesTypeName(refs,"UdpWait");
    needsUdpClass = xl6StdlibNeedsUdpClass(refs, used);
    needsUdpConfigClass = xl6StdlibNeedsUdpConfigClass(refs, used);
    needsUdpConfigClass=needsUdpConfigClass||needsUdpClass;
    if(needsUdpConfigClass){needsNetSocketClass=1;needsNetAddressClass=1;}
    if(needsUdpClass){needsNetEngineClass=1;needsNetBytesClass=1;}

    /* 依赖由高层类型向基础类型单向闭包。 */
    needsTcpStreamClass = needsTcpStreamClass || needsTcpListenerClass || needsTcpServerClass;
    needsTcpProxyDial=needsTcpProxyDial&&needsTcpStreamClass;
    needsNetProxyClass=needsNetProxyClass||needsTcpProxyDial;
    needsNetEngineClass=needsNetEngineClass||needsTcpStreamClass;
    needsNetAddressClass=needsNetAddressClass||needsTcpStreamClass;
    needsTcpStreamOptions=needsTcpStreamOptions||needsTcpStreamClass;
    /* Declared static Dial overloads depend on these TYPES, not on a default
     * Resolver instance. Native providers are still selected only by retained
     * IR calls; a plain TcpStream must not acquire Dial or a ready queue. */
    needsTcpDialOptions=needsTcpDialOptions||needsTcpStreamClass;
    needsNetResolverClass=needsNetResolverClass||needsTcpStreamClass;
    needsNetResolverOptionsClass=needsNetResolverOptionsClass||needsNetResolverClass;
    needsNetResolverStatsClass=needsNetResolverStatsClass||needsNetResolverClass;
    needsNetAddressListClass=needsNetAddressListClass||needsNetResolverClass;
    needsTcpListenOptions=needsTcpListenOptions||needsTcpListenerClass;
    needsNetBytesClass = needsNetBytesClass || needsTlsStreamClass||needsHttpTcpTransport;
    needsNetEngineStatsClass = needsNetEngineStatsClass || needsNetEngineClass;
    needsTcpStreamStatsClass = needsTcpStreamStatsClass || needsTcpStreamClass;
    needsTcpListenerStatsClass = needsTcpListenerStatsClass || needsTcpListenerClass;
    needsUdpStatsClass = needsUdpStatsClass || needsUdpClass;
    needsNetRuntime = needsNetAddressClass || needsNetInterfaceClass ||
        needsNetBytesClass ||
        needsNetEngineStatsClass || needsNetResolverStatsClass ||
        needsNetEngineClass ||
        needsTcpServerStats || needsTcpStreamStatsClass || needsTcpListenerStatsClass ||
        needsTcpStreamClass || needsTcpListenerClass ||
        needsUdpStatsClass || needsUdpClass || needsUdpConfigClass;
    needsFileClass = xl6StdlibNeedsFileClass(refs, used);
    needsFileClass = needsFileClass || xl6StdlibNeedsAsyncFileClass(refs,used) || needsVfs || xl6StdlibFuncUsed(used, "file", "info") || xl6StdlibFuncUsed(used, "file", "temp") || xl6StdlibFuncUsed(used, "file", "stat") ||
        xl6StdlibFuncUsed(used, "file", "root") || xl6StdlibUsesTypeName(refs, "FileRoot") ||
        xl6StdlibUsesTypeName(refs, "MappedFile") || xl6StdlibUsesTypeName(refs, "FileLock") ||
        xl6StdlibFuncUsed(used, "dir", "open") || xl6StdlibUsesTypeName(refs, "FileStat") ||
        xl6StdlibUsesTypeName(refs, "DirectoryIterator");
    needsIoReader = needsIoReader || needsFileClass;
    needsIoWriter = needsIoWriter || needsFileClass;
    needsAsyncFileClass = xl6StdlibNeedsAsyncFileClass(refs, used);
    needsJsonClass = xl6StdlibNeedsJsonClass(refs, used);
    needsProcessClass = xl6StdlibNeedsProcessClass(refs, used);
    needsPipelineClass = xl6StdlibFuncUsed(used,"process","pipeline") ||
        xl6StdlibUsesTypeName(refs,"PipelineResult") ||
        xl6StdlibUsesTypeName(refs,"ProcessPipeline") || xl6StdlibUsesTypeName(refs,"ProcessStageResult");
    needsLiveProcessClass = xl6StdlibFuncUsed(used,"process","start") ||
        xl6StdlibFuncUsed(used,"process","startFile") || xl6StdlibUsesTypeName(refs,"Process") ||
        (needsProcessClass && xl6StdlibUsesMemberName(refs,"start"));
    needsProcessClass = needsProcessClass || needsLiveProcessClass || needsPipelineClass;
    needsProcessStreams = needsLiveProcessClass &&
        (xl6StdlibUsesMemberName(refs,"stdinWriter") || xl6StdlibUsesMemberName(refs,"stdoutReader") ||
         xl6StdlibUsesMemberName(refs,"stderrReader") || xl6StdlibUsesTypeName(refs,"IoReader") ||
         xl6StdlibUsesTypeName(refs,"IoWriter"));
    needsIoReader = needsIoReader || needsProcessStreams;
    needsIoWriter = needsIoWriter || needsProcessStreams;
    needsTaskGroupClass = xl6StdlibNeedsTaskGroupClass(refs, used) || xl6StdlibFuncUsed(used, "signal", "cancelOn");
    needsLoggerClass = xl6StdlibNeedsLoggerClass(refs, used);
    needsIoWriter = needsIoWriter || needsLoggerClass;
    if (needsLoggerClass) xl6StdlibMarkFuncUsed(used,"__xl_runtime","logStats");
    needsSignalClass = xl6StdlibNeedsSignalClass(refs, used);
    needsSignalHandleClass = xl6StdlibNeedsSignalHandleClass(refs, used);
    needsTemplateClass = xl6StdlibNeedsTemplateClass(refs, used);
    needsTemplateEngine = xl6StdlibFuncUsed(used,"template","engine") || xl6StdlibUsesTypeName(refs,"TemplateEngine");
    needsTemplateFile = xl6StdlibFuncUsed(used,"template","compileFile") || xl6StdlibFuncUsed(used,"template","renderFile") ||
        (needsTemplateEngine && xl6StdlibUsesMemberName(refs,"compileFile"));
    needsTemplateVfs = xl6StdlibFuncUsed(used,"template","compileFileIn") || xl6StdlibFuncUsed(used,"template","renderFileIn") ||
        (needsTemplateEngine && xl6StdlibUsesMemberName(refs,"compileFileIn"));
    needsVfs = needsVfs || needsTemplateVfs;
    needsTemplateBuffer = needsTemplateClass && xl6StdlibUsesMemberName(refs,"appendTo");
    needsTemplateWriter = needsTemplateClass && xl6StdlibUsesMemberName(refs,"writeTo");
    needsIoWriter = needsIoWriter || needsTemplateWriter;
    needsDeflater = xl6StdlibFuncUsed(used, "compress", "deflater") || xl6StdlibUsesTypeName(refs, "Deflater");
    needsInflater = xl6StdlibFuncUsed(used, "compress", "inflater") || xl6StdlibUsesTypeName(refs, "Inflater");
    needsCompress = needsDeflater || needsInflater || xl6StdlibUsesTypeName(refs, "DeflateOptions") ||
        xl6StdlibUsesTypeName(refs, "InflateOptions") || xl6StdlibFuncUsed(used, "compress", "encode") ||
        xl6StdlibFuncUsed(used, "compress", "encodeBuffer") || xl6StdlibFuncUsed(used, "compress", "decode") ||
        xl6StdlibFuncUsed(used, "compress", "decodeBuffer");
    needsCryptoClass = xl6StdlibNeedsCryptoClass(refs, used);
    needsCryptoAdvancedClass = xl6StdlibUsesTypeName(refs,"AesBlockCipher") ||
        xl6StdlibUsesTypeName(refs,"Poly1305") ||
        xl6StdlibFuncUsed(used,"cryptoAdvanced","aes") ||
        xl6StdlibFuncUsed(used,"cryptoAdvanced","poly1305Stream");
    needsTlsClientContext=needsTlsManagedSession||xl6StdlibUsesTypeName(refs,"TlsClientContext");
    needsTlsServerContext=needsTlsManagedSession||xl6StdlibUsesTypeName(refs,"TlsServerContext");
    needsTlsResume=needsTlsClientContext||needsTlsServerContext||xl6StdlibUsesTypeName(refs,"TlsResume")||xl6StdlibUsesTypeName(refs,"TlsTicketResult");
    needsTlsResumeRequest=needsTlsServerContext||xl6StdlibUsesTypeName(refs,"TlsResumeRequest");
    needsTlsSelector=needsTlsServerContext||xl6StdlibUsesTypeName(refs,"TlsServerRequest")||xl6StdlibUsesTypeName(refs,"TlsServerChoice");
    needsTlsIdentity = needsTlsSelector || xl6StdlibUsesTypeName(refs,"TlsIdentity") || xl6StdlibUsesTypeName(refs,"TlsIdentityKind");
    needsTlsVerifier=needsTlsClientContext || xl6StdlibUsesTypeName(refs,"TlsVerifier")||
        xl6StdlibUsesTypeName(refs,"TlsRevocationPolicy")||xl6StdlibUsesTypeName(refs,"TlsRevocationRequest");
    needsTlsVerifiedPeer=needsTlsVerifier||xl6StdlibUsesTypeName(refs,"TlsVerifiedPeer");
    needsTlsVerificationPolicy=needsTlsVerifier || xl6StdlibUsesTypeName(refs,"TlsVerificationPolicy");
    needsX509Island=needsTlsIdentity||needsTlsVerifiedPeer||needsTlsResume||xl6StdlibNeedsX509(refs,used);
    needsTlsParameters=needsTlsResume || needsTlsClientContext || needsTlsServerContext || xl6StdlibUsesTypeName(refs,"TlsParameters") || xl6StdlibUsesTypeName(refs,"TlsPolicy") ||
        xl6StdlibUsesTypeName(refs,"TlsLimits") || xl6StdlibUsesTypeName(refs,"TlsVersion") ||
        xl6StdlibUsesTypeName(refs,"TlsCipherSuite") || xl6StdlibUsesTypeName(refs,"TlsGroup") ||
        xl6StdlibUsesTypeName(refs,"TlsSignature") || xl6StdlibUsesTypeName(refs,"TlsKeySharePolicy");
    needsRsaPrivateClass = needsTlsIdentity || xl6StdlibUsesTypeName(refs,"RsaPrivateKey") || xl6StdlibFuncUsed(used,"cryptoAdvanced","rsaPrivate");
    needsRsaPublicClass = needsRsaPrivateClass || xl6StdlibUsesTypeName(refs,"RsaPublicKey") || xl6StdlibFuncUsed(used,"cryptoAdvanced","rsaPublic");
    needsNistClass = needsTlsIdentity || xl6StdlibUsesTypeName(refs,"P256Key") || xl6StdlibUsesTypeName(refs,"P384Key") ||
        xl6StdlibFuncUsed(used,"crypto","p256KeyPair") || xl6StdlibFuncUsed(used,"crypto","p384KeyPair");
    needsEd25519Class = needsTlsIdentity || xl6StdlibUsesTypeName(refs,"Ed25519Key") ||
        xl6StdlibFuncUsed(used,"crypto","ed25519KeyPair");
    /*
        只有公开面真正交换字节容器时才注入 Buffer。同步地址解析等纯网络
        能力不依赖 Buffer，不能因为同属网络体系就拉入文件和二进制运行时。
    */
    needsBufferClass = needsNetFileClass || needsTcpStreamClass || needsNetBuffer || needsNetFrameResult || needsNetSocketClass || needsTemplateBuffer || needsDeflater || needsInflater || xl6StdlibFuncUsed(used, "compress", "encodeBuffer") ||
        xl6StdlibFuncUsed(used, "compress", "decodeBuffer") || needsRegexBuffer || xl6StdlibFuncUsed(used, "io", "writeFile") || (needsIoBuffer && (needsIoReader || needsIoWriter)) || needsRandomBufferMethods || xl6StdlibNeedsBufferClass(refs, used) ||
        needsNetBytesClass ||
        needsTcpStreamClass || needsUdpClass ||
        needsHttp1Class ||
        needsWsProtocols || needsFileClass ||
        needsAsyncFileClass || needsCryptoClass || needsCryptoAdvancedClass || needsEd25519Class || needsLoggerClass || needsX509PathIsland;
    needsTccClass = xl6StdlibNeedsTccClass(refs, used);
    needsXlangClass = xl6StdlibNeedsXlangClass(refs, used);
    if ( needsCryptoClass || needsFileClass ) {
        xl6StdlibMarkFuncUsed(used, "__xrt_string", "byteLen");
    }
    if ( xl6StdlibFuncUsed(used, "signal", "cancelOn") ) {
        needsTaskGroupClass = 1;
    }
    needsCoreClass = needsMemorySnapshots || needsObjectPools || needsCoreClass || needsTcpStreamOptions || needsNetResolverOptionsClass || needsCompress || needsDateTime || needsConsoleOptions || needsIoReader || needsIoWriter || needsIoLines || needsStringIterator || needsUtf8Validator || needsRegex || needsRandomClass || needsSipHasher64Class || needsXidClass ||
        needsBufferClass || needsNetAddressClass || needsNetInterfaceClass ||
        needsNetBytesClass ||
        needsNetEngineStatsClass || needsNetResolverStatsClass ||
        needsNetProxyClass || needsNetEngineClass || needsTcpStreamStatsClass ||
        needsTcpServerStats || needsTcpListenerStatsClass || needsTcpStreamClass || needsTcpListenerClass ||
        needsUdpStatsClass || needsUdpClass || needsUdpConfigClass ||
        needsTlsStreamClass || needsTlsServerClass ||
        needsHttp1Class || needsWsProtocols ||
        needsFileClass || needsAsyncFileClass ||
        needsJsonClass || needsTaskGroupClass ||
        needsLoggerClass || needsTemplateClass ||
        needsCryptoClass || needsTccClass || needsXlangClass;
    if ( needsRandomClass || needsXidClass || needsBufferClass || needsNetRuntime ||
         needsHttp1Class || needsWsProtocols || needsFileClass ||
         needsJsonClass ||
         needsCryptoClass || needsXlangClass ) {
        xl6StdlibMarkFuncUsed(used, "__xl_runtime", "takeCstr");
    }
    if ( needsRandomClass || needsSipHasher64Class )
        xl6StdlibMarkFuncUsed(used, "__xrt_string", "byteLen");
    if ( needsXidClass ) {
        xl6StdlibMarkFuncUsed(used, "__xrt_id", "toString");
        xl6StdlibMarkFuncUsed(used, "__xrt_id", "toBytes");
        xl6StdlibMarkFuncUsed(used, "__xrt_id", "timestamp");
        xl6StdlibMarkFuncUsed(used, "__xrt_id", "compare");
        xl6StdlibMarkFuncUsed(used, "__xrt_id", "equal");
        xl6StdlibMarkFuncUsed(used, "__xrt_id", "isZero");
    }
    xl6StdlibApplyDeps(used);

    /* 只为实际使用的标准库函数注入 extern 声明。 */
    xl6StdlibBuilderInit(&builder);
    if (needsVfs) xl6StdlibBuilderAppend(&builder, xl6StdlibVfsSource);
    if ( needsCoreClass ) {
        xl6StdlibBuilderAppend(&builder, xl6StdlibCoreClassSource);
    }
    if (needsMemorySnapshots) xl6StdlibBuilderAppend(&builder,xl6StdlibMemorySource);
    if (needsObjectPools) xl6StdlibBuilderAppend(&builder,xl6StdlibObjectPoolsSource);
    if (needsIoProtocols) xl6StdlibBuilderAppend(&builder, xl6StdlibIoProtocolsSource);
    if (needsConsoleOptions) xl6StdlibBuilderAppend(&builder, xl6StdlibConsoleOptionsSource);
    if (needsConsoleSession) xl6StdlibBuilderAppend(&builder, xl6StdlibConsoleSessionSource);
    if (needsIoReader) {
        xl6StdlibBuilderAppend(&builder, xl6StdlibIoReaderSource);
        if (needsProcessStreams) xl6StdlibBuilderAppend(&builder,
            "    extern \"xl6ProcessReaderV1\" create(Process process, int stream)\n");
        if (needsFileClass) xl6StdlibBuilderAppend(&builder,
            "    extern \"xl6_xrt_fs_file_reader\" create(File file)\n");
        if (needsIoBuffer) xl6StdlibBuilderAppend(&builder, xl6StdlibIoReaderBufferSource);
        xl6StdlibBuilderAppend(&builder, "end\n");
    }
    if (needsIoWriter) {
        xl6StdlibBuilderAppend(&builder, xl6StdlibIoWriterSource);
        if (needsProcessStreams) xl6StdlibBuilderAppend(&builder,
            "    extern \"xl6ProcessWriterV1\" create(Process process)\n");
        if (needsFileClass) xl6StdlibBuilderAppend(&builder,
            "    extern \"xl6_xrt_fs_file_writer\" create(File file)\n");
        if (needsIoBuffer) xl6StdlibBuilderAppend(&builder, xl6StdlibIoWriterBufferSource);
        xl6StdlibBuilderAppend(&builder, "end\n");
    }
    if (needsIoLines) xl6StdlibBuilderAppend(&builder, xl6StdlibIoLinesSource);
    if (needsStringIterator) xl6StdlibBuilderAppend(&builder, xl6StdlibStringIteratorSource);
    if (needsUtf8Validator) xl6StdlibBuilderAppend(&builder, xl6StdlibUtf8ValidatorSource);
    if (needsRegex) {
        xl6StdlibBuilderAppend(&builder, xl6StdlibRegexSource);
        if (needsRegexBuffer) xl6StdlibBuilderAppend(&builder, xl6StdlibRegexBufferSource);
        xl6StdlibBuilderAppend(&builder, xl6StdlibRegexEndSource);
        xl6StdlibBuilderAppend(&builder, xl6StdlibRegexReplacerSource);
        if (needsRegexBuffer) xl6StdlibBuilderAppend(&builder, xl6StdlibRegexReplacerBufferSource);
        xl6StdlibBuilderAppend(&builder, "end\n");
    }
    if (needsRegexSet) xl6StdlibBuilderAppend(&builder, xl6StdlibRegexSetSource);
    if (needsPattern) xl6StdlibBuilderAppend(&builder, xl6StdlibPatternSource);
    if (needsDateTime) xl6StdlibBuilderAppend(&builder, xl6StdlibDateTimeSource);
    if (needsNetEngineClass || xl6StdlibUsesTypeName(refs,"NetEngineOptions") ||
        xl6StdlibUsesTypeName(refs,"NetBackend") ||
        xl6StdlibFuncUsed(used,"net","backendCompiled") ||
        xl6StdlibFuncUsed(used,"net","backendCapabilities") ||
        xl6StdlibFuncUsed(used,"net","backendName") ||
        xl6StdlibFuncUsed(used,"net","defaultBackend")) {
        xl6StdlibBuilderAppend(&builder,xl6StdlibNetBackendSource);
    }
    if (needsDateTime || xl6StdlibUsesTypeName(refs, "TimeFold"))
        xl6StdlibBuilderAppend(&builder, xl6StdlibTimeFoldSource);
    if (xl6StdlibUsesTypeName(refs,"CurrencyRound") ||
        xl6StdlibFuncUsed(used,"currency","toInt") ||
        xl6StdlibFuncUsed(used,"currency","round") ||
        xl6StdlibFuncUsed(used,"currency","mulRatio"))
        xl6StdlibBuilderAppend(&builder, xl6StdlibCurrencyRoundSource);
    if (xl6StdlibUsesTypeName(refs, "RegexSplitFlags"))
        xl6StdlibBuilderAppend(&builder, xl6StdlibRegexSplitFlagsSource);
    if (xl6StdlibUsesTypeName(refs, "RegexFlags"))
        xl6StdlibBuilderAppend(&builder, xl6StdlibRegexFlagsSource);
    if (xl6StdlibUsesTypeName(refs, "NumberParseFlags"))
        xl6StdlibBuilderAppend(&builder, xl6StdlibNumberParseFlagsSource);
    if (xl6StdlibUsesTypeName(refs, "IntegerTextFlags"))
        xl6StdlibBuilderAppend(&builder, xl6StdlibIntegerTextFlagsSource);
    if (xl6StdlibUsesTypeName(refs, "FloatTextFlags"))
        xl6StdlibBuilderAppend(&builder, xl6StdlibFloatTextFlagsSource);
    if ( xl6StdlibFuncUsed(used, "math", "classify") ||
         xl6StdlibUsesTypeName(refs, "FloatClass") ) {
        xl6StdlibBuilderAppend(&builder, xl6StdlibFloatClassSource);
    }
    if ( needsRandomClass ) {
        xl6StdlibBuilderAppend(&builder, xl6StdlibRandomClassSource);
        if ( needsRandomBufferMethods )
            xl6StdlibBuilderAppend(&builder, xl6StdlibRandomBufferMethodsSource);
        xl6StdlibBuilderAppend(&builder, xl6StdlibRandomClassEndSource);
    }
    if ( needsXidClass ) {
        xl6StdlibBuilderAppend(&builder, xl6StdlibXidClassSource);
    }
    if ( needsBufferClass ) {
        xl6StdlibBuilderAppend(&builder, xl6StdlibBufferClassSource);
    }
    if ( xl6StdlibUsesTypeName(refs, "FixedStack") ) {
        xl6StdlibBuilderAppend(&builder, xl6StdlibFixedStackSource);
    }
    if ( needsSipHasher64Class ) {
        xl6StdlibBuilderAppend(&builder, xl6StdlibSipHasher64ClassSource);
        if ( needsSipHasher64BufferMethod )
            xl6StdlibBuilderAppend(&builder, xl6StdlibSipHasher64BufferMethodSource);
        xl6StdlibBuilderAppend(&builder, xl6StdlibSipHasher64ClassEndSource);
    }
    if ( needsNetAddressClass ) {
        xl6StdlibBuilderAppend(&builder, xl6StdlibNetAddressClassSource);
        if(needsNetAddressListClass)
            xl6StdlibBuilderAppend(&builder,xl6StdlibNetAddressListClassSource);
    }
    if(needsNetResolverOptionsClass)xl6StdlibBuilderAppend(&builder,xl6StdlibNetResolverOptionsSource);
    if(needsNetResolverClass){
        xl6StdlibBuilderAppend(&builder,xl6StdlibNetResolveOperationSource);
        xl6StdlibBuilderAppend(&builder,xl6StdlibNetResolverSource);
    }
    if(needsNetDefaultResolver)xl6StdlibBuilderAppend(&builder,xl6StdlibNetDefaultResolverSource);
    if(needsNetBuffer){
        xl6StdlibBuilderAppend(&builder,xl6StdlibNetBufferSource);
        if(needsNetBytesClass)xl6StdlibBuilderAppend(&builder,xl6StdlibNetBufferRefMembersSource);
        xl6StdlibBuilderAppend(&builder,"end\n");
    }
    if(needsNetFrameResult)xl6StdlibBuilderAppend(&builder,xl6StdlibNetFrameResultSource);
    if(needsNetLineFramer)xl6StdlibBuilderAppend(&builder,xl6StdlibNetLineFramerSource);
    if(needsNetLengthFramer)xl6StdlibBuilderAppend(&builder,xl6StdlibNetLengthFramerSource);
    if ( needsNetInterfaceClass ) {
        xl6StdlibBuilderAppend(&builder, xl6StdlibNetInterfaceClassSource);
    }
    if(needsNetSocketClass||needsTcpStreamClass||xl6StdlibUsesTypeName(refs,"NetStatus"))
        xl6StdlibBuilderAppend(&builder,xl6StdlibNetStatusSource);
    if(needsNetSocketClass)xl6StdlibBuilderAppend(&builder,xl6StdlibNetSocketSource);
    if ( needsNetBytesClass ) {
        xl6StdlibBuilderAppend(&builder, xl6StdlibNetBytesClassSource);
    }
    if(needsTlsStreamClass)xl6StdlibBuilderAppend(&builder,xl6StdlibNetBytesAdoptSource);
    if ( needsNetEngineStatsClass ) {
        xl6StdlibBuilderAppend(&builder,xl6StdlibNetEngineStateSource);
        xl6StdlibBuilderAppend(&builder, xl6StdlibNetEngineStatsClassSource);
    }
    else if(xl6StdlibUsesTypeName(refs,"NetEngineState"))
        xl6StdlibBuilderAppend(&builder,xl6StdlibNetEngineStateSource);
    if ( needsNetResolverStatsClass ) {
        xl6StdlibBuilderAppend(&builder, xl6StdlibNetResolverStatsClassSource);
    }
    if ( needsNetProxyClass ) {
        xl6StdlibBuilderAppend(&builder, xl6StdlibNetProxyClassSource);
    }
    if(needsNetProxyHandshake)xl6StdlibBuilderAppend(&builder,xl6StdlibNetProxyHandshakeSource);
    if(needsTcpStreamOptions)xl6StdlibBuilderAppend(&builder,xl6StdlibTcpStreamOptionsSource);
    if(needsTcpDialOptions)xl6StdlibBuilderAppend(&builder,xl6StdlibTcpDialOptionsSource);
    if(needsTcpProxyDialOptions)xl6StdlibBuilderAppend(&builder,xl6StdlibTcpProxyDialOptionsSource);
    if(needsTcpListenOptions)xl6StdlibBuilderAppend(&builder,xl6StdlibTcpListenOptionsSource);
    if(needsTcpServerOptions)xl6StdlibBuilderAppend(&builder,xl6StdlibTcpServerOptionsSource);
    if(needsTcpServerStats)xl6StdlibBuilderAppend(&builder,xl6StdlibTcpServerStatsSource);
    if(needsTcpServerStats||xl6StdlibUsesTypeName(refs,"TcpServerState"))
        xl6StdlibBuilderAppend(&builder,xl6StdlibTcpServerStateSource);
    if ( needsNetEngineClass ) {
        xl6StdlibBuilderAppend(&builder, xl6StdlibNetEngineOptionsSource);
        xl6StdlibBuilderAppend(&builder, xl6StdlibNetEngineClassSource);
    }
    else if (xl6StdlibUsesTypeName(refs,"NetEngineOptions"))
        xl6StdlibBuilderAppend(&builder,xl6StdlibNetEngineOptionsSource);
    if(needsNetFileClass)xl6StdlibBuilderAppend(&builder,xl6StdlibNetFileClassSource);
    if ( needsTcpStreamStatsClass ) {
        xl6StdlibBuilderAppend(&builder, xl6StdlibTcpStreamStatsClassSource);
    }
    if ( needsTcpListenerStatsClass ) {
        xl6StdlibBuilderAppend(&builder, xl6StdlibTcpListenerStatsClassSource);
    }
    if(needsTcpStreamClass||needsTcpStreamStatsClass||xl6StdlibUsesTypeName(refs,"TcpStreamState"))
        xl6StdlibBuilderAppend(&builder,xl6StdlibTcpStreamStateSource);
    if(needsTcpListenerClass||needsTcpListenerStatsClass||xl6StdlibUsesTypeName(refs,"TcpListenerState"))
        xl6StdlibBuilderAppend(&builder,xl6StdlibTcpListenerStateSource);
    if(needsTcpStreamClass||xl6StdlibUsesTypeName(refs,"TcpWait"))
        xl6StdlibBuilderAppend(&builder,xl6StdlibTcpWaitSource);
    if ( needsTcpStreamClass ) {
        xl6StdlibBuilderAppend(&builder, xl6StdlibTcpStreamClassBodySource);
        if(needsTcpProxyDial)xl6StdlibBuilderAppend(&builder,xl6StdlibTcpProxyDialMembersSource);
        if(xl6StdlibUsesMemberName(refs,"sendVector"))xl6StdlibBuilderAppend(&builder,xl6StdlibTcpVectorMembersSource);
        if(needsNetBytesClass)xl6StdlibBuilderAppend(&builder,xl6StdlibTcpSendRefMembersSource);
        if(needsNetBytesClass)xl6StdlibBuilderAppend(&builder,xl6StdlibTcpRecvOwnedMembersSource);
        if(xl6StdlibUsesMemberName(refs,"sendMove"))xl6StdlibBuilderAppend(&builder,xl6StdlibTcpSendMoveMembersSource);
        if(needsNetBuffer)xl6StdlibBuilderAppend(&builder,xl6StdlibTcpNetBufferMembersSource);
        if(needsNetLineFramer)xl6StdlibBuilderAppend(&builder,xl6StdlibTcpLineMembersSource);
        if(needsNetLengthFramer)xl6StdlibBuilderAppend(&builder,xl6StdlibTcpLengthMembersSource);
        if(needsFileClass)xl6StdlibBuilderAppend(&builder,xl6StdlibTcpFileMembersSource);
        xl6StdlibBuilderAppend(&builder,"end\n");
    }
    if ( needsTcpListenerClass ) {
        xl6StdlibBuilderAppend(&builder, xl6StdlibTcpListenerClassSource);
    }
    if(needsTcpServerClass)xl6StdlibBuilderAppend(&builder,xl6StdlibTcpServerClassSource);
    if ( needsUdpStatsClass ) {
        xl6StdlibBuilderAppend(&builder, xl6StdlibUdpStateSource);
        xl6StdlibBuilderAppend(&builder, xl6StdlibUdpStatsClassSource);
    }
    if ( needsUdpClass ) {
        xl6StdlibBuilderAppend(&builder, xl6StdlibUdpClassSource);
    }
    if ( needsUdpConfigClass ) {
        xl6StdlibBuilderAppend(&builder, xl6StdlibUdpConfigClassSource);
    }
    if ( needsTlsStreamClass ) {
        xl6StdlibBuilderAppend(&builder, xl6StdlibTlsMetadataSource);
        xl6StdlibBuilderAppend(&builder, xl6StdlibTlsStreamClassSource);
        xl6StdlibBuilderAppend(&builder, xl6StdlibTlsStreamDialSource);
        xl6StdlibBuilderAppend(&builder, "end\n");
    }
    if ( needsTlsServerClass ) {
        xl6StdlibBuilderAppend(&builder, xl6StdlibTlsServerClassSource);
    }
    if(needsTlsMetadata&&!needsTlsStreamClass)
        xl6StdlibBuilderAppend(&builder,xl6StdlibTlsMetadataSource);
    if ( needsHttp1Class ) {
        if(needsHttp1Class==2){
            xl6StdlibBuilderAppend(&builder,xl6StdlibHttpClassSource);
            xl6StdlibBuilderAppend(&builder,xl6StdlibHttpBodySource);
            if(needsHttpTcpTransport||needsHttpTlsTransport||xl6StdlibUsesMemberName(refs,"readFromNetBuffer")||xl6StdlibUsesMemberName(refs,"discardFromNetBuffer"))
                xl6StdlibBuilderAppend(&builder,xl6StdlibHttpBodyNetSource);
            xl6StdlibBuilderAppend(&builder,"end\n");
            xl6StdlibBuilderAppend(&builder,xl6StdlibHttpHeadSource);
            if(needsHttpTcpTransport||needsHttpTlsTransport||xl6StdlibUsesMemberName(refs,"requestFromNetBuffer") || xl6StdlibUsesMemberName(refs,"responseFromNetBuffer")) xl6StdlibBuilderAppend(&builder,xl6StdlibHttpHeadNetSource);
            if(xl6StdlibUsesMemberName(refs,"requestFromTls") || xl6StdlibUsesMemberName(refs,"responseFromTls")) xl6StdlibBuilderAppend(&builder,xl6StdlibHttpHeadTlsSource);
            xl6StdlibBuilderAppend(&builder,"end\n");
        }
    }
    if(needsHttpLimits)xl6StdlibBuilderAppend(&builder,xl6StdlibHttpLimitsSource);
    if(needsHttpTcpTransport)xl6StdlibBuilderAppend(&builder,needsWsStream?xl6StdlibHttpTcpTransportWsSource:xl6StdlibHttpTcpTransportSource);
    if(needsHttpTlsTransport)xl6StdlibBuilderAppend(&builder,needsWsStream?xl6StdlibHttpTlsTransportWsSource:xl6StdlibHttpTlsTransportSource);
    if ( needsWsProtocols ) xl6StdlibBuilderAppend(&builder,xl6StdlibWsSource);
    if ( needsWsUpgrade ) xl6StdlibBuilderAppend(&builder,xl6StdlibWsUpgradeSource);
    if ( needsWsStream ) xl6StdlibBuilderAppend(&builder,xl6StdlibWsStreamSource);
    if ( needsLoggerClass ) {
        xl6StdlibBuilderAppend(&builder, xl6StdlibLoggerClassSource);
        if (xl6StdlibFuncUsed(used,"log","setDefault"))
            xl6StdlibBuilderAppend(&builder, xl6StdlibLogDefaultScopeSource);
    }
    if ( needsSignalClass ) {
        xl6StdlibBuilderAppend(&builder, xl6StdlibSignalClassSource);
    }
    if ( needsSignalHandleClass ) {
        xl6StdlibBuilderAppend(&builder, xl6StdlibSignalHandleClassSource);
    }
    if ( needsTaskGroupClass ) {
        xl6StdlibBuilderAppend(&builder, xl6StdlibTaskGroupClassSource);
    }
    if ( needsTemplateClass ) {
        if (needsTemplateFile) xl6StdlibBuilderAppend(&builder,xl6StdlibTemplateReadFileSource);
        if (needsTemplateVfs) xl6StdlibBuilderAppend(&builder,xl6StdlibTemplateReadVfsSource);
        xl6StdlibBuilderAppend(&builder, xl6StdlibTemplateClassSource);
        if (needsTemplateBuffer) xl6StdlibBuilderAppend(&builder,xl6StdlibTemplateBufferSource);
        if (needsTemplateWriter) xl6StdlibBuilderAppend(&builder,xl6StdlibTemplateWriterSource);
        if (needsTemplateFile) xl6StdlibBuilderAppend(&builder,xl6StdlibTemplateFileSource);
        if (needsTemplateVfs) xl6StdlibBuilderAppend(&builder,xl6StdlibTemplateVfsSource);
        xl6StdlibBuilderAppend(&builder,xl6StdlibTemplateEndSource);
        if (needsTemplateEngine) {
            xl6StdlibBuilderAppend(&builder,xl6StdlibTemplateEngineSource);
            if (needsTemplateFile) xl6StdlibBuilderAppend(&builder,xl6StdlibTemplateEngineFileSource);
            if (needsTemplateVfs) xl6StdlibBuilderAppend(&builder,xl6StdlibTemplateEngineVfsSource);
            xl6StdlibBuilderAppend(&builder,xl6StdlibTemplateEngineEndSource);
        }
    }
    if ( needsCompress ) xl6StdlibBuilderAppend(&builder, xl6StdlibCompressOptionsSource);
    if ( needsDeflater ) xl6StdlibBuilderAppend(&builder, xl6StdlibDeflaterSource);
    if ( needsInflater ) xl6StdlibBuilderAppend(&builder, xl6StdlibInflaterSource);
    if (needsX509Island || xl6StdlibUsesTypeName(refs, "DerValue") ||
        xl6StdlibUsesTypeName(refs, "DerReader") ||
        xl6StdlibUsesTypeName(refs, "DerBuilder") ||
        xl6StdlibUsesTypeName(refs, "PemBlock") ||
        xl6StdlibUsesTypeName(refs, "PemReader") ||
        xl6StdlibFuncUsed(used, "asn1", "parse") || xl6StdlibFuncUsed(used, "pem", "parse") || xl6StdlibFuncUsed(used, "pem", "decode")) xl6StdlibBuilderAppend(&builder, xl6StdlibAsn1ClassSource);
    if (needsUdpClass || needsNetResolverClass || needsNetEngineClass || needsTaskGroupClass || xl6StdlibHasConcurrentImport(root)) {
        bool needsChannelCases=xl6StdlibUsesTypeName(refs,"ChannelCase") ||
            xl6StdlibUsesTypeName(refs,"ChannelSelection");
        bool needsChannelDirect=xl6StdlibUsesTypeName(refs,"ChannelReceiveResult") ||
            xl6StdlibUsesMemberName(refs,"sendAsync") || xl6StdlibUsesMemberName(refs,"sendAsyncCancel") ||
            xl6StdlibUsesMemberName(refs,"recvAsync") || xl6StdlibUsesMemberName(refs,"recvAsyncCancel") ||
            xl6StdlibUsesMemberName(refs,"sendAsyncTimeout") || xl6StdlibUsesMemberName(refs,"sendAsyncUntil") ||
            xl6StdlibUsesMemberName(refs,"sendAsyncTimeoutCancel") || xl6StdlibUsesMemberName(refs,"sendAsyncUntilCancel") ||
            xl6StdlibUsesMemberName(refs,"recvAsyncTimeout") || xl6StdlibUsesMemberName(refs,"recvAsyncUntil") ||
            xl6StdlibUsesMemberName(refs,"recvAsyncTimeoutCancel") || xl6StdlibUsesMemberName(refs,"recvAsyncUntilCancel");
        if(needsChannelCases)xl6StdlibBuilderAppend(&builder,xl6StdlibChannelCaseSource);
        if(needsChannelDirect)xl6StdlibBuilderAppend(&builder,xl6StdlibChannelDirectFutureSource);
        if (xl6StdlibUsesTypeName(refs, "Once")) xl6StdlibBuilderAppend(&builder, xl6StdlibOnceSource);
        if (xl6StdlibUsesTypeName(refs,"Executor") || xl6StdlibUsesTypeName(refs,"ExecutorSnapshot"))
            xl6StdlibBuilderAppend(&builder,xl6StdlibExecutorSource);
        int needsTaskPoolClass=xl6StdlibUsesTypeName(refs,"TaskPool")||xl6StdlibUsesTypeName(refs,"TaskPoolSnapshot");
        if(needsTaskPoolClass)xl6StdlibBuilderAppend(&builder,xl6StdlibTaskPoolSource);
        if (xl6StdlibUsesTypeName(refs, "Event")) xl6StdlibBuilderAppend(&builder, xl6StdlibEventSource);
        if (xl6StdlibUsesTypeName(refs, "ThreadLocal")) xl6StdlibBuilderAppend(&builder, xl6StdlibThreadLocalSource);
        if (xl6StdlibUsesTypeName(refs, "CancellationSource") ||
            xl6StdlibUsesTypeName(refs, "CancellationToken") ||
            xl6StdlibUsesTypeName(refs, "CancellationRegistration") ||
            xl6StdlibUsesTypeName(refs, "Promise") || needsUdpClass || needsNetResolverClass || needsNetEngineClass || needsTaskGroupClass || needsChannelCases || needsChannelDirect || needsTaskPoolClass)
            xl6StdlibBuilderAppend(&builder, xl6StdlibCancellationSource);
        if(xl6StdlibUsesTypeName(refs,"Promise"))xl6StdlibBuilderAppend(&builder,xl6StdlibPromiseSource);
        if (needsHttpTcpTransport||needsHttpTlsTransport||xl6StdlibUsesTypeName(refs, "AtomicInt32")) xl6StdlibBuilderAppend(&builder, xl6StdlibAtomicInt32Source);
        if (xl6StdlibUsesTypeName(refs, "AtomicUInt32")) xl6StdlibBuilderAppend(&builder, xl6StdlibAtomicUInt32Source);
        if (xl6StdlibUsesTypeName(refs, "AtomicInt64")) xl6StdlibBuilderAppend(&builder, xl6StdlibAtomicInt64Source);
        if (xl6StdlibUsesTypeName(refs, "AtomicUInt64")) xl6StdlibBuilderAppend(&builder, xl6StdlibAtomicUInt64Source);
        if (xl6StdlibUsesTypeName(refs, "AtomicBool")) xl6StdlibBuilderAppend(&builder, xl6StdlibAtomicBoolSource);
    }
    if ( needsCryptoClass ) {
        xl6StdlibBuilderAppend(&builder, xl6StdlibCryptoClassSource);
    }
    if (needsCryptoAdvancedClass) {
        xl6StdlibBuilderAppend(&builder,xl6StdlibCryptoAdvancedClassSource);
    }
    if (needsX509Island) {
        xl6StdlibBuilderAppend(&builder,xl6StdlibX509EnumsSource);
        xl6StdlibBuilderAppend(&builder,xl6StdlibX509RecordsSource);
        xl6StdlibBuilderAppend(&builder,xl6StdlibX509SignatureInfoSource);
        if(needsBufferClass)xl6StdlibBuilderAppend(&builder,xl6StdlibX509SignatureInfoBufferSource);
        xl6StdlibBuilderAppend(&builder,"end\n");
        xl6StdlibBuilderAppend(&builder,xl6StdlibX509PublicKeyInfoSource);
        xl6StdlibBuilderAppend(&builder,xl6StdlibX509ProfilesSource);
        xl6StdlibBuilderAppend(&builder,xl6StdlibX509CrlProfilesSource);
        xl6StdlibBuilderAppend(&builder,xl6StdlibX509SignatureStatusSource);
        if(needsTlsVerifier || xl6StdlibUsesX509CrlPolicyClasses(refs) ||
            xl6StdlibUsesTypeName(refs,"X509CrlPolicyFlags") ||
            xl6StdlibUsesTypeName(refs,"X509RevocationStatus"))
            xl6StdlibBuilderAppend(&builder,xl6StdlibX509CrlPolicyEnumsSource);
        if(needsTlsVerifier || xl6StdlibUsesX509CrlPolicyClasses(refs))
            xl6StdlibBuilderAppend(&builder,xl6StdlibX509CrlPolicySource);
        if(needsX509PathIsland || xl6StdlibUsesTypeName(refs,"X509PathFlags") ||
            xl6StdlibUsesTypeName(refs,"X509ValidationStatus") || xl6StdlibUsesTypeName(refs,"X509PathReason"))
            xl6StdlibBuilderAppend(&builder,xl6StdlibX509PathEnumsSource);
        if(needsX509PathIsland)xl6StdlibBuilderAppend(&builder,xl6StdlibX509PathSource);
        if(needsX509PathIsland)xl6StdlibBuilderAppend(&builder,xl6StdlibX509StoreSource);
        xl6StdlibBuilderAppend(&builder,xl6StdlibX509DataSource);
    }
    if(needsTlsIdentity)xl6StdlibBuilderAppend(&builder,xl6StdlibTlsIdentitySource);
    if(needsTlsParameters)xl6StdlibBuilderAppend(&builder,xl6StdlibTlsParametersSource);
    if(needsTlsVerificationPolicy)xl6StdlibBuilderAppend(&builder,xl6StdlibTlsVerificationPolicySource);
    if(needsTlsManagedSession||needsTlsVerifiedPeer)xl6StdlibBuilderAppend(&builder,xl6StdlibTlsSessionEnumsSource);
    if(needsTlsVerifiedPeer)xl6StdlibBuilderAppend(&builder,xl6StdlibTlsVerifiedPeerSource);
    if(needsTlsVerifier)xl6StdlibBuilderAppend(&builder,xl6StdlibTlsRevocationSource);
    if(needsTlsVerifier)xl6StdlibBuilderAppend(&builder,xl6StdlibTlsVerifierSource);
    if(needsTlsClientContext)xl6StdlibBuilderAppend(&builder,xl6StdlibTlsClientContextSource);
    if(needsTlsResume)xl6StdlibBuilderAppend(&builder,xl6StdlibTlsResumeSource);
    if(needsTlsResumeRequest)xl6StdlibBuilderAppend(&builder,xl6StdlibTlsResumeRequestSource);
    if(needsTlsManagedSession||xl6StdlibUsesTypeName(refs,"TlsTicketResult"))
        xl6StdlibBuilderAppend(&builder,xl6StdlibTlsTicketResultSource);
    if(needsTlsSelector)xl6StdlibBuilderAppend(&builder,xl6StdlibTlsSelectorSource);
    if(needsTlsServerContext)xl6StdlibBuilderAppend(&builder,xl6StdlibTlsServerContextSource);
    if(needsTlsManagedSession)xl6StdlibBuilderAppend(&builder,xl6StdlibTlsManagedSessionClassSource);
    if(needsTlsStreamClass||xl6StdlibUsesTypeName(refs,"TlsStreamOptions")||xl6StdlibUsesTypeName(refs,"TlsDialOptions"))
        xl6StdlibBuilderAppend(&builder,xl6StdlibTlsStreamOptionsSource);
    if(needsTlsStreamClass||xl6StdlibUsesTypeName(refs,"TlsDialOptions"))xl6StdlibBuilderAppend(&builder,xl6StdlibTlsDialOptionsSource);
    if (xl6StdlibUsesTypeName(refs,"X25519Key") || xl6StdlibUsesTypeName(refs,"X448Key") ||
        xl6StdlibFuncUsed(used,"crypto","x25519KeyPair") || xl6StdlibFuncUsed(used,"crypto","x448KeyPair"))
        xl6StdlibBuilderAppend(&builder,xl6StdlibXdhClassSource);
    if (needsEd25519Class)
        xl6StdlibBuilderAppend(&builder,xl6StdlibEd25519ClassSource);
    if (needsNistClass || xl6StdlibUsesTypeName(refs,"SignatureHash"))
        xl6StdlibBuilderAppend(&builder,xl6StdlibSignatureHashSource);
    if (needsNistClass)
        xl6StdlibBuilderAppend(&builder,xl6StdlibNistClassSource);
    if (needsRsaPublicClass || xl6StdlibUsesTypeName(refs,"RsaHash"))
        xl6StdlibBuilderAppend(&builder,xl6StdlibRsaHashSource);
    if (needsRsaPrivateClass || xl6StdlibUsesTypeName(refs,"RsaPrivatePart"))
        xl6StdlibBuilderAppend(&builder,xl6StdlibRsaPrivatePartSource);
    if (needsRsaPublicClass)
        xl6StdlibBuilderAppend(&builder,xl6StdlibRsaPublicClassSource);
    if (needsRsaPrivateClass)
        xl6StdlibBuilderAppend(&builder,xl6StdlibRsaPrivateClassSource);
    if (xl6StdlibFuncUsed(used, "path", "parse") || xl6StdlibFuncUsed(used, "path", "components") ||
        xl6StdlibUsesTypeName(refs, "PathParts") || xl6StdlibUsesTypeName(refs, "PathIterator") ||
        xl6StdlibUsesTypeName(refs, "PathComponent"))
        xl6StdlibBuilderAppend(&builder, xl6StdlibFsPathSource);
    if (xl6StdlibFuncUsed(used, "file", "walk") || xl6StdlibFuncUsed(used, "dir", "entries") ||
        xl6StdlibFuncUsed(used, "dir", "matchEntries") || xl6StdlibFuncUsed(used, "dir", "walk") ||
        xl6StdlibUsesTypeName(refs, "WalkEntry") || xl6StdlibUsesTypeName(refs, "WalkError"))
        xl6StdlibBuilderAppend(&builder, xl6StdlibFsWalkSource);
    if (xl6StdlibFuncUsed(used,"file","copyTreeAsync") || xl6StdlibFuncUsed(used,"file","removeTreeAsync") ||
        xl6StdlibFuncUsed(used,"dir","copyAsync") || xl6StdlibFuncUsed(used,"dir","deleteAsync") ||
        xl6StdlibFuncUsed(used,"dir","cleanAsync") || xl6StdlibFuncUsed(used,"dir","statsAsync"))
        xl6StdlibBuilderAppend(&builder,xl6StdlibFsAsyncStatsSource);
    if (xl6StdlibFuncUsed(used,"file","copyTreeAsync") || xl6StdlibFuncUsed(used,"file","removeTreeAsync") ||
        xl6StdlibFuncUsed(used,"dir","copyAsync") || xl6StdlibFuncUsed(used,"dir","deleteAsync") ||
        xl6StdlibFuncUsed(used,"dir","cleanAsync") || xl6StdlibFuncUsed(used,"dir","statsAsync") ||
        xl6StdlibFuncUsed(used, "file", "walk") || xl6StdlibUsesTypeName(refs, "WalkStats") || xl6StdlibUsesTypeName(refs, "TreeStats") || xl6StdlibFuncUsed(used, "file", "walkStats") ||
        xl6StdlibFuncUsed(used, "file", "copyTree") || xl6StdlibFuncUsed(used, "file", "removeTree") ||
        xl6StdlibFuncUsed(used, "dir", "stats") || xl6StdlibFuncUsed(used, "dir", "count") ||
        xl6StdlibFuncUsed(used, "dir", "clean") || xl6StdlibFuncUsed(used, "dir", "delete"))
        xl6StdlibBuilderAppend(&builder, xl6StdlibFsTreeSource);
    if ( needsFileClass ) {
        xl6StdlibBuilderAppend(&builder, xl6StdlibFsFileSource);
        if (needsVfs) xl6StdlibBuilderAppend(&builder, xl6StdlibFsFileVfsSource);
        xl6StdlibBuilderAppend(&builder, "end\n");
        xl6StdlibBuilderAppend(&builder, xl6StdlibFsStatSource);
        if (needsVfs) xl6StdlibBuilderAppend(&builder, xl6StdlibFsStatVfsSource);
        xl6StdlibBuilderAppend(&builder, "end\n");
        xl6StdlibBuilderAppend(&builder, xl6StdlibFsDirectorySource);
        if (needsVfs) xl6StdlibBuilderAppend(&builder, xl6StdlibFsDirectoryVfsSource);
        xl6StdlibBuilderAppend(&builder, "end\n");
        xl6StdlibBuilderAppend(&builder, xl6StdlibFsResourceSource);
    }
    if ( needsAsyncFileClass ) {
        xl6StdlibBuilderAppend(&builder, xl6StdlibAsyncFileClassSource);
    }
    if ( needsJsonClass ) {
        xl6StdlibBuilderAppend(&builder, xl6StdlibJsonClassSource);
    }
    if ( needsProcessClass ) {
        xl6StdlibBuilderAppend(&builder, xl6StdlibProcessClassSource);
        xl6StdlibBuilderAppend(&builder, xl6StdlibProcessStatusSource);
        if (needsLiveProcessClass) xl6StdlibBuilderAppend(&builder,
            "    extern \"xl6ProcessLiveStatusV1\" create(Process process)\n");
        if (needsPipelineClass) xl6StdlibBuilderAppend(&builder,
            "    extern \"xl6ProcessStageStatusV1\" create(ProcessStageResult stage)\n");
        xl6StdlibBuilderAppend(&builder, "end\n");
        xl6StdlibBuilderAppend(&builder, xl6StdlibProcessCommandSource);
        if (needsFileClass) xl6StdlibBuilderAppend(&builder, xl6StdlibProcessFileSource);
        if (needsLiveProcessClass) xl6StdlibBuilderAppend(&builder,
            "    func start() as Process\n        return Process(self)\n    end\n");
        xl6StdlibBuilderAppend(&builder, "end\n");
        if (needsLiveProcessClass) {
            xl6StdlibBuilderAppend(&builder, xl6StdlibProcessLiveSource);
            if (needsProcessStreams) xl6StdlibBuilderAppend(&builder, xl6StdlibProcessStreamSource);
            xl6StdlibBuilderAppend(&builder, "end\n");
        }
        if (needsPipelineClass) {
            xl6StdlibBuilderAppend(&builder, xl6StdlibProcessPipelineSource);
        }
    }
    if ( needsTccClass ) {
        xl6StdlibBuilderAppend(&builder, xl6StdlibTccClassSource);
    }
    if ( needsXlangClass ) {
        xl6StdlibBuilderAppend(&builder, xl6StdlibXlangClassSource);
    }
    for ( i = 0; i < XL6_STDLIB_FUNC_COUNT; ++i ) {
        if ( used[i] ) {
            xl6StdlibAppendFuncDecl(&builder, &xl6StdlibFuncs[i]);
        }
    }
    ok = builder.ok && xl6StdlibMergeGeneratedDecls(root, builder.data, diags);
    xl6StdlibBuilderFree(&builder);
    return ok;
}

int xl6StdlibExpandModule(XL6_AstNode* root, XL6_DiagList* diags)
{
    int used[XL6_STDLIB_FUNC_COUNT] = {0};
    xmap refs;
    if ( !root ) return 1;
    if ( !xl6StdlibRewriteRefsScoped(root, used, diags, NULL) ) return 0;
    if ( !xrtMapInit(&refs, sizeof(uint8)) ) return 0;
    int ok = xl6StdlibCollectRefs(&refs, root) &&
             xl6StdlibExpandReferences(root, diags, used, &refs);
    xrtMapUnit(&refs);
    return ok;
}
