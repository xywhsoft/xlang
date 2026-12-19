/* A single asynchronous DAP client per workbench. All XUI work stays on the
 * frame thread. xide_process owns the launch, reads, writes and cancellation. */
#include "ui/debug_view.h"
#include "ui/profile_view.h"
#include "ui/editor_view.h"
#include "ui/goto_view.h"
#include "ui/task_view.h"
#include "ui/workbench_windows.h"
#include "platform/path.h"
#include "platform/process.h"
#include "services/execution_target.h"
#include "../../../src/debug/xld_wire.h"
#include <math.h>
#include <stdarg.h>
#include <windows.h>
#define DBG_TRY(expr) do { int r_=(expr); if(r_!=XUI_OK) return r_; } while(0)
#define DBG_COUNT(a) (sizeof(a)/sizeof((a)[0]))
#define DBG_ROWS 512
#define DBG_REQUESTS 256
#define DBG_BREAKS 256

typedef struct {
    char *file,*condition,*log,*hit;
    int line,state;
} DebugPoint;
typedef struct {
    int seq,epoch,context;
    char* key;
} DebugRequest;
typedef struct {
    char* titles[DBG_ROWS];
    int64_t ids[DBG_ROWS];
    int kind[DBG_ROWS],count;
} DebugRows;
enum { DB_IDLE, DB_BUILD, DB_RUNNING, DB_PAUSED, DB_STOPPING };
static const int controls[]={XIDE_ACTION_DEBUG_START,XIDE_ACTION_DEBUG_PAUSE,XIDE_ACTION_DEBUG_NEXT,
    XIDE_ACTION_DEBUG_IN,XIDE_ACTION_DEBUG_OUT,XIDE_ACTION_DEBUG_CURSOR,XIDE_ACTION_DEBUG_STOP,
    XIDE_ACTION_DEBUG_BREAK,XIDE_ACTION_DEBUG_WATCH};
static const char* const labels[]={"开始 F6","暂停","逐过程 F10","进入 F11","跳出","到光标","结束","断点 F9","监视"};
typedef struct xide_debug {
    xide_app* app;
    xui_widget panel,buttons[DBG_COUNT(controls)],stateLabel,stack,vars,console,input,submit;
    xui_widget_event_proc originalKey,originalIme;
    void *keyUser,*imeUser;
    xide_process* process;
    XldBuffer rx,tx,output;
    xvalue *launch,*frames,*threads,*scopes[3],*expanded,*watches;
    DebugRows stackRows,varRows;
    DebugRequest pending[DBG_REQUESTS];
    DebugPoint points[DBG_BREAKS];
    int count,seq,state,epoch,ready,dirty,refreshing,composing,failed;
    int64_t tid,frame,refs[3];
    char *location,*virtualPath;
    uint64_t virtualDoc;
    int line;
    xvalue* functions;
    int exceptions,smokeStep,shownState;
    uint64_t smokeStart;
} Debug;

static char* copyText(const char* s)
{
    char* out=malloc(strlen(s)+1);
    if(out) strcpy(out,s);
    return out;
}
static void replaceValue(xvalue** slot,xvalue* value)
{
    xvalue* next=value?xrtValueRetain(value):NULL;
    xrtValueRelease(*slot);
    *slot=next;
}
static void printDebug(Debug* d,const char* fmt,...)
{
    char text[16392];
    va_list args;
    va_start(args,fmt);
    int n=vsnprintf(text,sizeof(text),fmt,args);
    va_end(args);
    if(n<=0) return;
    if(d->output.len>128*1024) {
        size_t i=d->output.len-96*1024;
        while(i<d->output.len && ((unsigned char)d->output.data[i]&192)==128) ++i;
        xldConsume(&d->output,i);
    }
    size_t bytes=(size_t)n;
    if(bytes>=sizeof(text)) {
        bytes=sizeof(text)-1;
        while(bytes && ((unsigned char)text[bytes-1]&128)) --bytes;
    }
    xldAppend(&d->output,text,bytes);
    d->dirty=1;
}
static const char* debugPath(Debug* d,xide_document* doc)
{
    if(!doc || !doc->open)return NULL;
    if(!doc->path && doc->id==d->virtualDoc)return d->virtualPath;
    return doc->path && xidePathHasExtension(doc->path,".xl")?doc->path:NULL;
}
static xide_document* scriptDocument(Debug* d,const char* path)
{
    if(!d->virtualDoc || !path || !d->virtualPath || strcmp(d->virtualPath,path))return NULL;
    for(size_t i=0;i<d->app->documents.count;++i) {
        xide_document* doc=d->app->documents.items[i];
        if(doc->open && !doc->path && doc->id==d->virtualDoc)return doc;
    }
    return NULL;
}
static int openSource(Debug* d,const char* path,xide_model_error* error)
{
    xide_document* doc=scriptDocument(d,path);
    if(doc)return xideEditorShow(d->app,doc)==XUI_OK;
    return xideEditorOpen(d->app,path,error);
}
static xide_document* debugDocument(Debug* d,xui_widget editor)
{
    for(size_t i=0;i<d->app->documents.count;++i) {
        xide_document* doc=d->app->documents.items[i];
        if(doc->editor==editor && debugPath(d,doc)) return doc;
    }
    return NULL;
}
static int caretLine(xide_document* doc)
{
    xui_code_selection_t sel={0};
    int line=0;
    if(!doc || !doc->editor ||
        xuiCodeSelectionGetState(xuiCodeEditGetSelection(doc->editor),&sel)!=XUI_OK ||
        xuiCodeDocumentOffsetToLineColumn(xuiCodeEditGetDocument(doc->editor),sel.iCaretOffset,&line,NULL)!=XUI_OK)
        return 0;
    return line+1;
}
static int findPoint(Debug* d,const char* file,int line)
{
    for(int i=0;i<d->count;++i)
        if(d->points[i].line==line && xidePathEqual(file,d->points[i].file)) return i;
    return -1;
}
static void invalidateEditors(Debug* d)
{
    for(size_t i=0;i<d->app->documents.count;++i) {
        xide_document* doc=d->app->documents.items[i];
        if(doc->open && doc->editor) xuiWidgetInvalidate(doc->editor,XUI_WIDGET_DIRTY_RENDER|XUI_WIDGET_DIRTY_CACHE);
    }
    xgeRenderRequest();
}
static void showLocation(Debug* d,const char* file,int line)
{
    free(d->location); d->location=NULL; d->line=0;
    if(file && *file && line>0) {
        d->location=copyText(file); d->line=line;
        xide_model_error error={0};
        if(openSource(d,file,&error)) {
            xide_document* doc=d->app->activeDocument;
            int offset=0;
            if(doc && doc->editor && debugPath(d,doc) && xidePathEqual(debugPath(d,doc),file)) {
                xui_code_document text=xuiCodeEditGetDocument(doc->editor);
                if(xuiCodeDocumentLineColumnToOffset(text,line-1,0,&offset)==XUI_OK) {
                    xideGotoRevealLine(doc->editor,line-1);
                    xuiCodeSelectionGotoOffset(xuiCodeEditGetSelection(doc->editor),text,offset,0);
                    xuiCodeEditEnsureCaretVisible(doc->editor);
                }
            }
        } else printDebug(d,"无法打开 %s  %s\n",file,error.message);
    }
    invalidateEditors(d);
}
/* Source references belong to one DAP session. Never create a file using a
 * path supplied by a host, or reuse an editor belonging to a physical file. */
static void showScript(Debug* d,const char* path,int line,const char* content)
{
    xide_document_store* store=&d->app->documents;
    xide_text_file base={0};
    xide_model_error error={0};
    char title[512];
    snprintf(title,sizeof(title),"[脚本] %s",xdBase(path));
    if(!scriptDocument(d,path)) {
        if(!xideTextFileEncode(content,(int)strlen(content),0,XUI_CODE_EOL_LF,&base,&error))goto fail;
        xide_document* doc=xideDocumentRecover(store,NULL,title,"xlang",&base,content,
            xideDocumentsSourceEpoch(store),&error);
        xideTextFileClear(&base);
        if(!doc)goto fail;
        doc->debugSource=1;
        free(d->virtualPath);d->virtualPath=copyText(path);d->virtualDoc=doc->id;
        if(!d->virtualPath || xuiCodeEditSetReadonly(doc->editor,1)!=XUI_OK) {
            xideEditorClose(d->app,doc,1,NULL);
            goto fail;
        }
    }
    showLocation(d,path,line);return;
fail:
    printDebug(d,"无法显示动态脚本  %s\n",error.message);
}

static int sendDebug(Debug* d,const char* command,xvalue* args,int context,const char* key)
{
    int seq=++d->seq;
    DebugRequest* request=d->pending+seq%DBG_REQUESTS;
    if(!d->process || request->seq) {
        xrtValueRelease(args); printDebug(d,"调试请求队列已满或会话未启动\n");
        return 0;
    }
    xvalue* msg=xrtValueObject();
    xdStr(msg,"type","request"); xdNum(msg,"seq",seq); xdStr(msg,"command",command);
    if(args) xdPut(msg,"arguments",args);
    int ok=xdEncode(&d->tx,msg);
    xrtValueRelease(msg);
    if(!ok) { d->failed=1;return 0; }
    *request=(DebugRequest){seq,d->epoch,context,key?copyText(key):NULL};
    return 1;
}
static void sendPoints(Debug* d,const char* file)
{
    if(!d->ready) return;
    xvalue* a=xrtValueObject();
    xdSource(a,file);
    xvalue* list=xdList(a,"breakpoints");
    for(int i=0;i<d->count;++i) {
        DebugPoint* b=&d->points[i];
        if(!xidePathEqual(b->file,file)) continue;
        xvalue* item=xdAdd(list);
        xdNum(item,"line",b->line);
        if(b->condition) xdStr(item,"condition",b->condition);
        if(b->log) xdStr(item,"logMessage",b->log);
        if(b->hit) xdStr(item,"hitCondition",b->hit);
    }
    sendDebug(d,"setBreakpoints",a,0,file);
}
static void dropPoint(DebugPoint* b)
{
    free(b->file);free(b->condition);free(b->log);free(b->hit);
    memset(b,0,sizeof(*b));
}
static void togglePoint(Debug* d,const char* file,int line)
{
    if(!file || line<1) return;
    int i=findPoint(d,file,line);
    if(i>=0) {
        dropPoint(d->points+i);
        --d->count;
        memmove(d->points+i,d->points+i+1,(size_t)(d->count-i)*sizeof(DebugPoint));
    } else if(d->count<DBG_BREAKS) {
        char* path=copyText(file);
        if(path) d->points[d->count++]=(DebugPoint){.file=path,.line=line};
    }
    sendPoints(d,file);
    ++d->app->workbenchLayoutRevision;
    invalidateEditors(d);
}
static int debugMark(xui_widget editor,int id,int line,xui_draw_context draw,xui_rect_t rect,void* user)
{
    xide_app* app=user;
    Debug* d=app->debug;
    if(!d || line<0 || (!d->count && !d->line))return XUI_OK;
    xide_document* doc=debugDocument(d,editor);
    if(!doc)return XUI_OK;
    int at=findPoint(d,debugPath(d,doc),line+1);
    int here=d->location && d->line==line+1 && xidePathEqual(debugPath(d,doc),d->location);
    if(at<0 && !here) return XUI_OK;
    xui_proxy_t proxy;
    DBG_TRY(xuiGetProxy(app->context,&proxy));
    if(here && proxy.drawLine) {
        float x=rect.fX+rect.fW*.5f,y=rect.fY+rect.fH*.5f;
        if(at>=0) DBG_TRY(proxy.drawLine(&proxy,draw,x-6,y-5,x-6,y+5,3,0xe5484dffu));
        for(int col=0;col<9;++col) {
            float height=(9-col)*.62f;
            DBG_TRY(proxy.drawLine(&proxy,draw,x-3+col,y-height,x-3+col,y+height,1.25f,0xe38b0effu));
        }
        return XUI_OK;
    }
    if(!proxy.drawText) return XUI_OK;
    uint32_t color=here?0xf59e0bffu:0xe5484dffu;
    const char* mark=here?">":d->points[at].state<0?"○":"●";
    xui_text_item_t item={.iSize=sizeof(item),.pFont=app->uiFont,.sText=mark,.iTextSize=-1,.iFlags=XUI_TEXT_SHAPE_DEFAULT};
    return proxy.drawText(&proxy,draw,&item,rect,color,XUI_TEXT_ALIGN_CENTER|XUI_TEXT_ALIGN_MIDDLE|XUI_TEXT_CLIP);
}
static void stackRows(Debug* d);
static int debugClick(xui_widget editor,int id,int line,int event,xui_rect_t rect,void* user)
{
    xide_app* app=user;
    if(app->debug && event==XUI_EVENT_POINTER_DOWN && line>=0) {
        xide_document* doc=debugDocument(app->debug,editor);
        if(doc) { togglePoint(app->debug,debugPath(app->debug,doc),line+1); stackRows(app->debug); }
    }
    return XUI_OK;
}
int xideDebugGutter(xide_app* app,xui_widget editor)
{
    xui_code_margin_model model=xuiCodeEditGetMargins(editor);
    for(int i=0;i<xuiCodeMarginModelGetCount(model);++i) {
        xui_code_margin_info_t m={.iSize=sizeof(m)};
        DBG_TRY(xuiCodeMarginModelGet(model,i,&m));
        if(m.iKind!=XUI_CODE_MARGIN_MARKER) continue;
        xui_code_margin_desc_t desc={.iSize=sizeof(desc),.iId=m.iId,.iKind=m.iKind,.fWidth=19,
            .iFlags=m.iFlags|XUI_CODE_MARGIN_CLICKABLE,.onRender=debugMark,.onEvent=debugClick,.pUser=app};
        return xuiCodeMarginModelAdd(model,&desc);
    }
    return XUI_OK;
}

static void clearRows(DebugRows* rows)
{
    for(int i=0;i<rows->count;++i) free(rows->titles[i]);
    rows->count=0;
}
static void row(DebugRows* lines,int kind,int64_t id,const char* fmt,...)
{
    if(lines->count==DBG_ROWS) return;
    char text[1024];
    va_list args;
    va_start(args,fmt);
    int n=vsnprintf(text,sizeof(text),fmt,args);
    va_end(args);
    if(n<0) return;
    if((size_t)n>=sizeof(text)) {
        size_t len=sizeof(text)-5;
        while(len && ((unsigned char)text[len]&192)==128) --len;
        strcpy(text+len,"...");
    }
    int i=lines->count;
    if(!(lines->titles[i]=copyText(text))) return;
    lines->ids[i]=id; lines->kind[i]=kind;
    ++lines->count;
}
static void publishRows(Debug* d,DebugRows* old,DebugRows* list,xui_widget view)
{
    xui_tree_view_node_t nodes[DBG_ROWS]={0};
    for(int i=0;i<list->count;++i)
        nodes[i]=(xui_tree_view_node_t){.iId=i+1,.iParent=-1,.sText=list->titles[i],.bEnabled=1};
    d->refreshing=1;
    if(xuiTreeViewSetNodes(view,nodes,list->count)==XUI_OK) {
        clearRows(old); *old=*list;
    } else clearRows(list);
    d->refreshing=0;
}
static void stackRows(Debug* d)
{
    DebugRows list={0};
    row(&list,0,0,"线程和调用堆栈");
    for(size_t i=0;d->threads && i<xrtValueCount(d->threads);++i) {
        xvalue* t=xdAt(d->threads,i);
        int64_t id=xdInt(t,"id");
        row(&list,id==d->tid?1:0,id,"%s %lld  %s%s",id==d->tid?"●":"○",(long long)id,
            xdText(t,"name"),id==d->tid?"":"  (运行中)");
        if(id!=d->tid) continue;
        for(size_t j=0;d->frames && j<xrtValueCount(d->frames);++j) {
            xvalue* f=xdAt(d->frames,j);
            row(&list,2,xdInt(f,"id"),"  %s %s  ·  %s  %lld",xdInt(f,"id")==d->frame?">":" ",
                xdText(f,"name"),xdText(xdGet(f,"source"),"name"),(long long)xdInt(f,"line"));
        }
    }
    for(int i=0;i<d->count;++i) {
        DebugPoint* b=d->points+i;
        row(&list,3,i,"%s %s  %d%s%s",b->state<0?"○":"●",xdBase(b->file),b->line,
            b->condition?"  if ":"",b->condition?b->condition:"");
    }
    for(size_t i=0;i<xrtValueCount(d->functions);++i)
        row(&list,0,0,"●  func %s",xdString(xdAt(d->functions,i)));
    publishRows(d,&d->stackRows,&list,d->stack);
}
static void addVariables(Debug* d,DebugRows* list,xvalue* vars,int depth)
{
    if(depth>5)return;
    for(size_t i=0;vars && i<xrtValueCount(vars) && list->count<DBG_ROWS;++i) {
        xvalue* v=xdAt(vars,i);
        int64_t id=xdInt(v,"variablesReference");
        char key[32];
        snprintf(key,sizeof(key),"%lld",(long long)id);
        xvalue* children=xdGet(d->expanded,key);
        row(list,4,id,"%*s%s%s   %s   %s",depth*3,"",id?children?"−  ":"+  ":"",
            xdText(v,"name"),xdText(v,"value"),xdText(v,"type"));
        if(children) addVariables(d,list,children,depth+1);
    }
}
static void variableRows(Debug* d)
{
    DebugRows list={0};
    const char* titles[]={"局部变量","参数","全局变量"};
    if(xrtValueCount(d->watches)) {
        row(&list,0,0,"监视");
        for(size_t i=0;i<xrtValueCount(d->watches);++i) {
            xvalue* w=xdAt(d->watches,i);
            row(&list,0,0,"  %s = %s",xdText(w,"expr"),d->state==DB_PAUSED?xdText(w,"result"):"…");
        }
    }
    for(int i=0;i<3;++i) {
        if(!d->scopes[i] || !xrtValueCount(d->scopes[i])) continue;
        row(&list,0,0,"%s",titles[i]);
        addVariables(d,&list,d->scopes[i],1);
    }
    if(!list.count) row(&list,0,0,"变量与监视");
    publishRows(d,&d->varRows,&list,d->vars);
}
static void clearScopes(Debug* d)
{
    ++d->epoch;
    for(int i=0;i<3;++i) {
        replaceValue(&d->scopes[i],NULL);
        d->refs[i]=0;
    }
    xrtValueRelease(d->expanded); d->expanded=xrtValueObject();
}
static void clearStop(Debug* d)
{
    clearScopes(d);
    replaceValue(&d->frames,NULL); replaceValue(&d->threads,NULL);
    d->tid=d->frame=0;
    showLocation(d,NULL,0);
    stackRows(d);variableRows(d);
}
static void evaluate(Debug* d,const char* expr,int watch)
{
    xvalue* a=xrtValueObject();
    xdNum(a,"frameId",d->frame);
    xdStr(a,"context",watch?"watch":"repl");xdStr(a,"expression",expr);
    sendDebug(d,"evaluate",a,watch,expr);
}
static void selectFrame(Debug* d,int64_t frame)
{
    for(size_t i=0;d->frames && i<xrtValueCount(d->frames);++i) {
        xvalue* f=xdAt(d->frames,i);
        if(xdInt(f,"id")!=frame) continue;
        clearScopes(d);
        d->frame=frame;
        xvalue* source=xdGet(f,"source");
        const char* path=xdText(source,"path");
        int line=(int)xdInt(f,"line");
        if(xdInt(source,"sourceReference")>0 && !scriptDocument(d,path)) {
            xvalue* args=xrtValueObject();
            xdNum(args,"sourceReference",xdInt(source,"sourceReference"));
            sendDebug(d,"source",args,line,path);
        } else showLocation(d,path,line);
        xvalue* a=xrtValueObject();xdNum(a,"frameId",frame);
        sendDebug(d,"scopes",a,0,NULL);
        for(size_t j=0;j<xrtValueCount(d->watches);++j)
            evaluate(d,xdText(xdAt(d->watches,j),"expr"),(int)j+1);
        break;
    }
    stackRows(d);variableRows(d);
}
static void inspectThread(Debug* d,int64_t id)
{
    ++d->epoch; d->tid=id;
    xvalue* a=xrtValueObject();
    xdNum(a,"threadId",id);xdNum(a,"levels",128);
    sendDebug(d,"stackTrace",a,0,NULL);
}
static void inspectReference(Debug* d,int64_t id,int index,const char* key)
{
    xvalue* args=xrtValueObject();xdNum(args,"variablesReference",id);
    xdNum(args,"count",256);
    sendDebug(d,"variables",args,index,key);
}
static void selected(xui_widget widget,int id,void* user)
{
    Debug* d=user;
    DebugRows* rows=widget==d->stack?&d->stackRows:&d->varRows;
    if(d->refreshing || id<1 || id>rows->count) return;
    int64_t value=rows->ids[id-1];
    switch(rows->kind[id-1]) {
    case 1: inspectThread(d,value); break;
    case 2: selectFrame(d,value);break;
    case 3:
        if(value>=0 && value<d->count) {
            xide_model_error e={0};
            DebugPoint* b=d->points+value;
            if(openSource(d,b->file,&e)) {
                xui_widget w=d->app->activeDocument->editor;
                xui_code_document doc=xuiCodeEditGetDocument(w);
                int offset;
                if(xuiCodeDocumentLineColumnToOffset(doc,b->line-1,0,&offset)==XUI_OK) {
                    xuiCodeSelectionGotoOffset(xuiCodeEditGetSelection(w),doc,offset,0);
                    xuiCodeEditEnsureCaretVisible(w);
                }
            }
        }
        break;
    case 4:
        if(value>0) {
            char key[32];snprintf(key,sizeof(key),"%lld",(long long)value);
            if(xdGet(d->expanded,key)) {
                xrtValueObjectRemove(d->expanded,xdView(key));variableRows(d);
            } else inspectReference(d,value,3,key);
        }
        break;
    }
}
static void sendFunctions(Debug* d)
{
    if(!d->ready)return;
    xvalue* args=xrtValueObject();
    xvalue* items=xdList(args,"breakpoints");
    for(size_t i=0;i<xrtValueCount(d->functions);++i)
        xdStr(xdAdd(items),"name",xdString(xdAt(d->functions,i)));
    sendDebug(d,"setFunctionBreakpoints",args,0,NULL);
}
static void sendExceptions(Debug* d)
{
    if(!d->ready)return;
    xvalue* args=xrtValueObject();
    xvalue* filters=xdList(args,"filters");
    if(d->exceptions&1)xrtValueArrayAppendNew(filters,xrtValueString(xdView("raised")));
    if(d->exceptions&2)xrtValueArrayAppendNew(filters,xrtValueString(xdView("uncaught")));
    sendDebug(d,"setExceptionBreakpoints",args,0,NULL);
}
static void configureDebug(Debug* d)
{
    d->ready=1;
    for(int i=0;i<d->count;++i) {
        int j=0;
        while(j<i && !xidePathEqual(d->points[i].file,d->points[j].file)) ++j;
        if(i==j)sendPoints(d,d->points[i].file);
    }
    sendFunctions(d);
    sendExceptions(d);
    sendDebug(d,"configurationDone",NULL,0,NULL);
    d->state=DB_RUNNING;
}
static void onDebugEvent(Debug* d,const char* event,xvalue* b)
{
    if(!strcmp(event,"initialized")) configureDebug(d);
    else if(!strcmp(event,"output")) printDebug(d,"%s",xdText(b,"output"));
    else if(!strcmp(event,"stopped")) {
        d->state=DB_PAUSED;
        d->tid=xdInt(b,"threadId");
        printDebug(d,"已暂停  %s  %s\n",xdText(b,"reason"),xdText(b,"text"));
        sendDebug(d,"threads",NULL,0,NULL);
        xideWorkbenchRevealBottom(d->app,XIDE_DEBUG);
    } else if(!strcmp(event,"continued")) {
        d->state=DB_RUNNING; clearStop(d);
    } else if(!strcmp(event,"exited")) printDebug(d,"进程已退出  %lld\n",(long long)xdInt(b,"exitCode"));
    else if(!strcmp(event,"terminated")) {
        d->state=DB_STOPPING;d->ready=0;
        clearStop(d);
        sendDebug(d,"disconnect",NULL,0,NULL);
    }
}
static void onDebugReply(Debug* d,xvalue* msg)
{
    int seq=(int)xdInt(msg,"request_seq");
    if(seq<=0 || d->pending[seq%DBG_REQUESTS].seq!=seq) return;
    DebugRequest req=d->pending[seq%DBG_REQUESTS];
    d->pending[seq%DBG_REQUESTS]=(DebugRequest){0};
    const char* cmd=xdText(msg,"command");
    xvalue* body=xdGet(msg,"body");
    int ok=xdBool(msg,"success",0);
    if(!ok) {
        printDebug(d,"%s  %s\n",cmd,xdText(msg,"message"));
        if(!strcmp(cmd,"initialize") || !strcmp(cmd,"launch") || !strcmp(cmd,"attach")) d->failed=1;
    }
    if(!strcmp(cmd,"initialize") && ok) sendDebug(d,xdGet(d->launch,"processId")?"attach":"launch",xrtValueRetain(d->launch),0,NULL);
    else if(!strcmp(cmd,"xlang/input") && ok && xdInt(body,"bytesWritten")!=req.context) {
        printDebug(d,"仅写入 %lld 字节。\n",(long long)xdInt(body,"bytesWritten"));
    } else if(!strcmp(cmd,"setFunctionBreakpoints") && ok) {
        xvalue* items=xdGet(body,"breakpoints");
        for(size_t i=0;items && i<xrtValueCount(items);++i)
            if(!xdBool(xdAt(items,i),"verified",0))
                printDebug(d,"函数断点未绑定  %s\n",xdString(xdAt(d->functions,i)));
    } else if(!strcmp(cmd,"setBreakpoints") && req.key) {
        xvalue* items=xdGet(body,"breakpoints");
        for(size_t i=0;items && i<xrtValueCount(items);++i) {
            xvalue* b=xdAt(items,i);
            int at=findPoint(d,req.key,(int)xdInt(b,"line"));
            if(at<0) continue;
            d->points[at].state=xdBool(b,"verified",0)?1:-1;
            if(d->points[at].state<0) printDebug(d,"%s  %d  %s\n",xdBase(req.key),d->points[at].line,xdText(b,"message"));
        }
        stackRows(d); invalidateEditors(d);
    } else if(req.epoch==d->epoch && d->state==DB_PAUSED) {
        if(!strcmp(cmd,"source") && ok && req.key) {
            showScript(d,req.key,req.context,xdText(body,"content"));
        } else if(!strcmp(cmd,"threads") && ok) {
            replaceValue(&d->threads,xdGet(body,"threads"));
            inspectThread(d,d->tid);
        } else if(!strcmp(cmd,"stackTrace") && ok) {
            replaceValue(&d->frames,xdGet(body,"stackFrames"));
            selectFrame(d,xdInt(xdAt(d->frames,0),"id"));
        } else if(!strcmp(cmd,"scopes") && ok) {
            xvalue* list=xdGet(body,"scopes");
            for(size_t i=0;list && i<xrtValueCount(list) && i<3;++i) {
                d->refs[i]=xdInt(xdAt(list,i),"variablesReference");
                inspectReference(d,d->refs[i],(int)i,NULL);
            }
        } else if(!strcmp(cmd,"variables") && ok) {
            xvalue* values=xdGet(body,"variables");
            if(req.context<3)replaceValue(&d->scopes[req.context],values);
            else if(req.key) xrtValueObjectSet(d->expanded,xdView(req.key),values);
            variableRows(d);
        } else if(!strcmp(cmd,"evaluate")) {
            const char* result=ok?xdText(body,"result"):xdText(msg,"message");
            if(req.context && req.key) {
                xvalue* w=xdAt(d->watches,(size_t)req.context-1);
                if(w && !strcmp(req.key,xdText(w,"expr"))) xdStr(w,"result",result);
                variableRows(d);
            } else if(ok) printDebug(d,"= %s\n",result);
        } else if(!strcmp(cmd,"setVariable") && ok) {
            printDebug(d,"= %s\n",xdText(body,"value"));
            selectFrame(d,d->frame);
        }
    }
    free(req.key);
}

static int launchDebug(Debug* d,int jit,int64_t pid,const char* token)
{
    xide_app* a=d->app;
    xide_execution_context target={0};
    xideExecutionResolve(a,0,&target);
    const char* compiler=xideTaskViewCompiler(a);
    if(!compiler || !*compiler || xideTasksAdmissionHeld(a->tasks)) {
        printDebug(d,"调试需要可用的 xlang 编译器，且源码事务已结束。\n");return 0;
    }
    const char* program=NULL;
    xide_configuration* config=NULL;
    char *outputDir=NULL,*working=NULL;
    if(pid) program=compiler;
    else if(target.file || !target.project) {
        xide_document* doc=a->activeDocument;
        if(!doc || !doc->open || !xideEditorSaveForTask(a,doc) || !doc->path || !xidePathHasExtension(doc->path,".xl")) {
            printDebug(d,"请先保存并打开 xlang 文件。\n");return 0;
        }
        program=doc->path;
    } else {
        xide_project* p=target.project;
        if(!p->available || !target.configurationId || !p->id)return 0;
        char* project=copyText(p->id);
        char* configuration=copyText(target.configurationId);
        if(!project || !configuration || !xideEditorSaveForProject(a,p)) {
            free(project); free(configuration);return 0;
        }
        p=xideWorkspaceFindProject(&a->workspaceModel,project);
        config=p?xideProjectFindConfiguration(p,configuration):NULL;
        free(project); free(configuration);
        xide_model_error error={0};
        if(!p || !p->available || !config || !p->manifest || (p->dirty && !xideProjectSave(p,NULL,&error))) {
            printDebug(d,"项目或配置不可用。%s\n",error.message);return 0;
        }
        char* output=NULL;
        if(xideTaskResolveTarget(&a->workspaceModel,p,config,0,&output,&working))
            outputDir=xidePathDirectory(output);
        free(output);
        if(!outputDir) {
            printDebug(d,"无法确定项目调试输出目录。\n");free(working);return 0;
        }
        program=p->manifest;
    }
    const char* args[]={"dap"};
    char* folder=xidePathDirectory(program);
    xide_process_spec spec={.program=compiler,.directory=folder,.arguments=args,.argumentCount=1,
        .separateStderr=1,.interactive=1,.stdoutCapacity=16*1024*1024};
    char error[512]={0};
    d->process=xideProcessStart(&spec,error,sizeof(error));
    free(folder);
    if(!d->process) { printDebug(d,"%s\n",error);free(working);free(outputDir);return 0; }
    d->launch=xrtValueObject();
    if(pid) {
        xdNum(d->launch,"processId",pid);
        xdStr(d->launch,"token",token);
    } else {
        xdStr(d->launch,"program",program);
        xdFlag(d->launch,"jit",jit);
    }
    xdFlag(d->launch,"stopOnEntry",pid || (!d->count && !xrtValueCount(d->functions)));
    if(config) {
        xdStr(d->launch,"configurationId",config->id);
        xdStr(d->launch,"outputDirectory",outputDir);
        xdStr(d->launch,"cwd",working);
        free(outputDir);free(working);
        xvalue* parameters=xdList(d->launch,"args");
        for(size_t i=0;i<config->arguments.count;++i)
            xrtValueArrayAppendNew(parameters,xrtValueString(xdView(config->arguments.items[i])));
        if(config->environment) xrtValueObjectSet(d->launch,xdView("env"),config->environment);
    }
    d->state=DB_BUILD;
    d->failed=0;
    if(pid) printDebug(d,"附加到进程 %lld，结束调试将保留该进程。\n",(long long)pid);
    else printDebug(d,"启动调试  %s%s\n",jit?"JIT  ":"",program);
    xvalue* init=xrtValueObject();
    xdStr(init,"adapterID","xlang");xdStr(init,"clientID","xlang-ide");
    xdFlag(init,"linesStartAt1",1);xdFlag(init,"columnsStartAt1",1);
    xdFlag(init,"supportsVariableType",1);xdFlag(init,"supportsVariablePaging",1);
    return sendDebug(d,"initialize",init,0,NULL);
}
static void releaseSession(Debug* d)
{
    if(d->process) xideProcessDestroy(d->process);
    d->process=NULL; d->state=DB_IDLE; d->ready=0;
    for(size_t i=0;i<DBG_REQUESTS;++i) {
        free(d->pending[i].key);
        d->pending[i]=(DebugRequest){0};
    }
    d->rx.len=d->tx.len=0;
    replaceValue(&d->launch,NULL);
    if(d->virtualPath) {
        for(int i=d->count-1;i>=0;--i) {
            if(strcmp(d->points[i].file,d->virtualPath))continue;
            dropPoint(&d->points[i]);
            d->points[i]=d->points[--d->count];
        }
        free(d->virtualPath);d->virtualPath=NULL;d->virtualDoc=0;
    }
    for(int i=0;i<d->count;++i) d->points[i].state=0;
}
static int sendControl(Debug* d,const char* cmd)
{
    xvalue* a=xrtValueObject();xdNum(a,"threadId",d->tid);
    return sendDebug(d,cmd,a,0,NULL);
}
int xideDebugActive(xide_app* a) {return a && a->debug && a->debug->state!=DB_IDLE;}
int xideDebugEnabled(xide_app* a,int id)
{
    Debug* d=a?a->debug:NULL;
    if(!d) return 0;
    xide_document* doc=a->activeDocument;
    if(xideProfileActive(a) && (id==XIDE_ACTION_DEBUG_START || id==XIDE_ACTION_DEBUG_ATTACH || id==XIDE_ACTION_DEBUG_JIT)) return 0;
    int source=debugPath(d,doc)!=NULL;
    switch(id) {
    case XIDE_ACTION_DEBUG_JIT:case XIDE_ACTION_DEBUG_ATTACH:return d->state==DB_IDLE;
    case XIDE_ACTION_DEBUG_START:return d->state==DB_PAUSED || d->state==DB_IDLE;
    case XIDE_ACTION_DEBUG_STOP:return d->state!=DB_IDLE && d->state!=DB_STOPPING;
    case XIDE_ACTION_DEBUG_PAUSE:return d->state==DB_RUNNING;
    case XIDE_ACTION_DEBUG_BREAK:return source;
    case XIDE_ACTION_DEBUG_CURSOR:return source && d->state==DB_PAUSED;
    case XIDE_ACTION_DEBUG_CLEAR:return d->count>0 || xrtValueCount(d->functions)>0;
    case XIDE_ACTION_DEBUG_WATCH:return 1;
    default:return d->state==DB_PAUSED && d->tid>0;
    }
}
int xideDebugAction(xide_app* a,int id)
{
    Debug* d=a->debug;
    if(!xideDebugEnabled(a,id))return 0;
    xide_document* doc=a->activeDocument;
    switch(id) {
    case XIDE_ACTION_DEBUG_ATTACH:
        xideWorkbenchRevealBottom(a,XIDE_DEBUG);
        printDebug(d,"输入 attach 进程号 令牌，仅可附加到已启用 XLD_ATTACH 的程序。\n");
        xuiEditSetText(d->input,"attach ");xuiSetFocusWidget(a->context,d->input);
        break;
    case XIDE_ACTION_DEBUG_JIT:
    case XIDE_ACTION_DEBUG_START:
        xideWorkbenchRevealBottom(a,XIDE_DEBUG);
        if(d->state==DB_IDLE) launchDebug(d,id==XIDE_ACTION_DEBUG_JIT,0,NULL);
        else sendControl(d,"continue");
        break;
    case XIDE_ACTION_DEBUG_PAUSE: sendControl(d,"pause");break;
    case XIDE_ACTION_DEBUG_NEXT: sendControl(d,"next");break;
    case XIDE_ACTION_DEBUG_IN: sendControl(d,"stepIn");break;
    case XIDE_ACTION_DEBUG_OUT: sendControl(d,"stepOut");break;
    case XIDE_ACTION_DEBUG_STOP: sendControl(d,"terminate");d->state=DB_STOPPING;break;
    case XIDE_ACTION_DEBUG_BREAK:
        togglePoint(d,debugPath(d,doc),caretLine(doc));stackRows(d);break;
    case XIDE_ACTION_DEBUG_CURSOR: {
        xvalue* args=xrtValueObject();xdSource(args,debugPath(d,doc));xdNum(args,"line",caretLine(doc));
        sendDebug(d,"xlang/runToCursor",args,0,NULL);
        break;
    }
    case XIDE_ACTION_DEBUG_CLEAR:
        xrtValueRelease(d->functions);d->functions=xrtValueArray();
        sendFunctions(d);
        while(d->count>0) {
            DebugPoint b=d->points[--d->count];
            if(d->ready && b.file) sendPoints(d,b.file);
            dropPoint(&b);
        }
        ++a->workbenchLayoutRevision;
        stackRows(d);invalidateEditors(d);break;
    case XIDE_ACTION_DEBUG_WATCH:
        xideWorkbenchRevealBottom(a,XIDE_DEBUG);
        xuiEditSetText(d->input,"watch ");xuiSetFocusWidget(a->context,d->input);
        break;
    }
    xgeRenderRequest();return 1;
}
static void consoleCommand(Debug* d,const char* command)
{
    if(!command || !*command)return;
    while(*command==' ' || *command=='\t')++command;
    if(!strncmp(command,"attach",6) && (!command[6] || command[6]==' ' || command[6]=='\t')) {
        /* The rendezvous token must never appear in the console transcript. */
        char* end=NULL;
        long long pid=strtoll(command+6,&end,10);
        if(d->state!=DB_IDLE) printDebug(d,"请先结束当前调试。\n");
        else if(pid<=0 || pid>UINT32_MAX || !end || *end!=' ' ||
                strlen(end+1)!=32 || strspn(end+1,"0123456789abcdef")!=32)
            printDebug(d,"用法  attach 进程号 32位小写十六进制令牌\n");
        else launchDebug(d,0,pid,end+1);
        return;
    }
    printDebug(d,"> %s\n",command);
    if(!strncmp(command,"func ",5) && command[5]) {
        const char* name=command+5;
        size_t i=0,n=xrtValueCount(d->functions);
        while(i<n && strcmp(xdString(xdAt(d->functions,i)),name))++i;
        if(i<n)xrtValueArrayRemove(d->functions,i,1);
        else if(n<64)xrtValueArrayAppendNew(d->functions,xrtValueString(xdView(name)));
        else { printDebug(d,"函数断点最多 64 项。\n");return; }
        ++d->app->workbenchLayoutRevision;
        sendFunctions(d);stackRows(d);xideActionsRefresh(d->app);
    } else if(!strncmp(command,"catch ",6)) {
        const char* mode=command+6;
        if(!strcmp(mode,"off"))d->exceptions=0;
        else if(!strcmp(mode,"raised"))d->exceptions=1;
        else if(!strcmp(mode,"uncaught"))d->exceptions=2;
        else if(!strcmp(mode,"all"))d->exceptions=3;
        else { printDebug(d,"用法  catch off / raised / uncaught / all\n");return; }
        ++d->app->workbenchLayoutRevision;
        sendExceptions(d);
    } else if(!strncmp(command,"input ",6) || !strcmp(command,"eof")) {
        char line[4097];
        if(strlen(command)>sizeof(line)+4) { printDebug(d,"单行输入最多 4095 字节。\n");return; }
        xvalue* args=xrtValueObject();
        int bytes=0;
        if(*command=='i') {
            bytes=snprintf(line,sizeof(line),"%s\n",command+6);
            xdStr(args,"text",line);
        } else xdFlag(args,"eof",1);
        sendDebug(d,"xlang/input",args,bytes,NULL);
    } else if(!strncmp(command,"watch ",6) && command[6]) {
        if(xrtValueCount(d->watches)>=64) { printDebug(d,"监视最多 64 项。\n");return; }
        ++d->app->workbenchLayoutRevision;
        xvalue* w=xdAdd(d->watches);xdStr(w,"expr",command+6);
        if(d->frame) evaluate(d,command+6,(int)xrtValueCount(d->watches));
        variableRows(d);
    } else if(!strcmp(command,"unwatch")) {
        ++d->app->workbenchLayoutRevision;
        xrtValueRelease(d->watches);d->watches=xrtValueArray();variableRows(d);
    } else if(!strncmp(command,"if ",3) || !strncmp(command,"hit ",4) || !strncmp(command,"log ",4)) {
        xide_document* doc=d->app->activeDocument;
        const char* path=debugPath(d,doc);
        if(!path) return;
        int line=caretLine(doc);
        int at=findPoint(d,path,line);
        if(at<0) { togglePoint(d,path,line); at=findPoint(d,path,line); }
        if(at<0) return;
        DebugPoint* b=d->points+at;
        char** field=*command=='i'?&b->condition:*command=='h'?&b->hit:&b->log;
        free(*field);*field=copyText(strchr(command,' ')+1);
        ++d->app->workbenchLayoutRevision;
        sendPoints(d,path);stackRows(d);
        printDebug(d,"%s  第 %d 行断点已更新\n",xdBase(b->file),b->line);
    } else if(!strcmp(command,"help")) {
        printDebug(d,"表达式直接输入，watch 表达式 添加监视，unwatch 清空监视，set 名称 = 表达式 修改变量。\n当前行用 if 条件、hit 次数、log 文本 {表达式} 设置断点。\nfunc 函数名 切换函数断点。catch raised / uncaught / all / off 选择异常类型。\ninput 文本 发送一行，eof 关闭输入。附加用 attach 进程号 令牌。\n");
    } else if(!d->frame) printDebug(d,"请在程序暂停后求值。输入 help 查看命令。\n");
    else if(!strncmp(command,"set ",4)) {
        const char* eq=strchr(command+4,'=');
        if(!eq || eq==command+4) { printDebug(d,"用法  set 名称 = 表达式\n");return; }
        size_t n=(size_t)(eq-command)-4;
        while(n && command[3+n]==' ')--n;
        for(int j=0;j<3;++j) {
            for(size_t i=0;d->scopes[j] && i<xrtValueCount(d->scopes[j]);++i) {
                const char* name=xdText(xdAt(d->scopes[j],i),"name");
                if(strlen(name)!=n || strncmp(name,command+4,n))continue;
                xvalue* args=xrtValueObject();
                xdNum(args,"variablesReference",d->refs[j]);xdStr(args,"name",name);xdStr(args,"value",eq+1);
                sendDebug(d,"setVariable",args,0,NULL);return;
            }
        }
        printDebug(d,"当前栈帧中没有该变量。\n");
    } else evaluate(d,command,0);
}
static void debugButton(xui_widget w,void* user)
{
    Debug* d=user;
    if(w==d->submit) {
        consoleCommand(d,xuiEditGetText(d->input));
        xuiEditSetText(d->input,"");xuiSetFocusWidget(d->app->context,d->input);
    } else for(size_t i=0;i<DBG_COUNT(controls);++i)
        if(d->buttons[i]==w) xideActionExecute(d->app,controls[i]);
}
static int debugKey(xui_widget w,const xui_event_t* e,void* user)
{
    Debug* d=user;
    if(e->iPhase==XUI_EVENT_PHASE_TARGET && e->iKey==XUI_KEY_ENTER && !e->iModifiers && !d->composing) {
        debugButton(d->submit,d);
        return XUI_EVENT_DISPATCH_STOP;
    }
    return d->originalKey?d->originalKey(w,e,d->keyUser):XUI_OK;
}
static int debugIme(xui_widget w,const xui_event_t* e,void* user)
{
    Debug* d=user;
    if(e->iPhase==XUI_EVENT_PHASE_TARGET) d->composing=e->bCompositionActive;
    return d->originalIme?d->originalIme(w,e,d->imeUser):XUI_OK;
}

static int layoutDebug(xui_widget panel,xui_rect_t area,void* user)
{
    Debug* d=user;
    float x=area.fX+4,y=area.fY+3,w=fmaxf(1,area.fW-8);
    float h=fmaxf(1,area.fH-6),bar=fminf(29,h*0.25f);
    float unit=fminf(88,w/10.5f);
    for(size_t i=0;i<DBG_COUNT(controls);++i)
        DBG_TRY(xuiLayoutArrangeChild(panel,d->buttons[i],(xui_rect_t){x+unit*i,y,fmaxf(1,unit-3),bar}));
    float left=unit*DBG_COUNT(controls);
    DBG_TRY(xuiLayoutArrangeChild(panel,d->stateLabel,(xui_rect_t){x+left+3,y,fmaxf(1,w-left-3),bar}));
    y+=bar+4;
    h=fmaxf(1,h-bar-4);
    float a=w*.28f,b=w*.32f,c=fmaxf(1,w-a-b);
    DBG_TRY(xuiLayoutArrangeChild(panel,d->stack,(xui_rect_t){x,y,fmaxf(1,a-4),h}));
    DBG_TRY(xuiLayoutArrangeChild(panel,d->vars,(xui_rect_t){x+a,y,fmaxf(1,b-4),h}));
    DBG_TRY(xuiLayoutArrangeChild(panel,d->console,(xui_rect_t){x+a+b,y,c,fmaxf(1,h-bar-4)}));
    float send=fminf(56,c*.24f);
    DBG_TRY(xuiLayoutArrangeChild(panel,d->input,(xui_rect_t){x+a+b,y+h-bar,fmaxf(1,c-send-3),bar}));
    DBG_TRY(xuiLayoutArrangeChild(panel,d->submit,(xui_rect_t){x+w-send,y+h-bar,send,bar}));
    return XUI_OK;
}
static int makeButton(Debug* d,xui_widget* target,const char* name)
{
    xui_button_desc_t b={.iSize=sizeof(b),.pFont=d->app->uiFont,.sText=name};
    DBG_TRY(xuiButtonCreate(d->app->context,target,&b));
    DBG_TRY(xuiButtonSetClick(*target,debugButton,d));
    return xuiWidgetAddChild(d->panel,*target);
}
int xideDebugCreate(xide_app* app)
{
    Debug* d=calloc(1,sizeof(*d));
    if(!d)return XUI_ERROR_OUT_OF_MEMORY;
    d->app=app;app->debug=d;
    d->watches=xrtValueArray();d->functions=xrtValueArray();d->exceptions=2;
    DBG_TRY(xuiWidgetCreate(app->context,&d->panel));
    app->panels[XIDE_DEBUG]=d->panel;
    DBG_TRY(xuiWidgetSetLayoutType(d->panel,XUI_LAYOUT_MANUAL));
    DBG_TRY(xuiWidgetSetLayoutChildrenCallback(d->panel,layoutDebug,d));
    for(size_t i=0;i<DBG_COUNT(controls);++i) DBG_TRY(makeButton(d,d->buttons+i,labels[i]));
    xui_label_desc_t label={.iSize=sizeof(label),.pFont=app->uiFont,.sText="未启动"};
    DBG_TRY(xuiLabelCreate(app->context,&d->stateLabel,&label));
    DBG_TRY(xuiWidgetAddChild(d->panel,d->stateLabel));
    xui_tree_view_desc_t tree={.iSize=sizeof(tree),.pFont=app->uiFont,.fItemHeight=23,.fPadding=4,.fIndent=10};
    for(int i=0;i<2;++i) {
        xui_widget* widget=i?&d->vars:&d->stack;
        DBG_TRY(xuiTreeViewCreate(app->context,widget,&tree));
        DBG_TRY(xuiTreeViewSetSelect(*widget,selected,d));
        DBG_TRY(xuiWidgetAddChild(d->panel,*widget));
    }
    xui_code_edit_desc_t output={.iSize=sizeof(output),.pFont=app->codeFont,.sText="",.bReadonly=1,.bWordWrap=1};
    DBG_TRY(xuiCodeEditCreate(app->context,&d->console,&output));
    DBG_TRY(xuiCodeEditSetDefaultMargins(d->console,0,0,0,0));
    DBG_TRY(xuiWidgetAddChild(d->panel,d->console));
    xui_input_desc_t input={.iSize=sizeof(input),.pFont=app->uiFont};
    DBG_TRY(xuiInputCreate(app->context,&d->input,&input));
    DBG_TRY(xuiWidgetSetAccessibleName(d->input,"调试控制台输入"));
    DBG_TRY(xuiWidgetAddChild(d->panel,d->input));
    DBG_TRY(xuiWidgetGetEventHandler(d->input,XUI_EVENT_KEY_DOWN,&d->originalKey,&d->keyUser));
    DBG_TRY(xuiWidgetSetEventHandler(d->input,XUI_EVENT_KEY_DOWN,debugKey,d));
    DBG_TRY(xuiWidgetGetEventHandler(d->input,XUI_EVENT_IME_COMPOSITION,&d->originalIme,&d->imeUser));
    DBG_TRY(xuiWidgetSetEventHandler(d->input,XUI_EVENT_IME_COMPOSITION,debugIme,d));
    DBG_TRY(makeButton(d,&d->submit,"执行"));
    printDebug(d,"调试控制台  ·  输入 help 查看命令\n");
    stackRows(d);variableRows(d);
    return XUI_OK;
}
void xideDebugDestroy(xide_app* a)
{
    Debug* d=a->debug;
    if(!d)return;
    if(d->process) xideProcessCloseInput(d->process);
    releaseSession(d);
    for(int i=0;i<d->count;++i) dropPoint(d->points+i);
    for(int i=0;i<3;++i) xrtValueRelease(d->scopes[i]);
    clearRows(&d->stackRows);clearRows(&d->varRows);
    xrtValueRelease(d->threads);xrtValueRelease(d->frames);
    xrtValueRelease(d->expanded);xrtValueRelease(d->watches);xrtValueRelease(d->functions);
    free(d->location); free(d->rx.data);free(d->tx.data);free(d->output.data);
    free(d); a->debug=NULL;
}
static void pumpDebug(Debug* d)
{
    char buf[32768];
    if(d->tx.len) {
        size_t n=d->tx.len<sizeof(buf)?d->tx.len:sizeof(buf);
        if(xideProcessWrite(d->process,d->tx.data,n))xldConsume(&d->tx,n);
    }
    for(int i=0;i<16;++i) {
        size_t n=xideProcessRead(d->process,buf,sizeof(buf));
        if(!n)break;
        if(!xldAppend(&d->rx,buf,n)) { d->failed=1;break; }
        xvalue* msg=NULL;
        int ret;
        while((ret=xdReadPacket(&d->rx,&msg))>0) {
            const char* type=xdText(msg,"type");
            if(!strcmp(type,"event")) onDebugEvent(d,xdText(msg,"event"),xdGet(msg,"body"));
            if(!strcmp(type,"response")) onDebugReply(d,msg);
            xrtValueRelease(msg);
        }
        if(ret<0) { d->failed=1;printDebug(d,"调试协议消息格式错误\n");break; }
    }
    size_t n=xideProcessReadError(d->process,buf,sizeof(buf)-1);
    if(n) { buf[n]=0;printDebug(d,"%s",buf); }
    xide_process_info info={0};
    xideProcessGetInfo(d->process,&info);
    if(info.state==XIDE_PROCESS_FINISHED) {
        xide_document* script=scriptDocument(d,d->virtualPath);
        if(script && !script->dirty)xideEditorClose(d->app,script,1,NULL);
        if(info.error[0])printDebug(d,"%s\n",info.error);
        releaseSession(d);clearStop(d);
    } else {
        if(info.droppedBytes || info.ioError || d->failed) xideProcessCancel(d->process);
        xgeRenderRequestAfter(.015f);
    }
}
void xideDebugPoll(xide_app* app)
{
    Debug* d=app->debug;
    if(!d)return;
    int before=d->state;
    if(d->process)pumpDebug(d);
    if(d->dirty) {
        if(xuiCodeEditSetText(d->console,d->output.data?d->output.data:"")==XUI_OK) {
            xui_code_document text=xuiCodeEditGetDocument(d->console);
            xuiCodeSelectionGotoOffset(xuiCodeEditGetSelection(d->console),text,xuiCodeDocumentGetLength(text),0);
            xuiCodeEditEnsureCaretVisible(d->console);
        }
        d->dirty=0;
    }
    if(before!=d->state || !app->frames || d->shownState!=d->state+1) {
        const char* state[]={"未启动","正在构建","运行中","已暂停","正在结束"};
        xuiLabelSetText(d->stateLabel,state[d->state]);
        xuiButtonSetText(d->buttons[6],xdGet(d->launch,"processId")?"断开":"结束");
        xuiButtonSetText(d->buttons[0],d->state==DB_PAUSED?"继续 F6":"开始 F6");
        d->shownState=d->state+1;
        xideActionsRefresh(app);
    }
    for(size_t i=0;i<DBG_COUNT(controls);++i) {
        int enabled=xideDebugEnabled(app,controls[i]);
        if(enabled!=xuiWidgetGetEnabled(d->buttons[i])) xuiWidgetSetEnabled(d->buttons[i],enabled);
    }
}

/* Persist definitions only. Attach credentials, evaluated values, console
 * contents and source references never belong to a workspace snapshot. */
xvalue* xideDebugCapture(xide_app* a)
{
    xvalue* state=xrtValueObject();
    Debug* d=a->debug;
    if(!d || !state)return state;
    xdPut(state,"functions",xrtValueDeepClone(d->functions));
    xdNum(state,"exceptions",d->exceptions);
    xvalue* points=xdList(state,"points");
    for(int i=0;i<d->count;++i) {
        DebugPoint* b=&d->points[i];
        if(d->virtualPath && !strcmp(b->file,d->virtualPath))continue;
        xvalue* v=xdAdd(points);
        xdStr(v,"path",b->file);xdNum(v,"line",b->line);
        if(b->condition)xdStr(v,"condition",b->condition);
        if(b->hit)xdStr(v,"hit",b->hit);
        if(b->log)xdStr(v,"log",b->log);
    }
    xvalue* expressions=xdList(state,"watches");
    for(size_t i=0;i<xrtValueCount(d->watches);++i) {
        const char* expr=xdText(xdAt(d->watches,i),"expr");
        xrtValueArrayAppendNew(expressions,xrtValueString(xdView(expr)));
    }
    return state;
}
void xideDebugRestore(xide_app* a,const xvalue* state)
{
    Debug* d=a->debug;
    if(!d)return;
    if(d->process && d->state!=DB_STOPPING) {
        sendDebug(d,"disconnect",NULL,0,NULL);
        d->state=DB_STOPPING;
    }
    while(d->count)dropPoint(&d->points[--d->count]);
    xrtValueRelease(d->watches);d->watches=xrtValueArray();
    xrtValueRelease(d->functions);d->functions=xrtValueArray();
    xvalue* names=xdGet(state,"functions");
    for(size_t i=0;names && i<64 && i<xrtValueCount(names);++i) {
        const char* name=xdString(xdAt(names,i));
        if(*name)xrtValueArrayAppendNew(d->functions,xrtValueString(xdView(name)));
    }
    d->exceptions=xdGet(state,"exceptions")?(int)(xdInt(state,"exceptions")&3):2;
    xvalue* points=xdGet(state,"points");
    xvalue* expressions=xdGet(state,"watches");
    for(size_t i=0;points && i<DBG_BREAKS && i<xrtValueCount(points);++i) {
        xvalue* v=xdAt(points,i);
        const char* path=xdText(v,"path");
        int64_t line=xdInt(v,"line");
        if(!*path || !xidePathHasExtension(path,".xl") || line<=0 || line>INT_MAX ||
            findPoint(d,path,(int)line)>=0)continue;
        char* filename=copyText(path);
        if(!filename)break;
        DebugPoint* b=&d->points[d->count++];
        *b=(DebugPoint){.file=filename,.line=(int)line};
        if(*xdText(v,"condition"))b->condition=copyText(xdText(v,"condition"));
        if(*xdText(v,"hit"))b->hit=copyText(xdText(v,"hit"));
        if(*xdText(v,"log"))b->log=copyText(xdText(v,"log"));
    }
    for(size_t i=0;expressions && i<64 && i<xrtValueCount(expressions);++i) {
        const char* expr=xdString(xdAt(expressions,i));
        if(*expr)xdStr(xdAdd(d->watches),"expr",expr);
    }
    stackRows(d);variableRows(d);invalidateEditors(d);
}

/* Only available with the hidden bounded GUI profile. Exercise the same
 * gutter, toolbar, watches and editor navigation as an interactive session. */
int xideDebugSmokeFrame(xide_app* a)
{
    Debug* d=a->debug;
    if(!d || a->frames<3)return 0;
    if(!d->smokeStart)d->smokeStart=GetTickCount64();
    if(GetTickCount64()-d->smokeStart>30000 || d->failed)goto fail;
    if(!d->smokeStep && getenv("XIDE_SMOKE_ATTACH")) {
        xideDebugAction(a,XIDE_ACTION_DEBUG_ATTACH);
        char cmd[96];
        snprintf(cmd,sizeof(cmd),"attach %s",getenv("XIDE_SMOKE_ATTACH"));
        xuiEditSetText(d->input,cmd);
        debugButton(d->submit,d);
        d->smokeStep=11;
    } else if(d->smokeStep==11 && d->line==1 && d->scopes[2]) {
        if(!a->activeDocument || a->activeDocument->id!=d->virtualDoc || !d->virtualPath ||
            a->activeDocument->path || a->activeDocument->dirty)goto fail;
        debugButton(d->buttons[2],d);
        d->smokeStep=12;
    } else if(d->smokeStep==12 && d->line==2 && d->scopes[2]) {
        if(strcmp(xdText(xdAt(d->scopes[2],0),"value"),"42"))goto fail;
        xuiEditSetText(d->input,"set n = n + 1");
        debugButton(d->submit,d);
        d->smokeStep=13;
    } else if(d->smokeStep==13 && d->scopes[2] && !strcmp(xdText(xdAt(d->scopes[2],0),"value"),"43")) {
        if(a->screenshot && xideAppCapture(a,a->screenshot)!=XUI_OK)goto fail;
        a->screenshot=NULL;
        debugButton(d->buttons[6],d);
        d->smokeStep=14;
    } else if(d->smokeStep==14 && d->state==DB_IDLE) {
        puts("XIDE DAP OK: attach, script source, edit n=43, detach");
        a->debugSmoke=0;
        return 1;
    } else if(!d->smokeStep) {
        xide_document* doc=a->activeDocument;
        if(!doc || !doc->editor || !doc->path)goto fail;
        xui_code_margin_model model=xuiCodeEditGetMargins(doc->editor);
        for(int i=0;i<xuiCodeMarginModelGetCount(model);++i) {
            xui_code_margin_info_t info={.iSize=sizeof(info)};
            if(xuiCodeMarginModelGet(model,i,&info)!=XUI_OK || info.iKind!=XUI_CODE_MARGIN_MARKER || !info.onEvent)continue;
            info.onEvent(doc->editor,info.iId,8,XUI_EVENT_POINTER_DOWN,(xui_rect_t){0},info.pUser);
        }
        if(d->count!=1)goto fail;
        if(getenv("XIDE_SMOKE_JIT")) {
            consoleCommand(d,"func twice");
            consoleCommand(d,"catch raised");
        }
        xvalue* saved=xideDebugCapture(a);
        xideDebugRestore(a,NULL);
        xideDebugRestore(a,saved);
        xrtValueRelease(saved);
        if(d->count!=1 || d->points[0].line!=9)goto fail;
        if(getenv("XIDE_SMOKE_JIT")) {
            if(d->exceptions!=1 || xrtValueCount(d->functions)!=1)goto fail;
            xideDebugAction(a,XIDE_ACTION_DEBUG_JIT);
        }
        else debugButton(d->buttons[0],d);
        d->smokeStep=1;
    } else if(d->smokeStep==1 && d->line==9 && d->scopes[2]) {
        if(d->points[0].state!=1 || !d->frame)goto fail;
        if(getenv("XIDE_SMOKE_JIT")) {
            debugButton(d->buttons[0],d);
            d->smokeStep=15;
        } else {
            debugButton(d->buttons[3],d);
            d->smokeStep=2;
        }
    } else if(d->smokeStep==15 && d->line==1 && d->scopes[1]) {
        if(!d->frames || strcmp(xdText(xdAt(d->frames,0),"name"),"twice"))goto fail;
        debugButton(d->buttons[2],d);
        d->smokeStep=2;
    } else if(d->smokeStep==2 && d->line==2 && d->scopes[1]) {
        if(!d->frames || xrtValueCount(d->frames)!=2 ||
           strcmp(xdText(xdAt(d->scopes[1],0),"value"),"5") ||
           !a->activeDocument || !a->activeDocument->path ||
           strcmp(xdBase(a->activeDocument->path),"helper.xl"))goto fail;
        debugButton(d->buttons[2],d);
        d->smokeStep=3;
    } else if(d->smokeStep==3 && d->line==3 && d->scopes[0]) {
        xuiEditSetText(d->input,"watch result + v");
        debugButton(d->submit,d);
        d->smokeStep=4;
    } else if(d->smokeStep==4 && !strcmp(xdText(xdAt(d->watches,0),"result"),"15")) {
        d->smokeStep=5;
    } else if(d->smokeStep==5) {
        if(a->screenshot && xideAppCapture(a,a->screenshot)!=XUI_OK)goto fail;
        a->screenshot=NULL;
        debugButton(d->buttons[4],d);
        d->smokeStep=6;
    } else if(d->smokeStep==6 && d->line==10) {
        debugButton(d->buttons[0],d);
        d->smokeStep=7;
    } else if(d->smokeStep==7 && d->state==DB_IDLE) {
        if(!d->output.data || !strstr(d->output.data,"完成"))goto fail;
        puts("XIDE DAP OK: gutter, stepIn, two frames, variables, watch=15, stepOut, stdout, disconnect");
        a->debugSmoke=0;
        return 1;
    }
    if(d->state==DB_IDLE)goto fail;
    xgeRenderRequestAfter(.01f);
    return 0;
fail:
    fprintf(stderr,"XIDE DAP failed at step %d line %d\n%s\n",d->smokeStep,d->line,d->output.data?d->output.data:"");
    a->debugSmoke=0; a->taskExit=1;
    return 1;
}
