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

int main(void)
{
 char* entry=xrtPathAbs("main.xl");
 char* dependency=xrtPathAbs("dep #😀.xl");
 const xide_semantic_source sources[]={{entry,"root.",1,0},{dependency,"member",1,0}};
 int okay=entry && dependency && checkLimit(sources,0) && checkLimit(sources,1);
 xrtFree(dependency);
 xrtFree(entry);
 if(okay) puts("semantic_completion_wire_test passed");
 return !okay;
}
