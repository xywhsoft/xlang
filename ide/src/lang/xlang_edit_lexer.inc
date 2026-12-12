/* One bounded entry per UI thread. Only our complete lexical output may
 * seed an edit. XUI's token buffer can contain unrelated semantic styles. */
#include "analysis/text_span.h"
enum { XIDE_LEX_MIN=64*1024, XIDE_LEX_BUDGET=8*1024*1024 };
typedef struct xide_editor_lex {
    xui_widget editor;
    xui_lifetime_link_t life;
    char* text;
    int length;
    xarray tokens,folds;
} xide_editor_lex;
static _Thread_local xide_editor_lex editorLex;

static void releaseEditorLex(void* user)
{
    xide_editor_lex* cache=user;
    xrtFree(cache->text);
    xrtArrayUnit(&cache->tokens);
    if(cache->folds.ItemSize)xrtArrayUnit(&cache->folds);
    *cache=(xide_editor_lex){0};
}
static void dropEditorLex(void)
{
    if(!editorLex.editor)return;
    xuiLifetimeUnwatch(&editorLex.life);
    releaseEditorLex(&editorLex);
}
static void saveEditorLex(xui_widget editor,const char* text,int length,xarray* tokens,xarray* folds)
{
    dropEditorLex();
    size_t available=XIDE_LEX_BUDGET-(size_t)length-1;
    if(tokens->Capacity>available/sizeof(xui_code_token_t))return;
    available-=tokens->Capacity*sizeof(xui_code_token_t);
    char* copy=xrtStrDupN(text,(size_t)length);
    if(!copy)return;
    if(xuiWidgetLifetimeWatch(editor,&editorLex.life,releaseEditorLex,&editorLex)!=XUI_OK){
        xrtFree(copy);
        return;
    }
    editorLex.editor=editor;
    editorLex.text=copy;
    editorLex.length=length;
    editorLex.tokens=*tokens;
    *tokens=(xarray){0};
    if(folds->Capacity<=available/sizeof(xui_code_fold_range_t)){
        editorLex.folds=*folds;
        *folds=(xarray){0};
    }
}
static int firstTokenAt(const xui_code_token_t* tokens,int count,int offset)
{
    int lo=0,hi=count;
    while(lo<hi){
        int mid=lo+(hi-lo)/2;
        if(tokens[mid].iStartOffset<offset)lo=mid+1;
        else hi=mid;
    }
    return lo;
}
/* Only called for an isolated physical line with no crossing tokens on
 * either side. Such a line can contribute at most one stack operation.
 * Keep only generated geometry. User collapse flags come from live XUI. */
static int lineFoldAction(const char* text,const xui_code_token_t* tokens,int start,int end)
{
    for(int i=start;i<end;++i){
        int kind=tokens[i].iKind;
        if(kind==XUI_CODE_TOKEN_COMMENT || kind==XUI_CODE_TOKEN_STRING || kind==XUI_CODE_TOKEN_ERROR)return FOLD_NONE;
        int action=xlangFoldWord(text,tokens+i);
        if(action!=FOLD_MODIFIER)return action;
    }
    return FOLD_NONE;
}
static int editorLexTokens(xui_widget editor,const char* text,int length,xarray* output,int* count,int* sameFolds)
{
    *count=0;
    *sameFolds=0;
    if(editorLex.editor!=editor)goto full;
    const char* before=editorLex.text;
    const xui_code_token_t* tokens=(const xui_code_token_t*)editorLex.tokens.Data;
    int total=(int)editorLex.tokens.Count;
    xls_text_span span;
    if(!xlsTextSpanDiff(before,editorLex.length,text,length,NULL,NULL,&span)){
        if(total && !xrtArrayAppend(output,tokens,total))return XUI_ERROR_OUT_OF_MEMORY;
        *count=total;
        *sameFolds=1;
        return XUI_OK;
    }
    /* The exact diff preserves CRLF and UTF-8 boundaries. Re-scan from
     * the start of the physical line so directives and literal prefixes
     * see their original context. Keep the entire input for lookahead. */
    if(memchr(before+span.start,'\r',span.beforeEnd-span.start) ||
       memchr(before+span.start,'\n',span.beforeEnd-span.start) ||
       memchr(text+span.start,'\r',span.afterEnd-span.start) ||
       memchr(text+span.start,'\n',span.afterEnd-span.start))goto full;
    int start=(int)span.start,end=(int)span.afterEnd,delta=length-editorLex.length;
    while(start && text[start-1]!='\n' && text[start-1]!='\r')--start;
    while(end<length && text[end]!='\n' && text[end]!='\r')++end;
    int left=firstTokenAt(tokens,total,start),right=firstTokenAt(tokens,total,end-delta);
    /* A token consuming either line break can carry lexical state across
     * this edit. This includes a previous error consuming a final newline. */
    if((left && tokens[left-1].iEndOffset>=start) ||
       (right && tokens[right-1].iEndOffset>end-delta))goto full;
    if(!xrtArrayReserve(output,total) || (left && !xrtArrayAppend(output,tokens,left)))
        return XUI_ERROR_OUT_OF_MEMORY;
    *count=left;
    int result=xlangScan(text,length,start,start,end,NULL,0,count,output);
    if(result!=XUI_OK)return result;
    if(*count>left && ((const xui_code_token_t*)output->Data)[*count-1].iEndOffset>end){
        xrtArrayClear(output);
        *count=0;
        goto full;
    }
    *sameFolds=lineFoldAction(before,tokens,left,right)==
               lineFoldAction(text,(const xui_code_token_t*)output->Data,left,*count);
    if(right<total){
        if(!xrtArrayAppend(output,tokens+right,total-right))return XUI_ERROR_OUT_OF_MEMORY;
        xui_code_token_t* tail=(xui_code_token_t*)output->Data+*count;
        if(delta)for(int i=0;i<total-right;++i){
            tail[i].iStartOffset+=delta;
            tail[i].iEndOffset+=delta;
        }
        *count+=total-right;
    }
    return XUI_OK;
full:
    return xlangScan(text,length,0,0,length,NULL,0,count,output);
}
