#include "protocol/lsp_wire.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(expr) do { if(!(expr)) { \
 fprintf(stderr,"lsp_wire_portable_test:%d: %s\n",__LINE__,#expr); return 0; \
} } while(0)

typedef struct sink { size_t expectedBytes; unsigned calls; } sink;
static int receive(xvalue* message,size_t length,void* user)
{
 sink* received=user;
 ++received->calls;
 const xstrview expected=XRT_STR_LITERAL("中😀");
 xstrview text={0};
 if(length!=received->expectedBytes ||
    !xrtValueGetString(xrtValueObjectGet(message,XRT_STR_LITERAL("text")),&text) ||
    !xrtStrEqual(text,expected)) return 0;
 xrtValueRelease(message);
 return 1;
}

static int framing(void)
{
 static const char body[]=" {\"text\":\"中😀\"} ";
 char frame[256];
 int length=snprintf(frame,sizeof(frame),
   "cOnTeNt-LeNgTh: %zu\r\ncOnTeNt-TyPe: application/vscode-jsonrpc; ChArSeT=\"UtF-8\"\r\n\r\n%s",
   sizeof(body)-1,body);
 CHECK(length>0 && (size_t)length<sizeof(frame));
 xide_lsp_stream stream={0};
 xide_model_error error={0};
 sink received={.expectedBytes=sizeof(body)-1};
 for(int i=0;i<length;++i) {
  CHECK(xideLspStreamFeedOwned(&stream,frame+i,1,receive,&received,&error));
 }
 CHECK(received.calls==1 && xideLspStreamEnd(&stream,&error));
 xideLspStreamClear(&stream);
 const char* invalid[]={
  "Content-Length: 2\r\ncontent-length: 2\r\n\r\n{}",
  "Content-Length: 2\r\nContent-Type: application/json; charset=UTF-16\r\n\r\n{}",
  "Content-Length: 4\r\n\r\n{\xc0\x80}",
  "Content-Length: 5\r\n\r\n{\xed\xa0\x80}",
  "Content-Length: 10\r\n\r\n{\"t\":\"\xc0\x80\"}",
  "Content-Length: 11\r\n\r\n{\"t\":\"\xed\xa0\x80\"}",
  "Content-Length: 6\r\n\r\n{} \xc0\x80 ",
  "Content-Length: 6\r\n\r\n{}//xx"
 };
 for(size_t i=0;i<sizeof(invalid)/sizeof(*invalid);++i) {
  CHECK(!xideLspStreamFeedOwned(&stream,invalid[i],strlen(invalid[i]),receive,&received,&error));
  CHECK(received.calls==1 && !xideLspStreamEnd(&stream,&error));
  xideLspStreamClear(&stream);
 }
 const char nulInString[]="Content-Length: 10\r\n\r\n{\"t\":\"\0x\"}";
 const char nulAfterObject[]="Content-Length: 4\r\n\r\n{}\0 ";
 const xstrview withNul[]={XRT_STR_LITERAL(nulInString),XRT_STR_LITERAL(nulAfterObject)};
 for(size_t i=0;i<sizeof(withNul)/sizeof(*withNul);++i) {
  CHECK(!xideLspStreamFeedOwned(&stream,withNul[i].Data,withNul[i].Size,receive,&received,&error));
  CHECK(received.calls==1 && !xideLspStreamEnd(&stream,&error));
  xideLspStreamClear(&stream);
 }
 return 1;
}

static int paths(void)
{
 xide_model_error error={0};
 static const struct { const char *input,*uri,*path; } cases[]={
#ifdef _WIN32
  {"C:/test/../中文/a #%.xl","file:///C:/%E4%B8%AD%E6%96%87/a%20%23%25.xl","C:/中文/a #%.xl"},
  {"\\\\server\\share\\x.xl","file://server/share/x.xl","//server/share/x.xl"},
  {"C:/","file:///C:/","C:/"}
#else
  {"/test/../中文/a #%.xl","file:///%E4%B8%AD%E6%96%87/a%20%23%25.xl","/中文/a #%.xl"},
  {"/tmp/a\\b\nc?.xl","file:///tmp/a%5Cb%0Ac%3F.xl","/tmp/a\\b\nc?.xl"},
  {"/","file:///","/"}
#endif
 };
 for(size_t i=0;i<sizeof(cases)/sizeof(*cases);++i) {
  char* uri=xideLspPathToUri(cases[i].input,&error);
  CHECK(uri && !strcmp(uri,cases[i].uri));
  char* path=xideLspUriToPath(uri,&error);
  CHECK(path && !strcmp(path,cases[i].path));
  free(uri);
  free(path);
 }
 const char* invalid[]={
  "file://","file://localhost","https://localhost/source.xl","file:///a.xl?x",
  "file:///a.xl#L1","file:///a\\b","file:///a%2Fb","file:///a%00b","file:///a%G0",
  "file:///a%","file:///a%F4%90%80%80","file:///a\nb",
#ifdef _WIN32
  "file:///C:/a%5Cb","file:///C:/a%0Ab"
#else
  "file://remote/tmp/a.xl","file://localhost.example/tmp/a.xl"
#endif
 };
 for(size_t i=0;i<sizeof(invalid)/sizeof(*invalid);++i) {
  CHECK(!xideLspUriToPath(invalid[i],&error));
 }
 CHECK(!xideLspPathToUri("relative/file.xl",&error));
#ifdef _WIN32
 char* local=xideLspUriToPath("FiLe://LOCALHOST/C:/src/a.xl",&error);
 CHECK(local && !strcmp(local,"C:/src/a.xl"));
#else
 CHECK(!xideLspPathToUri("C:/src/a.xl",&error));
 char* local=xideLspUriToPath("FiLe://LOCALHOST/src/a.xl",&error);
 CHECK(local && !strcmp(local,"/src/a.xl"));
#endif
 free(local);
 return 1;
}

static int positions(void)
{
 const char* text="a😀\r\n中\n";
 int offset=-1,line=-1,column=-1;
 CHECK(xideLspPositionToOffset(text,0,3,&offset) && offset==5);
 CHECK(!xideLspPositionToOffset(text,0,2,&offset));
 CHECK(!xideLspOffsetToPosition(text,6,&line,&column));
 CHECK(xideLspOffsetToPosition(text,10,&line,&column) && line==1 && column==1);
 CHECK(!xideLspPositionToOffset("\xf4\x90\x80\x80",0,0,&offset));
 CHECK(!xideLspPositionToOffset("\xed\xa0\x80",0,0,&offset));
 CHECK(!xideLspPositionToOffset("\xe4\xb8",0,0,&offset));
 return 1;
}

int main(void)
{
 if(!framing() || !paths() || !positions()) return 1;
 puts("lsp_wire_portable_test passed: framing, local file URIs and UTF-16 positions.");
 return 0;
}
