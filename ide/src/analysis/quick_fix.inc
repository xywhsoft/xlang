/* Private to the resident syntax session. A cache entry owns no source text
 * or parser objects and is carried forward only with the same parse. */
#include "src/lexer/xl6_lexer_api.h"
#include "src/parser/xl6_parser_api.h"

#define QUICK_FIX_BYTES (512u * 1024u)

typedef struct quick_candidate {
    const char* title;
    size_t start, end, triggerStart, triggerEnd;
    char replacement[12];
} quick_candidate;
typedef struct quick_fix_cache {
    int scanned;
    quick_candidate candidate;
    xls_quick_fix fix;
} quick_fix_cache;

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
    *fix = (quick_candidate){.title=title,.start=start,.end=end,.triggerStart=start,.triggerEnd=end};
    snprintf(fix->replacement,sizeof(fix->replacement),"%s%s%s",left,word,right);
}

static const char* quickLineBreak(const char* source, size_t size)
{
    while (size && source[size-1] != '\r' && source[size-1] != '\n') --size;
    if (size && source[size-1] == '\r') return "\r";
    return size > 1 && source[size-2] == '\r' ? "\r\n" : "\n";
}

static void quickAppend(quick_candidate* fix, const char* source, size_t size,
                        const char* title, const char* suffix, size_t triggerStart, size_t triggerEnd)
{
    *fix = (quick_candidate){.title=title,.start=size,.end=size,.triggerStart=triggerStart,.triggerEnd=triggerEnd};
    const char* separator = size && source[size-1] != '\r' && source[size-1] != '\n' ?
                            quickLineBreak(source,size) : "";
    snprintf(fix->replacement,sizeof(fix->replacement),"%s%s",separator,suffix);
}

static int quickFindCandidate(const xls_text* text, const xls_syntax_diagnostic* diagnostic,
                              int (*cancelled)(void*), void* user, quick_candidate* fix)
{
    const char* source = xlsTextData(text);
    const size_t size = xlsTextSize(text);
    XL6_Lexer lexer = {0};
    if (!xl6LexerOpen(&lexer,source)) {
        xl6LexerClose(&lexer);
        return 0;
    }
    const size_t prefix = size-lexer.extra.sourceSize;
    XL6_Token previous = {0};
    while (!cancelled || !cancelled(user)) {
        XL6_Token token = xl6LexerNext(&lexer);
        size_t start = prefix + token.startOffset, end = prefix + token.endOffset;
        int atDiagnostic = token.startLine == diagnostic->line && token.startColumn == diagnostic->column;
        if ((atDiagnostic || (previous.startLine == diagnostic->line && previous.startColumn == diagnostic->column)) &&
            (token.kind == XL6_TK_BIT_AND || token.kind == XL6_TK_BIT_OR) &&
            token.kind == previous.kind && token.startOffset == previous.endOffset &&
            previous.endOffset == previous.startOffset+1 && end == start+1 && end <= size) {
            start = prefix+previous.startOffset;
            if (token.kind == XL6_TK_BIT_AND)
                quickWord(fix,source,size,"Use 'and' for '&&'","and",start,end);
            else quickWord(fix,source,size,"Use 'or' for '||'","or",start,end);
            break;
        }
        if (token.kind == XL6_TK_ERROR) {
            if (atDiagnostic && end==size && lexer.extra.commentDepth==1)
                quickAppend(fix,source,size,"Close block comment","*/",start,end);
            break;
        }
        if (token.kind == XL6_TK_EOF) {
            if (atDiagnostic)
                quickAppend(fix,source,size,"Insert missing 'end'","end",start,end);
            break;
        }
        previous = token;
    }
    xl6LexerClose(&lexer);
    return !cancelled || !cancelled(user);
}

static int quickFix(const xls_syntax* syntax, quick_fix_cache* cache, xls_quick_fix_stats* stats,
    size_t left, size_t right, int (*cancelled)(void*), void* user, xls_quick_fix* result)
{
    const xls_text* text = xlsSyntaxText(syntax);
    size_t size = xlsTextSize(text);
    xls_position first,last;
    if (left>right || !xlsTextPosition(text,left,&first) || !xlsTextPosition(text,right,&last) ||
        (cancelled && cancelled(user))) return 0;
    if (xlsSyntaxAccepted(syntax) || size>QUICK_FIX_BYTES) return 1;
    xls_syntax_diagnostic diagnostic;
    if (!xlsSyntaxDiagnostic(syntax,0,&diagnostic) || diagnostic.line<1) return 1;
    size_t line=(size_t)(diagnostic.line-1);
    if ((line<first.line && (right!=size || line+1!=first.line)) || line>last.line) return 1;
    if (!cache->scanned) {
        quick_candidate found={0};
        ++stats->scans;
        if (!quickFindCandidate(text,&diagnostic,cancelled,user,&found)) return 0;
        cache->candidate=found;
        cache->scanned=1;
    }
    const quick_candidate* candidate=&cache->candidate;
    if (!candidate->title ||
        (!quickIntersects(candidate->triggerStart,candidate->triggerEnd,left,right) &&
         !quickIntersects(candidate->start,candidate->end,left,right))) return 1;
    if (cache->fix.title) {
        *result=cache->fix;
        ++stats->hits;
        return 1;
    }

    const char* source = xlsTextData(text);
    size_t replacement=strlen(candidate->replacement),tail=size-candidate->end;
    char* trial=xrtMalloc(candidate->start+replacement+tail+1);
    if (!trial) return 0;
    memcpy(trial,source,candidate->start);
    memcpy(trial+candidate->start,candidate->replacement,replacement);
    memcpy(trial+candidate->start+replacement,source+candidate->end,tail+1);
    XL6_ParseResult proof;
    xl6ParseResultInit(&proof);
    ++stats->proofs;
    int accepted=xl6ParseSource(trial,xlsSyntaxPath(syntax),&proof);
    xl6ParseResultFree(&proof);
    xrtFree(trial);
    if (cancelled && cancelled(user)) return 0;
    /* A rejected parse can include a transient resource failure. */
    if (!accepted) return 1;
    if (!xlsTextPosition(text,candidate->start,&result->start) ||
        !xlsTextPosition(text,candidate->end,&result->end)) return 0;
    result->title=candidate->title;
    memcpy(result->replacement,candidate->replacement,replacement+1);
    cache->fix=*result;
    return 1;
}
