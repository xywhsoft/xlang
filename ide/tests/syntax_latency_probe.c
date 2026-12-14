/* Diagnostic only. Isolate syntax refresh after progressive edits without a UI frame. */
#include "lang/languages.h"
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int matches(xui_widget edit)
{
    xui_code_language_t lang={0};
    xui_code_document doc=xuiCodeEditGetDocument(edit);
    int n=0,got=0;
    if(xuiCodeLanguageRegistryFind(xuiCodeEditGetLanguageRegistry(edit),xuiCodeEditGetLanguage(edit),&lang)!=XUI_OK ||
       xuiCodeLanguageLex(&lang,doc,0,-1,NULL,0,&n,NULL,0)!=XUI_OK || n<=0)return 0;
    xui_code_token_t* ref=calloc(n,sizeof(*ref));
    xui_code_token_t* actual=calloc(n,sizeof(*actual));
    int okay=ref && actual && xuiCodeLanguageLex(&lang,doc,0,-1,ref,n,&got,NULL,0)==XUI_OK && got==n &&
        xuiCodeTokenBufferGetTokens(xuiCodeEditGetTokenBuffer(edit),xuiCodeDocumentGetVersion(doc),actual,n,&got)==XUI_OK && got==n;
    for(int i=0;okay && i<n;++i)
        okay=ref[i].iStartOffset==actual[i].iStartOffset && ref[i].iEndOffset==actual[i].iEndOffset &&
            ref[i].iKind==actual[i].iKind && ref[i].iStyle==actual[i].iStyle && ref[i].iFlags==actual[i].iFlags;
    free(ref);
    free(actual);
    return okay;
}
#define REQUIRE(test) do {if(!(test)){fprintf(stderr,"syntax check at %d: %s\n",__LINE__,#test);goto done;}}while(0)
int main(int argc,char**argv)
{
    int rc=1;
    char* body=NULL;
    xui_context ui=NULL;
    xui_widget edit=NULL;
    FILE* file=argc==3 ? fopen(argv[1],"rb") : NULL;
    REQUIRE(file && !fseek(file,0,SEEK_END));
    long n=ftell(file);
    REQUIRE(n>0 && n<=8000000 && !fseek(file,0,SEEK_SET));
    body=malloc(n+1);
    REQUIRE(body && fread(body,1,n,file)==(size_t)n);
    body[n]=0;
    LARGE_INTEGER hz,begin,end;
    REQUIRE(QueryPerformanceFrequency(&hz));
    REQUIRE(xuiCreate(&ui)==XUI_OK && xuiCodeEditCreate(ui,&edit,NULL)==XUI_OK);
    REQUIRE(xideRegisterLanguages(xuiCodeEditGetLanguageRegistry(edit))==XUI_OK && xuiCodeEditSetText(edit,body)==XUI_OK);
    REQUIRE(xideConfigureEditorLanguage(edit,argv[2])==XUI_OK && matches(edit));
    xui_code_document doc=xuiCodeEditGetDocument(edit);
    int at=0,limit=0;
    REQUIRE(xuiCodeDocumentGetLineRange(doc,xuiCodeDocumentGetLineCount(doc)/2+2,&at,&limit)==XUI_OK && limit>at+16);
    at+=16;
    const char* expr="alue + data_测试 + (item1 * 4) - 23";
    int offsets[128]={0},count=0;
    for(int b=0;expr[b];){
        ++b;
        while(((unsigned char)expr[b]&0xc0)==0x80)++b;
        offsets[++count]=b;
    }
    const int trials=4;
    printf("%d %d\n",trials,count);
    for(int trial=-1;trial<trials;++trial){
        for(int back=0;back<2;++back){
            for(int j=0;j<count;++j){
                int k=back ? count-1-j : j;
                int size=offsets[k+1]-offsets[k];
                char unit[5]={0};
                if(!back)memcpy(unit,expr+offsets[k],size);
                int pos=at+offsets[k];
                REQUIRE(xuiCodeDocumentReplace(doc,pos,pos+(back ? size : 0),unit)==XUI_OK);
                QueryPerformanceCounter(&begin);
                int result=xideRefreshEditorSyntax(edit);
                QueryPerformanceCounter(&end);
                REQUIRE(result==XUI_OK);
                if(trial>=0)printf("%s %d %d %.6f\n",back ? "delete" : "type",trial,j,(end.QuadPart-begin.QuadPart)*1000.0/hz.QuadPart);
            }
            REQUIRE(matches(edit));
        }
        REQUIRE(!strcmp(body,xuiCodeDocumentGetText(doc)));
    }
    rc=0;
done:
    if(file)fclose(file);
    if(ui)xuiDestroy(ui);
    free(body);
    return rc;
}
