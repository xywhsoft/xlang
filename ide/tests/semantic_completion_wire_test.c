#include "services/semantic_completion.h"
#include <stdio.h>
#include <string.h>

#define CHECK(expr) do { if(!(expr)) { \
 fprintf(stderr,"semantic_completion_wire_test:%d: %s\n",__LINE__,#expr); return 0; \
} } while(0)

enum { WIRE_LIMIT=7*1024*1024-16*1024, MAX_DETAIL=8192 };

static xvalue* get(const xvalue* object,const char* name)
{ return xrtValueObjectGet(object,xrtStrView(name)); }

static int setDetail(xvalue* row,size_t wireBytes)
{
 char detail[MAX_DETAIL];
 size_t escaped=wireBytes/6,plain=wireBytes%6;
 if(!wireBytes || escaped+plain>sizeof(detail)) return 0;
 memset(detail,1,escaped);
 memset(detail+escaped,'a',plain);
 return xrtValueObjectSetNew(row,XRT_STR_LITERAL("canonicalType"),
   xrtValueString((xstrview){detail,escaped+plain}));
}

static int jsonSize(const xvalue* value,size_t* size)
{
 char* text=xrtJsonStringify(value,false,size);
 if(!text) return 0;
 xrtFree(text);
 return 1;
}

static int checkLimit(const xide_semantic_source* sources,int shared)
{
 xvalue* query=xrtJsonParse(XRT_STR_LITERAL(
   "{\"schema\":1,\"scope\":\"cursor-query\",\"complete\":true,\"checkedCompilation\":false,"
   "\"offsetEncoding\":\"utf-8-after-bom\",\"columnEncoding\":\"unicode-scalar-1-based\","
   "\"rangeConvention\":\"half-open\",\"sourceId\":1,\"offset\":5,\"prefix\":\"\",\"error\":null,"
   "\"replacementRange\":{\"startOffset\":5,\"endOffset\":5,\"startLine\":1,\"endLine\":1,"
   "\"startColumn\":6,\"endColumn\":6},\"items\":[]}"));
 xvalue* row=xrtJsonParse(XRT_STR_LITERAL(
   "{\"name\":\"member\",\"kind\":\"field\",\"symbolId\":17,\"selectionSourceId\":2,"
   "\"selectionRange\":{\"startOffset\":0,\"endOffset\":6,\"startLine\":1,\"endLine\":1,"
   "\"startColumn\":1,\"endColumn\":7}}"));
 CHECK(query && row && setDetail(row,MAX_DETAIL*6));
 const struct {const char* text;int allowed;} blank[]={
  {"plus()",1},{"f(1, )",1},{"plus(,7)",1},{"plus(x)",0},{"plus( 7)",0},{"plus(+)",0},
  {"name )",0},{"fn(7 )",0},{"fn(/* */)",0},{"fn(// text",0},
  {"xx = ",1},{"x += )",1},{"x == ;",1},{"x or ",1},{"xx = 7",0},{"x += name",0},
  {"if    then return 1 end",1},{"x in ",1},{"if   then",0},{"if    then2",0},{"if    then名",0},
  {"item[]",1},{"arr?[]",1},{"[1,  ]",1},{"{1:  }",1},{"abc{ : 7}",1},
  {"f(); ;",1},{"f(); /* ; */\n",1},{"f(); /* ; */ value",0},{"f(); // note\n",1},
  {"f(); );",0},{"f(); /* unfinished",0},{"/* ; \n*/",0},{"aa ; name",0},
  {"item[0]",0},{"item[ zz]",0},{"abc::",0},{"abc: ",0},{"//  [",0},{"/*  [",0},{"\"abc[",0},
  {"if   true",0},{"aif  ",0},{"//if ",0},{"\"if  ",0},{"in   1",0},
  {"//  =",0},{"/*  +",0},{"\"ab +",0},{"xx = +7",0}
 };
 for(size_t i=0;i<sizeof(blank)/sizeof(*blank);++i){
  xide_semantic_source input={sources[0].path,blank[i].text,1,0};
  xide_model_error failure={0};
  xvalue* response=xideSemanticCompletion(query,&input,NULL,1,input.path,5,7,1,shared,&failure);
  CHECK(blank[i].allowed ? response!=NULL : !response && failure.code==XIDE_MODEL_INVALID);
  xrtValueRelease(response);
 }
 xvalue* items=get(query,"items");
 CHECK(items && xrtValueArrayAppend(items,row));
 xide_model_error error={0};
 xvalue* result=xideSemanticCompletion(query,sources,NULL,2,sources[0].path,5,7,1,shared,&error);
 size_t single=0,singleResult=0;
 CHECK(result && jsonSize(result,&singleResult));
 const xvalue* item=xrtValueArrayGet(get(result,"items"),0);
 CHECK(item && jsonSize(item,&single));
 CHECK(!!get(result,"itemDefaults")==shared && !!get(item,"textEdit")==!shared);
 CHECK(xrtValueObjectSetNew(row,XRT_STR_LITERAL("name"),xrtValueString(XRT_STR_LITERAL("different"))));
 xstrview label={0},filter={0};
 CHECK(xrtValueGetString(get(item,"label"),&label) && !strcmp(label.Data,"member"));
 CHECK(xrtValueGetString(get(item,"filterText"),&filter) && !strcmp(filter.Data,"member"));
 if(!shared) {
  xstrview replacement={0};
  CHECK(xrtValueGetString(get(get(item,"textEdit"),"newText"),&replacement) && !strcmp(replacement.Data,"member"));
 }
 CHECK(xrtValueObjectSetNew(row,XRT_STR_LITERAL("name"),xrtValueString(XRT_STR_LITERAL("member"))));
 const xvalue* location=get(get(item,"data"),"declaration");
 xstrview uri={0};
 CHECK(location && xrtValueGetString(get(location,"uri"),&uri));
 CHECK(strstr(uri.Data,"%20%23") && strstr(uri.Data,"%F0%9F%98%80"));
 CHECK(single>MAX_DETAIL*6 && singleResult>single);
 xrtValueRelease(result);

 /* Same labels, symbols, locations and four-digit sort keys keep the fixed
    portion of each item equal. Split the remainder across two detail values. */
 size_t fullRows=WIRE_LIMIT/(single+1)-1;
 size_t overhead=single+1-MAX_DETAIL*6;
 size_t extra=WIRE_LIMIT-fullRows*(single+1)-2*overhead;
 for(size_t i=1;i<fullRows;++i) CHECK(xrtValueArrayAppend(items,row));
 xvalue* penultimate=xrtValueDeepClone(row);
 xvalue* last=xrtValueDeepClone(row);
 CHECK(penultimate && last && setDetail(penultimate,extra/2) && setDetail(last,extra-extra/2));
 CHECK(xrtValueArrayAppend(items,penultimate) && xrtValueArrayAppend(items,last));

 result=xideSemanticCompletion(query,sources,NULL,2,sources[0].path,5,7,1,shared,&error);
 size_t actual=0;
 CHECK(result && xrtValueCount(get(result,"items"))==fullRows+2 && jsonSize(result,&actual));
 CHECK(actual==singleResult-single+WIRE_LIMIT-1);
 xrtValueRelease(result);

 CHECK(setDetail(last,extra-extra/2+1));
 result=xideSemanticCompletion(query,sources,NULL,2,sources[0].path,5,7,1,shared,&error);
 CHECK(!result && error.code==XIDE_MODEL_INVALID);
 xrtValueRelease(last);
 xrtValueRelease(penultimate);
 xrtValueRelease(row);
 xrtValueRelease(query);
 return 1;
}

static int checkSparseRanges(const char* entry,int bom,int shared)
{
 /* Start on line one, then jump twice over mixed newlines. The first
    character of each target line occupies two UTF-16 code units. */
 char bytes[1200],json[1600],gap[401];
 memset(gap,'x',sizeof(gap)-1);gap[sizeof(gap)-1]=0;
 int length=snprintf(bytes,sizeof(bytes),"%smember\r\n%s\r😀中memberVar\n%s\r\n😀a.me_",
                     bom ? "\xef\xbb\xbf" : "",gap,gap);
 CHECK(length>0 && (size_t)length<sizeof(bytes));
 xls_text* index=xlsTextCreate(bytes,(size_t)length,sizeof(bytes),NULL);
 CHECK(index && xlsTextLines(index)==5);
 const char* text=xlsTextData(index)+(bom ? 3 : 0);
 int declared=(int)(strstr(text,"memberVar")-text),start=(int)(strstr(text,"me_")-text);
 int written=snprintf(json,sizeof(json),
   "{\"schema\":1,\"scope\":\"cursor-query\",\"complete\":true,\"checkedCompilation\":false,"
   "\"offsetEncoding\":\"utf-8-after-bom\",\"columnEncoding\":\"unicode-scalar-1-based\","
   "\"rangeConvention\":\"half-open\",\"sourceId\":1,\"offset\":%d,\"prefix\":\"me\",\"error\":null,"
   "\"replacementRange\":{\"startOffset\":%d,\"endOffset\":%d,\"startLine\":5,\"endLine\":5,"
   "\"startColumn\":4,\"endColumn\":7},\"items\":["
   "{\"name\":\"memberVar\",\"kind\":\"variable\",\"canonicalType\":\"int\",\"symbolId\":18,\"selectionSourceId\":1,"
   "\"selectionRange\":{\"startOffset\":%d,\"endOffset\":%d,\"startLine\":3,\"endLine\":3,"
   "\"startColumn\":3,\"endColumn\":12}},"
   "{\"name\":\"member\",\"kind\":\"field\",\"canonicalType\":null,\"symbolId\":17,\"selectionSourceId\":1,"
   "\"selectionRange\":{\"startOffset\":0,\"endOffset\":6,\"startLine\":1,\"endLine\":1,"
   "\"startColumn\":1,\"endColumn\":7}}]}",start+2,start,start+3,declared,declared+9);
 CHECK(written>0 && (size_t)written<sizeof(json));
 xvalue* query=xrtJsonParse(xrtStrView(json));CHECK(query);
 xide_model_error error={0};
 const xls_text* indexes[]={index};
 xide_semantic_source source={entry,text,1,bom};
 xvalue* linear=xideSemanticCompletion(query,&source,NULL,1,entry,start+2,9,1,shared,&error);
 CHECK(linear);
 const xvalue* items=get(linear,"items");
 const xvalue* decl=get(get(xrtValueArrayGet(items,0),"data"),"declaration");
 const xvalue* first=get(get(xrtValueArrayGet(items,1),"data"),"declaration");
 int64 n;
 CHECK(xrtValueGetInt(get(get(get(decl,"range"),"start"),"character"),&n) && n==3);
 CHECK(xrtValueGetInt(get(get(get(first,"range"),"start"),"character"),&n) && n==bom);
 CHECK(xrtValueGetInt(get(get(get(linear,"replacementRange"),"start"),"character"),&n) && n==4);
 char* expected=xrtJsonStringify(linear,false,NULL);CHECK(expected);
 for(int copy=0;copy<2;++copy) {
  source.text=copy ? bytes+(bom ? 3 : 0) : text;
  xvalue* value=xideSemanticCompletion(query,&source,indexes,1,entry,start+2,9,1,shared,&error);
  CHECK(value);
  char* actual=xrtJsonStringify(value,false,NULL);
  CHECK(actual && !strcmp(actual,expected));
  xrtFree(actual);xrtValueRelease(value);
 }
 source.text=text;
 xvalue* selection=get(xrtValueArrayGet(get(query,"items"),0),"selectionRange");
 const struct {const char* key;int wrong;} cases[]={
  {"startLine",2},{"startLine",4},{"endLine",1},{"endLine",6},{"startColumn",4},
  {"startOffset",7},{"startOffset",declared-6},{"startOffset",declared-1},{"endOffset",length+1}
 };
 for(size_t i=0;i<sizeof(cases)/sizeof(*cases);++i) {
  xstrview key=xrtStrView(cases[i].key);
  CHECK(xrtValueGetInt(xrtValueObjectGet(selection,key),&n));
  CHECK(xrtValueObjectSetNew(selection,key,xrtValueInt(cases[i].wrong)));
  CHECK(!xideSemanticCompletion(query,&source,indexes,1,entry,start+2,9,1,shared,&error));
  CHECK(error.code==XIDE_MODEL_INVALID && xrtValueObjectSetNew(selection,key,xrtValueInt(n)));
 }
 xrtFree(expected);xrtValueRelease(linear);xrtValueRelease(query);xlsTextRelease(index);
 return 1;
}

int main(void)
{
 char* entry=xrtPathAbs("main.xl");
 char* dependency=xrtPathAbs("dep #😀.xl");
 const xide_semantic_source sources[]={{entry,"root.",1,0},{dependency,"member",1,0}};
 int okay=entry && dependency && checkLimit(sources,0) && checkLimit(sources,1);
 for(int bom=0;bom<2 && okay;++bom) for(int shared=0;shared<2 && okay;++shared)
  okay=checkSparseRanges(entry,bom,shared);
 xrtFree(dependency);
 xrtFree(entry);
 if(okay) puts("semantic_completion_wire_test passed: completion limits and sparse ranges with BOM and shared text");
 return !okay;
}
