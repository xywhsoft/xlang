#include "lang/languages.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static size_t checks,bodyReads,arrayCalls,failAt,singleTokens,foldWalks;
static int skipCopy;
static const char* readBody(xui_code_document document)
{++bodyReads;return xuiCodeDocumentGetText(document);}
static int rejectArray(void) {return ++arrayCalls==failAt;}
static bool arrayInit(xarray* array,size_t item)
{return !rejectArray() && xrtArrayInit(array,item);}
static bool arrayReserve(xarray* array,size_t count)
{
    if(array->ItemSize==sizeof(int))++foldWalks;
    return !rejectArray() && xrtArrayReserve(array,count);
}
static bool arrayAppend(xarray* array,const void* items,size_t count)
{
    if(array->ItemSize==sizeof(xui_code_token_t) && count==1)++singleTokens;
    return !rejectArray() && xrtArrayAppend(array,items,count);
}
static void* snapshot(size_t bytes)
{return skipCopy ? NULL : xrtMalloc(bytes);}
/* Exercise the real refresh and count whole-body acquisition. Faults affect
 * only its XRT arrays, not the SDK context or our comparison oracle. */
#define xuiCodeDocumentGetText readBody
#define xrtArrayInit arrayInit
#define xrtArrayReserve arrayReserve
#define xrtArrayAppend arrayAppend
#define xrtMalloc snapshot
#include "../src/lang/languages.c"
#undef xrtMalloc
#undef xuiCodeDocumentGetText
#undef xrtArrayInit
#undef xrtArrayReserve
#undef xrtArrayAppend
#define CHECK(e) do{++checks;if(!(e)){fprintf(stderr,"language_refresh:%d %s\n",__LINE__,#e);return 0;}}while(0)

static int reservedWords(void)
{
    const size_t count=sizeof(xlangWords)/sizeof(*xlangWords);
    for(size_t i=0;i<count;++i) {
        const xlang_word* entry=xlangWords+i;
        CHECK((size_t)entry->length==strlen(entry->text));
        if(i) {
            const xlang_word* previous=entry-1;
            CHECK(previous->length<entry->length ||
                  (previous->length==entry->length && strcmp(previous->text,entry->text)<0));
        }
        CHECK(xlangWordKind(entry->text,entry->length)==entry->kind);
        CHECK(xideXlangReservedWord(entry->text));
    }
    CHECK(!xideXlangReservedWord(NULL) && !xideXlangReservedWord(""));
    CHECK(!xideXlangReservedWord("Return") && !xideXlangReservedWord("func2") &&
          !xideXlangReservedWord("func_") && !xideXlangReservedWord("c_uint中文"));
    CHECK(xlangWordKind("if_extra",2)==XUI_CODE_TOKEN_KEYWORD);
    return 1;
}

static int equivalent(xui_widget editor)
{
    xui_code_document document=xuiCodeEditGetDocument(editor);xui_code_language_t language={0};
    CHECK(xuiCodeLanguageRegistryFind(xuiCodeEditGetLanguageRegistry(editor),xuiCodeEditGetLanguage(editor),&language)==XUI_OK);
    int count=0,actualCount=0;uint32_t version=0;int begin=-1,end=-1;
    CHECK(xuiCodeLanguageLex(&language,document,0,-1,NULL,0,&count,NULL,0)==XUI_OK && count>=0);
    xui_code_token_t *expected=calloc((size_t)count+1,sizeof(*expected)),*actual=calloc((size_t)count+1,sizeof(*actual));
    if(!expected || !actual) {free(expected);free(actual);return 0;}
    int okay=xuiCodeLanguageLex(&language,document,0,-1,expected,count,&actualCount,NULL,0)==XUI_OK && count==actualCount &&
        xuiCodeTokenBufferGetTokens(xuiCodeEditGetTokenBuffer(editor),xuiCodeDocumentGetVersion(document),actual,count,&actualCount)==XUI_OK && count==actualCount;
    for(int i=0;okay && i<count;++i) okay=expected[i].iStartOffset==actual[i].iStartOffset && expected[i].iEndOffset==actual[i].iEndOffset &&
        expected[i].iKind==actual[i].iKind && expected[i].iStyle==actual[i].iStyle && expected[i].iFlags==actual[i].iFlags;
    free(expected);free(actual);CHECK(okay);
    CHECK(xuiCodeTokenBufferGetRange(xuiCodeEditGetTokenBuffer(editor),&version,&begin,&end)==XUI_OK &&
          version==xuiCodeDocumentGetVersion(document) && begin==0 && end==xuiCodeDocumentGetLength(document));
    xui_code_fold_state fresh=NULL;CHECK(xuiCodeFoldStateCreate(&fresh)==XUI_OK);
    okay=!language.onFold || xuiCodeFoldStateBuildFromProvider(fresh,document,language.onFold,language.pUser)==XUI_OK;
    int folds=xuiCodeFoldStateGetCount(fresh),installed=xuiCodeFoldStateGetCount(xuiCodeEditGetFoldState(editor));
    xui_code_fold_range_t *left=calloc((size_t)folds+1,sizeof(*left)),*right=calloc((size_t)installed+1,sizeof(*right));
    if(!left || !right) {free(left);free(right);xuiCodeFoldStateDestroy(fresh);return 0;}
    okay=okay && folds==installed && xuiCodeFoldStateGetRanges(fresh,left,folds,&folds)==XUI_OK &&
         xuiCodeFoldStateGetRanges(xuiCodeEditGetFoldState(editor),right,installed,&installed)==XUI_OK;
    for(int i=0;okay && i<folds;++i) okay=left[i].iStartLine==right[i].iStartLine && left[i].iEndLine==right[i].iEndLine &&
        left[i].iLevel==right[i].iLevel && (left[i].iFlags&~XUI_CODE_FOLD_COLLAPSED)==(right[i].iFlags&~XUI_CODE_FOLD_COLLAPSED);
    free(left);free(right);xuiCodeFoldStateDestroy(fresh);CHECK(okay);return 1;
}
static int refreshCases(xui_widget editor)
{
    const char* cases[]={""," \t\r\n","func main(...) as int\n return 1\nend\n",
        "#doc\r\nfunc fake()\r\n#end\r\nasync func main(...) as int\r\n if true then\r\n return 2\r\n end\r\nend\r\n",
        "/* outer\r /* nested */\r end */\rfunc main()\r string 中文 = rf\"{f\"{1+2}\"}\"\r return #2026-10-23#\rend\r",
        "export class Item\n func value() as string\n return \"\"\"line\nend class fake\nlast\"\"\"\n end\nend\n",
        "func incomplete()\n string text = \"unfinished\n if true then\n", "/* unfinished\n func fake()\nend",
        "func main()\n var 中 = `end /* text */`\n return 0b101 + 3.5e-2\nend"};
    CHECK(xuiCodeEditSetLanguage(editor,"xlang")==XUI_OK);
    for(size_t i=0;i<sizeof(cases)/sizeof(*cases);++i) {
        CHECK(xuiCodeEditSetText(editor,cases[i])==XUI_OK);bodyReads=0;
        CHECK(xideRefreshEditorSyntax(editor)==XUI_OK && bodyReads==2 && equivalent(editor));
    }
    xstrbuf large;xrtStrBufInit(&large);
    for(int i=0;i<32768;++i) if(!xrtStrBufAppend(&large,xrtStrView("// 0123456789abcdef0123456789abcde\n"))) {xrtStrBufFree(&large);return 0;}
    int okay=xrtStrBufAppend(&large,xrtStrView("func main(...) as int\n return 0\nend\n")) && xuiCodeEditSetText(editor,large.Data)==XUI_OK;
    bodyReads=0;okay=okay && xideRefreshEditorSyntax(editor)==XUI_OK && bodyReads==2 && equivalent(editor);xrtStrBufFree(&large);CHECK(okay);
    return 1;
}
static int collapseAndSwitch(xui_widget editor)
{
    const char* text="func main(...) as int\n return 1\nend\n";CHECK(xuiCodeEditSetText(editor,text)==XUI_OK && xideConfigureEditorLanguage(editor,"xlang")==XUI_OK);
    xui_code_document document=xuiCodeEditGetDocument(editor);xui_code_fold_state state=xuiCodeEditGetFoldState(editor);
    CHECK(xuiCodeFoldStateToggleLine(state,0)==XUI_OK);
    int at=(int)(strstr(text,"1")-text);CHECK(xuiCodeDocumentReplace(document,at,at+1,"2")==XUI_OK && xideRefreshEditorSyntax(editor)==XUI_OK && equivalent(editor));
    xui_code_fold_range_t range={0};int count=0;CHECK(xuiCodeFoldStateGetRanges(state,&range,1,&count)==XUI_OK && count==1 && (range.iFlags&XUI_CODE_FOLD_COLLAPSED));
    CHECK(xuiCodeDocumentInsert(document,0,"// moved\n")==XUI_OK && xideRefreshEditorSyntax(editor)==XUI_OK && equivalent(editor));
    CHECK(xuiCodeFoldStateGetRanges(state,&range,1,&count)==XUI_OK && !(range.iFlags&XUI_CODE_FOLD_COLLAPSED));
    CHECK(xuiCodeEditSetText(editor,"int main(void) {\n return 0;\n}\n")==XUI_OK && xideConfigureEditorLanguage(editor,"xlang")==XUI_OK);
    CHECK(xuiCodeEditSetLanguage(editor,"c")==XUI_OK && xideRebuildEditorFolds(editor)==XUI_OK && xuiCodeFoldStateGetCount(state)==1);
    CHECK(xideRefreshEditorSyntax(editor)==XUI_OK && equivalent(editor));
    CHECK(xideConfigureEditorLanguage(editor,"text")==XUI_OK && equivalent(editor));
    CHECK(xideConfigureEditorLanguage(editor,"xlang")==XUI_OK && equivalent(editor));return 1;
}
static int allocationFailures(xui_widget editor)
{
    const char* text="func main(...) as int\n /* block\n comment */\n if true then\n return 1\n end\nend\n";
    CHECK(xuiCodeEditSetText(editor,text)==XUI_OK && xideConfigureEditorLanguage(editor,"xlang")==XUI_OK);
    arrayCalls=0;CHECK(xideRefreshEditorSyntax(editor)==XUI_OK);size_t total=arrayCalls;CHECK(total>10);
    xui_code_document document=xuiCodeEditGetDocument(editor);int at=(int)(strstr(text,"1")-text);
    for(size_t i=1;i<=total;++i) {
        CHECK(xuiCodeDocumentReplace(document,at,at+1,(i&1) ? "2" : "1")==XUI_OK);arrayCalls=0;failAt=i;
        int result=xideRefreshEditorSyntax(editor);failAt=0;CHECK(result==XUI_ERROR_OUT_OF_MEMORY);
        uint32_t cached=0;int start=0,end=0;
        if(xuiCodeTokenBufferGetRange(xuiCodeEditGetTokenBuffer(editor),&cached,&start,&end)==XUI_OK && cached==xuiCodeDocumentGetVersion(document))
            CHECK(start==0 && end==xuiCodeDocumentGetLength(document) && xuiCodeFoldStateGetCount(xuiCodeEditGetFoldState(editor))==0);
        CHECK(xideRefreshEditorSyntax(editor)==XUI_OK && equivalent(editor));
    }
    return 1;
}
static int changeLine(xui_widget editor,const char* find,const char* replacement,int incremental)
{
    xui_code_document doc=xuiCodeEditGetDocument(editor);
    const char* text=xuiCodeDocumentGetText(doc);
    const char* match=strstr(text,find);CHECK(match);
    int start=(int)(match-text);
    CHECK(xuiCodeDocumentReplace(doc,start,start+(int)strlen(find),replacement)==XUI_OK);
    singleTokens=foldWalks=0;
    CHECK(xideRefreshEditorSyntax(editor)==XUI_OK);
    CHECK(incremental ? singleTokens<32 : singleTokens>1000);
    if(editorLex.editor==editor){
        CHECK(!strcmp(editorLex.text,xuiCodeDocumentGetText(doc)));
        CHECK(editorLex.textCapacity+editorLex.tokens.Capacity*sizeof(xui_code_token_t)+
              editorLex.folds.Capacity*sizeof(xui_code_fold_range_t)<=XIDE_LEX_BUDGET);
    }
    size_t refreshWalks=foldWalks;
    CHECK(equivalent(editor));
    foldWalks=refreshWalks; /* Exclude the independent full-provider oracle. */
    return 1;
}
static int largeEdits(xui_context context,xui_widget editor)
{
    xstrbuf body;xrtStrBufInit(&body);
    CHECK(xrtStrBufAppend(&body,xrtStrView("func first()\r\n return 1\r\nend\r\n")));
    for(int half=0;half<2;++half){
        if(half)CHECK(xrtStrBufAppend(&body,xrtStrView(
            "func edited()\r\n return 中文A\r\nend\r\n"
            "/* nested /* inner */\ncontinued */\n#doc\nexample\n#end\n"
            "string text=\"\"\"first\nsecond\"\"\"\r// gap\r")));
        for(int i=0;i<1500;++i)
            CHECK(xrtStrBufAppend(&body,xrtStrView("// 0123456789abcdef0123456789abcdef\n")));
    }
    CHECK(xrtStrBufAppend(&body,xrtStrView("func last()\n return tail\nend")));
    CHECK(xuiCodeEditSetText(editor,body.Data)==XUI_OK && xideConfigureEditorLanguage(editor,"xlang")==XUI_OK);
    CHECK(editorLex.editor==editor);
    CHECK(editorLex.length==xuiCodeDocumentGetLength(xuiCodeEditGetDocument(editor)));
    CHECK(!strcmp(editorLex.text,xuiCodeEditGetText(editor)) && equivalent(editor));
    CHECK(editorLex.folds.ItemSize==sizeof(xui_code_fold_range_t) && editorLex.folds.Count>=3);
    void* tokens=editorLex.tokens.Data;
    char* snapshotText=editorLex.text;
    CHECK(changeLine(editor,"first()","start()",1));
    CHECK(editorLex.tokens.Data==tokens && editorLex.text==snapshotText);
    xui_code_fold_state state=xuiCodeEditGetFoldState(editor);
    CHECK(xuiCodeFoldStateToggleLine(state,0)==XUI_OK);
    CHECK(changeLine(editor,"中文A","中文输入😀",1) && !foldWalks);
    CHECK(editorLex.tokens.Data==tokens && editorLex.text==snapshotText);
    xui_code_fold_range_t range={0};
    CHECK(xuiCodeFoldStateGetRange(state,0,&range)==XUI_OK && (range.iFlags&XUI_CODE_FOLD_COLLAPSED));
    CHECK(xuiCodeFoldStateToggleLine(state,0)==XUI_OK);
    CHECK(changeLine(editor,"中文输入😀","中文",1));
    CHECK(xuiCodeFoldStateGetRange(state,0,&range)==XUI_OK && !(range.iFlags&XUI_CODE_FOLD_COLLAPSED));
    CHECK(changeLine(editor,"return 中文","if true then",1) && foldWalks==1);
    CHECK(changeLine(editor,"if true then","public async func nested()",1) && !foldWalks);
    CHECK(changeLine(editor,"public async func nested()","end",1) && foldWalks==1);
    CHECK(changeLine(editor," end\nend"," return 9\nend",1) && foldWalks==1);
    CHECK(changeLine(editor,"return 9","// end",1) && !foldWalks);
    CHECK(changeLine(editor,"// end","return 9",1) && !foldWalks);
    xui_code_document doc=xuiCodeEditGetDocument(editor);
    CHECK(xuiCodeDocumentUndo(doc)==XUI_OK && strstr(xuiCodeDocumentGetText(doc),"// end"));
    CHECK(xideRefreshEditorSyntax(editor)==XUI_OK && equivalent(editor));
    CHECK(xuiCodeDocumentRedo(doc)==XUI_OK && strstr(xuiCodeDocumentGetText(doc),"return 9"));
    CHECK(xideRefreshEditorSyntax(editor)==XUI_OK && equivalent(editor));
    CHECK(changeLine(editor,"// gap","",1));
    CHECK(changeLine(editor,"tail","tailValue",1));
    CHECK(changeLine(editor,"inner","inside",0));
    CHECK(changeLine(editor,"example","doc example",0));
    CHECK(changeLine(editor,"second","next",0));
    CHECK(changeLine(editor,"return 9","/* open",0));
    CHECK(changeLine(editor,"/* open","return 9",0));
    CHECK(changeLine(editor,"return 9","return 9\r\n // added",0));
    /* XUI normalizes the inserted CRLF to LF in the editing buffer. */
    CHECK(changeLine(editor,"\n // added","",0));
    CHECK(changeLine(editor,"return 9","#doc",0));
    CHECK(changeLine(editor,"#doc","return 9",0));
    CHECK(changeLine(editor,"tailValue\nend","tailValue\nend\n/* unfinished\n",0));
    CHECK(changeLine(editor,"/* unfinished\n","/* unfinished\nlast */",0));
    CHECK(changeLine(editor,"last */","other */",0));
    CHECK(changeLine(editor,"tailValue","tail",1));
    /* Neither arbitrary token-buffer replacement nor a failed optional
     * snapshot can publish unverified tokens on the next refresh. */
    xuiCodeTokenBufferClear(xuiCodeEditGetTokenBuffer(editor));
    singleTokens=0;CHECK(xideRefreshEditorSyntax(editor)==XUI_OK && singleTokens<32 && equivalent(editor));
    skipCopy=1;
    CHECK(changeLine(editor,"tail","tail2",1) && editorLex.editor==editor);
    char large[5000];memset(large,'z',sizeof(large)-1);large[sizeof(large)-1]=0;
    CHECK(changeLine(editor,"tail2",large,1));
    skipCopy=0;
    CHECK(!editorLex.editor && changeLine(editor,large,"tail3",0));
    const char* current=xuiCodeDocumentGetText(doc);
    const char* target=strstr(current,"return 9");CHECK(target);
    int at=(int)(target-current);
    CHECK(xuiCodeDocumentReplace(doc,at,at+8,"return longer")==XUI_OK);
    /* The line has two tokens. Reject initialization, both appends and
     * the final reserve, before any byte of the cache can be changed. */
    for(size_t failure=1;failure<=4;++failure){
        arrayCalls=0;failAt=failure;
        int status=xideRefreshEditorSyntax(editor);failAt=0;
        CHECK(status==XUI_ERROR_OUT_OF_MEMORY && editorLex.editor==editor);
        CHECK(strstr(editorLex.text,"return 9") && !strstr(editorLex.text,"return longer"));
    }
    CHECK(xideRefreshEditorSyntax(editor)==XUI_OK && equivalent(editor));
    /* Several edits can arrive between refreshes, even when the byte
     * length returns to its old value. Do not trust just the last range. */
    current=xuiCodeDocumentGetText(doc);
    target=strstr(current,"tail3");CHECK(target);
    int secondAt=(int)(target-current);
    CHECK(xuiCodeDocumentReplace(doc,secondAt,secondAt+5,"false")==XUI_OK);
    CHECK(xuiCodeDocumentReplace(doc,at,at+6,"public")==XUI_OK);
    singleTokens=0;
    CHECK(xideRefreshEditorSyntax(editor)==XUI_OK && singleTokens>1000 && equivalent(editor));
    /* A cache of tokens without retained fold storage still needs the
     * original full fold provider before it can reuse geometry again. */
    xrtArrayUnit(&editorLex.folds);editorLex.folds=(xarray){0};
    CHECK(changeLine(editor,"public longer","return longer",1) && foldWalks==1);
    CHECK(changeLine(editor,"return longer","return 9",1) && !foldWalks);
    CHECK(xideConfigureEditorLanguage(editor,"text")==XUI_OK && !editorLex.editor);
    xui_widget second=NULL;
    CHECK(xuiCodeEditCreate(context,&second,NULL)==XUI_OK);
    CHECK(xideRegisterLanguages(xuiCodeEditGetLanguageRegistry(second))==XUI_OK);
    CHECK(xuiCodeEditSetText(second,body.Data)==XUI_OK && xideConfigureEditorLanguage(second,"xlang")==XUI_OK);
    CHECK(editorLex.editor==second);
    xuiWidgetDestroy(second);
    CHECK(!editorLex.editor && !editorLex.text && !editorLex.tokens.Data);
    xrtStrBufFree(&body);
    return 1;
}
static int cChange(xui_widget editor,const char* find,const char* replacement,int local)
{
    xui_code_document doc=xuiCodeEditGetDocument(editor);
    const char* text=xuiCodeDocumentGetText(doc);
    const char* match=strstr(text,find);
    CHECK(match);
    int at=(int)(match-text);
    CHECK(xuiCodeDocumentReplace(doc,at,at+(int)strlen(find),replacement)==XUI_OK);
    bodyReads=0;
    CHECK(xideRefreshEditorSyntax(editor)==XUI_OK && editorLex.builtinC);
    CHECK(bodyReads==(local ? 1 : 2));
    CHECK(!strcmp(editorLex.text,xuiCodeDocumentGetText(doc)));
    CHECK(equivalent(editor));
    return 1;
}
static int cEdits(xui_widget editor)
{
    xstrbuf body;xrtStrBufInit(&body);
    CHECK(xrtStrBufAppend(&body,xrtStrView("int header;\n#if FEATURE\nint f(void) {\r\n")));
    for(int i=0;i<2500;++i)
        CHECK(xrtStrBufAppend(&body,xrtStrView("    int value = 9; // 0123456789abcdef\r\n")));
    CHECK(xrtStrBufAppend(&body,xrtStrView(
        "    int 中文 = 12; // field\r\n    /* note\ncontinued\n*/\n"
        "#define VALUE \\\n    100\n    const char *s=\"quote\";\n    return 中文;\n}\n#endif\n// last")));
    CHECK(xuiCodeEditSetText(editor,body.Data)==XUI_OK);
    xrtStrBufFree(&body);
    CHECK(xideConfigureEditorLanguage(editor,"xlang")==XUI_OK && !editorLex.builtinC);
    CHECK(xideConfigureEditorLanguage(editor,"c")==XUI_OK && editorLex.builtinC && equivalent(editor));
    xui_code_document doc=xuiCodeEditGetDocument(editor);
    xui_code_fold_state folds=xuiCodeEditGetFoldState(editor);
    CHECK(xuiCodeFoldStateToggleLine(folds,2)==XUI_OK);
    void* tokens=editorLex.tokens.Data;
    char* snapshotText=editorLex.text;
    CHECK(cChange(editor,"header","longer_name",1));
    CHECK(editorLex.tokens.Data==tokens && editorLex.text==snapshotText);
    CHECK(cChange(editor,"中文 =","中文变量 =",1));
    CHECK(cChange(editor,"field","数字",1));
    CHECK(cChange(editor,"last","last!",1));
    xui_code_fold_range_t ranges[8];int count=0,collapsed=0;
    CHECK(xuiCodeFoldStateGetRanges(folds,ranges,8,&count)==XUI_OK);
    for(int i=0;i<count;++i)if(ranges[i].iStartLine==2 && (ranges[i].iFlags&XUI_CODE_FOLD_COLLAPSED))++collapsed;
    CHECK(collapsed==1);
    CHECK(cChange(editor,"continued","new note",0));
    CHECK(cChange(editor,"100\n","110\n",0));
    CHECK(cChange(editor,"quote","escaped\\\"",0));
    CHECK(cChange(editor,"FEATURE","ALTERNATE",0));
    CHECK(cChange(editor,"return 中文;","return 中文; /*",0));
    CHECK(cChange(editor,"; /*\n}","; */\n}",0));
    CHECK(cChange(editor,"; */\n}",";\n}\n// new",0));
    CHECK(xuiCodeDocumentUndo(doc)==XUI_OK && xideRefreshEditorSyntax(editor)==XUI_OK && equivalent(editor));
    CHECK(xuiCodeDocumentRedo(doc)==XUI_OK && xideRefreshEditorSyntax(editor)==XUI_OK && equivalent(editor));
    xrtArrayUnit(&editorLex.folds);editorLex.folds=(xarray){0};
    CHECK(cChange(editor,"last!","end!",0));
    CHECK(xuiCodeDocumentInsert(doc,0,"static ")==XUI_OK);
    arrayCalls=0;failAt=2;
    int result=xideRefreshEditorSyntax(editor);failAt=0;
    CHECK(result==XUI_ERROR_OUT_OF_MEMORY && xideRefreshEditorSyntax(editor)==XUI_OK && equivalent(editor));
    CHECK(xideConfigureEditorLanguage(editor,"xlang")==XUI_OK && !editorLex.builtinC && equivalent(editor));
    CHECK(xuiCodeEditSetText(editor,"")==XUI_OK && xideConfigureEditorLanguage(editor,"c")==XUI_OK && equivalent(editor));
    return 1;
}
static int customLex(xui_code_document document,int start,int end,xui_code_token_t* tokens,int capacity,int* count,void* user)
{
    (void)start;(void)end;(void)user;int length=xuiCodeDocumentGetLength(document);*count=length ? 1 : 0;
    if(length && tokens && capacity>0) tokens[0]=(xui_code_token_t){0,length,XUI_CODE_TOKEN_TEXT,XUI_CODE_TOKEN_TEXT,0};
    return XUI_OK;
}
static int customFold(xui_code_document document,xui_code_fold_range_t* ranges,int capacity,int* count,void* user)
{
    (void)user;*count=xuiCodeDocumentGetLineCount(document)>1 ? 1 : 0;
    if(*count && ranges && capacity>0) ranges[0]=(xui_code_fold_range_t){sizeof(*ranges),0,1,0,XUI_CODE_FOLD_CUSTOM|XUI_CODE_FOLD_HEADER};
    return XUI_OK;
}
static int customProvider(xui_widget editor)
{
    xui_code_language_t language={0};language.iSize=sizeof(language);language.sId="custom-refresh";language.sName="Custom refresh";
    language.iLexerType=XUI_CODE_LEXER_CALLBACK;language.onLex=customLex;language.onFold=customFold;
    CHECK(xuiCodeLanguageRegistryRegister(xuiCodeEditGetLanguageRegistry(editor),&language)==XUI_OK);
    CHECK(xuiCodeEditSetText(editor,"custom\nprovider\n")==XUI_OK && xideConfigureEditorLanguage(editor,"custom-refresh")==XUI_OK && equivalent(editor));return 1;
}
int main(void)
{
    xui_context context=NULL;xui_widget editor=NULL;int okay=xuiCreate(&context)==XUI_OK && xuiCodeEditCreate(context,&editor,NULL)==XUI_OK;
    if(okay) okay=reservedWords() && xideRegisterLanguages(xuiCodeEditGetLanguageRegistry(editor))==XUI_OK && refreshCases(editor) && collapseAndSwitch(editor) && allocationFailures(editor) && largeEdits(context,editor) && cEdits(editor) && customProvider(editor);
    if(context) xuiDestroy(context);
    if(okay) printf("language_refresh_test passed: %zu checks; single lexical pass/body access bound, full-cache/provider equivalence, empty/Unicode/CRLF/CR/multiline/incomplete/1MiB, collapse preservation and moved expansion, raw language switch, custom providers, all XRT array-operation failures and recovery.\n",checks);
    return okay ? 0 : 1;
}
