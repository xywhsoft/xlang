#include "analysis/formatting.h"
#include "analysis/frontend_internal.h"
#include "src/lexer/xl6_lexer_api.h"
#include <string.h>

#define FORMAT_MAX_LINES (2u * 1024u * 1024u)
#define FORMAT_MAX_EDITS 8192u
#define FORMAT_MAX_REPLACEMENT (512u * 1024u)

struct xls_formatting { xarray edits; size_t replacementBytes; };

typedef struct indentation {
    const xls_text* text;
    size_t lines, prefix;
    int* changes;
} indentation;

static int horizontal(char c) { return c == ' ' || c == '\t'; }
static int newline(char c) { return c == '\r' || c == '\n'; }

static int closedContainer(XL6_AstKind kind)
{
    switch (kind) {
    case XL6_AST_CLASS:
    case XL6_AST_PROTOCOL:
    case XL6_AST_ENUM:
    case XL6_AST_UNION:
    case XL6_AST_MATCH:
#ifdef XLS_NATIVE_AST_C_RECORD
    case XL6_AST_C_RECORD:
#endif
        return 1;
    default:
        return 0;
    }
}

static int collectIndent(const XL6_AstNode* node, const XL6_AstRange* range, void* user)
{
    indentation* indent = user;
    int block = node->kind == XL6_AST_BLOCK;
    if ((!block && !closedContainer(node->kind)) || !range->known || !node->childCount)
        return 1;

    size_t start = range->startOffset + indent->prefix;
    size_t end = range->endOffset + indent->prefix;
    /* The parser may widen a reused block node over its else/finally header.
     * Child ranges still identify the actual body, in the original unit's
     * coordinates. Translate by the same offset as the enclosing node. */
    const XL6_AstRange* firstRange = block ? &node->children[0]->range : &node->tokenRange;
    if (firstRange->known && firstRange->startOffset >= node->range.startOffset &&
        firstRange->startOffset <= node->range.endOffset)
        start += firstRange->startOffset - node->range.startOffset;
    if (block) {
        const XL6_AstRange* lastRange = &node->children[node->childCount-1]->range;
        if (lastRange->known && lastRange->endOffset >= node->range.startOffset &&
            lastRange->endOffset <= node->range.endOffset)
            end = range->startOffset + indent->prefix + lastRange->endOffset - node->range.startOffset;
    }
    xls_position first, last;
    if (start >= end || !xlsTextPosition(indent->text, start, &first) ||
        !xlsTextPosition(indent->text, end, &last))
        return 1;

    size_t from = first.line;
    size_t until = last.line + (last.character != 0);
    if (!block) {
        /* Containers with non-statement members or match cases own their
         * interior lines. Their closing keyword shares the header's level. */
        ++from;
        until = last.line;
    } else {
        /* A block may begin after an inline header or separator. Such a
         * block cannot set the indentation of code already on that line. */
        size_t lineStart;
        if (!xlsTextOffset(indent->text, (xls_position){from, 0}, &lineStart))
            return -1;
        if (from == 0) lineStart += indent->prefix;
        const char* source = xlsTextData(indent->text);
        while (lineStart < start && horizontal(source[lineStart])) ++lineStart;
        if (lineStart != start) ++from;
    }
    if (from < until && until <= indent->lines) {
        ++indent->changes[from];
        --indent->changes[until];
    }
    return 1;
}

static int pushEdit(xls_formatting* result, const xls_text* text, const xls_format_options* options,
                    size_t from, size_t until, const char* replacement, char fill, size_t length)
{
    if (options->hasRange && (from < options->start || until > options->end ||
        (from == until && from == options->end))) return 1;
    if (result->edits.Count >= FORMAT_MAX_EDITS || length > FORMAT_MAX_REPLACEMENT - result->replacementBytes)
        return 0;
    xls_text_edit edit = {.length = length, .hasRange = 1};
    if (!xlsTextPosition(text, from, &edit.start) || !xlsTextPosition(text, until, &edit.end))
        return 0;
    char* bytes = xrtMalloc(length + 1);
    if (!bytes) return 0;
    if (replacement) memcpy(bytes, replacement, length);
    else memset(bytes, fill, length);
    bytes[length] = '\0';
    edit.text = bytes;
    if (!xrtArrayPush(&result->edits, &edit)) {
        xrtFree(bytes);
        return 0;
    }
    result->replacementBytes += length;
    return 1;
}

static int leadingEdit(xls_formatting* result, const indentation* indent,
                       const xls_format_options* options, size_t tokenStart, size_t line, int depth)
{
    size_t start;
    if (!xlsTextOffset(indent->text, (xls_position){line, 0}, &start)) return 0;
    if (!line) start += indent->prefix;
    const char* source = xlsTextData(indent->text);
    size_t cursor = start;
    while (cursor < tokenStart && horizontal(source[cursor])) ++cursor;
    if (cursor != tokenStart) return 1;

    size_t width = (size_t)depth * (options->insertSpaces ? options->tabSize : 1);
    char space = options->insertSpaces ? ' ' : '\t';
    if (width == tokenStart - start) {
        while (start < tokenStart && source[start] == space) ++start;
        if (start == tokenStart) return 1;
        start = tokenStart - width;
    }
    return pushEdit(result, indent->text, options, start, tokenStart, NULL, space, width);
}

static int finalEdits(xls_formatting* result, const indentation* indent,
                      const xls_format_options* options, size_t protectedEnd)
{
    if (options->hasRange) return 1;
    const char* source = xlsTextData(indent->text);
    size_t size = xlsTextSize(indent->text);
    if (size == indent->prefix) return 1;
    if (options->trimFinalNewlines && newline(source[size - 1])) {
        size_t first = size;
        while (first > indent->prefix && newline(source[first - 1])) --first;
        size_t keep = first + (source[first] == '\r' && source[first + 1] == '\n' ? 2 : 1);
        if (keep < size && keep >= protectedEnd)
            return pushEdit(result, indent->text, options, keep, size, NULL, ' ', 0);
    }
    if (!options->insertFinalNewline || newline(source[size - 1])) return 1;
    /* Reuse the first line separator, including CR-only source, when one
     * exists. Appending at EOF never modifies a literal or comment body. */
    size_t first = indent->prefix;
    while (first < size && !newline(source[first])) ++first;
    if (first == size) return pushEdit(result, indent->text, options, size, size, "\n", 0, 1);
    size_t width = source[first] == '\r' && source[first + 1] == '\n' ? 2 : 1;
    return pushEdit(result, indent->text, options, size, size, source + first, 0, width);
}

static int collectEdits(xls_formatting* result, const indentation* indent, const xls_format_options* options,
                        int (*cancelled)(void*), void* user)
{
    const char* source = xlsTextData(indent->text);
    size_t size = xlsTextSize(indent->text), line = 0, lastLine = SIZE_MAX;
    size_t tokens = 0, protectedEnd = 0;
    int depth = 0, okay = 1;
    XL6_Lexer lexer;
    if (!xl6LexerOpen(&lexer, source)) return 0;
    for (;;) {
        if ((tokens++ & 63u) == 0 && cancelled && cancelled(user)) { okay = 0; break; }
        int continuation = lexer.extra.parenDepth || lexer.extra.braceDepth || lexer.extra.bracketDepth;
        XL6_Token token = xl6LexerNext(&lexer);
        if (token.kind == XL6_TK_EOF) break;
        if (token.kind == XL6_TK_ERROR || token.endOffset > size - indent->prefix) { okay = 0; break; }
        size_t start = token.startOffset + indent->prefix;
        size_t end = token.endOffset + indent->prefix;
        if (token.kind == XL6_TK_DOC) {
            protectedEnd = end;
            continue;
        }
        if (token.kind == XL6_TK_SEP) continue;
        if (end > protectedEnd) protectedEnd = end;
        size_t tokenLine = (size_t)token.startLine - 1;
        if (tokenLine >= indent->lines) { okay = 0; break; }
        while (line <= tokenLine) depth += indent->changes[line++];
        if (!continuation && tokenLine != lastLine &&
            !leadingEdit(result, indent, options, start, tokenLine, depth)) { okay = 0; break; }
        lastLine = tokenLine;
        if (options->trimTrailingWhitespace) {
            size_t after = end;
            while (after < size && horizontal(source[after])) ++after;
            if (after != end && (after == size || newline(source[after])) &&
                !pushEdit(result, indent->text, options, end, after, NULL, ' ', 0)) { okay = 0; break; }
        }
    }
    xl6LexerClose(&lexer);
    return okay && finalEdits(result, indent, options, protectedEnd);
}

xls_formatting* xlsFormattingCreate(const xls_syntax* syntax, const xls_format_options* options,
                                     int (*cancelled)(void*), void* user)
{
    if (!syntax || !options || !options->tabSize || options->tabSize > 32 || (cancelled && cancelled(user)))
        return NULL;
    const xls_text* text = xlsSyntaxText(syntax);
    size_t size = xlsTextSize(text), lines = xlsTextLines(text);
    if (lines > FORMAT_MAX_LINES || (options->hasRange && (options->start > options->end || options->end > size)))
        return NULL;
    xls_formatting* result = xrtCalloc(1, sizeof(*result));
    if (!result) return NULL;
    if (!xrtArrayInit(&result->edits, sizeof(xls_text_edit))) { xrtFree(result); return NULL; }
    if (!xlsSyntaxAccepted(syntax) || (options->hasRange && options->start == options->end)) return result;

    const unsigned char* data = (const unsigned char*)xlsTextData(text);
    size_t prefix = size >= 3 && data[0] == 0xef && data[1] == 0xbb && data[2] == 0xbf ? 3 : 0;
    indentation indent = {.text = text, .lines = lines, .prefix = prefix};
    indent.changes = xrtCalloc(lines + 1, sizeof(*indent.changes));
    int okay = indent.changes && xlsSyntaxVisit(syntax, collectIndent, &indent, cancelled, user) &&
               collectEdits(result, &indent, options, cancelled, user);
    xrtFree(indent.changes);
    if (okay && (!cancelled || !cancelled(user))) return result;
    xlsFormattingDestroy(result);
    return NULL;
}

const xls_text_edit* xlsFormattingEdits(const xls_formatting* formatting, size_t* count)
{
    *count = formatting->edits.Count;
    return (const xls_text_edit*)formatting->edits.Data;
}

void xlsFormattingDestroy(xls_formatting* formatting)
{
    if (!formatting) return;
    for (size_t i = 0; i < formatting->edits.Count; ++i) {
        xls_text_edit* edit = xrtArrayGet(&formatting->edits, i);
        xrtFree((void*)edit->text);
    }
    xrtArrayUnit(&formatting->edits);
    xrtFree(formatting);
}
