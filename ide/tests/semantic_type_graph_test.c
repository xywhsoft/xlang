#include "services/semantic_type_graph.h"
#include "platform/path.h"
#include <stdio.h>
#include <string.h>

static unsigned checks;
#define CHECK(expr) do {++checks;if(!(expr)){fprintf(stderr,"semantic_type_graph_test:%d: %s\n",__LINE__,#expr);return 0;}} while(0)

static const char library[]=
 "\xef\xbb\xbf" "export class 😀Base\r\n"
 " func read() as int\r\n return 1\r\n end\r\n"
 " func size() as int\r\n return 2\r\n end\r\nend\r\n"
 "export protocol Reader\r\n func read() as int\r\n func size() as int\r\nend\r\n"
 "export class Derived extends 😀Base\r\nend\r\n"
 "export class Leaf extends Derived\r\nend\r\n"
 "export class Sibling extends 😀Base\r\nend\r\n"
 "export class Unrelated\r\nend\r\n";
static const char entry[]=
 "import dep\n"
 "class Derived\nend\n"
 "typedef Alias = Derived\n"
 "func accept(Alias alias) as int\n return 0\nend\n"
 "func through(dep.Reader value) as int\n return value.read()+value.size()\nend\n"
 "func main(...) as int\n auto item=dep.Derived()\n auto leaf=dep.Leaf()\n"
 " auto local=Derived()\n int scalar=2\n return through(item)+through(leaf)+scalar\nend\n";

typedef struct fixture {
 xls_semantic_check* check;
 xls_projection_store* cache;
 xide_semantic_source sources[8];
 size_t count;
} fixture;

static int openFixture(fixture* f,const char* root,const xls_semantic_input* inputs,size_t count)
{
 f->check=xlsSemanticCheckCreate(root,inputs,count,1,NULL,NULL,NULL,0);
 CHECK(f->check);
 xls_check_info checked=xlsSemanticCheckInfo(f->check);
 if(!checked.accepted){
  for(size_t i=0;i<checked.diagnostics;++i){
   xls_check_diagnostic diag;
   if(xlsSemanticCheckDiagnostic(f->check,i,&diag))fprintf(stderr,"%s:%d: %s\n",diag.path,diag.line,diag.message);
  }
 }
 CHECK(checked.accepted);
 xls_inputs info;
 CHECK(xlsSemanticCheckInputs(f->check,&info) && info.sources<=8);
 f->count=info.sources;
 for(size_t i=0;i<f->count;++i){
  xls_check_source source;
  CHECK(xlsSemanticCheckSource(f->check,i,&source));
  int prefix=0;
  for(size_t j=0;j<count;++j){
   const xls_semantic_input* input=inputs+j;
   if(xidePathLexicalEqual(source.path,input->path))
    prefix=input->size>=3 && !memcmp(input->text,"\xef\xbb\xbf",3);
  }
  f->sources[i]=(xide_semantic_source){source.path,source.text,source.kind,prefix};
 }
 f->cache=xlsProjectionStoreCreate(32u*1024u*1024u);
 CHECK(f->cache);
 return 1;
}

static void closeFixture(fixture* f)
{xlsProjectionStoreDestroy(f->cache);xlsSemanticCheckDestroy(f->check);}

static int pointAt(xide_type_point* point,const char* path,const char* text,const char* needle,size_t skip)
{
 const char* at=strstr(text,needle);
 CHECK(at && skip<strlen(needle));
 *point=(xide_type_point){.path=path};
 CHECK(xideLspOffsetToPosition(text,(int)((at-text)+skip),&point->line,&point->character));
 return 1;
}

static int sameName(xide_type_item* item,const char* name)
{return item->name.Size==strlen(name) && !memcmp(item->name.Data,name,item->name.Size);}

static int neighbors(xide_type_graph* graph,size_t id,int subtypes,unsigned kind,const char** expected,size_t count)
{
 xide_type_view view;
 CHECK(xideSemanticTypeGraphNeighbors(graph,id,subtypes,&view));
 size_t matched=0;
 for(size_t i=0;i<view.count;++i){
  size_t at=SIZE_MAX;unsigned relation=0;xide_type_item item;
  CHECK(xideSemanticTypeGraphNeighborAt(&view,i,&at,&relation) && xideSemanticTypeGraphItem(graph,at,&item));
  if(relation&kind){
   CHECK(matched<count && sameName(&item,expected[matched]));
   ++matched;
  }
 }
 CHECK(matched==count);
 size_t at=0;unsigned relation=1;
 CHECK(!xideSemanticTypeGraphNeighborAt(&view,view.count,&at,&relation) && at==SIZE_MAX && !relation);
 return 1;
}

static xide_type_graph* capture(fixture* f,const xide_type_point* point,size_t* selected,size_t quota)
{
 return xideSemanticTypeGraphCreate(f->cache,f->check,f->sources,f->count,point,selected,quota,NULL,NULL,NULL);
}

static int cancelAfter(void* user)
{
 size_t* remaining=user;
 if(!*remaining)return 1;
 --*remaining;
 return 0;
}

static int run(void)
{
 char* directory=xrtPathAbs("build/type-graph");
 CHECK(directory && xrtDirCreateAll(directory));
 char* mainPath=xrtPathJoin(directory,"入口😀.xl"),*dep=xrtPathJoin(directory,"dep.xl");
 CHECK(mainPath && dep);
 xls_semantic_input inputs[]={{mainPath,entry,strlen(entry)},{dep,library,strlen(library)}};
 fixture f={0};CHECK(openFixture(&f,mainPath,inputs,2));
 xide_type_point point;
 CHECK(pointAt(&point,mainPath,entry,"item=dep.Derived",0));
 size_t child=SIZE_MAX;
 xide_type_graph* graph=capture(&f,&point,&child,XIDE_REFERENCE_BYTES);
 xide_type_graph_info info;
 CHECK(graph && xideSemanticTypeGraphInfo(graph,&info) && info.items==7 && info.relations>=5);
 xide_type_item childItem;
 CHECK(xideSemanticTypeGraphItem(graph,child,&childItem));
 CHECK(sameName(&childItem,"Derived") && xidePathLexicalEqual(childItem.path,dep));
 CHECK(childItem.kind==5 && childItem.identity.utf16Prefix);
 CHECK(neighbors(graph,child,0,XIDE_TYPE_EXTENDS,(const char*[]){"😀Base"},1));
 CHECK(neighbors(graph,child,1,XIDE_TYPE_EXTENDS,(const char*[]){"Leaf"},1));
 CHECK(neighbors(graph,child,0,XIDE_TYPE_PROTOCOL_WITNESS,(const char*[]){"Reader"},1));

 CHECK(pointAt(&point,dep,library,"😀Base",0));
 size_t base=SIZE_MAX;
 xide_type_graph* again=capture(&f,&point,&base,info.bytes);
 xide_type_item baseItem;
 CHECK(again && xideSemanticTypeGraphItem(again,base,&baseItem) && sameName(&baseItem,"😀Base"));
 CHECK(baseItem.selection.start.line==0 && baseItem.selection.start.character==point.character &&
       baseItem.selection.end.character-point.character==6);
 CHECK(baseItem.selection.start.offset==point.character-1 && baseItem.range.start.offset<=baseItem.selection.start.offset &&
       baseItem.range.end.offset>=baseItem.selection.end.offset);
 CHECK(neighbors(again,base,1,XIDE_TYPE_EXTENDS,(const char*[]){"Derived","Sibling"},2));
 CHECK(neighbors(again,base,0,XIDE_TYPE_EXTENDS,NULL,0));
 xideSemanticTypeGraphRelease(again);
 size_t selected=0;
 CHECK(!capture(&f,&point,&selected,info.bytes-1) && selected==SIZE_MAX);
 for(size_t i=0;i<6;++i){
  size_t remaining=i;
  CHECK(!xideSemanticTypeGraphCreate(f.cache,f.check,f.sources,f.count,&point,&selected,info.bytes,
                                   cancelAfter,&remaining,NULL) && selected==SIZE_MAX);
 }
 CHECK(pointAt(&point,mainPath,entry,"scalar=2",0));
 again=capture(&f,&point,&selected,info.bytes);
 CHECK(again && selected==SIZE_MAX);
 xideSemanticTypeGraphRelease(again);
 CHECK(pointAt(&point,mainPath,entry,"local=Derived",0));
 again=capture(&f,&point,&selected,info.bytes);
 xide_type_item localItem;
 CHECK(again && xideSemanticTypeGraphItem(again,selected,&localItem) && xidePathLexicalEqual(localItem.path,mainPath));
 CHECK(neighbors(again,selected,0,XIDE_TYPE_EXTENDS,NULL,0));
 size_t local=selected;
 xideSemanticTypeGraphRelease(again);
 CHECK(pointAt(&point,mainPath,entry,"Alias alias",6));
 again=capture(&f,&point,&selected,info.bytes);
 CHECK(again && selected==local);
 xideSemanticTypeGraphRelease(again);
 CHECK(pointAt(&point,mainPath,entry,"Alias alias",0));
 again=capture(&f,&point,&selected,info.bytes);
 CHECK(again && selected==local);
 xideSemanticTypeGraphRelease(again);

 const xide_type_identity original=childItem.identity;
 xide_type_identity altered=original;
 altered.sha256[0]^=1u;
 CHECK(xideSemanticTypeGraphFind(graph,dep,&altered,&selected)==XIDE_REFERENCE_SOURCE_CHANGED && selected==SIZE_MAX);
 altered=original;altered.utf16Prefix=0;
 CHECK(xideSemanticTypeGraphFind(graph,dep,&altered,&selected)==XIDE_REFERENCE_SOURCE_CHANGED && selected==SIZE_MAX);
 altered=original;--altered.start;
 CHECK(xideSemanticTypeGraphFind(graph,dep,&altered,&selected)==XIDE_REFERENCE_MATCH && selected==SIZE_MAX);
 const char* saved=f.sources[0].text;f.sources[0].text="changed";
 CHECK(!capture(&f,NULL,NULL,info.bytes));
 f.sources[0].text=saved;
 xide_type_graph* retained=xideSemanticTypeGraphRetain(graph);
 xideSemanticTypeGraphRelease(graph);
 closeFixture(&f);
 CHECK(xideSemanticTypeGraphFind(retained,dep,&original,&selected)==XIDE_REFERENCE_MATCH && selected==child);
 CHECK(xideSemanticTypeGraphItem(retained,child,&childItem) && sameName(&childItem,"Derived"));
 CHECK(neighbors(retained,child,1,XIDE_TYPE_EXTENDS,(const char*[]){"Leaf"},1));
 xideSemanticTypeGraphRelease(retained);
 xrtFree(dep);xrtFree(mainPath);xrtFree(directory);
 return 1;
}

int main(void)
{
 if(!run())return 1;
 printf("semantic_type_graph_test passed: %u checks\n",checks);
 return 0;
}
