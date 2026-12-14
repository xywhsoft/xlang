/* Included after the original token finalizer,within the shared parser TU. */
#include "analysis/signature_internal.h"
#include "analysis/frontend_completion_path.h"
#include "analysis/frontend_cancel.h"
static _Thread_local xls_signature_scope* xlsActiveSignature;
void xlsSignatureScopeBegin(xls_signature_scope* scope,xls_signature_data* data,int (*cancelled)(void*),void* user)
{
    *scope=(xls_signature_scope){.previous=xlsActiveSignature,.data=data,.cancelled=cancelled,.cancelUser=user};xlsActiveSignature=scope;
}
void xlsSignatureScopeEnd(xls_signature_scope* scope)
{if(scope && xlsActiveSignature==scope)xlsActiveSignature=scope->previous;}
xls_signature_scope* xlsSignatureScopeCurrent(const XL6_CompletionQuery* query)
{return xlsActiveSignature && query && xlsActiveSignature->query==query && xlsActiveSignature->data->hasSite ? xlsActiveSignature : NULL;}
int xlsSignatureScopeCancelled(xls_signature_scope* scope)
{if(!scope)return 0;if(!scope->cancelObserved && scope->cancelled && scope->cancelled(scope->cancelUser))scope->cancelObserved=1;return scope->cancelObserved;}
static int xlsSignatureToken(XL6_ParseTokenStream* stream,XL6_Token token,XL6_CompletionQuery* query)
{
    if(xl6ParseTokenStreamAppend(stream,&token))return 1;
    query->error="cannot allocate signature projection tokens";return 0;
}
static XL6_Token xlsSignatureSynthetic(XL6_Lexer* lexer,XL6_TokenKind kind,const char* spelling)
{
    XL6_Token token={.kind=kind,.text=spelling,.len=strlen(spelling),.startOffset=lexer->extra.offset,.endOffset=lexer->extra.offset,
        .startLine=lexer->extra.line,.endLine=lexer->extra.line,.startColumn=lexer->extra.column,.endColumn=lexer->extra.column};return token;
}
/* Flex token text can point into the scanner buffer. Preserve only verified
 * slices of the immutable, BOM-stripped input across a scanner restart. */
static int xlsKeepSourceToken(XL6_Token* token,const char* source,size_t size)
{
    if(!token->len)return 1;
    if(!token->text || token->endOffset<token->startOffset || token->endOffset>size ||
       token->len!=token->endOffset-token->startOffset || memcmp(token->text,source+token->startOffset,token->len))return 0;
    token->text=source+token->startOffset;
    return 1;
}

/* A trailing comparison or shift before a grouped expression isn't a
 * call. For explicit ::<...> use the parser's own virtual >> matcher. */
static int xlsCompletionCallee(const XL6_ParseTokenStream* stream,size_t first,size_t* name)
{
    if(!first)return 0;
    XL6_TokenKind kind=stream->tokens[first-1].kind;
    if(kind==XL6_TK_GT || kind==XL6_TK_SHR){
        size_t at=first,angles=0;
        do{
            if(at<=2 || first-at==512)return 0;
            kind=stream->tokens[--at].kind;
            if(kind==XL6_TK_GT)++angles;
            else if(kind==XL6_TK_SHR)angles+=2;
            else if(kind==XL6_TK_LT)--angles;
        }while(angles);
        if(stream->tokens[at-1].kind!=XL6_TK_SCOPE)return 0;
        XL6_ParseTokenStream window={.tokens=stream->tokens+at,.count=first-at};
        XL6_VTokenPos args={1,0},close;
        if(!xl6ParserVMatchTypeList(&window,args,&close) || xl6ParserVKindAt(&window,close)!=XL6_TK_GT)return 0;
        XL6_VTokenPos next=xl6ParserVNext(&window,close);
        if(next.secondGt || next.index!=window.count)return 0;
        first=at-1;
        kind=stream->tokens[first-1].kind;
    }
    if(!xlsCursorIdentifier(kind,first>=2 ? stream->tokens[first-2].kind : XL6_TK_EOF) && kind!=XL6_TK_RPAREN && kind!=XL6_TK_RBRACKET)return 0;
    if(name)*name=first-1;
    return first<2 || (stream->tokens[first-2].kind!=XL6_KW_FUNC && stream->tokens[first-2].kind!=XL6_KW_GET &&
                       stream->tokens[first-2].kind!=XL6_KW_LET);
}

/* A gap may contain nested comments, a line comment or CRLF. Let the
 * compiler scanner prove that an identifier written at the caret would
 * actually be a token and obtain its exact source coordinates. */
static int xlsCompletionGapPosition(const XL6_Token* left,const char* source,size_t offset,XL6_Token* marker)
{
    int line=left->endLine,column=left->endColumn;
    size_t gap=offset-left->endOffset;
    if(gap){
        XL6_Lexer probe={0};
        char* text=xrtMalloc(gap+2);
        if(!text)return 0;
        memcpy(text,source+left->endOffset,gap);text[gap]='_';text[gap+1]=0;
        int found=0;
        if(xl6LexerOpen(&probe,text)){
            probe.extra.line=line;probe.extra.column=column;probe.extra.parenDepth=1;
            XL6_Token token=xl6LexerNext(&probe);
            found=token.kind==XL6_TK_IDENT && token.startOffset==gap;
            line=token.startLine;column=token.startColumn;
        }
        xl6LexerClose(&probe);xrtFree(text);
        if(!found)return 0;
    }
    *marker=(XL6_Token){.kind=XL6_TK_IDENT,.text=source+offset,.startOffset=offset,.endOffset=offset,
        .startLine=line,.endLine=line,.startColumn=column,.endColumn=column};
    return 1;
}

/* A keyword must remain a separate token after the edit. Let the normal
 * parser check the enclosing statement and the actual expression grammar. */
static int xlsCompletionControlValue(XL6_TokenKind kind)
{
    return kind==XL6_KW_IF || kind==XL6_KW_ELSEIF || kind==XL6_KW_WHILE ||
           kind==XL6_KW_IN || kind==XL6_KW_MATCH;
}
static int xlsCompletionExpectsValue(const XL6_Token* left,size_t offset)
{
    if(xlsCompletionControlValue(left->kind))return left->endOffset<offset;
    switch(left->kind){
    case XL6_KW_RETURN: case XL6_KW_THROW: case XL6_KW_YIELD: case XL6_KW_ASSERT:
    case XL6_KW_AND: case XL6_KW_OR: case XL6_KW_NOT:
        return left->endOffset<offset;
    case XL6_TK_ASSIGN: case XL6_TK_PLUS_ASSIGN: case XL6_TK_MINUS_ASSIGN:
    case XL6_TK_STAR_ASSIGN: case XL6_TK_SLASH_ASSIGN: case XL6_TK_PERCENT_ASSIGN:
    case XL6_TK_POW_ASSIGN: case XL6_TK_BIT_AND_ASSIGN: case XL6_TK_BIT_OR_ASSIGN:
    case XL6_TK_BIT_XOR_ASSIGN: case XL6_TK_NULL_ASSIGN:
    case XL6_TK_PLUS: case XL6_TK_MINUS: case XL6_TK_STAR: case XL6_TK_SLASH:
    case XL6_TK_PERCENT: case XL6_TK_POW: case XL6_TK_EQ: case XL6_TK_NE:
    case XL6_TK_LT: case XL6_TK_LE: case XL6_TK_GT: case XL6_TK_GE: case XL6_TK_APPROX:
    case XL6_TK_NULL_COALESCE: case XL6_TK_BANG: case XL6_TK_BIT_NOT:
    case XL6_TK_BIT_AND: case XL6_TK_BIT_OR: case XL6_TK_BIT_XOR:
    case XL6_TK_SHL: case XL6_TK_SHR:
        return 1;
    default:return 0;
    }
}

/* The caret may have moved back to the name of a still-open call or
 * subscript. Only close a suffix attached directly to that name. A later
 * expression or an unfinished nested call has its own recovery boundary. */
static int xlsCompletionOpenSuffix(const XL6_ParseTokenStream* stream,size_t cursor,size_t open)
{
    if(cursor>=open)return 0;
    const XL6_Token* token=stream->tokens+cursor;
    const XL6_Token* group=stream->tokens+open;
    if(group->startLine!=token->endLine)return 0;
    int dot=token->kind==XL6_TK_DOT || token->kind==XL6_TK_SAFE_DOT;
    if(group->kind!=XL6_TK_LPAREN && group->kind!=XL6_TK_LBRACKET &&
       group->kind!=XL6_TK_SAFE_LBRACKET)return 0;
    if(dot && open==cursor+1)return 1;
    if(dot)++cursor;
    if(!xlsCursorIdentifier(stream->tokens[cursor].kind,cursor ? stream->tokens[cursor-1].kind : XL6_TK_EOF))return 0;
    if(group->kind!=XL6_TK_LPAREN)return open==cursor+1;
    size_t name;
    return xlsCompletionCallee(stream,open,&name) && name==cursor;
}
static XL6_TokenKind xlsCompletionCloseKind(XL6_TokenKind open)
{
    return open==XL6_TK_LPAREN ? XL6_TK_RPAREN : open==XL6_TK_LBRACE ? XL6_TK_RBRACE : XL6_TK_RBRACKET;
}

/* The normal marker pass consumes a zero-width identifier. Prefer existing
 * identifiers including their suffix. A blank argument needs a verified
 * callee. A missing operand needs an expression introducer and a boundary. */
static int xlsCompleteExpression(XL6_Lexer* lexer,XL6_ParseTokenStream* stream,XL6_DiagList* diags,XL6_CompletionQuery* query)
{
    const char* source=lexer->extra.sourceText;
    size_t size=lexer->extra.sourceSize,open[256],depth=0,cursor=SIZE_MAX,split=0,keep=0;
    size_t missing=(size_t)lexer->extra.parenDepth+lexer->extra.bracketDepth+lexer->extra.braceDepth;
    if(!source || !query->offset || query->offset>size || missing>sizeof(open)/sizeof(open[0]))return 1;
    /* Balanced identifier and member queries need no delimiter walk. */
    if(!missing && !strchr("([{,:; \t\r\n\f\v/=+-*%<>?&|^!~",source[query->offset-1]))return 1;
    for(size_t i=0;i<stream->count;++i){
        if(!(i%1024) && xlsFrontendCancelPoll()){query->error="completion scan cancelled";return 0;}
        const XL6_Token* token=&stream->tokens[i];
        if(cursor==SIZE_MAX){
            if((xlsCursorIdentifier(token->kind,i ? stream->tokens[i-1].kind : XL6_TK_EOF) && token->startOffset<=query->offset && query->offset<=token->endOffset) ||
               ((token->kind==XL6_TK_DOT || token->kind==XL6_TK_SAFE_DOT) && token->endOffset==query->offset))
                cursor=i;
            else if(i && (token->kind==XL6_TK_EOF || token->startOffset>=query->offset) &&
                    stream->tokens[i-1].endOffset<=query->offset){
                const XL6_Token* left=&stream->tokens[i-1];
                XL6_TokenKind group=depth ? stream->tokens[open[depth-1]].kind : XL6_TK_EOF;
                int argument=group==XL6_TK_LPAREN && (left->kind==XL6_TK_LPAREN || left->kind==XL6_TK_COMMA) &&
                    xlsCompletionCallee(stream,open[depth-1],NULL);
                /* Index lists, collection literals and key/value pairs share
                 * their opening tokens. Let the parser validate the shape. */
                int collection=group==XL6_TK_LBRACKET || group==XL6_TK_SAFE_LBRACKET || group==XL6_TK_LBRACE;
                int element=collection && (left->kind==group || left->kind==XL6_TK_COMMA || left->kind==XL6_TK_COLON);
                /* Only complete a grouped control expression at its own
                 * empty pair. Do not reinterpret an arbitrary () as a call. */
                int condition=i>=2 && left->kind==XL6_TK_LPAREN && token->kind==XL6_TK_RPAREN &&
                    xlsCompletionControlValue(stream->tokens[i-2].kind);
                /* For an empty statement require real separators on both
                 * sides. Do not borrow an operand from the preceding line.
                 * The ordinary parser must accept the marker as a statement. */
                int statement=0;
                if(!depth && !missing && left->kind==XL6_TK_SEP && token->kind==XL6_TK_SEP){
                    size_t prior=i-1;
                    while(prior && stream->tokens[prior-1].kind==XL6_TK_SEP){
                        if(!(prior%1024) && xlsFrontendCancelPoll()){query->error="completion scan cancelled";return 0;}
                        --prior;
                    }
                    statement=prior && !xlsCompletionExpectsValue(&stream->tokens[prior-1],query->offset);
                }
                if(!statement && !condition && !argument && !element && !xlsCompletionExpectsValue(left,query->offset))return 1;
                XL6_Token marker;
                if(!xlsCompletionGapPosition(left,source,query->offset,&marker))return 1;
                /* A value inserted directly against "then" would absorb
                 * the keyword. Require a real gap on the right as well. */
                int boundary=token->kind==XL6_TK_SEP || token->kind==XL6_TK_EOF ||
                    (token->kind==XL6_KW_THEN && query->offset<token->startOffset);
                int delimiter=token->kind==XL6_TK_RPAREN || token->kind==XL6_TK_COMMA ||
                    ((collection || missing) && (token->kind==XL6_TK_RBRACKET || token->kind==XL6_TK_RBRACE)) ||
                    (collection && token->kind==XL6_TK_COLON);
                int endOfValue=(!depth && boundary) || (missing && (boundary || token->startLine>marker.endLine));
                if(!delimiter && !endOfValue)return 1;
                size_t tail=stream->count-i;
                if(!xl6ParseTokenStreamAppend(stream,&marker)){
                    query->error="cannot allocate completion expression token";return 0;
                }
                memmove(stream->tokens+i+1,stream->tokens+i,tail*sizeof(*stream->tokens));
                memmove(stream->parserKinds+i+1,stream->parserKinds+i,tail*sizeof(*stream->parserKinds));
                stream->tokens[i]=marker;stream->parserKinds[i]=XL6PG_IDENT;
                if(!missing)return 1;
                cursor=i;
                continue;
            }
        }else if(!split && depth==missing && (token->kind==XL6_TK_SEP || token->kind==XL6_TK_EOF ||
                                              token->startLine>stream->tokens[i-1].endLine)){
            /* Let real delimiters on following lines close nested arguments. */
            split=i;
        }
        if(token->kind==XL6_TK_LPAREN || token->kind==XL6_TK_LBRACKET || token->kind==XL6_TK_SAFE_LBRACKET || token->kind==XL6_TK_LBRACE){
            if(depth==sizeof(open)/sizeof(open[0]))return 1;
            open[depth++]=i;
        }else if(token->kind==XL6_TK_RPAREN || token->kind==XL6_TK_RBRACKET || token->kind==XL6_TK_RBRACE){
            if(!depth)return 1;
            if(token->kind!=xlsCompletionCloseKind(stream->tokens[open[depth-1]].kind)){
                /* The editor may already have paired the outer call, as
                 * in use(items[|). Keep its real close and rescan from it. */
                if(!missing || missing>=depth || cursor==SIZE_MAX ||
                   token->kind!=xlsCompletionCloseKind(stream->tokens[open[depth-missing-1]].kind))return 1;
                keep=depth-missing;split=i;break;
            }
            --depth;
        }
    }
    /* A real close on a later line or an unmatched open in a later
     * statement must not be attributed to this cursor. */
    if(!split || !missing || depth!=missing+keep || cursor==SIZE_MAX)return 1;
    int suffix=open[depth-1]>=cursor;
    if(suffix && !xlsCompletionOpenSuffix(stream,cursor,open[depth-1]))return 1;
    if((!suffix || depth-1!=keep) && stream->tokens[open[keep]].kind==XL6_TK_LPAREN &&
       !xlsCompletionCallee(stream,open[keep],NULL))return 1;
    /* Only supply the exact unmatched kinds reported by the scanner.
     * Preserve the surviving outer nesting across the scanner restart. */
    int paren=0,bracket=0,brace=0;
    for(size_t i=depth;i>0;){
        --i;
        XL6_TokenKind kind=stream->tokens[open[i]].kind;
        if(kind==XL6_TK_LPAREN)++paren;
        else if(kind==XL6_TK_LBRACE)++brace;
        else ++bracket;
        if(i==keep){
            if(paren!=lexer->extra.parenDepth || bracket!=lexer->extra.bracketDepth || brace!=lexer->extra.braceDepth)return 1;
            paren=bracket=brace=0;
        }
    }
    size_t end=stream->tokens[split-1].endOffset;
    if(end<query->offset || end>size)return 1;
    for(size_t i=0;i<split;++i)if(!xlsKeepSourceToken(&stream->tokens[i],source,size)){
        query->error="completion token is not an original source slice";return 0;
    }
    /* Restore suppressed statement separators with the shared scanner.
     * Restart before trailing comments so their delimiters stay opaque. */
    if(!xlsFrontendLexerResume(lexer,source,end,paren,bracket,brace)){
        query->error="cannot resume completion source scanner";return 0;
    }
    stream->count=split;
    for(size_t i=depth;i>keep;--i){
        XL6_TokenKind kind=xlsCompletionCloseKind(stream->tokens[open[i-1]].kind);
        XL6_Token close=xlsSignatureSynthetic(lexer,kind,kind==XL6_TK_RPAREN ? ")" : kind==XL6_TK_RBRACE ? "}" : "]");
        if(!xl6ParseTokenStreamAppend(stream,&close)){
            query->error="cannot allocate completion projection tokens";return 0;
        }
    }
    return xlsParserReadRawTokens(lexer,stream,diags);
}
static int xlsSignatureOpener(const XL6_Token* token,const xls_call_site* site)
{
    return token->endOffset==site->argumentsStart &&
        (token->kind==XL6_TK_LPAREN || token->kind==XL6_TK_LBRACKET || token->kind==XL6_TK_SAFE_LBRACKET);
}
static int xlsSignatureReadTokens(XL6_Lexer* lexer,XL6_ParseTokenStream* stream,XL6_DiagList* diags,const char* raw,XL6_CompletionQuery* query)
{
    xls_signature_scope* scope=xlsSignatureScopeCurrent(query);
    if(!scope){
        if(!xlsParserReadRawTokens(lexer,stream,diags))return 0;
        if(query && !xlsCompleteExpression(lexer,stream,diags,query))return 0;
        return xlsParserFinishTokens(stream,diags);
    }
    xls_signature_data* data=scope->data;const char* source=raw;size_t size=strlen(raw);
    if(size>=3 && !memcmp(source,"\xef\xbb\xbf",3)){source+=3;size-=3;}
    const xls_call_site* site=&data->site;
    if(size!=data->size || memcmp(source,data->source,size) || !xlsCompletionPathEqual(data->path,query->path) || query->offset!=data->offset ||
       !site->argumentsStart || site->argumentsStart>size || (source[site->argumentsStart-1]!='(' && source[site->argumentsStart-1]!='[') || site->argumentStart<site->argumentsStart || site->argumentStart>data->offset){query->error="signature projection does not match the original source";return 0;}
    int indexed=source[site->argumentsStart-1]=='[';
    XL6_TokenKind stack[256];size_t depth=0;int opened=0,projected=0;
    for(;;){
        if(xlsSignatureScopeCancelled(scope)){query->error="signature projection cancelled";return 0;}
        if(!projected && opened && lexer->extra.offset>=site->argumentStart){
            if(lexer->extra.offset!=site->argumentStart || !depth || stack[depth-1]!=(XL6_TokenKind)opened){query->error="signature argument boundary is not proven";return 0;}
            XL6_Token dummy=xlsSignatureSynthetic(lexer,XL6_TK_INT,"0");
            if(!xlsSignatureToken(stream,dummy,query))return 0;
            size_t end=site->argumentsEnd;
            if(site->closed){if(end>=size || source[end]!=(indexed ? ']' : ')')){query->error="signature closing delimiter is not proven";return 0;}}
            else{end=data->offset;while(end<size && source[end]!='\r' && source[end]!='\n')++end;}
            int paren=lexer->extra.parenDepth,bracket=lexer->extra.bracketDepth,brace=lexer->extra.braceDepth;
            if(!xlsFrontendLexerResume(lexer,source,end,paren,bracket,brace)){query->error="cannot resume signature source scanner";return 0;}
            if(!site->closed){
                while(depth){XL6_TokenKind kind=stack[--depth],close=kind==XL6_TK_LPAREN ? XL6_TK_RPAREN : kind==XL6_TK_LBRACE ? XL6_TK_RBRACE : XL6_TK_RBRACKET;
                    const char* spelling=close==XL6_TK_RPAREN ? ")" : close==XL6_TK_RBRACE ? "}" : "]";
                    if(!xlsSignatureToken(stream,xlsSignatureSynthetic(lexer,close,spelling),query))return 0;
                }
                lexer->extra.parenDepth=lexer->extra.bracketDepth=lexer->extra.braceDepth=0;
            }
            projected=data->projected=1;
        }
        XL6_Token token=xl6LexerNext(lexer);
        if(token.kind==XL6_TK_EOF){token.text=source+size;token.len=0;token.startOffset=token.endOffset=size;token.startLine=token.endLine=lexer->extra.line;token.startColumn=token.endColumn=lexer->extra.column;}
        if(!xlsKeepSourceToken(&token,source,size)){query->error="signature token is not an original source slice";return 0;}
        if(token.kind==XL6_TK_ERROR){query->error="signature prerequisites contain a lexical error";return 0;}
        if(token.kind==XL6_TK_LPAREN || token.kind==XL6_TK_LBRACKET || token.kind==XL6_TK_SAFE_LBRACKET || token.kind==XL6_TK_LBRACE){
            if(depth==256){query->error="signature projection nesting limit";return 0;}stack[depth++]=token.kind;
            if(xlsSignatureOpener(&token,site))opened=token.kind;
        }else if(token.kind==XL6_TK_RPAREN || token.kind==XL6_TK_RBRACKET || token.kind==XL6_TK_RBRACE){if(depth)--depth;}
        if(!xlsSignatureToken(stream,token,query))return 0;
        if(token.kind==XL6_TK_EOF)break;
    }
    if(!projected){query->error="signature call was not projected";return 0;}
    return xlsParserFinishTokens(stream,diags);
}
static int xlsSignatureCompletionToken(XL6_ParseTokenStream* stream,const char* source,XL6_CompletionQuery* query)
{
    xls_signature_scope* scope=xlsSignatureScopeCurrent(query);
    if(!scope)return xl6ParserCompletionToken(stream,source,query);
    for(size_t i=0;i<stream->count;++i){const XL6_Token* token=&stream->tokens[i];
        if(xlsSignatureOpener(token,&scope->data->site)){
            query->replacement=xl6AstRangeFromToken(token);
            /* Keep the one-byte cache key on '[' even for the '?[' token. */
            if(token->kind==XL6_TK_SAFE_LBRACKET){
                ++query->replacement.startOffset;
                ++query->replacement.startColumn;
            }
            query->prefix=xrtStrDup("");return query->replacement.known && query->prefix;
        }
    }
    query->error="signature call has no original source token";return 0;
}

/* When a new control header is typed just before an enclosing end/else,
 * the ordinary parser may consume that delimiter for the new block. Only
 * retry a rejected cursor parse, never an ordinary check or a signature.
 * Keep all real suffix tokens and the original marker coordinates. */
static size_t xlsOpenControlSplit(const XL6_ParseTokenStream* stream,const XL6_CompletionQuery* query)
{
    if(!query->replacement.known || !query->prefix || xlsSignatureScopeCurrent(query))return 0;
    const XL6_Token* tokens=stream->tokens;
    size_t start=0;
    for(size_t i=0;i<stream->count;++i){
        if(!(i%1024) && xlsFrontendCancelPoll())return 0;
        if(tokens[i].kind==XL6_TK_SEP){start=i+1;continue;}
        if(tokens[i].startOffset>query->offset)break;
        if(tokens[i].kind!=XL6_TK_IDENT || tokens[i].startOffset!=query->replacement.startOffset ||
           tokens[i].endOffset!=query->replacement.endOffset || tokens[i].len!=sizeof(XL6_COMPLETION_MARKER)-1 ||
           memcmp(tokens[i].text,XL6_COMPLETION_MARKER,tokens[i].len))continue;
        XL6_TokenKind kind=tokens[start].kind;
        if(start==i || (kind!=XL6_KW_IF && kind!=XL6_KW_WHILE && kind!=XL6_KW_FOR))return 0;
        if(kind==XL6_KW_FOR){
            size_t in=start+1;
            while(in<i && tokens[in].kind!=XL6_KW_IN)++in;
            if(in==i)return 0;
        }
        size_t after=i+1;
        while(after<stream->count && tokens[after].kind==XL6_TK_RPAREN)++after;
        if(kind==XL6_KW_IF && after<stream->count && tokens[after].kind==XL6_KW_THEN)++after;
        if(after>=stream->count || tokens[after].kind!=XL6_TK_SEP)return 0;
        do{++after;}while(after<stream->count && stream->tokens[after].kind==XL6_TK_SEP);
        if(after>=stream->count)return 0;
        XL6_TokenKind next=tokens[after].kind;
        return next==XL6_KW_END || next==XL6_KW_ELSE || next==XL6_KW_ELSEIF || next==XL6_TK_EOF ? after : 0;
    }
    return 0;
}

static int xlsRecoverOpenControl(const XL6_ParseTokenStream* stream,XL6_CompletionQuery* query,XL6_ParseContext* original)
{
    if(original->root || !original->hadError || !original->diags)return 0;
    size_t split=xlsOpenControlSplit(stream,query);
    if(!split)return 0;
    void* parser=xl6ParseAlloc(malloc);
    if(!parser)return 0;
    XL6_DiagList diagnostics;
    xl6DiagInit(&diagnostics);
    diagnostics.defaultFile=original->diags->defaultFile;
    XL6_ParseContext retry={0};retry.diags=&diagnostics;
    int finished=0;
    for(size_t i=0;i<stream->count && !retry.hadError;++i){
        if(!(i%256) && xlsFrontendCancelPoll())break;
        XL6_Token token=stream->tokens[i];
        if(i==split){
            XL6_Token close=token;
            close.endOffset=close.startOffset;close.endLine=close.startLine;close.endColumn=close.startColumn;
            close.kind=XL6_KW_END;close.text="end";close.len=3;
            xl6Parse(parser,XL6PG_KW_END,close,&retry);
            if(retry.hadError)break;
            close.kind=XL6_TK_SEP;close.text="";close.len=0;
            xl6Parse(parser,XL6PG_SEP,close,&retry);
            if(retry.hadError)break;
        }
        if(token.kind==XL6_TK_EOF){xl6Parse(parser,0,token,&retry);finished=1;break;}
        xl6Parse(parser,stream->parserKinds[i],token,&retry);
    }
    xl6ParseFree(parser,free);
    int accepted=finished && !retry.hadError && !diagnostics.count && retry.root && !xlsFrontendCancelPoll();
    xl6DiagFree(&diagnostics);
    if(!accepted){xl6AstFree(retry.root);return 0;}
    const char* file=original->diags->defaultFile;
    xl6DiagFree(original->diags);xl6DiagInit(original->diags);original->diags->defaultFile=file;
    original->root=retry.root;original->hadError=0;
    return 1;
}
