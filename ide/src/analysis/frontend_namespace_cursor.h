#ifndef XLANG_ANALYSIS_FRONTEND_NAMESPACE_CURSOR_H
#define XLANG_ANALYSIS_FRONTEND_NAMESPACE_CURSOR_H

#include "src/sem/xl6_completion.h"
#include <string.h>

static inline int xlsFrontendNamespaceCursor(const XL6_AstNode* node)
{
    return node->source && node->source->completionQuery && node->text &&
        node->tokenRange.known &&
        node->tokenRange.startOffset==node->source->completionStart &&
        node->tokenRange.endOffset==node->source->completionEnd &&
        !strcmp(node->text,XL6_COMPLETION_MARKER);
}

#endif
