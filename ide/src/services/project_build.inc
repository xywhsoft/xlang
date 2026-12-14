/* Resolve project references on the build worker, before the first compiler
 * process. The local queue owns the frozen requests, the initiating task owns
 * cancellation, and all DLLs share the initiating target's output directory. */
typedef struct project_plan {
    xide_task* root;
    xide_tasks* queue;
    xide_task* visited[XIDE_TASK_PENDING_LIMIT+1];
    xide_task* ordered[XIDE_TASK_PENDING_LIMIT];
    int walking[XIDE_TASK_PENDING_LIMIT+1];
    size_t count,ready;
} project_plan;

static int linkProjectOutput(xide_task* parent,const char* path)
{
    xide_strings* links=&parent->linkLibraries;
    for(size_t i=0;i<links->count;++i)
        if(xidePathLexicalEqual(links->items[i],path))return 1;
    char** items=realloc(links->items,(links->count+1)*sizeof(*items));
    if(!items)return 0;
    links->items=items;links->capacity=links->count+1;
    if(!(items[links->count]=copy(path)))return 0;
    ++links->count;
    return 1;
}
static int failProject(xide_task* root,const char* cause,const char* path)
{
    setFailure(root,"%s：%s",cause,path);return 0;
}
static int visitProject(project_plan* plan,size_t index)
{
    xide_task* current=plan->visited[index];
    xide_task* root=plan->root;
    plan->walking[index]=1;
    xvalue* ide=xrtValueObjectGet(current->source,view("ide"));
    xvalue* libraries=ide ? xrtValueObjectGet(ide,view("libraries")):NULL;
    for(size_t i=0;i<xrtValueCount(libraries);++i){
        xvalue* ref=xrtValueArrayGet(libraries,i);
        if(strcmp(deliveryText(ref,"kind"),"project"))continue;
        const char* relative=deliveryText(ref,"name");
        if(interrupted(root))return 0;
        char* path=xidePathResolve(current->directory,relative);
        if(!path || !xidePathHasExtension(path,".xlp")){
            free(path);return failProject(root,"请选择 DLL 工程清单",relative);
        }
        size_t found=0;
        while(found<plan->count && !xidePathEqual(plan->visited[found]->manifest,path))++found;
        if(found<plan->count && plan->walking[found]){
            setFailure(root,"工程循环引用：%s → %s",current->name,path);
            free(path);return 0;
        }
        if(found==plan->count){
            if(found>XIDE_TASK_PENDING_LIMIT){free(path);return failProject(root,"工程引用过多",relative);}
            xide_project project={0};xide_model_error error={0};
            int ok=xideProjectLoad(&project,path,&error);
            if(!ok || (strcmp(project.kind,"dll") && strcmp(project.kind,"shared"))){
                setFailure(root,"无法引用 %s，%s",path,ok ? "需要动态库工程。":error.message);
                xideProjectClear(&project);free(path);return 0;
            }
            const char* id=project.activeConfiguration;
            if(xideProjectFindConfiguration(&project,current->configurationId))id=current->configurationId;
            xide_task* child=startTask(plan->queue,NULL,&project,id,root->compiler,0,0,0,&root->pendingInputs,&error);
            xideProjectClear(&project);
            if(!child){
                setFailure(root,"无法准备引用工程 %s，%s",path,error.message);free(path);return 0;
            }
            for(size_t k=0;k<found;++k)if(xidePathLexicalEqual(child->output,plan->visited[k]->output)){
                setFailure(root,"工程输出重名：%s 与 %s",path,plan->visited[k]->manifest);
                free(path);return 0;
            }
            if(!addInput(root,path,1)){free(path);return 0;}
            plan->visited[plan->count++]=child;
            if(!visitProject(plan,found)){free(path);return 0;}
            plan->ordered[plan->ready++]=child;
        }
        free(path);
        if(!linkProjectOutput(current,plan->visited[found]->output))return 0;
    }
    plan->walking[index]=0;return 1;
}
static int compileProjectReferences(xide_task* root)
{
    if(root->parent || root->singleFile)return 1;
    xvalue* ide=xrtValueObjectGet(root->source,view("ide"));
    xvalue* libs=ide ? xrtValueObjectGet(ide,view("libraries")):NULL;
    size_t count=xrtValueCount(libs),i=0;
    for(;i<count;++i)if(!strcmp(deliveryText(xrtValueArrayGet(libs,i),"kind"),"project"))break;
    if(i==count)return 1;
    root->dependencies=xideTasksCreate();
    if(!root->dependencies)return 0;
    root->dependencies->batchRoot=root;
    project_plan plan={.root=root,.queue=root->dependencies,.count=1,.visited={root}};
    if(!visitProject(&plan,0) || !captureInputs(root,0))return 0;
    for(i=0;i<plan.ready;++i){
        if(interrupted(root))return 0;
        xide_task* child=plan.ordered[i];
        logText(root,"[引用工程] %s\n",child->manifest);
        child->began=GetTickCount64();child->info.state=XIDE_TASK_EXECUTING;
        taskWorker(child);
        uint64_t cursor=0,dropped=0;unsigned char bytes[8192];size_t length;
        while((length=xideTaskReadLog(child,&cursor,bytes,sizeof(bytes),&dropped))){
            EnterCriticalSection(&root->lock);ringAppend(&root->log,bytes,length);LeaveCriticalSection(&root->lock);
        }
        if(child->info.state!=XIDE_TASK_SUCCEEDED){
            setFailure(root,"引用工程 %s 构建失败，%s",child->name,child->info.error);
            return 0;
        }
        for(size_t k=0;k<child->inputCount;++k)if(!addInput(root,child->inputs[k].path,-1))return 0;
    }
    return !interrupted(root);
}
