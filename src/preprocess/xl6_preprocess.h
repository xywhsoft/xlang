#ifndef XL6_PREPROCESS_H
#define XL6_PREPROCESS_H

#include "src/lexer/xl6_lexer_api.h"

/* Owned by a host context. A request borrows the immutable list under the
 * context lock. Local #define and #undef never mutate this list. */
typedef struct XL6_PpDefine {
    struct XL6_PpDefine *next;
    char *name, *value;
} XL6_PpDefine;

typedef struct XL6_PpOptions {
    XL6_PpDefine *defines;
    int preview; /* 0 native, 1 win_x64, 2 linux_x64, 3 android_arm64 */
    int quiet;
    int clang, apiLevel, isolated;
    const char *commonExtensions, *profile;
    const char* targetExtensions; /* CLI-owned for the duration of one compilation */
} XL6_PpOptions;

int xl6PpSet(XL6_PpOptions *options, const char *name, const char *value);
void xl6PpClear(XL6_PpOptions *options);
const XL6_PpOptions *xl6PpCurrent(void);
int xl6PpBind(const XL6_PpOptions *options);
int xl6PpNeeded(const char *text);
int xl6LexerOpenInput(XL6_Lexer *lexer, const char *source, const char *path, XL6_DiagList *diags);
int xl6PpPrint(XL6_Output *out, const char *source, const char *path, int dump, int json, XL6_DiagList *diags);
int xl6LexerDumpInputTo(XL6_Output *out, const char *source, const char *path, int json);
#endif
