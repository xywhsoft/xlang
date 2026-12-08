#include "src/ast/xl6_ast.h"

int xl6AstIsTopLevelRuntimeStmt(const XL6_AstNode* node)
{
    if ( node == NULL ) {
        return 0;
    }
    switch ( node->kind ) {
    case XL6_AST_IMPORT:
    case XL6_AST_FUNC:
    case XL6_AST_ASYNC_FUNC:
    case XL6_AST_EXTERN_FUNC:
    case XL6_AST_EXPORT_FUNC:
    case XL6_AST_EXTERN_VAR:
    case XL6_AST_EXPORT_VAR:
    case XL6_AST_EXPORT_CONST:
    case XL6_AST_VAR_DECL:
    case XL6_AST_CONST_DECL:
    case XL6_AST_TYPE_ALIAS:
    case XL6_AST_EXTERN_TYPE_ALIAS:
    case XL6_AST_UNION: case XL6_AST_C_RECORD:
    case XL6_AST_CLASS:
    case XL6_AST_PROTOCOL:
    case XL6_AST_ENUM:
        return 0;
    default:
        return 1;
    }
}

const char* xl6AstKindName(XL6_AstKind kind)
{
    switch ( kind ) {
    case XL6_AST_MODULE: return "module";
    case XL6_AST_LIST: return "list";
    case XL6_AST_IMPORT: return "import";
    case XL6_AST_FUNC: return "func";
    case XL6_AST_ASYNC_FUNC: return "async_func";
    case XL6_AST_ANON_FUNC: return "anon_func";
    case XL6_AST_EXTERN_FUNC: return "extern_func";
    case XL6_AST_EXPORT_FUNC: return "export_func";
    case XL6_AST_EXTERN_VAR: return "extern_var";
    case XL6_AST_EXPORT_VAR: return "export_var";
    case XL6_AST_EXPORT_CONST: return "export_const";
    case XL6_AST_TYPE_ALIAS: return "type_alias";
    case XL6_AST_EXTERN_TYPE_ALIAS: return "extern_type_alias";
    case XL6_AST_CLASS: return "class";
    case XL6_AST_PROTOCOL: return "protocol";
    case XL6_AST_ENUM: return "enum";
    case XL6_AST_ENUM_VARIANT: return "enum_variant";
    case XL6_AST_UNION: return "union";
    case XL6_AST_C_RECORD: return "C record";
    case XL6_AST_DERIVE: return "derive";
    case XL6_AST_FIELD: return "field";
    case XL6_AST_GET: return "get";
    case XL6_AST_LET: return "let";
    case XL6_AST_CREATE: return "create";
    case XL6_AST_NATIVE_EXTERN_SPECIAL: return "native_extern_special";
    case XL6_AST_NATIVE_EXTERN_FUNC: return "native_extern_func";
    case XL6_AST_TYPE_PARAMS: return "type_params";
    case XL6_AST_GENERIC_CONSTRAINT: return "generic_constraint";
    case XL6_AST_FIELD_ATTR: return "field_attr";
    case XL6_AST_PARAM: return "param";
    case XL6_AST_RETURN_TYPES: return "return_types";
    case XL6_AST_BLOCK: return "block";
    case XL6_AST_VAR_DECL: return "var_decl";
    case XL6_AST_MULTI_VAR_DECL: return "multi_var_decl";
    case XL6_AST_CONST_DECL: return "const_decl";
    case XL6_AST_RETURN: return "return";
    case XL6_AST_YIELD: return "yield";
    case XL6_AST_EXPR_STMT: return "expr_stmt";
    case XL6_AST_TYPE: return "type";
    case XL6_AST_NAME: return "name";
    case XL6_AST_INT: return "int";
    case XL6_AST_FLOAT: return "float";
    case XL6_AST_STRING: return "string";
    case XL6_AST_CHAR: return "char";
    case XL6_AST_BYTES: return "bytes";
    case XL6_AST_INTERP_STRING: return "interp_string";
    case XL6_AST_INTERP_TEXT: return "interp_text";
    case XL6_AST_TIME: return "time";
    case XL6_AST_CURRENCY: return "currency";
    case XL6_AST_BOOL: return "bool";
    case XL6_AST_NULL: return "null";
    case XL6_AST_CALL: return "call";
    case XL6_AST_MEMBER: return "member";
    case XL6_AST_SAFE_MEMBER: return "safe_member";
    case XL6_AST_INDEX: return "index";
    case XL6_AST_SAFE_INDEX: return "safe_index";
    case XL6_AST_GENERIC_INSTANT: return "generic_instant";
    case XL6_AST_ARG: return "arg";
    case XL6_AST_NAMED_ARG: return "named_arg";
    case XL6_AST_ASSIGN: return "assign";
    case XL6_AST_MULTI_ASSIGN: return "multi_assign";
    case XL6_AST_CONDITIONAL: return "conditional";
    case XL6_AST_BINARY: return "binary";
    case XL6_AST_TYPE_IS: return "type_is";
    case XL6_AST_TYPE_AS: return "type_as";
    case XL6_AST_UNARY: return "unary";
    case XL6_AST_AWAIT: return "await";
    case XL6_AST_ARRAY_LITERAL: return "array_literal";
    case XL6_AST_LIST_LITERAL: return "list_literal";
    case XL6_AST_SET_LITERAL: return "set_literal";
    case XL6_AST_DICT_LITERAL: return "dict_literal";
    case XL6_AST_TYPED_LITERAL: return "typed_literal";
    case XL6_AST_KEY_VALUE: return "key_value";
    case XL6_AST_IF: return "if";
    case XL6_AST_ELSEIF: return "elseif";
    case XL6_AST_WHILE: return "while";
    case XL6_AST_DO_WHILE: return "do_while";
    case XL6_AST_FOR: return "for";
    case XL6_AST_FOR_TARGETS: return "for_targets";
    case XL6_AST_MATCH: return "match";
    case XL6_AST_MATCH_CASE: return "match_case";
    case XL6_AST_PATTERN_VARIANT: return "pattern_variant";
    case XL6_AST_PATTERN_LITERAL: return "pattern_literal";
    case XL6_AST_PATTERN_ELSE: return "pattern_else";
    case XL6_AST_TRY: return "try";
    case XL6_AST_CATCH: return "catch";
    case XL6_AST_THROW: return "throw";
    case XL6_AST_ASSERT: return "assert";
    case XL6_AST_BREAK: return "break";
    case XL6_AST_CONTINUE: return "continue";
    default: return "unknown";
    }
}

XL6_AstRange xl6AstRangeFromToken(const XL6_Token* token)
{
    XL6_AstRange range;
    memset(&range, 0, sizeof(range));
    if (token && token->startLine > 0 && token->startColumn > 0 &&
        token->endLine >= token->startLine && token->endColumn > 0 &&
        token->endOffset >= token->startOffset &&
        (token->endLine != token->startLine || token->endColumn >= token->startColumn)) {
        range.known = 1;
        range.startOffset = token->startOffset;
        range.endOffset = token->endOffset;
        range.startLine = token->startLine;
        range.startColumn = token->startColumn;
        range.endLine = token->endLine;
        range.endColumn = token->endColumn;
    }
    return range;
}

void xl6AstRangeInclude(XL6_AstRange* range, const XL6_AstRange* part)
{
    if (!range || !part || !part->known) return;
    if (!range->known) { *range = *part; return; }
    if (part->startOffset < range->startOffset) {
        range->startOffset = part->startOffset;
        range->startLine = part->startLine;
        range->startColumn = part->startColumn;
    }
    if (part->endOffset > range->endOffset) {
        range->endOffset = part->endOffset;
        range->endLine = part->endLine;
        range->endColumn = part->endColumn;
    }
}

XL6_AstNode* xl6AstNew(XL6_AstKind kind, const XL6_Token* token)
{
    XL6_AstNode* node;

    node = (XL6_AstNode*)xrtCalloc(1, sizeof(*node));
    if ( node == NULL ) {
        return NULL;
    }
    node->kind = kind;
    node->tokenRange = xl6AstRangeFromToken(token);
    node->range = node->tokenRange;
    if ( token != NULL ) {
        node->line = token->startLine;
        node->column = token->startColumn;
        if ( token->text != NULL && token->len > 0 ) {
    node->text = xrtStrDupN(token->text, token->len);
        }
    }
    return node;
}

XL6_AstNode* xl6AstNewText(XL6_AstKind kind, const char* text, size_t len, const XL6_Token* token)
{
    XL6_AstNode* node;

    node = xl6AstNew(kind, token);
    if ( node == NULL ) {
        return NULL;
    }
    xrtFree(node->text);
    node->text = xrtStrDupN(text != NULL ? text : "", len);
    return node;
}

int xl6AstSetLiteralData(XL6_AstNode* node, const void* data, size_t size)
{
    unsigned char* copy;

    if ( node == NULL || (data == NULL && size != 0) || size == SIZE_MAX ) {
        return 0;
    }
    copy = (unsigned char*)xrtMalloc(size + 1);
    if ( copy == NULL ) {
        return 0;
    }
    if ( size != 0 ) {
        memcpy(copy, data, size);
    }
    copy[size] = 0;
    xrtFree(node->literalData);
    node->literalData = copy;
    node->literalSize = size;
    node->literalDecoded = 1;
    return 1;
}

XL6_AstNode* xl6AstNewBinary(const XL6_Token* op, XL6_AstNode* left, XL6_AstNode* right)
{
    XL6_AstNode* node;

    node = xl6AstNew(XL6_AST_BINARY, op);
    xl6AstAddChild(node, left);
    xl6AstAddChild(node, right);
    return node;
}

XL6_AstNode* xl6AstNewUnary(const XL6_Token* op, XL6_AstNode* expr)
{
    XL6_AstNode* node;

    node = xl6AstNew(XL6_AST_UNARY, op);
    xl6AstAddChild(node, expr);
    return node;
}

XL6_AstNode* xl6AstNewCall(XL6_AstNode* callee, XL6_AstNode* args, const XL6_Token* token)
{
    XL6_AstNode* node;

    node = xl6AstNew(XL6_AST_CALL, token);
    xl6AstAddChild(node, callee);
    xl6AstAddChild(node, args);
    return node;
}

XL6_AstNode* xl6AstNewGenericType(const XL6_Token* name, XL6_AstNode* args)
{
    XL6_AstNode* node;

    node = xl6AstNew(XL6_AST_TYPE, name);
    xl6AstAddChild(node, args);
    return node;
}

void xl6AstSetDoc(XL6_AstNode* node, const XL6_Token* token)
{
    if ( node == NULL || token == NULL ) {
        return;
    }
    xrtFree(node->doc);
    node->doc = xrtStrDupN(token->text != NULL ? token->text : "", token->len);
}

void xl6AstAddChild(XL6_AstNode* parent, XL6_AstNode* child)
{
    XL6_AstNode** newChildren;
    size_t newCapacity;

    if ( (parent == NULL) || (child == NULL) ) {
        return;
    }
    if ( parent->childCount == parent->childCapacity ) {
        newCapacity = (parent->childCapacity == 0) ? 4 : parent->childCapacity * 2;
        newChildren = (XL6_AstNode**)xrtRealloc(parent->children, newCapacity * sizeof(XL6_AstNode*));
        if ( newChildren == NULL ) {
            return;
        }
        parent->children = newChildren;
        parent->childCapacity = newCapacity;
    }
    parent->children[parent->childCount++] = child;
}

void xl6AstMoveChildren(XL6_AstNode* dst, XL6_AstNode* src)
{
    size_t i;

    if ( (dst == NULL) || (src == NULL) ) {
        return;
    }
    for ( i = 0; i < src->childCount; ++i ) {
        xl6AstAddChild(dst, src->children[i]);
        src->children[i] = NULL;
    }
    src->childCount = 0;
}

int xl6AstBindSourceNamespace(XL6_AstNode* root, const char* ns)
{
    if (!root || !root->source || !ns || !ns[0]) return 0;
    if (root->source->importNamespace)
        return strcmp(root->source->importNamespace, ns) == 0;
    root->source->importNamespace = xrtStrDupN(ns, strlen(ns));
    return root->source->importNamespace != NULL;
}

static void xl6AstReleaseSource(XL6_AstSource* source)
{
    if (source && --source->references == 0) {
        xrtFree(source->path);
        xrtFree(source->importNamespace);
        xrtFree(source);
    }
}

void xl6AstCopySource(XL6_AstNode* dst, const XL6_AstNode* src)
{
    XL6_AstSource* source = src ? src->source : NULL;
    if (!dst) return;
    if (src) {
        dst->range = src->range;
        dst->tokenRange = src->tokenRange;
    } else {
        memset(&dst->range, 0, sizeof(dst->range));
        memset(&dst->tokenRange, 0, sizeof(dst->tokenRange));
    }
    if (dst->source == source) return;
    if (source) source->references++;
    xl6AstReleaseSource(dst->source);
    dst->source = source;
}

const char* xl6AstSourcePath(const XL6_AstNode* node)
{
    return node && node->source ? node->source->path : NULL;
}

static void xl6AstAttachSourceTree(XL6_AstNode* node, XL6_AstSource* source)
{
    size_t i;
    if (!node) return;
    source->references++;
    xl6AstReleaseSource(node->source);
    node->source = source;
    for (i = 0; i < node->childCount; ++i) xl6AstAttachSourceTree(node->children[i], source);
    xl6AstAttachSourceTree(node->inferredType, source);
}

int xl6AstSetSourceTree(XL6_AstNode* node, const char* path)
{
    XL6_AstSource* source;
    if (!node || !path || !*path) return 1;
    source = (XL6_AstSource*)xrtCalloc(1, sizeof(*source));
    if (!source) return 0;
    source->path = xrtStrDupN(path, strlen(path));
    if (!source->path) { xrtFree(source); return 0; }
    source->references = 1;
    xl6AstAttachSourceTree(node, source);
    xl6AstReleaseSource(source);
    return 1;
}

void xl6AstFree(XL6_AstNode* node)
{
    size_t i;

    if ( node == NULL ) {
        return;
    }
    for ( i = 0; i < node->childCount; ++i ) {
        xl6AstFree(node->children[i]);
    }
    xrtFree(node->children);
    xl6AstFree(node->inferredType);
    xl6AstFree(node->semanticDeclaredType);
    xrtFree(node->compiledPackageLink);
    xrtFree(node->text);
    xrtFree(node->diagnosticName);
    xrtFree(node->literalData);
    xrtFree(node->doc);
    xl6AstReleaseSource(node->source);
    xrtFree(node);
}
