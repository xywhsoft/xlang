#ifndef XIDE_COMPLETION_ANCHOR_H
#define XIDE_COMPLETION_ANCHOR_H
#include <stddef.h>
#include <ctype.h>
#include <string.h>
#include "../lang/xlang_literal_span.h"

/* Only the compiler decides whether this is an argument of a call. Both
 * ends of the wire independently require an insertion boundary in the
 * original bytes. A zero-width edit cannot consume an identifier suffix.
 * The usual path only walks the whitespace next to the caret. */
static inline int xideCompletionArgumentAnchor(const char* text,size_t size,size_t at)
{
    if(!at || at>size)return 0;
    size_t right=at;
    while(right<size && (text[right]==' ' || text[right]=='\t' || text[right]=='\f' || text[right]=='\v'))++right;
    if(right<size && text[right]!=')' && text[right]!=',' && text[right]!=';' &&
       text[right]!='\r' && text[right]!='\n' &&
       !(text[right]=='/' && right+1<size && (text[right+1]=='*' || text[right+1]=='/')))return 0;
    size_t left=at;
    while(left && isspace((unsigned char)text[left-1]))--left;
    if(!left)return 0;
    if(text[left-1]=='(' || text[left-1]==',')return 1;
    if(text[left-1]!='/' && !memchr(text+left,'\n',at-left) && !memchr(text+left,'\r',at-left))return 0;

    /* Only a gap ending in a comment needs token boundaries. Scan forward
     * so // inside strings or block comments cannot hide a delimiter. */
    int anchor=0;
    for(size_t i=0;i<at;){
        unsigned char c=(unsigned char)text[i];
        if(isspace(c)){++i;continue;}
        if(c=='/' && i+1<at && text[i+1]=='/'){
            i+=2;
            while(i<at && text[i]!='\n' && text[i]!='\r')++i;
            if(i==at)return 0;
            continue;
        }
        if(c=='/' && i+1<at && text[i+1]=='*'){
            size_t depth=1;
            i+=2;
            while(depth && i+1<at){
                if(text[i]=='/' && text[i+1]=='*'){++depth;i+=2;}
                else if(text[i]=='*' && text[i+1]=='/'){--depth;i+=2;}
                else ++i;
            }
            if(depth)return 0;
            continue;
        }
        anchor=c=='(' || c==',';
        XL6_LiteralFrame frame;
        size_t content;
        if(xl6LiteralOpening(text,at,i,&frame,&content)){
            XL6_LiteralSpan literal=xl6ScanLiteralSpan(text,at,i,0);
            if(literal.error)return 0;
            i=literal.end;
        }else if(xl6LiteralIdentByte(c)){
            do{++i;}while(i<at && xl6LiteralIdentByte((unsigned char)text[i]));
        }else ++i;
    }
    return anchor;
}
#endif
