#ifndef XLS_SYNTAX_PREPROCESS_H
#define XLS_SYNTAX_PREPROCESS_H
#include "src/preprocess/xl6_preprocess.h"
#include <string.h>

/* A #doc block is copied verbatim. For documents containing one, allow
 * fragment parsing only when the shared preprocessor proves that the whole
 * input (including every byte outside the edit) is still unchanged. */
static inline int xlsSyntaxInputUnchanged(const char* path,const char* source)
{
    if(!xl6PpNeeded(source))return 1;
    const XL6_PpOptions* options=xl6PpCurrent();
    if((options && options->defines) || !strstr(source,"#doc"))return 0;
    /* Do not evaluate other directives (notably #warning) speculatively. */
    for(const char* p=strchr(source,'#');p;p=strchr(p+1,'#')){
        if(strncmp(p,"#doc",4) && strncmp(p,"#end",4))return 0;
        if(p[4] && !strchr(" \t\r\n",p[4]))return 0;
    }
    XL6_Lexer lexer={0};XL6_DiagList diags;
    xl6DiagInit(&diags);
    int opened=xl6LexerOpenInput(&lexer,source,path,&diags);
    if(!strncmp(source,"\xef\xbb\xbf",3))source+=3;
    size_t size=strlen(source);
    int same=opened && !diags.count && lexer.extra.sourceSize==size &&
             !memcmp(lexer.extra.sourceText,source,size);
    if(opened)xl6LexerClose(&lexer);
    xl6DiagFree(&diags);
    return same;
}
#endif
