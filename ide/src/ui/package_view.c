/* Project package management. All discovery, network access, solving and
 * writes belong to the SDK companion. The UI only owns a bounded JSON reply. */
#include "ui/package_view.h"
#include "ui/task_view.h"
#include "ui/debug_view.h"
#include "ui/workspace_view.h"
#include "ui/language_view.h"
#include "ui/completion_view.h"
#include "services/execution_target.h"
#include "platform/path.h"
#include "platform/process.h"
#include <windows.h>
#include <shellapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TRY(call) do { int rc_=(call); if(rc_!=XUI_OK)return rc_; } while(0)
#define REPLY_LIMIT (4u*1024u*1024u)
enum {
    SCOPE, TARGET, QUERY, LIST, DETAILS, STATUS, TITLE,
    SEARCH, ADD, UPDATE, REMOVE, RESTORE, LOCAL, PACK, PUBLISH, CREATOR, APPLY, CANCEL, CLOSE, COUNT
};
enum { INSTALLED, SDK, ONLINE };
enum { IDLE, READING, PREVIEW, CONFIRM, WRITING };
static const char* targetNames[]={"win_x64","linux_x64","android_arm64"};
static const char* captions[COUNT]={
    [SEARCH]="搜索 / 刷新",[ADD]="安装",[UPDATE]="更新",[REMOVE]="移除",[RESTORE]="恢复依赖",
    [LOCAL]="本地安装…",[PACK]="打包…",[PUBLISH]="提交审核…",[CREATOR]="创作中心",
    [APPLY]="确认应用",[CANCEL]="取消",[CLOSE]="关闭"
};

struct xide_package_view {
    xui_widget window,body,w[COUNT];
    char *project,*manifest,*directory,*helper,*argument,*output;
    xide_process* process;
    xvalue* catalog;
    char** rows;
    size_t count;
    int phase,action,scope,target,changing,cancelled,nativeConsent;
    char expected[65],message[1024];
    ULONGLONG started,smokeStart;
    int smoke;
};
typedef xide_package_view View;

/* A missing optional JSON field must not set an XRT callback error. */
static size_t itemsCount(const xvalue* v)
{
    return v && (xrtValueType(v)==XVALUE_ARRAY || xrtValueType(v)==XVALUE_OBJECT) ? xrtValueCount(v) : 0;
}
static xvalue* get(const xvalue* v,const char* key)
{ return v && xrtValueType(v)==XVALUE_OBJECT?xrtValueObjectGet(v,xrtStrView(key)):NULL; }
static const char* text(const xvalue* v,const char* key)
{
    xstrview s={0};
    xvalue* field=get(v,key);
    return field && xrtValueType(field)==XVALUE_STRING && xrtValueGetString(field,&s) && s.Size && !memchr(s.Data,0,s.Size)?s.Data:"";
}
static int64 number(const xvalue* v,const char* key)
{
    int64 n=0;
    xvalue* field=get(v,key);
    if(field && xrtValueType(field)==XVALUE_INT)xrtValueGetInt(field,&n);
    return n;
}
static int flag(const xvalue* v,const char* key)
{
    bool b=false;
    xvalue* field=get(v,key);
    return field && xrtValueType(field)==XVALUE_BOOL && xrtValueGetBool(field,&b) && b;
}
static const char* origin(const char* source)
{
    if(!strcmp(source,"sdk"))return "SDK";
    if(!strcmp(source,"local"))return "本地";
    return "在线";
}
static void status(View* v,const char* message)
{
    snprintf(v->message,sizeof(v->message),"%s",message);
    xuiLabelSetText(v->w[STATUS],v->message);
    xgeRenderRequest();
}
static void details(View* v,const char* value)
{ xuiTextEditSetText(v->w[DETAILS],value); }
static xide_project* project(xide_app* a)
{
    View* v=a->packageView;
    xide_project* p=v && v->project ? xideWorkspaceFindProject(&a->workspaceModel,v->project):NULL;
    return p && p->available && xidePathLexicalEqual(p->manifest,v->manifest)?p:NULL;
}
static int direct(const xide_project* p,const char* name)
{
    xvalue* refs=p?get(p->source,"packageReferences"):NULL;
    for(size_t i=0;i<itemsCount(refs);++i)
        if(!strcmp(text(xrtValueArrayGet(refs,i),"name"),name))return 1;
    return 0;
}
static int clean(xide_app* a,xide_project* p)
{
    if(!p || !p->available || p->dirty || xideWorkspaceViewHasDraft(a) ||
       xideTasksBusy(a->tasks) || xideTasksAdmissionHeld(a->tasks) || xideDebugActive(a))return 0;
    for(size_t i=0;i<a->documents.count;i++){
        xide_document* doc=a->documents.items[i];
        if(!doc->open || !doc->dirty || !doc->path)continue;
        if(xidePathLexicalEqual(doc->path,p->manifest))return 0;
        size_t n=strlen(p->manifest);
        if(!_strnicmp(doc->path,p->manifest,n) && !_stricmp(doc->path+n,".lock.json"))return 0;
    }
    return 1;
}
static xvalue* at(View* v,int i)
{
    if(i<0 || (size_t)i>=v->count)return NULL;
    return v->scope==INSTALLED?xrtValueObjectAt(v->catalog,(size_t)i,NULL):xrtValueArrayGet(v->catalog,(size_t)i);
}
static void enable(xide_app* a)
{
    View* v=a->packageView;
    int idle=v->phase==IDLE;
    for(int i=SCOPE;i<=CREATOR;++i)
        if(i<=LIST || i>=SEARCH)xuiWidgetSetEnabled(v->w[i],idle);
    xvalue* selected=at(v,xuiListViewGetSelected(v->w[LIST]));
    int installed=selected && v->scope==INSTALLED;
    int editable=installed && direct(project(a),text(selected,"name"));
    xuiWidgetSetEnabled(v->w[ADD],idle && selected && !installed);
    xuiWidgetSetEnabled(v->w[UPDATE],idle && editable && strcmp(text(selected,"source"),"local")!=0);
    xuiWidgetSetEnabled(v->w[REMOVE],idle && editable);
    xuiWidgetSetEnabled(v->w[QUERY],idle && v->scope!=INSTALLED);
    xuiButtonSetText(v->w[APPLY],v->phase==CONFIRM && v->nativeConsent?"允许原生代码":captions[APPLY]);
    xuiWidgetSetEnabled(v->w[APPLY],v->phase==CONFIRM);
    xuiWidgetSetEnabled(v->w[CANCEL],v->phase!=IDLE && v->phase!=WRITING);
    xuiWidgetSetEnabled(v->w[CLOSE],idle);
    xgeRenderRequest();
}
static void selected(xui_widget list,int i,void* user)
{
    (void)list;
    xide_app* a=user;View* v=a->packageView;
    if(v->changing || v->phase!=IDLE)return;
    xvalue* item=at(v,i);
    if(item){
        char out[4096],deps[1024]={0};
        const char* name=text(item,"name");
        xvalue* refs=get(item,"dependencies");
        size_t used=0;
        for(size_t j=0;j<itemsCount(refs)&&used<sizeof(deps);++j){
            xvalue* ref=xrtValueArrayGet(refs,j);
            used+=(size_t)snprintf(deps+used,sizeof(deps)-used,"%s%s@%s",j?"、":"",text(ref,"name"),text(ref,"version"));
        }
        if(v->scope==INSTALLED) {
            snprintf(out,sizeof(out),"%s  %s    %s依赖 · %s · ABI %s · %lld 字节%s\n依赖项　%s\nSHA-256　%s",
                     name,text(item,"version"),direct(project(a),name)?"直接":"间接",origin(text(item,"source")),
                     text(item,"abiVersion"),(long long)number(item,"bytes"),flag(item,"native") || number(item,"native")>0?" · 含原生代码":"",
                     *deps?deps:"无",text(item,"sha256"));
        } else {
            snprintf(out,sizeof(out),"%s  %s    ABI %s    %s\n%s\n%s%s%s",name,text(item,"version"),
                     text(item,"abiVersion"),text(item,"targets"),
                     v->scope==SDK?"随当前 SDK 提供。安装前可预览所需的全部依赖。":text(item,"description"),
                     v->scope==SDK?"":"许可证　",text(item,"license"),direct(project(a),name)?"    已在项目中直接引用":"");
        }
        details(v,out);
    }
    enable(a);
}
static void clearRows(View* v)
{
    for(size_t i=0;i<v->count;i++)free(v->rows[i]);
    free(v->rows);v->rows=NULL;v->count=0;
    xrtValueRelease(v->catalog);v->catalog=NULL;
}
static void resetRows(View* v)
{
    v->changing=1;xuiListViewSetItems(v->w[LIST],NULL,0);clearRows(v);v->changing=0;
    details(v,"");
}
static void catalog(xide_app* a,xvalue* data)
{
    View* v=a->packageView;
    resetRows(v);
    xvalue* items=v->scope==INSTALLED?get(get(data,"targets"),targetNames[v->target]):data;
    size_t count=itemsCount(items);
    if(!count){
        const char* hint=v->scope==INSTALLED?"当前目标没有已锁定的依赖。可切换至 SDK 或在线目录，也可以从本地归档安装。":"没有匹配项，请更换关键词或目标平台。";
        details(v,hint);status(v,"查询完成");return;
    }
    if(count>4096 || !(v->rows=calloc(count,sizeof(char*)))){status(v,"结果过多，请缩小查询范围。");return;}
    v->catalog=xrtValueRetain(items);v->count=count;
    for(size_t i=0;i<count;i++){
        xvalue* item=at(v,(int)i);
        const char* name=text(item,"name");
        v->rows[i]=malloc(512);
        if(!v->rows[i]){clearRows(v);status(v,"无法分配列表内存。");return;}
        const char* kind=v->scope==INSTALLED?(direct(project(a),name)?"直接":"间接"):(v->scope==SDK?"SDK":"在线");
        snprintf(v->rows[i],512,"  %s     %s   @ %s      %s",kind,name,text(item,"version"),
                 v->scope==INSTALLED?origin(text(item,"source")):text(item,"license"));
    }
    v->changing=1;
    int rc=xuiListViewSetItems(v->w[LIST],(const char**)v->rows,(int)count);
    if(rc==XUI_OK)xuiListViewSetSelected(v->w[LIST],0);
    v->changing=0;
    if(rc!=XUI_OK){clearRows(v);status(v,"列表更新失败。");return;}
    selected(NULL,0,a);
    char summary[192];
    snprintf(summary,sizeof(summary),"%s   ·   共 %zu 项%s",targetNames[v->target],count,v->scope==INSTALLED?"   ·   仅直接依赖可以更新或移除":"");
    status(v,summary);
}

static void resetOperation(View* v)
{
    free(v->argument);v->argument=NULL;
    free(v->output);v->output=NULL;
    v->phase=IDLE;v->expected[0]=0;v->nativeConsent=0;
}

static int start(xide_app* a,int phase)
{
    View* v=a->packageView;
    const char* args[20];
    size_t n=0;
    const char* command=NULL;
    int action=v->action;
    if(v->process)return 0;
    if(phase!=READING && !clean(a,project(a))){
        status(v,"项目或文档状态已变化，请先保存项目，并结束构建或调试。");return 0;
    }
    switch(action){
        case SEARCH:command=v->scope==INSTALLED?"list":"search";break;
        case ADD:case LOCAL:command="add";break;
        case UPDATE:command="update";break;
        case REMOVE:command="remove";break;
        case RESTORE:command="restore";break;
        case PACK:command="pack";break;
        case PUBLISH:command="publish";break;
        default:return 0;
    }
    args[n++]=command;
    if(v->argument && *v->argument)args[n++]=v->argument;
    args[n++]="--json";
    if(action==PACK) {
        if(!v->output)return 0;
        args[n++]="--out";args[n++]=v->output;
    }else if(action==PUBLISH){
        args[n++]="--submit";
    }else{
        args[n++]="--target";args[n++]=targetNames[v->target];
        if(action!=SEARCH || v->scope==INSTALLED){
            args[n++]="--project";args[n++]=v->manifest;
        }
        if((action==SEARCH || action==ADD) && v->scope==SDK){
            args[n++]="--source";args[n++]="sdk";
        }
    }
    if(phase==PREVIEW)args[n++]="--preview";
    if(phase==WRITING){
        if(strlen(v->expected)!=64)return 0;
        args[n++]="--expect";args[n++]=v->expected;
        if(v->nativeConsent && v->phase==CONFIRM)args[n++]="--allow-native";
    }
    char error[512]={0};
    xide_process_spec spec={.program=v->helper,.directory=v->directory,.arguments=args,
        .argumentCount=n,.separateStderr=1,.stdoutCapacity=REPLY_LIMIT};
    v->process=xideProcessStart(&spec,error,sizeof(error));
    if(!v->process){status(v,*error?error:"无法启动 xlpm.exe，请检查编译器目录。");return 0;}
    v->started=GetTickCount64();v->phase=phase;v->cancelled=0;
    status(v,phase==READING?"正在读取扩展库…":phase==PREVIEW?"正在解析依赖并校验归档…":"正在应用已确认的操作…");
    enable(a);
    return 1;
}
static void refresh(xide_app* a)
{
    View* v=a->packageView;
    if(v->phase!=IDLE || v->changing)return;
    resetOperation(v);resetRows(v);
    v->action=SEARCH;
    if(v->scope!=INSTALLED){
        const char* q=xuiEditGetText(v->w[QUERY]);
        if(q && *q)v->argument=_strdup(q);
    }
    start(a,READING);
    enable(a);
}
static void filterChanged(xui_widget w,int index,int value,void* user)
{
    (void)value;
    xide_app* a=user;
    View* v=a->packageView;
    if(v->changing || v->phase!=IDLE || index<0 || index>2)return;
    if(w==v->w[TARGET])v->target=index;
    else v->scope=index;
    refresh(a);
}
static int preview(View* v,xvalue* data)
{
    const char* digest=text(data,v->action==PACK?"sha256":"fingerprint");
    if(strlen(digest)!=64)return 0;
    memcpy(v->expected,digest,65);
    char out[8192];
    if(v->action==PACK) {
        snprintf(out,sizeof(out),"创建归档　%s\n%zu 个文件，%lld 字节%s\nSHA-256　%s",
                 v->output,itemsCount(get(data,"files")),(long long)number(data,"bytes"),
                 flag(data,"native")?"，含原生代码":"",digest);
    }else if(v->action==PUBLISH) {
        snprintf(out,sizeof(out),"送审　%s@%s　　%s　　%lld 字节%s\n%s\n归档将上传至 xge.xywhsoft.com，由管理员审核。",
                 text(data,"name"),text(data,"version"),text(data,"license"),(long long)number(data,"bytes"),
                 flag(data,"native")?"，含 C 源码，需要许可和链接核验":"",text(data,"description"));
    }else{
        xvalue* graph=get(get(get(data,"lock"),"targets"),targetNames[v->target]);
        if(!graph)return 0;
        size_t count=itemsCount(graph);
        long long bytes=0;
        for(size_t i=0;i<count;i++)bytes+=(long long)number(xrtValueObjectAt(graph,i,NULL),"bytes");
        size_t used=(size_t)snprintf(out,sizeof(out),"%s   %s   ·   应用后 %zu 个依赖，归档共 %lld 字节\n",
            captions[v->action],v->argument?v->argument:targetNames[v->target],count,bytes);
        /* A single edit can change dependencies on several locked targets.
         * Do not enable consent if any changed native input would be hidden. */
        xvalue* changes=get(data,"nativeChanges");
        for(size_t i=0;i<itemsCount(changes);i++){
            if(used>=sizeof(out)-512)return -1;
            xvalue* change=xrtValueArrayGet(changes,i);
            int wrote=snprintf(out+used,sizeof(out)-used,"原生代码    %s  %s@%s  ·  %s  ·  %s\nSHA-256  %s\n",
                text(change,"target"),text(change,"name"),text(change,"version"),origin(text(change,"source")),
                *text(change,"license")?text(change,"license"):"未声明许可证",text(change,"sha256"));
            if(wrote<0 || (size_t)wrote>=sizeof(out)-used)return -1;
            used+=(size_t)wrote;
        }
        v->nativeConsent=itemsCount(changes)>0;
        for(size_t i=0;i<count && used<sizeof(out)-512;i++){
            xvalue* node=xrtValueObjectAt(graph,i,NULL);
            used+=(size_t)snprintf(out+used,sizeof(out)-used,"%s  %s    %s  ·  ABI %s%s\n",text(node,"name"),text(node,"version"),
                origin(text(node,"source")),text(node,"abiVersion"),flag(node,"native")?"    含原生代码":"");
        }
    }
    details(v,out);
    status(v,v->nativeConsent?"仅允许可信来源。确认后会写入依赖，后续构建可包含这些原生代码。":
             v->action==PUBLISH?"确认后将使用当前 xlpm 会员登录提交审核。":"请核对预览。确认应用后才会写入文件。");
    return 1;
}

/* Replace only the project body. Its ID and the .xlw reference belong to
 * the workspace and must survive an external manifest refresh. */
static int reload(xide_app* a)
{
    View* v=a->packageView;
    xide_project* p=project(a);
    xide_model_error error={0};
    xide_project fresh={0};
    if(!p || p->dirty || !xideProjectLoad(&fresh,v->manifest,&error))return 0;
    fresh.id=p->id;p->id=NULL;
    fresh.referenceSource=p->referenceSource;p->referenceSource=NULL;
    xideProjectClear(p);*p=fresh;
    xide_document* doc=xideDocumentsFind(&a->documents,p->manifest);
    if(doc && doc->open && !doc->dirty)xideDocumentReload(doc,0,&error);
    if(xideWorkspaceViewRefresh(a)!=XUI_OK)return 0;
    xideLanguageViewConfigurationChanged(a);
    xideCompletionViewConfigurationChanged(a);
    return 1;
}
static void finished(xide_app* a,int phase,xvalue* result,const char* failure)
{
    View* v=a->packageView;
    xvalue* data=get(result,"data");
    v->phase=IDLE;
    if(v->cancelled){resetOperation(v);status(v,"操作已取消，项目未修改。");}
    else if(failure || !flag(result,"ok")){
        const char* why=text(result,"error");
        if(!*why)why=failure && *failure?failure:"无法读取 xlpm 响应，请检查 SDK 版本。";
        if(v->action==PUBLISH && (strstr(why,"login")||strstr(why,"401"))){
            details(v,"请在创作中心登录并上传，或通过 xl pm login --token-stdin 授权命令行客户端。");
        }
        if(v->action==RESTORE && strstr(why,"supply --source"))
            details(v,"本地包不在缓存中，请在命令行使用 xl pm restore --source <归档目录>。");
        status(v,why);resetOperation(v);
    }else if(phase==READING){
        catalog(a,data);
    }else if(phase==PREVIEW){
        int ready=preview(v,data);
        if(ready>0)v->phase=CONFIRM;
        else if(ready<0){resetOperation(v);status(v,"原生改动较多，无法完整显示。请在命令行分批审阅。");}
        else status(v,"预览缺少校验信息，请升级 xlpm。");
    }else if(v->action==PACK || v->action==PUBLISH){
        status(v,v->action==PACK?"打包完成。可选择“提交审核”上传该归档。":"已提交审核，可在创作中心查看进度。");
        resetOperation(v);
    }else{
        resetOperation(v);
        if(!reload(a)){status(v,"文件已写入，工程刷新失败，请重新打开项目。");enable(a);return;}
        v->changing=1;v->scope=INSTALLED;xuiComboBoxSetSelected(v->w[SCOPE],INSTALLED);v->changing=0;
        refresh(a);
    }
    enable(a);
}
void xidePackagePoll(xide_app* a)
{
    View* v=a->packageView;
    if(!v || !v->process)return;
    xide_process_info info={0};xideProcessGetInfo(v->process,&info);
    if(info.state!=XIDE_PROCESS_FINISHED){
        ULONGLONG seconds=(GetTickCount64()-v->started)/1000;
        if(seconds>0){
            char progress[192];
            snprintf(progress,sizeof(progress),"%s   ·   %llu 秒",v->cancelled?"正在取消":v->phase==WRITING?"正在应用变更":v->phase==READING?"正在读取扩展库":"正在解析和校验",seconds);
            if(strcmp(v->message,progress))status(v,progress);
        }
        xgeRenderRequest();
        return;
    }
    char* buf=malloc(REPLY_LIMIT+1);
    size_t size=0;
    if(buf)while(size<REPLY_LIMIT){
        size_t read=xideProcessRead(v->process,buf+size,REPLY_LIMIT-size);
        if(!read)break;
        size+=read;
    }
    char error[768]={0};
    xideProcessReadError(v->process,error,sizeof(error)-1);
    xideProcessDestroy(v->process);v->process=NULL;
    xerror* previous=xrtTakeError();
    xvalue* result=buf && size && !info.droppedBytes?xrtJsonParse(xrtStrViewN(buf,size)):NULL;
    xrtSetErrorTake(previous); /* Malformed helper output is reported in the dialog. */
    free(buf);
    const char* failure=info.droppedBytes?"返回内容过大，请缩小搜索范围。":
        !info.started || info.ioError || info.exit.Kind!=XPROCESS_EXIT_CODE || info.exit.Code?
        (*info.error?info.error:error):NULL;
    finished(a,v->phase,result,failure);
    xrtValueRelease(result);
}

static void saveArchive(xide_app* a,const char* path,void* unused)
{
    (void)unused;
    View* v=a->packageView;
    if(!path || v->phase!=IDLE || !v->argument)return;
    v->output=_strdup(path);
    if(v->output)start(a,PREVIEW);
}
static void choose(xide_app* a,const char* path,void* unused)
{
    (void)unused;
    View* v=a->packageView;
    if(!path || v->phase!=IDLE)return;
    v->argument=_strdup(path);
    if(!v->argument)return;
    if(v->action==PACK){
        xideFileDialogChoose(a,v->window,XUI_FILE_DIALOG_MODE_SAVE_FILE,"保存扩展库归档","xlang 扩展库|*.xlpkg",NULL,"xlpkg",saveArchive,NULL);
    }else start(a,PREVIEW);
}
static void clicked(xui_widget widget,void* user)
{
    xide_app* a=user;View* v=a->packageView;
    int id=SEARCH;
    while(id<COUNT && v->w[id]!=widget)++id;
    if(id==COUNT)return;
    if(id==CANCEL || id==CLOSE){
        if(v->phase==WRITING){status(v,"正在提交，完成后即可关闭。");return;}
        if(v->process){v->cancelled=1;xideProcessCancel(v->process);return;}
        if(id==CANCEL){
            resetOperation(v);
            selected(NULL,xuiListViewGetSelected(v->w[LIST]),a);
            status(v,"预览已取消。");
        }else{
            xideDialogSetOpen(v->window,0);xideActionsRefresh(a);
        }
        xgeRenderRequest();
        return;
    }
    if(v->phase==CONFIRM && id==APPLY){start(a,WRITING);return;}
    if(v->phase!=IDLE)return;
    if(id==SEARCH){refresh(a);return;}
    if(id==CREATOR){
        if((INT_PTR)ShellExecuteW(NULL,L"open",L"https://xge.xywhsoft.com/xlpm/creator",NULL,NULL,SW_SHOWNORMAL)<=32)
            status(v,"请访问 https://xge.xywhsoft.com/xlpm/creator");
        return;
    }
    resetOperation(v);
    v->action=id;
    if(id==LOCAL || id==PUBLISH || id==PACK){
        int folder=id==PACK;
        xideFileDialogChoose(a,v->window,folder?XUI_FILE_DIALOG_MODE_SELECT_FOLDER:XUI_FILE_DIALOG_MODE_OPEN_FILE,
            folder?"选择包含 xlang.package.json 的目录":"选择扩展库归档",
            folder?NULL:id==LOCAL?"xlang 扩展库|*.xlpkg;*.xlset":"xlang 扩展库|*.xlpkg",NULL,NULL,choose,NULL);
        return;
    }
    if(id!=RESTORE){
        xvalue* item=at(v,xuiListViewGetSelected(v->w[LIST]));
        if(!item)return;
        const char* name=text(item,"name");
        if(id==ADD){
            char spec[192];
            snprintf(spec,sizeof(spec),"%s@%s",name,text(item,"version"));
            v->argument=_strdup(spec);
        }else v->argument=_strdup(name);
        if(!v->argument)return;
    }
    start(a,PREVIEW);
}
static void closeWindow(xui_widget w,void* user)
{
    (void)w;
    xide_app* a=user;
    clicked(a->packageView->w[CLOSE],a);
}
static int put(View* v,int id,const char* name,float height)
{
    xui_widget w=v->w[id];
    TRY(xuiWidgetSetRect(w,(xui_rect_t){0,0,180,height}));
    TRY(xuiWidgetSetAccessibleName(w,name));
    return xuiWidgetAddChild(v->body,w);
}
static int combo(xide_app* a,int id,const char* label,const char** values)
{
    View* v=a->packageView;
    xui_combobox_desc_t d={0};d.iSize=sizeof(d);d.pFont=a->uiFont;d.arrItems=values;d.iItemCount=3;
    TRY(xuiComboBoxCreate(a->context,&v->w[id],&d));
    TRY(put(v,id,label,32));
    return xuiComboBoxSetSelect(v->w[id],filterChanged,a);
}
int xidePackageCreate(xide_app* a)
{
    static const char* scopes[]={"项目依赖","本机 SDK","在线目录"};
    static const char* platforms[]={"Windows x64","Linux x64","Android ARM64"};
    View* v=calloc(1,sizeof(*v));if(!v)return XUI_ERROR_OUT_OF_MEMORY;
    a->packageView=v;v->changing=1;
    TRY(xideDialogCreate(a,&v->window,"扩展库管理 · xlpm",820,650,16));
    TRY(xideDialogSetCancel(v->window,closeWindow,a));
    v->body=xideDialogGetContentWidget(v->window);
    TRY(xuiWidgetAddChild(a->root,v->window));
    TRY(xuiWidgetSetLayoutType(v->body,XUI_LAYOUT_MANUAL));
    TRY(combo(a,SCOPE,"扩展库来源",scopes));
    TRY(combo(a,TARGET,"目标平台",platforms));
    xui_input_desc_t field={0};field.iSize=sizeof(field);field.pFont=a->uiFont;field.sPlaceholder="按名称、用途或许可证搜索";
    TRY(xuiInputCreate(a->context,&v->w[QUERY],&field));TRY(put(v,QUERY,"搜索关键词",32));
    xui_list_view_desc_t list={0};list.iSize=sizeof(list);list.pFont=a->uiFont;list.fPadding=6;list.fItemHeight=30;
    TRY(xuiListViewCreate(a->context,&v->w[LIST],&list));TRY(put(v,LIST,"扩展库列表",190));
    TRY(xuiListViewSetSelect(v->w[LIST],selected,a));
    xui_text_edit_desc_t detail={0};detail.iSize=sizeof(detail);detail.pFont=a->uiFont;
    detail.bReadonly=1;detail.bWordWrap=1;detail.iMaxLength=16384;detail.sText="";
    TRY(xuiTextEditCreate(a->context,&v->w[DETAILS],&detail));TRY(put(v,DETAILS,"版本信息和变更预览",116));
    for(int i=STATUS;i<=TITLE;i++){
        xui_label_desc_t d={0};d.iSize=sizeof(d);d.pFont=a->uiFont;d.sText=" ";d.iWrapMode=XUI_TEXT_WRAP_WORD;
        TRY(xuiLabelCreate(a->context,&v->w[i],&d));TRY(put(v,i,i==STATUS?"操作进度":"当前项目",28));
    }
    for(int i=SEARCH;i<COUNT;i++){
        xui_button_desc_t d={0};d.iSize=sizeof(d);d.pFont=a->uiFont;d.sText=captions[i];
        TRY(xuiButtonCreate(a->context,&v->w[i],&d));TRY(put(v,i,captions[i],32));
        TRY(xuiButtonSetClick(v->w[i],clicked,a));
    }
    TRY(xideDialogFormBegin(v->window,560,420));
    TRY(xideDialogFormBlock(v->window,v->w[TITLE],0,0));
    const xui_widget filters[]={v->w[SCOPE],v->w[TARGET]};
    TRY(xideDialogFormRow(v->window,filters,2,32,0));
    TRY(xideDialogFormField(v->window,"关键词",v->w[QUERY],v->w[SEARCH],NULL));
    TRY(xideDialogFormBlock(v->window,v->w[LIST],168,1));
    TRY(xideDialogFormRow(v->window,&v->w[ADD],5,32,0));
    TRY(xideDialogFormBlock(v->window,v->w[DETAILS],110,0));
    TRY(xideDialogFormRow(v->window,&v->w[PACK],3,32,0));
    TRY(xideDialogFormBlock(v->window,v->w[STATUS],0,0));
    TRY(xideDialogFormActions(v->window,&v->w[APPLY],3));
    v->changing=0;
    return xideDialogFormEnd(v->window);
}
int xidePackageCanOpen(xide_app* a)
{
    if(!a || !a->packageView || !a->tasks || !a->selectedProject || !xideTaskViewCompiler(a))return 0;
    return clean(a,xideWorkspaceFindProject(&a->workspaceModel,a->selectedProject));
}
int xidePackageOpen(xide_app* a)
{
    if(!xidePackageCanOpen(a)||xideActionsHasModal(a))return 0;
    View* v=a->packageView;
    xide_project* p=xideWorkspaceFindProject(&a->workspaceModel,a->selectedProject);
    free(v->project);free(v->manifest);free(v->directory);free(v->helper);
    v->project=_strdup(p->id);v->manifest=_strdup(p->manifest);v->directory=xidePathDirectory(p->manifest);
    char* bin=xidePathDirectory(xideTaskViewCompiler(a));
    v->helper=bin?xidePathResolve(bin,"xlpm.exe"):NULL;
    free(bin);
    if(!v->project||!v->manifest||!v->directory||!v->helper)return 0;
    v->changing=1;v->target=0;v->scope=INSTALLED;
    for(int i=0;i<3;i++)if(!strcmp(text(p->source,"analysisTarget"),targetNames[i]))v->target=i;
    int override=xideExecutionAnalysisTarget(a);
    if(override>=1 && override<=3)v->target=override-1;
    xuiComboBoxSetSelected(v->w[TARGET],v->target);xuiComboBoxSetSelected(v->w[SCOPE],v->scope);
    xuiEditSetText(v->w[QUERY],"");
    char title[1024];snprintf(title,sizeof(title),"项目　%s    ·    %s",p->name,xidePathFilename(p->manifest));
    xuiLabelSetText(v->w[TITLE],title);
    v->changing=0;
    xidePackageLayout(a);xideDialogSetOpen(v->window,1);xideActionsRefresh(a);
    refresh(a);
    return 1;
}
int xidePackageIsOpen(xide_app* a)
{ return a && a->packageView && xideDialogIsOpen(a->packageView->window); }
xui_widget xidePackageWindow(xide_app* a)
{ return a && a->packageView?a->packageView->window:NULL; }
void xidePackageLayout(xide_app* a)
{
    if(a->packageView)xideDialogSetMaxSize(a->packageView->window,a->viewportWidth-32,a->viewportHeight-32);
}
void xidePackageStop(xide_app* a)
{
    if(!a->packageView)return;
    View* v=a->packageView;
    if(v->process){xideProcessDestroy(v->process);v->process=NULL;}
}
void xidePackageDestroy(xide_app* a)
{
    View* v=a->packageView;
    if(!v)return;
    xidePackageStop(a);clearRows(v);resetOperation(v);
    free(v->project);free(v->directory);free(v->manifest);free(v->helper);free(v);
    a->packageView=NULL;
}

/* A bounded, explicitly selected test project. Exercise the same menu action,
 * async queries and confirmation path as interactive installs. */
int xidePackageSmokeFrame(xide_app* a)
{
    View* v=a->packageView;
    if(a->frames<3)return 0;
    if(!v->smokeStart)v->smokeStart=GetTickCount64();
    if(GetTickCount64()-v->smokeStart>90000)goto fail;
    if(v->process)return 0;
    if(!v->smoke){
        if(xideActionExecute(a,XIDE_ACTION_PACKAGES)!=XIDE_ACTION_DISPATCHED)goto fail;
        v->smoke=1;
    }else if(v->smoke==1){
        if(!strcmp(a->packageSmoke,"list")){v->smoke=5;return 0;}
        if(!strncmp(a->packageSmoke,"preview:",8)){
            resetOperation(v);v->action=PUBLISH;choose(a,a->packageSmoke+8,NULL);v->smoke=6;return 0;
        }
        if(!strcmp(a->packageSmoke,"restore")){
            clicked(v->w[RESTORE],a);v->smoke=3;return 0;
        }
        v->changing=1;xuiComboBoxSetSelected(v->w[SCOPE],SDK);v->changing=0;
        filterChanged(v->w[SCOPE],SDK,0,a);v->smoke=2;
    }else if(v->smoke==2){
        if(!v->count)goto fail;
        if(!strcmp(a->packageSmoke,"sdk")){v->smoke=5;return 0;}
        if(!xidePathHasExtension(a->packageSmoke,".xlpkg") && !xidePathHasExtension(a->packageSmoke,".xlset"))goto fail;
        resetOperation(v);v->action=LOCAL;choose(a,a->packageSmoke,NULL);v->smoke=3;
    }else if(v->smoke==3){
        if(v->phase!=CONFIRM || v->action==PUBLISH)goto fail;
        if(v->action==LOCAL && xidePathHasExtension(a->packageSmoke,".xlset") && !v->nativeConsent)goto fail;
        clicked(v->w[APPLY],a);v->smoke=4;
    }else if(v->smoke==6){
        if(v->phase!=CONFIRM || v->action!=PUBLISH)goto fail;
        clicked(v->w[CANCEL],a);
        if(v->phase!=IDLE || *v->expected)goto fail;
        v->smoke=5;
    }else if(v->smoke==4){
        if(v->scope!=INSTALLED || !v->count || !direct(project(a),text(at(v,0),"name")))goto fail;
        v->smoke=5;
    }else{
        printf("XIDE xlpm OK: %s, rows=%zu\n",targetNames[v->target],v->count);
        a->packageSmoke=NULL;return 1;
    }
    return 0;
fail:
    fprintf(stderr,"XIDE xlpm failed at %d: %s\n",v->smoke,v->message);
    a->packageSmoke=NULL;a->taskExit=1;return 1;
}
