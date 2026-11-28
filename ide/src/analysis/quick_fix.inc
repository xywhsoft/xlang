/* Runs only on the syntax worker, against its immutable parser result. */
#include "src/lexer/xl6_lexer_api.h"
#include "src/parser/xl6_parser_api.h"

#define QUICK_FIX_BYTES (512u * 1024u)

typedef struct quick_candidate {
    const char* title;
    size_t start, end;
    char replacement[12];
} quick_candidate;

static int quickIntersects(size_t start, size_t end, size_t left, size_t right)
{
    if (start == end) return left <= start && start <= right;
    if (left == right) return start <= left && left < end;
    return start < right && left < end;
}

static void quickWord(quick_candidate* fix, const char* source, size_t size,
                      const char* title, const char* word, size_t start, size_t end)
{
    const char* left = start && source[start-1] != ' ' && source[start-1] != '\t' ? " " : "";
    const char* right = end < size && source[end] != ' ' && source[end] != '\t' ? " " : "";
    *fix = (quick_candidate){.title=title,.start=start,.end=end};
    snprintf(fix->replacement,sizeof(fix->replacement),"%s%s%s",left,word,right);
}

static const char* quickLineBreak(const char* source, size_t size)
{
    while (size && source[size-1] != '\r' && source[size-1] != '\n') --size;
    if (size && source[size-1] == '\r') return "\r";
    return size > 1 && source[size-2] == '\r' ? "\r\n" : "\n";
}

static void quickAppend(quick_candidate* fix, const char* source, size_t size,
                        const char* title, const char* suffix)
{
    *fix = (quick_candidate){.title=title,.start=size,.end=size};
    const char* separator = size && source[size-1] != '\r' && source[size-1] != '\n' ?
                            quickLineBreak(source,size) : "";
    snprintf(fix->replacement,sizeof(fix->replacement),"%s%s",separator,suffix);
}

static quick_candidate quickFindCandidate(const xls_syntax* syntax, size_t left, size_t right, xcancel* cancel)
{
    quick_candidate fix = {0};
    xls_syntax_diagnostic diagnostic;
    const xls_text* text = xlsSyntaxText(syntax);
    const char* source = xlsTextData(text);
    const size_t size = xlsTextSize(text);
    xls_position first,last;
    if (xlsSyntaxAccepted(syntax) || size > QUICK_FIX_BYTES ||
        !xlsSyntaxDiagnostic(syntax,0,&diagnostic) || diagnostic.line<1 ||
        !xlsTextPosition(text,left,&first) || !xlsTextPosition(text,right,&last)) return fix;
    size_t diagnosticLine=(size_t)(diagnostic.line-1);
    if ((diagnosticLine<first.line && (right!=size || diagnosticLine+1!=first.line)) ||
        diagnosticLine>last.line) return fix;

    XL6_Lexer lexer;
    if (!xl6LexerOpen(&lexer,source)) {
        xl6LexerClose(&lexer);
        return fix;
    }
    const size_t prefix = size-lexer.extra.sourceSize;
    XL6_Token previous = {0};
    while (!cancelled(cancel)) {
        XL6_Token token = xl6LexerNext(&lexer);
        size_t start = prefix + token.startOffset, end = prefix + token.endOffset;
        int atDiagnostic = token.startLine == diagnostic.line && token.startColumn == diagnostic.column;
        if ((atDiagnostic || (previous.startLine == diagnostic.line && previous.startColumn == diagnostic.column)) &&
            (token.kind == XL6_TK_BIT_AND || token.kind == XL6_TK_BIT_OR) &&
            token.kind == previous.kind && token.startOffset == previous.endOffset &&
            previous.endOffset == previous.startOffset+1 && end == start+1 && end <= size) {
            start = prefix+previous.startOffset;
            if (quickIntersects(start,end,left,right)) {
                if (token.kind == XL6_TK_BIT_AND)
                    quickWord(&fix,source,size,"Use 'and' for '&&'","and",start,end);
                else quickWord(&fix,source,size,"Use 'or' for '||'","or",start,end);
            }
            break;
        }
        if (token.kind == XL6_TK_ERROR) {
            if (atDiagnostic && end==size && lexer.extra.commentDepth==1 &&
                (quickIntersects(start,end,left,right) || quickIntersects(size,size,left,right)))
                quickAppend(&fix,source,size,"Close block comment","*/");
            break;
        }
        if (token.kind == XL6_TK_EOF) {
            if (atDiagnostic &&
                (quickIntersects(start,end,left,right) || quickIntersects(size,size,left,right)))
                quickAppend(&fix,source,size,"Insert missing 'end'","end");
            break;
        }
        previous = token;
    }
    xl6LexerClose(&lexer);
    return fix;
}

static int quickFix(const xls_syntax* syntax, size_t left, size_t right, xcancel* cancel, xls_quick_fix* result)
{
    quick_candidate candidate = quickFindCandidate(syntax,left,right,cancel);
    if (!candidate.title || cancelled(cancel)) return 1;
    const xls_text* text = xlsSyntaxText(syntax);
    const char* source = xlsTextData(text);
    size_t size = xlsTextSize(text), replacement = strlen(candidate.replacement), tail = size-candidate.end;
    char* trial = xrtMalloc(candidate.start+replacement+tail+1);
    if (!trial) return 0;
    memcpy(trial,source,candidate.start);
    memcpy(trial+candidate.start,candidate.replacement,replacement);
    memcpy(trial+candidate.start+replacement,source+candidate.end,tail+1);
    XL6_ParseResult proof;
    int accepted = xl6ParseSource(trial,xlsSyntaxPath(syntax),&proof);
    xl6ParseResultFree(&proof);
    xrtFree(trial);
    if (!accepted || cancelled(cancel)) return 1;
    if (!xlsTextPosition(text,candidate.start,&result->start) ||
        !xlsTextPosition(text,candidate.end,&result->end)) return 0;
    result->title = candidate.title;
    memcpy(result->replacement,candidate.replacement,replacement+1);
    return 1;
}
