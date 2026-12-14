/* One bounded entry per UI thread. Only our complete lexical output may
 * seed an edit. XUI's token buffer can contain unrelated semantic styles. */
#include "analysis/text_span.h"
enum { XIDE_LEX_MIN=64*1024, XIDE_LEX_BUDGET=8*1024*1024 };
typedef struct xide_editor_lex {
    xui_widget editor;
    xui_lifetime_link_t life;
    char* text;
    size_t textCapacity;
    int length,builtinC;
    xarray tokens,folds;
} xide_editor_lex;
static _Thread_local xide_editor_lex editorLex;

static void releaseEditorLex(void* user)
{
    xide_editor_lex* cache=user;
    xrtFree(cache->text);
    if(cache->tokens.ItemSize)xrtArrayUnit(&cache->tokens);
    if(cache->folds.ItemSize)xrtArrayUnit(&cache->folds);
    *cache=(xide_editor_lex){0};
}
static void dropEditorLex(void)
{
    if(!editorLex.editor)return;
    xuiLifetimeUnwatch(&editorLex.life);
    releaseEditorLex(&editorLex);
}
static void saveEditorLex(xui_widget editor,const char* text,int length,xarray* tokens,xarray* folds,int builtinC,
                          const xls_text_span* edit)
{
    size_t available=XIDE_LEX_BUDGET-(size_t)length-1;
    if(tokens->Capacity>available/sizeof(xui_code_token_t)){dropEditorLex();return;}
    available-=tokens->Capacity*sizeof(xui_code_token_t);
    int keepFolds=folds->Capacity<=available/sizeof(xui_code_fold_range_t);
    if(keepFolds)available-=folds->Capacity*sizeof(xui_code_fold_range_t);
    /* Leave room for typing without borrowing from the fold/token budget. */
    size_t needed=(size_t)length+1;
    if(editorLex.editor!=editor || editorLex.textCapacity<needed || editorLex.textCapacity>needed+available){
        dropEditorLex();
        size_t capacity=needed+(available<4096 ? available : 4096);
        char* copy=xrtMalloc(capacity);
        if(!copy)return;
        if(xuiWidgetLifetimeWatch(editor,&editorLex.life,releaseEditorLex,&editorLex)!=XUI_OK){
            xrtFree(copy);
            return;
        }
        editorLex.editor=editor;
        editorLex.text=copy;
        editorLex.textCapacity=capacity;
        edit=NULL;
    }
    if(edit){
        if(edit->beforeEnd!=edit->afterEnd)
            memmove(editorLex.text+edit->afterEnd,editorLex.text+edit->beforeEnd,needed-edit->afterEnd);
        memcpy(editorLex.text+edit->start,text+edit->start,edit->afterEnd-edit->start);
    } else memcpy(editorLex.text,text,needed);
    editorLex.length=length;
    editorLex.builtinC=builtinC;
    if(editorLex.tokens.ItemSize)xrtArrayUnit(&editorLex.tokens);
    editorLex.tokens=*tokens;
    *tokens=(xarray){0};
    if(editorLex.folds.ItemSize)xrtArrayUnit(&editorLex.folds);
    editorLex.folds=(xarray){0};
    if(keepFolds){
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
/* The built-in C provider has the same scanner for contiguous text. Only
 * splice lines that cannot open/close a fold or propagate lexical state. */
static int simpleCLine(const char* text,int start,int end)
{
    for(int i=start;i<end;++i){
        switch(text[i]){
        case '#': case '\\': case '\'': case '"': case '{': case '}': return 0;
        case '/': if(i+1<end && text[i+1]=='*')return 0; break;
        case '*': if(i+1<end && text[i+1]=='/')return 0; break;
        }
    }
    return 1;
}
static int cTokensInto(const char* text,int start,int end,xarray* output,int* count)
{
    int n=0;
    int result=xuiCodeLexerCTokenize(text+start,end-start,NULL,0,&n);
    if(result!=XUI_OK || !n)return result;
    if(!xrtArrayReserve(output,(size_t)*count+n))return XUI_ERROR_OUT_OF_MEMORY;
    xui_code_token_t* added=(xui_code_token_t*)output->Data+*count;
    result=xuiCodeLexerCTokenize(text+start,end-start,added,n,&n);
    if(result!=XUI_OK)return result;
    if(start)for(int i=0;i<n;++i){
        added[i].iStartOffset+=start;
        added[i].iEndOffset+=start;
    }
    *count+=n;
    output->Count=*count;
    return XUI_OK;
}
/* Transfer the complete array to the publisher. Until it is saved again,
 * the old text must never be used to seed another incremental scan. */
static void takeEditorTokens(xarray* output)
{
    xrtArrayUnit(output);
    *output=editorLex.tokens;
    editorLex.tokens=(xarray){0};
}
static int editorLexTokens(xui_widget editor,const char* text,int length,xarray* output,int* count,int* sameFolds,
                           int builtinC,xls_text_span* edit)
{
    *count=0;
    *sameFolds=0;
    if(editorLex.editor!=editor || editorLex.builtinC!=builtinC || !editorLex.tokens.ItemSize)goto full;
    const char* before=editorLex.text;
    const xui_code_token_t* tokens=(const xui_code_token_t*)editorLex.tokens.Data;
    int total=(int)editorLex.tokens.Count;
    if(!xlsTextSpanDiff(before,editorLex.length,text,length,NULL,NULL,edit)){
        takeEditorTokens(output);
        *count=total;
        *sameFolds=1;
        return XUI_OK;
    }
    xls_text_span span=*edit;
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
    if(builtinC){
        if(start && text[start-1]!='\n')goto full;
        int prev=start-2;
        if(prev>=0 && text[prev]=='\r')--prev;
        if(prev>=0 && text[prev]=='\\')goto full;
        /* C line comments include the CR of CRLF. */
        if(end<length && text[end]=='\r'){
            if(end+1>=length || text[end+1]!='\n')goto full;
            ++end;
        }
        if(!simpleCLine(before,start,end-delta) || !simpleCLine(text,start,end))goto full;
    }
    int left=firstTokenAt(tokens,total,start),right=firstTokenAt(tokens,total,end-delta);
    /* A token consuming either line break can carry lexical state across
     * this edit. This includes a previous error consuming a final newline. */
    if((left && tokens[left-1].iEndOffset>=start) ||
       (right && tokens[right-1].iEndOffset>end-delta))goto full;
    /* Stage just the line. A crossing token or a failed allocation leaves
     * both the saved text and the complete token array untouched. */
    int result=builtinC ? cTokensInto(text,start,end,output,count) :
                        xlangScan(text,length,start,start,end,NULL,0,count,output);
    if(result!=XUI_OK)return result;
    if(*count && ((const xui_code_token_t*)output->Data)[*count-1].iEndOffset>end){
        xrtArrayClear(output);
        *count=0;
        goto full;
    }
    *sameFolds=builtinC || lineFoldAction(before,tokens,left,right)==
               lineFoldAction(text,(const xui_code_token_t*)output->Data,0,*count);
    int kept=total-(right-left);
    if(*count>INT_MAX-kept || !xrtArrayReserve(&editorLex.tokens,(size_t)kept+*count))
        return XUI_ERROR_OUT_OF_MEMORY;
    xui_code_token_t* all=(xui_code_token_t*)editorLex.tokens.Data;
    if(right<total){
        xui_code_token_t* tail=all+left+*count;
        if(left+*count!=right)memmove(tail,all+right,(size_t)(total-right)*sizeof(*all));
        if(delta)for(int i=0;i<total-right;++i){
            tail[i].iStartOffset+=delta;
            tail[i].iEndOffset+=delta;
        }
    }
    if(*count)memcpy(all+left,output->Data,(size_t)*count*sizeof(*all));
    *count+=kept;
    editorLex.tokens.Count=*count;
    takeEditorTokens(output);
    return XUI_OK;
full:
    edit->start=SIZE_MAX;
    return builtinC ? cTokensInto(text,0,length,output,count) :
                      xlangScan(text,length,0,0,length,NULL,0,count,output);
}
