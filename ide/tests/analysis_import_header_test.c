#include "analysis/import_header.h"
#include "analysis/import_sites.h"
#include <xrt.h>
#include <stdio.h>
#include <string.h>

static int stop(void* user){int* n=user;return --*n<=0;}
#define CHECK(expr) do{++checks;if(!(expr)){fprintf(stderr,"line %d: %s (%s)\n",__LINE__,#expr,error);return 1;}}while(0)
int main(void)
{
 unsigned checks=0;
 char error[256]={0};
 char *entry=xrtPathAbs("header.xl"),*dep=xrtPathAbs("dep.xl");
 CHECK(entry && dep);
 const char *source="\xef\xbb\xbf/* 中文😀 */\r\nimport /* a /* b */ c */ dep\r\nfunc main(...) as int\r\n return 2 +\r\nend\r\nimport missing\r\n";
 const char *target="export func value() as int\n return 1\nend\n";
 xls_semantic_input input[]={{entry,source,strlen(source)},{dep,target,strlen(target)}};
 xls_semantic_check* check=xlsImportHeaderCheck(NULL,entry,input,2,NULL,NULL,error,sizeof(error));
 CHECK(check && xlsSemanticCheckValidate(check));
 xls_check_info info=xlsSemanticCheckInfo(check);
 CHECK(!info.accepted && !info.hasIndex && !info.irTypes && !info.irNodes && !strcmp(info.phase,"dependencies"));
 xls_check_source row;
 CHECK(xlsSemanticCheckSource(check,0,&row) && !strcmp(row.path,entry) &&
       row.size==strlen(source)-3 && !memcmp(row.text,source+3,row.size));
 CHECK(xlsSemanticCheckSource(check,1,&row) && !strcmp(row.path,dep) && !strcmp(row.origin,"overlay"));
 const xls_module_graph* graph=xlsSemanticCheckModules(check);
 xls_import_site site;
 CHECK(xlsModuleGraphImportCount(graph)==1 && xlsModuleGraphImportAt(graph,0,&site));
 CHECK(!strcmp(site.importer,entry) && !strcmp(site.target,dep) &&
       site.start==(size_t)(strstr(source,"dep")-source)-3 && site.end==site.start+3);
 xlsSemanticCheckDestroy(check);
 int n=5;
 CHECK(!xlsImportHeaderCheck(NULL,entry,input,2,stop,&n,error,sizeof(error)) && n<=0);
 const char* good[]={"from dep import value\nfunc broken(\n","import dep; func incomplete(",
  "import dep\nimport ","import dep\n\"unterminated"};
 for(size_t i=0;i<sizeof(good)/sizeof(*good);++i){
  input[0]=(xls_semantic_input){entry,good[i],strlen(good[i])};
  check=xlsImportHeaderCheck(NULL,entry,input,2,NULL,NULL,error,sizeof(error));
  CHECK(check && xlsModuleGraphImportCount(xlsSemanticCheckModules(check))==1);
  xlsSemanticCheckDestroy(check);
 }
 const char* bad[]={"","import dep as\nfunc broken(","/* import dep */\nfunc broken(",
  "func main(\nimport dep\n","\"import dep\"\n"};
 for(size_t i=0;i<sizeof(bad)/sizeof(*bad);++i){
  input[0]=(xls_semantic_input){entry,bad[i],strlen(bad[i])};
  CHECK(!xlsImportHeaderCheck(NULL,entry,input,2,NULL,NULL,error,sizeof(error)));
 }
 const char* missing="import unknown_module_xyz\nfunc broken(";
 input[0]=(xls_semantic_input){entry,missing,strlen(missing)};
 check=xlsImportHeaderCheck(NULL,entry,input,2,NULL,NULL,error,sizeof(error));
 xls_check_inputs captured;
 CHECK(check && !xlsSemanticCheckModules(check) && !xlsSemanticCheckInfo(check).accepted);
 CHECK(xlsSemanticCheckInputs(check,&captured) && captured.probes>0 && xlsSemanticCheckValidate(check));
 xlsSemanticCheckDestroy(check);
 xrtFree(dep);xrtFree(entry);
 printf("analysis_import_header_test passed: %u checks\n",checks);
 return 0;
}
