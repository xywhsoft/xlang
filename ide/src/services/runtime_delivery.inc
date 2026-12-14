/* Deliver the actual compiler inputs and their import closure. Keep a
 * per-output-directory ownership record outside the distributed tree. */
#include "services/pe_dependencies.inc"
typedef struct delivery_entry {
    char *source,*path,*pending,*backup;
    char digest[65],old[65];
    int installed,displaced,obsolete,managed,program;
} delivery_entry;
typedef struct delivery_plan {
    xide_task* task;
    char *dir,*state;
    HANDLE lock;
    xvalue *previous,*next;
    delivery_entry* items;
    size_t count;
    struct delivery_plan* prior;
} delivery_plan;

static const char* deliveryText(const xvalue* row,const char* field)
{
    xstrview result;
    const xvalue* v=row ? xrtValueObjectGet(row,view(field)) : NULL;
    return v && xrtValueGetString(v,&result) && result.Size==strlen(result.Data) ? result.Data : "";
}
static void deliveryHex(const unsigned char hash[32],char result[65])
{
    for(size_t n=0;n<32;++n) snprintf(result+2*n,3,"%02x",hash[n]);
}
static int deliveryDigest(xide_task* task,const char* path,char result[65])
{
    xfile f=xideIoOpen(path,XFILE_READ);
    if(!f)return 0;
    unsigned char data[65536],digest[32]; xsha256 sha; xrtSha256Init(&sha);
    int okay=1;
    while(okay) {
        size_t n=0;
        okay=!interrupted(task) && xrtRead(f,data,sizeof(data),&n);
        if(!okay || !n) break;
        okay=xrtSha256Update(&sha,data,n);
    }
    if(!xrtClose(f) || !okay || !xrtSha256Final(&sha,digest))return 0;
    deliveryHex(digest,result);
    return 1;
}
static int deliveryBegin(delivery_plan* plan)
{
    plan->dir=xidePathDirectory(plan->task->output);
    if(!plan->dir)return 0;
    wchar_t* key=xidePathNativeWide(plan->dir);
    if(!key)return 0;
    CharLowerBuffW(key,(DWORD)wcslen(key));
    xsha256 sha;unsigned char digest[32];char hash[65];xrtSha256Init(&sha);
    int ok=xrtSha256Update(&sha,key,wcslen(key)*sizeof(*key)) && xrtSha256Final(&sha,digest);
    free(key); if(!ok)return 0;
    deliveryHex(digest,hash);
    char lock[100];snprintf(lock,sizeof(lock),"Local\\xlang-deliver-%s",hash);
    plan->lock=CreateMutexA(NULL,FALSE,lock);
    if(!plan->lock)return 0;
    DWORD status=WaitForSingleObject(plan->lock,5000);
    if(status!=WAIT_OBJECT_0 && status!=WAIT_ABANDONED) {
        CloseHandle(plan->lock); plan->lock=NULL;
        setFailure(plan->task,"另一个构建正在写入 %s，请稍后重试。",plan->dir);
        return 0;
    }
    wchar_t local[32768]; char user[32768]; char name[100];
    DWORD n=GetEnvironmentVariableW(L"LOCALAPPDATA",local,32768);
    if(!n || n>=32768 || !WideCharToMultiByte(CP_UTF8,0,local,-1,user,sizeof(user),NULL,NULL))return 0;
    char* root=xidePathResolveLexical(user,"xlang/ide/delivery");
    snprintf(name,sizeof(name),"%s.json",hash);
    if(root && xideIoCreateDirectories(root)) plan->state=xidePathResolveLexical(root,name);
    free(root); if(!plan->state)return 0;
    if(xideIoExists(plan->state)) {
        size_t size=0;unsigned char* text=xideIoReadAllLimit(plan->state,8*1024*1024,&size);
        if(text) plan->previous=xrtJsonParse((xstrview){(const char*)text,size});
        xrtFree(text);
    } else plan->previous=xrtValueArray();
    plan->next=xrtValueArray();
    return plan->previous && xrtValueIs(plan->previous,XVALUE_ARRAY) && plan->next;
}
static delivery_entry* deliveryFind(delivery_plan* p,const char* name)
{
    for(size_t i=0;i<p->count;++i)
        if(!_stricmp(xidePathFilename(p->items[i].path),name))return &p->items[i];
    return NULL;
}
static int deliveryAdd(delivery_plan* p,const char* source,const char* name,int program)
{
    if(!program && !deliveryLeaf(name))return 0;
    delivery_entry* known=deliveryFind(p,name);
    if(known) {
        if(!known->source || !source)return !source;
        if(xidePathEqual(source,known->source))return 1;
        char digest[65];
        if(deliveryDigest(p->task,source,digest) && !strcmp(known->digest,digest))return 1;
        setFailure(p->task,"同名依赖 %s 内容不同：%s / %s",name,known->source,source);return 0;
    }
    if(p->count>=512)return 0;
    delivery_entry* entries=realloc(p->items,(p->count+1)*sizeof(*entries));
    if(!entries)return 0;
    p->items=entries;delivery_entry* e=&entries[p->count++];memset(e,0,sizeof(*e));
    e->path=xidePathResolveLexical(p->dir,name);e->program=program;
    if(!e->path)return 0;
    if(!source) {e->obsolete=1;return 1;}
    e->source=copy(source);
    return e->source && deliveryDigest(p->task,source,e->digest);
}
static int systemLibrary(const char* name)
{
    if(!_strnicmp(name,"api-ms-win-",11) || !_strnicmp(name,"ext-ms-win-",11))return 1;
    wchar_t path[MAX_PATH+260];UINT n=GetSystemDirectoryW(path,MAX_PATH);
    if(!n || n>=MAX_PATH)return 0;
    path[n++]=L'\\';
    return MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,name,-1,path+n,256) &&
           GetFileAttributesW(path)!=INVALID_FILE_ATTRIBUTES;
}
static int importedLibrary(void* context,const char* parent,const char* name)
{
    delivery_plan* p=context;
    if(systemLibrary(name))return 1;
    char* dir=xidePathDirectory(parent);
    char* file=dir ? xidePathResolveLexical(dir,name) : NULL;
    free(dir);
    int ok=0;
    /* For the executable, prefer the verified package over any old sibling. */
    if(xidePathLexicalEqual(parent,p->task->artifact) && deliveryFind(p,name))ok=1;
    else if(file && xideIoExists(file))ok=deliveryAdd(p,file,name,0);
    else if(deliveryFind(p,name))ok=1;
    else {
        char* path=xidePathResolveLexical(p->dir,name);
        if(path && xideIoExists(path))ok=deliveryAdd(p,path,name,0);
        else setFailure(p->task,"无法完成构建，%s 需要 %s。请检查对应的 win_x64 扩展包。",xidePathFilename(parent),name);
        free(path);
    }
    free(file);return ok;
}
/* A variant switch can put both manifests into a single receipt. Resolve
 * load-only DLLs from the selected variant, not from every observed parent. */
static int collectPackage(delivery_plan* plan,const char* path)
{
    xide_task* task=plan->task;
    size_t size=0;
    unsigned char* raw=xideIoReadAllLimit(path,4*1024*1024,&size);
    size_t bom=raw && size>=3 && !memcmp(raw,"\xef\xbb\xbf",3) ? 3:0;
    xvalue* package=raw ? xrtJsonParse((xstrview){(const char*)raw+bom,size-bom}):NULL;
    xrtFree(raw);
    char* base=xidePathDirectory(path);
    int ok=package && base && xrtValueIs(package,XVALUE_OBJECT);
    xvalue* native=ok ? xrtValueObjectGet(package,view("native")):NULL;
    xvalue* variants=native ? xrtValueObjectGet(native,view("variants")):NULL;
    const char* variant=deliveryText(variants,"static");
    char* alternative=*variant ? xidePathResolveLexical(base,variant):NULL;
    int replaced=alternative && xideBuildInputsHasFile(task->buildInputs,alternative);
    free(alternative);
    const char* platform=deliveryText(native,"platform");
    if(!replaced && *platform && _stricmp(platform,XIDE_RELEASE_TARGET)){
        setFailure(task,"扩展包 %s 的目标是 %s，当前需要 " XIDE_RELEASE_TARGET "。",path,platform);
        ok=0;
    }
    xvalue* loads=ok && !replaced ? xrtValueObjectGet(package,view("loadlibs")):NULL;
    for(size_t i=0;ok && i<xrtValueCount(loads);++i){
        xstrview lib={0};
        ok=xrtValueGetString(xrtValueArrayGet(loads,i),&lib) && lib.Size && strlen(lib.Data)==lib.Size;
        if(!ok || !xidePathHasExtension(lib.Data,".dll"))continue;
        const char* name=xidePathFilename(lib.Data);
        if(name==lib.Data && systemLibrary(name))continue;
        char* file=xidePathResolveLexical(base,lib.Data);
        if(!file || !xideIoExists(file)){
            setFailure(task,"扩展 %s 缺少 %s，请修复 " XIDE_RELEASE_TARGET " 扩展包后重试。",deliveryText(package,"name"),name);
            ok=0;
        }else ok=deliveryAdd(plan,file,name,0);
        free(file);
        const char* hash=deliveryText(native,"sha256");
        if(ok && *hash && !_stricmp(name,deliveryText(native,"loadName"))){
            delivery_entry* entry=deliveryFind(plan,name);
            if(!entry || _stricmp(entry->digest,hash)){
                setFailure(task,"扩展 %s 的 %s 与包内校验值不符，请修复此版本的扩展包。",deliveryText(package,"name"),name);
                ok=0;
            }
        }
    }
    xrtValueRelease(package);free(base);
    if(!ok && !task->info.error[0])setFailure(task,"无法验证已选扩展包的运行依赖：%s",path);
    return ok;
}
static int collectDelivery(delivery_plan* p)
{
    xide_task* task=p->task;
    if(!deliveryAdd(p,task->artifact,xidePathFilename(task->output),1))return 0;
    if(!task->buildInputs)return 1; /* Legacy test/alternate toolchains. */
    for(size_t i=0;i<xideBuildInputsPathCount(task->buildInputs);++i) {
        const char* src=xideBuildInputsPath(task->buildInputs,i);
        const char* name=xidePathFilename(src);
        if(!_stricmp(name,"xlang.package.json") && xideBuildInputsHasFile(task->buildInputs,src)){
            if(!collectPackage(p,src))return 0;
            continue;
        }
        if(!deliveryLeaf(name) || systemLibrary(name) || !xideBuildInputsHasFile(task->buildInputs,src))continue;
        if(!deliveryAdd(p,src,name,0))return 0;
    }
    for(size_t i=0;i<p->count;++i) {
        const char* image=p->items[i].source;
        if(interrupted(task) || !walkImage(image,importedLibrary,p)) {
            if(!interrupted(task) && !task->info.error[0])setFailure(task,"无法验证 win_x64 运行文件 %s",image);
            return 0;
        }
    }
    return 1;
}
static int deliveryRecord(delivery_plan* p,delivery_entry* e)
{
    xvalue* row=xrtValueObject();
    int ok=row && setString(row,"file",xidePathFilename(e->path)) &&
        setString(row,"owner",xidePathFilename(p->task->output)) &&
        setString(row,"manifest",p->task->manifest) && setString(row,"entry",p->task->entry) &&
        setString(row,"managed",e->managed?"yes":"no") && setString(row,"digest",e->digest) &&
        xrtValueArrayAppend(p->next,row);
    xrtValueRelease(row);return ok;
}
static char* deliverySibling(delivery_plan* p,size_t n,const char* ext)
{
    char name[144];
    snprintf(name,sizeof(name),"%s-%zu.%s",xidePathFilename(p->task->artifact),n,ext);
    return xidePathResolveLexical(p->dir,name);
}
static int planDelivery(delivery_plan* p)
{
    xide_task* task=p->task;
    const char* owner=xidePathFilename(task->output);
    for(size_t i=0;i<xrtValueCount(p->previous);++i) {
        xvalue* row=xrtValueArrayGet(p->previous,i);
        const char* name=deliveryText(row,"file");
        const char* digest=deliveryText(row,"digest");
        int same=!_stricmp(deliveryText(row,"owner"),owner);
        int upgrade=task->singleFile ? xidePathLexicalEqual(task->entry,deliveryText(row,"entry")) :
            xidePathLexicalEqual(task->entry,deliveryText(row,"manifest"));
        if(same && !upgrade && !xidePathLexicalEqual(task->manifest,deliveryText(row,"manifest")) &&
           xideIoExists(task->output)) {
            setFailure(task,"输出文件已分配给另一工程：%s",task->output);return 0;
        }
        delivery_entry* e=deliveryFind(p,name);
        if(!same) {
            if(e && !e->obsolete && _stricmp(e->digest,digest)) {
                setFailure(task,"依赖 %s 与 %s 使用的版本冲突。",name,deliveryText(row,"owner"));return 0;
            }
            if(!xrtValueArrayAppend(p->next,row))return 0;
        } else if(!e && deliveryLeaf(name) && !strcmp(deliveryText(row,"managed"),"yes")) {
            if(!deliveryAdd(p,NULL,name,0))return 0;
        }
    }
    for(size_t i=0;i<p->count;++i) {
        delivery_entry* e=&p->items[i];
        int exists=xideIoExists(e->path),owned=0,other=0;
        if(exists && !deliveryDigest(task,e->path,e->old))return 0;
        for(size_t j=0;j<xrtValueCount(p->previous);++j) {
            xvalue* row=xrtValueArrayGet(p->previous,j);
            if(_stricmp(deliveryText(row,"file"),xidePathFilename(e->path)))continue;
            if(_stricmp(deliveryText(row,"owner"),owner))other=1;
            if(!strcmp(e->old,deliveryText(row,"digest")) &&
               !strcmp(deliveryText(row,"managed"),"yes"))owned=1;
        }
        if(e->obsolete) {
            if(!exists || other || !owned)continue;
        } else {
            int identical=exists && !strcmp(e->digest,e->old);
            if(exists && !identical && !owned && !e->program) {
                setFailure(task,"目标目录已有不同的 %s，已保留原文件。",xidePathFilename(e->path));return 0;
            }
            e->managed=owned || !exists || e->program;
            /* A referenced project's own output stays owned by that project. */
            if(!e->program && identical && xidePathEqual(e->source,e->path))continue;
            if(!deliveryRecord(p,e))return 0;
            if(identical && !e->program)continue;
        }
        if(!taskOutputValid(task,e->path))return 0;
        if(exists) {
            e->backup=deliverySibling(p,i,"bak");
            if(!e->backup || xideIoExists(e->backup))return 0;
        }
        if(!e->obsolete) {
            e->pending=e->program ? copy(task->artifact) : deliverySibling(p,i,"new");
            if(!e->pending)return 0;
            if(!e->program) {
                if(!xideIoCopy(e->source,e->pending,false)) {
                    free(e->pending);e->pending=NULL;
                    setFailure(task,"无法复制运行依赖 %s",e->source);return 0;
                }
                char digest[65];
                if(!deliveryDigest(task,e->pending,digest) || strcmp(digest,e->digest))return 0;
            }
        }
    }
    return 1;
}
static int installDelivery(delivery_plan* p)
{
    xide_task* task=p->task;
    /* Dependencies first, executable last. Backups stay on the same volume
     * until all selected inputs and the published bytes have been verified. */
    for(size_t n=p->count;n;--n) {
        delivery_entry* e=&p->items[n-1];
        if(interrupted(task))return 0;
        if(e->backup) {
            char current[65];
            if(!deliveryDigest(task,e->path,current) || strcmp(current,e->old) ||
               !xideIoMove(e->path,e->backup,false)) {
                setFailure(task,"无法替换 %s，文件已改变或正在使用。",e->path);return 0;
            }
            e->displaced=1;
        }
        if(e->pending) {
            if(!xideIoMove(e->pending,e->path,false)) {
                setFailure(task,"无法写入 %s，已停止构建。",e->path);return 0;
            }
            e->installed=1;
        }
    }
    for(size_t i=0;i<p->count;++i) {
        delivery_entry* e=&p->items[i];
        if(e->obsolete)continue;
        char digest[65];
        if(!deliveryDigest(task,e->path,digest) || strcmp(digest,e->digest))return 0;
    }
    xide_model_error error={0};
    if(task->buildInputs && !xideBuildInputsMoved(task->buildInputs,task->output,&error)) {
        if(error.message[0])setFailure(task,"%s",error.message);
        return 0;
    }
    if(interrupted(task))return 0;
    size_t length=0;char* json=xrtJsonStringify(p->next,false,&length);
    int ok=json && xideIoWriteAtomic(p->state,(xbytesview){(unsigned char*)json,length});
    xrtFree(json);return ok;
}
static char* deliverySummary(delivery_plan* p)
{
    size_t size=512+strlen(p->task->output)+strlen(p->task->workingDirectory);
    size_t count=0;
    for(size_t i=1;i<p->count;++i)if(!p->items[i].obsolete){
        size+=strlen(xidePathFilename(p->items[i].path))+strlen(p->items[i].source)+32;
        ++count;
    }
    char* text=malloc(size);
    if(!text)return NULL;
    size_t n=(size_t)snprintf(text,size,"输出文件  %s\n工作目录  %s\n\n运行依赖  %zu 个\n",
        p->task->output,p->task->workingDirectory,count);
    for(size_t i=1;i<p->count;++i){
        delivery_entry* e=&p->items[i];
        if(!e->obsolete)n+=(size_t)snprintf(text+n,size-n,"%s  ←  %s\n",xidePathFilename(e->path),e->source);
    }
    snprintf(text+n,size-n,"\n静态链接的代码已在程序内。外部数据和自行加载的插件请随目标目录保留。");
    return text;
}
static void finishDelivery(delivery_plan p,int ok)
{
    xide_task* task=p.task;
    for(size_t i=0;i<p.count;++i) {
        delivery_entry* e=&p.items[i];
        if(ok) {
            if(e->displaced)taskRemoveFile(e->backup);
            if(!e->program && !e->obsolete)logText(task,"[Runtime] %s ← %s\n",e->path,e->source);
        } else {
            if(e->installed)taskRemoveFile(e->path);
            if(e->displaced && !xideIoMove(e->backup,e->path,false))
                logText(task->parent ? task->parent:task,"[Recovery] %s → %s\n",e->backup,e->path);
        }
        if(e->pending && !e->installed)taskRemoveFile(e->pending);
        free(e->source);free(e->path);free(e->pending);free(e->backup);
    }
    if(p.lock) { ReleaseMutex(p.lock);CloseHandle(p.lock); }
    xrtValueRelease(p.previous);xrtValueRelease(p.next);
    free(p.items);free(p.state);free(p.dir);
}
static void finishProjectDeliveries(xide_task* root,int commit)
{
    while(root->provisional){
        delivery_plan* plan=root->provisional;
        root->provisional=plan->prior;
        if(!commit) {
            size_t length=0;
            char* json=xrtJsonStringify(plan->previous,false,&length);
            if(!json || !xideIoWriteAtomic(plan->state,(xbytesview){(unsigned char*)json,length}))
                logText(root,"[Recovery] 无法恢复运行文件记录 %s\n",plan->state);
            xrtFree(json);
        }
        finishDelivery(*plan,commit);free(plan);
    }
}
static int publishApplication(xide_task* task)
{
    delivery_plan p={.task=task};
    delivery_plan* saved=task->parent ? malloc(sizeof(*saved)):NULL;
    int ok=(!task->parent || saved) && deliveryBegin(&p) && collectDelivery(&p) &&
           planDelivery(&p) && validateBuildInputs(task) && installDelivery(&p);
    if(ok)task->deliverySummary=deliverySummary(&p);
    if(!ok && !interrupted(task) && !task->info.error[0])
        setFailure(task,"无法完成运行文件校验，请检查输出目录和扩展包。");
    if(ok && saved) {
        /* One worker builds the whole graph. Retain the directory lock and
           old images until the host and its dependencies are all verified. */
        p.prior=task->parent->provisional;
        *saved=p;task->parent->provisional=saved;
    }else{
        free(saved);finishDelivery(p,ok);
        if(!task->parent)finishProjectDeliveries(task,ok);
    }
    return ok;
}
