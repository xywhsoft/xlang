#ifndef XIDE_COMPLETION_ANCHOR_H
#define XIDE_COMPLETION_ANCHOR_H
#include <stddef.h>
#include <ctype.h>
#include <string.h>
#include "../lang/xlang_literal_span.h"

static inline int xideCompletionValueKeyword(const char* text,size_t n)
{
    switch(n){
    case 2:return !memcmp(text,"or",2) || !memcmp(text,"if",2) || !memcmp(text,"in",2);
    case 3:return !memcmp(text,"and",3) || !memcmp(text,"not",3);
    case 5:return !memcmp(text,"throw",5) || !memcmp(text,"yield",5) ||
                  !memcmp(text,"while",5) || !memcmp(text,"match",5);
    case 6:return !memcmp(text,"return",6) || !memcmp(text,"assert",6) || !memcmp(text,"elseif",6);
    default:return 0;
    }
}

/* The compiler decides whether a call or expression can take a value.
 * Both ends of the wire check the original insertion boundary. Never
 * accept a zero-width edit that would merge with an existing identifier. */
static inline int xideCompletionInsertionAnchor(const char* text,size_t size,size_t at)
{
    if(!at || at>size)return 0;
    size_t right=at;
    while(right<size && (text[right]==' ' || text[right]=='\t' || text[right]=='\f' || text[right]=='\v'))++right;
    int separatedThen=right>at && size-right>=4 && !memcmp(text+right,"then",4) &&
        (size-right==4 || !xl6LiteralIdentByte((unsigned char)text[right+4]));
    int pairColon=right<size && text[right]==':' && (right+1==size || text[right+1]!=':');
    if(right<size && text[right]!=')' && text[right]!=']' && text[right]!='}' && text[right]!=',' && text[right]!=';' &&
       text[right]!='\r' && text[right]!='\n' &&
       !pairColon && !separatedThen && !(text[right]=='/' && right+1<size && (text[right+1]=='*' || text[right+1]=='/')))return 0;
    size_t left=at;
    while(left && isspace((unsigned char)text[left-1]))--left;
    if(!left)return 0;
    int collectionEnd=pairColon || (right<size && text[right]=='}');
    if(!collectionEnd && (text[left-1]=='(' || text[left-1]==','))return 1;
    /* The unusual blank-expression and comment cases need token
     * boundaries. Ignore punctuation inside strings and nested comments. */
    int anchor=0;
    size_t collections=0;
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
        if(c=='[' || c=='{')++collections;
        else if(collections && (c==']' || c=='}'))--collections;
        anchor=strchr("([{,=+-*/%<>?&|^!~",c)!=NULL || (collections && c==':' && (!i || text[i-1]!=':'));
        XL6_LiteralFrame frame;
        size_t content;
        if(xl6LiteralOpening(text,at,i,&frame,&content)){
            XL6_LiteralSpan literal=xl6ScanLiteralSpan(text,at,i,0);
            if(literal.error)return 0;
            anchor=0;i=literal.end;
        }else if(xl6LiteralIdentByte(c)){
            size_t start=i;
            do{++i;}while(i<at && xl6LiteralIdentByte((unsigned char)text[i]));
            anchor=i<at && xideCompletionValueKeyword(text+start,i-start);
        }else ++i;
    }
    return anchor && (!collectionEnd || collections);
}
#endif
