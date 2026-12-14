#include "services/tasks.h"
#include "model/release_layout.h"
#include "platform/path.h"
#include <stdio.h>
#include <string.h>
#include <windows.h>

/* Exercise the real task service with an externally supplied fixture. Caller
 * owns the temporary fixture and compares the resulting directory contents. */
int main(int argc,char** argv)
{
    if(argc!=5)return 2;
    xide_model_error error={0};
    xide_workspace ws={0};xide_project local={0};
    xide_tasks* queue=xideTasksCreate();
    xide_task* task=NULL;
    int run=!strcmp(argv[3],"run");
    int ok=0;
    if(!queue)return 2;
    if(xidePathHasExtension(argv[2],".xlw")) {
        if(!xideWorkspaceLoad(&ws,argv[2],&error))goto done;
        xide_project* project=xideWorkspaceFindProject(&ws,ws.startupProject);
        if(!project)goto done;
        task=xideTasksBuildInWorkspace(queue,&ws,project,NULL,argv[1],run,NULL,&error);
    } else if(xidePathHasExtension(argv[2],".xlp")) {
        if(!xideProjectLoad(&local,argv[2],&error))goto done;
        task=xideTasksBuild(queue,&local,NULL,argv[1],run,&error);
    } else task=xideTasksBuildFileGuarded(queue,argv[2],argv[1],run,NULL,&error);
    if(!task)goto done;
    xide_task_info info={0};
    ULONGLONG until=GetTickCount64()+120000;
    do {
        xideTasksPoll(queue); xideTaskInfo(task,&info);
        if(info.phase==XIDE_TASK_DONE)break;
        Sleep(5);
    } while(GetTickCount64()<until);
    uint64_t cursor=0,dropped=0;
    char buf[8192];size_t n=0;
    while((n=xideTaskReadLog(task,&cursor,buf,sizeof(buf),&dropped)))fwrite(buf,1,n,stdout);
    fprintf(stderr,"Output %s\n%s\n",xideTaskOutput(task),info.error);
    ok=info.state==XIDE_TASK_SUCCEEDED && info.built && info.ran==run &&
        info.inputsVerified && xidePathLexicalEqual(xideTaskOutput(task),argv[4]);
done:
    if(*error.message)fprintf(stderr,"%s\n",error.message);
    xideTasksDestroy(queue);xideWorkspaceClear(&ws);xideProjectClear(&local);
    return ok?0:1;
}
