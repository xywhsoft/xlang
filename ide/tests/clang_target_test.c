/* Exercise the same queue, compiler probe, output guard and publisher as the
 * target commands. This is opt-in because it needs three registered SDKs. */
#include "services/tasks.h"
#include "platform/path.h"
#include <stdio.h>
#include <string.h>
#include <windows.h>

int main(int argc, char **argv)
{
    if (argc != 3) return 2;
    const char *names[] = {"win_x64","linux_x64","android_arm64"};
    xide_tasks *queue = xideTasksCreate();
    if (!queue) return 2;
    int ok = 1;
    for (int i=0; i<3 && ok; i++) {
        xide_model_error error={0};
        xide_task_info info={0};
        xideTasksSetBuildTarget(queue,i+1);
        xide_task *task=xideTasksBuildFileGuarded(queue,argv[1],argv[2],0,NULL,&error);
        xideTasksSetBuildTarget(queue,0);
        if (!task) { fprintf(stderr,"%s\n",error.message);ok=0;break; }
        ULONGLONG deadline=GetTickCount64()+360000;
        do {
            xideTasksPoll(queue);
            xideTaskInfo(task,&info);
            if (info.state>=XIDE_TASK_SUCCEEDED) break;
            Sleep(15);
        } while (GetTickCount64()<deadline);
        const char* path=xideTaskOutput(task);
        ok=info.state==XIDE_TASK_SUCCEEDED && info.built && !info.ran &&
            path && strstr(path,names[i]) && xidePathExists(path);
        if (ok) printf("OK %s %s\n",names[i],path);
        else {
            uint64 cursor=0,drop=0;
            char text[4096];
            size_t n=xideTaskReadLog(task,&cursor,text,sizeof(text)-1,&drop);
            text[n]=0;
            fprintf(stderr,"%s\n%s\n",info.error,text);
        }
    }
    xideTasksDestroy(queue);
    return !ok;
}
