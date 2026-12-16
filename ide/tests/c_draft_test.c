#include "services/c_commands.h"
#include "services/c_language.c"
#include "platform/text_file.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(v) do { ++assertions; if(!(v)) { fprintf(stderr,"c_draft_test:%d: %s; %s\n",__LINE__,#v,error.message); failed=1; goto cleanup; } } while(0)
static int assertions;
static int writeText(const char* p,const char* t) { return xrtFileWriteAtomic(p,(xbytesview){(const unsigned char*)t,strlen(t)}); }
static int dump(const char* root,const char* name,const xvalue* value)
{ char* path=xidePathResolve(root,name); size_t n=0; char* json=xrtJsonStringify(value,true,&n); int ok=path && json && xrtFileWriteAtomic(path,(xbytesview){(unsigned char*)json,n}); free(path);xrtFree(json);return ok; }
static int contains(const xvalue* v,const char* expected)
{ size_t n=0; char* json=xrtJsonStringify(v,false,&n); int ok=json && strstr(json,expected);xrtFree(json);return ok; }
static int waitResult(xide_c_session* s,int id,xide_c_event* event)
{ uint64_t until=GetTickCount64()+15000; while(GetTickCount64()<until) { if(xideCSessionNext(s,event)) { if(event->kind==XIDE_C_RESULT && event->requestId==id) return 1; xideCEventClear(event); } if(xideCSessionState(s,NULL,0)>=XIDE_C_FAILED) return 0;Sleep(5); } return 0; }
static int ready(xide_c_session* s)
{
 uint64_t until=GetTickCount64()+15000;
 while(s && xideCSessionState(s,NULL,0)==XIDE_C_STARTING && GetTickCount64()<until) {
  xide_c_event ev={0}; if(xideCSessionNext(s,&ev)) xideCEventClear(&ev); else Sleep(5);
 }
 return s && xideCSessionState(s,NULL,0)==XIDE_C_READY;
}
static int member(xide_c_session* s,const char* text,const char* name,const char* root,const char* report)
{
 xide_c_event ev={0};xide_model_error error={0};
 int offset=(int)(strstr(text,"value.")-text)+6;
 int id=xideCSessionRequest(s,XIDE_C_COMPLETION,101,offset,&error);
 int ok=id>1 && waitResult(s,id,&ev) && dump(root,report,ev.message) && contains(cget(ev.message,"result"),name);
 xideCEventClear(&ev);return ok;
}
int main(int argc,char** argv)
{
 int failed=0; xide_model_error error={0}; xide_project project={0}; xvalue *commands=NULL,*originalCommands=NULL; xide_c_session *session=NULL,*other=NULL;
 char *root=NULL,*parent=NULL,*leaf=NULL,*entry=NULL,*xl=NULL,*manifest=NULL,*cache=NULL,*database=NULL,*local=NULL; char unique[120];
 CHECK(argc==3);snprintf(unique,sizeof(unique),"c-draft-%lu-%llu",GetCurrentProcessId(),(unsigned long long)GetTickCount64());
 root=xidePathResolve(argv[1],unique);parent=xidePathResolve(root,"types 空间😀.h");leaf=xidePathResolve(root,"leaf 空间😀.h");entry=xidePathResolve(root,"入口😀.c");xl=xidePathResolve(root,"main.xl");manifest=xidePathResolve(root,"项目.xlp");
 CHECK(root && parent && leaf && entry && xl && manifest && xrtDirCreateAll(root));
 const char* diskLeaf="#define FIELD_TYPE int\n";
 const char* parentText="#include \"leaf 空间😀.h\"\ntypedef struct Box { FIELD_TYPE field; } Box;\n";
 const char* entryText="#include \"types 空间😀.h\"\n/* 😀 */ double inspect(Box value) { return value.field; }\n";
 CHECK(writeText(parent,parentText) && writeText(leaf,diskLeaf) && writeText(entry,entryText) && writeText(xl,"func main(...) as int\n return 0\nend\n"));
 CHECK(xideProjectCreate(&project,manifest,"C 草稿快照",xl,&error) && xideProjectAddFile(&project,parent,"header",&error) && xideProjectAddFile(&project,leaf,"header",&error) && xideProjectAddFile(&project,entry,"c",&error));
 commands=xideCCommandsCreate(&project,NULL,NULL,&error);CHECK(commands);originalCommands=xrtValueDeepClone(commands);CHECK(originalCommands);
 char draft[]="typedef struct Box { int draft_only; } Box;\n";
 xide_c_document docs[]={{102,parent,draft,24},{101,entry,entryText,12}};
 session=xideCSessionStart(argv[2],root,commands,docs,2,&error);CHECK(ready(session));
 cache=ccopy(session->cache); database=xidePathResolve(cache,"compile_commands.json");local=xidePathResolve(root,"compile_commands.json");
 CHECK(cache && database && local && xideIoExists(database) && !xideIoExists(local));
 CHECK(xrtValueEqual(commands,originalCommands));
 draft[0]='X'; CHECK(session->documents[0].text[0]=='t');
 CHECK(member(session,entryText,"draft_only",root,"first.json"));
 /* A second IDE must get its own compile database and unsaved contents. */
 docs[0].text="typedef struct Box { int second_only; } Box;\n"; docs[0].version++;
 other=xideCSessionStart(argv[2],root,commands,docs,2,&error);
 CHECK(ready(other) && strcmp(cache,other->cache));
 CHECK(member(other,entryText,"second_only",root,"second.json"));
 CHECK(member(session,entryText,"draft_only",root,"first-again.json"));
 CHECK(xideCSessionUpdate(session,102,26,"typedef struct Box { int changed; } Box;\n",0));
 CHECK(xideCSessionUpdate(session,101,12,entryText,1));
 CHECK(member(session,entryText,"changed",root,"after-change.json"));
 CHECK(session->documents[1].wire>1 && session->documents[1].version==12);
 CHECK(member(other,entryText,"second_only",root,"independent.json"));
 xideCSessionDestroy(session);session=NULL;
 session=xideCSessionStart(argv[2],root,commands,docs,2,&error);
 CHECK(ready(session) && !strcmp(cache,session->cache));
 xide_text_file disk={0};CHECK(xideTextFileRead(parent,&disk,&error) && !strcmp(disk.text,parentText)); xideTextFileClear(&disk);
 CHECK(!xideIoExists(local));
 printf("cpp_ls drafts: %d checks passed\n",assertions);
cleanup:
 xideCSessionDestroy(session); xideCSessionDestroy(other);
 xideProjectClear(&project); xrtValueRelease(commands); xrtValueRelease(originalCommands);
 free(root);free(parent);free(leaf);free(entry);free(xl);free(manifest);free(cache);free(database);free(local);
 return failed;
}
