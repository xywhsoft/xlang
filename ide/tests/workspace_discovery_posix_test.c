#include "services/workspace_discovery.h"
#include "platform/file_io.h"
#include "platform/path.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static unsigned checks;
#define CHECK(expr) do { ++checks;if(!(expr)) { \
 fprintf(stderr,"workspace_discovery_posix_test:%d: %s\n",__LINE__,#expr);exit(1); \
} } while(0)

static char* child(const char* root,const char* name)
{
 char* path=xidePathResolveLexical(root,name);
 CHECK(path);
 return path;
}
static void writeText(const char* path,const char* text)
{
 char* directory=xidePathDirectory(path);
 CHECK(directory && xideIoCreateDirectories(directory));
 free(directory);
 CHECK(xideIoWriteAtomic(path,(xbytesview){(const unsigned char*)text,strlen(text)}));
}
static xide_workspace_folders* rootsOf(const char* path)
{
 xvalue* parameters=xrtValueObject();
 char* uri=xideLspPathToUri(path,NULL);
 CHECK(parameters && uri &&
       xrtValueObjectSetNew(parameters,XRT_STR_LITERAL("rootUri"),xrtValueString(xrtStrView(uri))));
 xide_workspace_folders* roots=xideWorkspaceFoldersRead(parameters,NULL);
 CHECK(roots && xideWorkspaceFoldersCount(roots)==1);
 free(uri);
 xrtValueRelease(parameters);
 return roots;
}
static int cancelNow(void* user) { return *(int*)user; }

static void paths(const char* base)
{
 char* target=child(base,"physical/target.xl");
 char* nested=child(base,"physical/nested");
 char* alias=child(base,"alias");
 char* hard=child(base,"hard.xl");
 char* spelling=child(base,"target.xl");
 writeText(target,"target");
 CHECK(xideIoCreateDirectories(nested));
 CHECK(symlink(nested,alias)==0 && link(target,hard)==0);
 char* real=xidePathResolve(base,"alias/../target.xl");
 char* lexical=xidePathResolveLexical(base,"alias/../target.xl");
 CHECK(real && lexical && !strcmp(real,target) && !strcmp(lexical,spelling));
 CHECK(xidePathIsDirectory(alias) && xidePathEqual(hard,target) && !xidePathLexicalEqual(hard,target));
 CHECK(!xidePathLexicalEqual("/tmp/Case.xl","/tmp/case.xl"));
 const char* pairs[]={target,hard,spelling};
 int cancelled=0;
 CHECK(!xidePathsDistinct(pairs,3,cancelNow,&cancelled));
 CHECK(!xidePathDistinctFrom(target,pairs+1,2));
 CHECK(xidePathsDistinct(pairs+1,2,cancelNow,&cancelled));
 cancelled=1;
 CHECK(!xidePathsDistinct(pairs+1,2,cancelNow,&cancelled));
 char* relative=xidePathRelative(base,target);
 CHECK(relative && !strcmp(relative,"physical/target.xl"));
 char* id=xideCreateId("file");
 CHECK(id && strlen(id)==41 && !strncmp(id,"file-",5) && id[19]=='4');
 free(id);free(relative);free(real);free(lexical);free(target);free(nested);free(alias);free(hard);free(spelling);
}

static void ready(void* event) { xrtEventSet(event); }
static xide_discovery_snapshot* discover(xide_workspace_discovery* service,xide_workspace_folders* roots,int expected)
{
 xevent event;
 CHECK(xrtEventInit(&event,0,0));
 xide_discovery_query* query=xideWorkspaceDiscoverySubmit(service,roots,NULL);
 CHECK(query && xideWorkspaceDiscoverySetWake(query,ready,&event));
 CHECK(xrtEventWaitFor(&event,5000)==XWAIT_OK);
 xide_discovery_work work={0};
 char error[512]={0};
 int state=xideWorkspaceDiscoveryResult(query,NULL,&work,error,sizeof(error));
 if(state!=expected)fprintf(stderr,"discovery state %d, expected %d, %s\n",state,expected,error);
 CHECK(state==expected && work.workerThread && work.workerThread!=xrtThreadCurrentId());
 xide_discovery_snapshot* snapshot=xideWorkspaceDiscoveryTake(query);
 CHECK((snapshot!=NULL)==(expected==XIDE_DISCOVERY_READY));
 xideWorkspaceDiscoveryQueryDestroy(query);
 CHECK(xrtEventUnit(&event));
 return snapshot;
}
typedef struct validation {xide_discovery_snapshot* snapshot;int cancelled,okay;} validation;
static int32 validateOnWorker(void* user)
{
 validation* task=user;
 task->okay=xideDiscoverySnapshotValidate(task->snapshot,cancelNow,&task->cancelled,NULL);
 return 0;
}
static int validate(xide_discovery_snapshot* snapshot,int cancelled)
{
 validation task={snapshot,cancelled,0};
 xthread* thread=xrtThreadCreate(validateOnWorker,&task,0);
 CHECK(thread && xrtThreadWaitFor(thread,5000)==XWAIT_OK);
 xrtThreadDestroy(thread);
 return task.okay;
}

int main(int argc,char** argv)
{
 CHECK(argc==2 && xrtPathIsAbs(argv[1]) && xidePathIsDirectory(argv[1]));
 paths(argv[1]);
 char* root=child(argv[1],"workspace");
 char* upper=child(root,"Main.xl");
 char* lower=child(root,"main.xl");
 char* loose=child(root,"中文\\工具.xl");
 char* ignored=child(root,".cache/broken.xlp");
 char* upperManifest=child(root,"App.xlp");
 char* lowerManifest=child(root,"app.xlp");
 char* workspace=child(root,"demo.xlw");
 static const char upperProject[]="{\"format\":\"xlang-project-1\",\"entry\":\"Main.xl\",\"ide\":{\"name\":\"Upper\"}}";
 static const char lowerProject[]="{\"format\":\"xlang-project-1\",\"entry\":\"main.xl\",\"ide\":{\"name\":\"Lower\"}}";
 static const char manifest[]="{\"format\":\"xlang-workspace-1\",\"name\":\"demo\",\"projects\":["
     "{\"id\":\"upper\",\"path\":\"App.xlp\"},{\"id\":\"lower\",\"path\":\"app.xlp\"}]}";
 static const char body[]="func main(...) as int\n return 0\nend\n";
 writeText(upper,body);writeText(lower,body);writeText(loose,body);writeText(ignored,"not JSON");
 writeText(upperManifest,upperProject);writeText(lowerManifest,lowerProject);writeText(workspace,manifest);
 CHECK(!xidePathEqual(upper,lower));
 xide_workspace_folders* roots=rootsOf(root);
 CHECK(xideWorkspaceDiscoveryRelevantPath(roots,upper));
 CHECK(!xideWorkspaceDiscoveryRelevantPath(roots,ignored));
 xide_workspace_discovery* service=xideWorkspaceDiscoveryCreate(NULL,NULL);
 CHECK(service);
 xide_discovery_snapshot* snapshot=discover(service,roots,XIDE_DISCOVERY_READY);
 xide_analysis_catalog* catalog=xideDiscoverySnapshotCatalog(snapshot);
 CHECK(xideAnalysisCatalogComplete(catalog) && xideAnalysisCatalogCount(catalog)==2 &&
       xideAnalysisCatalogFileCount(catalog)==1);
 const xls_context *upperContext=NULL,*lowerContext=NULL,*looseContext=NULL;
 CHECK(xideAnalysisCatalogFind(catalog,upper,&upperContext)==XIDE_ANALYSIS_PROJECT);
 CHECK(xideAnalysisCatalogFind(catalog,lower,&lowerContext)==XIDE_ANALYSIS_PROJECT);
 CHECK(upperContext!=lowerContext && !strcmp(xlsContextSpec(upperContext)->project,upperManifest) &&
       !strcmp(xlsContextSpec(lowerContext)->project,lowerManifest));
 CHECK(xideAnalysisCatalogFind(catalog,loose,&looseContext)==XIDE_ANALYSIS_UNOWNED && !looseContext);
 CHECK(!strcmp(xlsContextSpec(xideAnalysisCatalogFileAt(catalog,0))->entry,loose));
 CHECK(validate(snapshot,0)==XIDE_DISCOVERY_READY && validate(snapshot,1)==XIDE_DISCOVERY_CANCELLED &&
       !xideDiscoverySnapshotInvalidated(snapshot));
 writeText(upper,"func main(...) as int\n return 1\nend\n");
 CHECK(validate(snapshot,0)==XIDE_DISCOVERY_READY);
 char* added=child(root,"added.xl");
 writeText(added,body);
 CHECK(validate(snapshot,0)==XIDE_DISCOVERY_STALE && xideDiscoverySnapshotInvalidated(snapshot));
 xideDiscoverySnapshotRelease(snapshot);
 snapshot=discover(service,roots,XIDE_DISCOVERY_READY);
 CHECK(xideAnalysisCatalogFileCount(xideDiscoverySnapshotCatalog(snapshot))==2);
 writeText(upperManifest,"{\"format\":\"xlang-project-1\",\"entry\":\"Main.xl\",\"ide\":{\"name\":\"Other\"}}");
 CHECK(validate(snapshot,0)==XIDE_DISCOVERY_STALE && xideDiscoverySnapshotInvalidated(snapshot));
 xideDiscoverySnapshotRelease(snapshot);
 char* symlinkPath=child(root,"linked-dir");
 CHECK(symlink(argv[1],symlinkPath)==0);
 CHECK(!discover(service,roots,XIDE_DISCOVERY_FAILED));
 xideWorkspaceDiscoveryDestroy(service);
 xideWorkspaceFoldersRelease(roots);
 free(symlinkPath);free(added);free(workspace);free(upperManifest);free(lowerManifest);
 free(root);free(upper);free(lower);free(loose);free(ignored);
 printf("workspace_discovery_posix_test passed: %u checks on native paths, project ownership and discovery invalidation.\n",checks);
 return 0;
}
