/* The viewer consumes the same immutable profile records as xl. Collection
 * and export run outside the event loop. No commands are sent through DAP. */
#include "ui/profile_view.h"
#include "ui/debug_view.h"
#include "ui/editor_view.h"
#include "ui/goto_view.h"
#include "ui/task_view.h"
#include "ui/workbench_windows.h"
#include "ui/file_dialog.h"
#include "platform/path.h"
#include "platform/process.h"
#include "services/execution_target.h"
#include "../../../src/profile/xlp_compare.h"
#include <math.h>
#include <ctype.h>
#include <stdarg.h>
#include <windows.h>
#include <shellapi.h>

#define CHECK(x) do {int code_=(x);if(code_!=XUI_OK)return code_;} while(0)
enum {RUN,MODE,JIT,SCOPE,PREVIEW,TRIGGER,START,STOP,HISTORY,BASE,HTML,
      LOAD,SAVE,SELECT,SOURCE,ORDER,THREAD,GRAPH,NORMALIZE,FOCUS,BUTTONS};
static const char* const labels[BUTTONS]={
    "开始分析","函数计时","AOT","仅选中","预览","自动开始","开始采集","结束采集","历史报告","选择基线","离线报告",
    "载入组","保存组","加入组","转到源码","自身耗时","全部线程","火焰图","全程对比","只分析此项"};
static const char* const methods[]={"timing","trace","sample"};
static const char* const modeText[]={"函数计时","短时追踪","CPU 采样"};
static const char* const sorts[]={"自身耗时","累计耗时","调用次数","最慢调用","变化量","平均耗时","P95"};
typedef struct {
    xui_rect_t rect;
    unsigned symbol,path;
    size_t event;
} ProfileBlock;
typedef struct xide_profile {
    xide_app* app;
    xui_widget panel,btn[BUTTONS],rules,status,columns,grid,detail,canvas;
    xide_process *run,*exporter;
    char *folder,*root,*report,*baseline,*html,*preset;
    XpReport data,base,loading;
    HANDLE reader;
    char *readPath;
    int readBase,loadOk,preview,manual,mode,subtree,jit,graph,sort,per;
    unsigned thread,focus;
    XpRow* rows;
    size_t count,selected;
    char** titles;
    size_t ntitles;
    int refreshing,done,smoke,failed;
    unsigned long long nextPoll,began;
    ProfileBlock blocks[4096];
    size_t nblocks;
    char output[8192];
    char message[1400];
} Profile;

static void status(Profile* v,const char* fmt,...)
{
    va_list args;
    va_start(args,fmt);
    vsnprintf(v->message,sizeof(v->message),fmt,args);
    va_end(args);
    xuiLabelSetText(v->status,v->message);
    xgeRenderRequest();
}
static void change(char** p,const char* value)
{
    char* copy=value?xrtStrDup(value):NULL;
    xrtFree(*p);*p=copy;
}
static void show(Profile* v)
{
    xide_app* a=v->app;
    if(!xideWorkbenchWindowVisible(a,XIDE_PROFILE)) xideWorkbenchToggleWindow(a,XIDE_PROFILE);
    xui_dock_window_info_t info={.iSize=sizeof(info)};
    if(xuiDockPanelGetWindowInfo(a->dock,a->windows[XIDE_PROFILE],&info)==XUI_OK &&
        info.iState==XUI_DOCK_PANEL_WINDOW_DOCKED)
        xuiDockPanelSetPaneActiveWindow(a->dock,info.iPane,a->windows[XIDE_PROFILE]);
    xgeRenderRequest();
}
static void redraw(Profile* v)
{
    xuiWidgetInvalidate(v->canvas,XUI_WIDGET_DIRTY_CACHE|XUI_WIDGET_DIRTY_RENDER);
    xgeRenderRequest();
}
static int isProfileSource(const XpSymbol* s)
{
    return s && s->line && *s->file && *s->file!='<' && !strchr(s->file,':') &&
        !strstr(s->file,"..") && !strchr("/\\",*s->file) && xidePathHasExtension(s->file,".xl");
}
static int source(Profile* v)
{
    if(v->selected>=v->count)return 0;
    XpSymbol* s=v->rows[v->selected].now;
    if(!v->root || !isProfileSource(s)){status(v,"没有可用的 xlang 源位置");return 0;}
    char* path=xidePathResolve(v->root,s->file);
    size_t size=0;
    xerror* previous=xrtTakeError();
    bytes file=path?xrtFileReadAllLimit(path,64*1024*1024,&size):NULL;
    unsigned char hash[32];
    char digest[65]={0};
    if(file && xrtSha256(file,size,hash))for(int i=0;i<32;++i)snprintf(digest+2*i,3,"%02x",hash[i]);
    xrtFree(file);
    xrtErrorFree(xrtTakeError());xrtSetErrorTake(previous);
    if(!digest[0] || (*s->hash && strcmp(digest,s->hash))) {
        status(v,"源码不存在或版本与报告不一致，已取消跳转  ·  %s",s->file);free(path);return 0;
    }
    xide_model_error error={0};
    int ok=xideEditorOpen(v->app,path,&error);
    free(path);
    xide_document* doc=v->app->activeDocument;
    if(!ok || !doc || !doc->editor || doc->dirty) {
        status(v,"无法跳转到未修改版本  ·  %s",error.message);return 0;
    }
    xui_code_document text=xuiCodeEditGetDocument(doc->editor);
    int offset=0;
    if(xuiCodeDocumentLineColumnToOffset(text,(int)s->line-1,0,&offset)!=XUI_OK)return 0;
    xideGotoRevealLine(doc->editor,(int)s->line-1);
    xuiCodeSelectionGotoOffset(xuiCodeEditGetSelection(doc->editor),text,offset,0);
    xuiCodeEditEnsureCaretVisible(doc->editor);
    return 1;
}
static void append(char* text,size_t cap,const char* fmt,...)
{
    size_t n=strlen(text);
    if(n>=cap-1)return;
    va_list args;va_start(args,fmt);vsnprintf(text+n,cap-n,fmt,args);va_end(args);
}
static void details(Profile* v)
{
    if(v->selected>=v->count){xuiCodeEditSetText(v->detail,"当前范围没有可见记录");return;}
    XpRow* row=v->rows+v->selected;
    XpSymbol* s=row->symbol;
    XpStats* st=&s->stats;
    XpReport* r=&v->data;
    char b[12288]={0};
    double scale=r->sample?1.:1e6;
    const char* unit=r->sample?r->unit:"ms";
    append(b,sizeof(b),"%s\n%s  %u:%u\n\n",s->name,s->file,s->line,s->column);
    if(*s->label)append(b,sizeof(b),"命名区间  %s\n",s->label);
    if(v->base.header) {
        append(b,sizeof(b),"基线 %g → 当前 %g %s\n变化 %+.4f ",row->baseline/scale,row->current/scale,unit,(row->current-row->baseline)/scale);
        if(!xpUsed(row->now))append(b,sizeof(b),"已消失");
        else if(!xpUsed(row->before))append(b,sizeof(b),"新增");
        else if(row->baseline)append(b,sizeof(b),"%+.2f%%",100*(row->current/row->baseline-1));
        append(b,sizeof(b),"\n\n");
    }
    if(row->now && !r->preview) {
        append(b,sizeof(b),"自身  %.4f %s  (%.2f%%)\n累计  %.4f %s\n",
            st->self/scale,unit,r->total?100.*st->self/r->total:0.,st->outer/scale,unit);
        if(r->sample)append(b,sizeof(b),"样本  %llu\n未知权重（全程） %.2f%%\n实测  %.1f Hz\n",st->samples,
            r->unknown?100.*r->unknown/(r->unknown+r->total):0.,r->elapsed?1.e9*r->ticks/r->elapsed:0.);
        else {
            append(b,sizeof(b),"完成  %llu   异常 %llu   截断 %llu\n",st->calls,st->errors,st->cuts);
            if(st->calls)append(b,sizeof(b),"最小  %.2f μs\n均值  %.2f μs\n最慢  %.2f μs\n",
                st->min/1000.,xpValue(NULL,s,XP_CALL)/1000.,st->max/1000.);
            const unsigned q[]={50,95,99};
            for(int i=0;i<3;++i)if(st->hist && st->calls>=100/(100-q[i]))
                append(b,sizeof(b),"P%u ≈ %.2f μs\n",q[i],xpQuantile(st,q[i])/1000.);
        }
        for(int down=0;down<=1;++down) {
            append(b,sizeof(b),"\n%s\n",down?"直接子调用":r->filtered?"最近可见上级":"调用者");
            XpU64* weight=calloc(r->capacity,sizeof(XpU64));
            if(!weight)break;
            for(size_t j=0;j<r->pathCount;++j) {
                XpPath* p=r->paths+j;
                if(!p->parent || !p->weight)continue;
                unsigned caller=r->paths[p->parent-1].symbol;
                if((down?caller:p->symbol)==s->id)weight[down?p->symbol:caller]+=p->weight;
            }
            for(int i=0;i<20;++i) {
                size_t best=0;
                for(size_t j=1;j<r->capacity;++j)if(weight[j]>weight[best])best=j;
                if(!best)break;
                append(b,sizeof(b),"%s   %.4f %s\n",r->symbols[best]->name,weight[best]/scale,unit);
                weight[best]=0;
            }
            free(weight);
        }
    }
    if(v->report)append(b,sizeof(b),"\n报告\n%s\n",v->report);
    xuiCodeEditSetText(v->detail,b);
}
static void clearTitles(Profile* v)
{
    for(size_t i=0;i<v->ntitles;++i)free(v->titles[i]);
    free(v->titles);v->titles=NULL;v->ntitles=0;
}
static void publish(Profile* v)
{
    XpReport* r=&v->data;
    if(!r->header)return;
    free(v->rows);v->selected=0;v->focus=0;
    v->rows=xpRows(r,v->base.header?&v->base:NULL,v->sort,v->per,&v->count);
    size_t n=v->count;
    xui_tree_view_node_t* nodes=calloc(n+1,sizeof(*nodes));
    char** titles=calloc(n+1,sizeof(*titles));
    if(!nodes || !titles){free(nodes);free(titles);status(v,"报告过大");return;}
    v->refreshing=1;
    size_t i=0;
    for(;i<n;++i) {
        XpRow* row=v->rows+i;
        XpStats* s=&row->symbol->stats;
        char text[1536];
        if(r->preview)snprintf(text,sizeof(text),"%s   %s      %s:%u",
            row->symbol->flags&1?"选中":"子调用",row->symbol->name,row->symbol->file,row->symbol->line);
        else if(v->base.header) {
            double scale=r->sample?1.:1e6;
            snprintf(text,sizeof(text),"%10.3f  → %10.3f   %+10.3f    %s%s",row->baseline/scale,row->current/scale,
                (row->current-row->baseline)/scale,row->symbol->name,
                !xpUsed(row->now)?"  [消失]":!xpUsed(row->before)?"  [新增]":"");
        } else if(r->sample)snprintf(text,sizeof(text),"%6.2f%%   %6.2f%%   %7llu 样本    %s",
            r->total?100.*s->self/r->total:0.,r->total?100.*s->outer/r->total:0.,s->samples,row->symbol->name);
        else snprintf(text,sizeof(text),"%6.2f%%  %9.3f   %9.3f  %8llu    %s",
            r->total?100.*s->self/r->total:0.,s->self/1e6,s->outer/1e6,s->calls,row->symbol->name);
        titles[i]=malloc(strlen(text)+1);
        if(!titles[i])break;
        strcpy(titles[i],text);
        nodes[i]=(xui_tree_view_node_t){.iId=(int)i+1,.iParent=-1,.sText=titles[i],.bEnabled=1};
    }
    if(xuiTreeViewSetNodes(v->grid,nodes,(int)i)==XUI_OK) {
        clearTitles(v);v->titles=titles;v->ntitles=i;
        if(i)xuiTreeViewSetSelected(v->grid,1);
    }else {while(i)free(titles[--i]);free(titles);}
    free(nodes);
    v->refreshing=0;v->nblocks=0;
    const char* columns=r->preview?"选择器预览":v->base.header?"基线 → 当前    差值":
        r->sample?"自身 %    累计 %    样本数    函数":"自身 %    自身 ms    累计 ms    完成次数    函数";
    xuiLabelSetText(v->columns,columns);
    status(v,"%s    ·    %s %s    ·    %.2f ms     %u 线程     %llu 帧     丢失 %llu%s%s%s",
        modeText[r->sample?2:r->trace?1:0],r->jit?"JIT":"AOT",r->configuration,r->elapsed/1e6,r->threads,r->frames,r->dropped,
        !r->complete?"   未完整写入":!r->started?"   未开始":r->filtered?"   自身含未观测调用":"",
        v->base.header && !xpCompatible(r,&v->base)?"   配置不同，仅供参考":"",
        r->unavailable || r->rejected?"   部分线程未记录":"");
    xuiButtonSetText(v->btn[ORDER],r->sample && v->sort==XP_CALLS?"样本数":sorts[v->sort]);
    details(v);redraw(v);
}
static void selected(xui_widget w,int id,void* user)
{
    Profile* v=user;
    if(v->refreshing || id<=0 || (size_t)id>v->count)return;
    v->selected=(size_t)id-1;
    details(v);redraw(v);
}
static int openRow(xui_widget w,const xui_event_t* e,void* user)
{
    if(e->iPhase==XUI_EVENT_PHASE_TARGET)source(user);
    return XUI_OK;
}

static void block(Profile* v,xui_draw_context draw,xui_rect_t rect,unsigned symbol,unsigned path,size_t event,int spike)
{
    static const uint32_t colors[]={0x89d6c8ff,0x98c7eeff,0xe8baa1ff,0xc0b8efff,0x91d1e6ff,0xf3d28fff};
    if(rect.fW<.7f || rect.fH<1.f)return;
    if(v->nblocks<4096)v->blocks[v->nblocks++]=(ProfileBlock){rect,symbol,path,event};
    xui_proxy proxy=&v->app->proxy;
    int match=v->selected<v->count && v->rows[v->selected].now==xpSymbol(&v->data,symbol);
    proxy->drawRectFill(proxy,draw,rect,spike?0xed995bff:colors[symbol%6]);
    if(match)proxy->drawRectStroke(proxy,draw,rect,1.5f,0x007469ff);
    if(rect.fW<25 || rect.fH<15)return;
    rect.fX+=4;rect.fW-=6;
    xui_text_item_t item={.iSize=sizeof(item),.pFont=v->app->uiFont,.sText=v->data.symbols[symbol]->name,
        .iTextSize=-1,.iFlags=XUI_TEXT_SHAPE_DEFAULT};
    proxy->drawText(proxy,draw,&item,rect,0x172f45ff,XUI_TEXT_ALIGN_MIDDLE|XUI_TEXT_CLIP);
}
typedef struct {float left,width,next;int depth;} PathLayout;
static int chart(xui_widget widget,xui_draw_context draw,uint32_t state,void* user)
{
    Profile* v=user;
    XpReport* r=&v->data;
    xui_rect_t rect=xuiWidgetGetContentRect(widget);
    v->nblocks=0;
    if(!r->header || !r->total || rect.fW<=0 || rect.fH<2)return XUI_OK;
    if(v->graph==1 && r->eventCount && r->elapsed) {
        float h=fminf(24,rect.fH/(v->thread?1:r->threads?r->threads:1));
        for(size_t i=0;i<r->eventCount;++i) {
            XpEvent* e=r->events+i;
            if(v->thread && v->thread!=e->thread)continue;
            double scale=rect.fW/r->elapsed;
            float width=(float)(e->elapsed*scale);
            if(width<.7f)continue;
            block(v,draw,(xui_rect_t){rect.fX+(float)(e->start*scale),rect.fY+(v->thread?0:e->thread-1)*h,
                width,h-1},e->symbol,0,i,0);
        }
    }else if(v->graph==2 && r->frames) {
        XpU64 high=16666667;
        for(size_t i=0;i<r->eventCount;++i) {
            XpEvent* e=r->events+i;
            if((!v->thread || v->thread==e->thread) && (r->symbols[e->symbol]->flags&4) && !e->cut && e->elapsed>high)
                high=e->elapsed;
        }
        float unit=rect.fW/r->frames;
        unsigned index=0;
        for(size_t i=0;i<r->eventCount;++i) {
            XpEvent* e=r->events+i;
            if((v->thread && v->thread!=e->thread) || !(r->symbols[e->symbol]->flags&4) || e->cut)continue;
            float h=fmaxf(3,rect.fH*e->elapsed/high);
            block(v,draw,(xui_rect_t){rect.fX+unit*index++,rect.fY+rect.fH-h,fmaxf(1,unit-1),h},
                e->symbol,0,i,e->elapsed>16666667);
        }
    }else{
        PathLayout* levels=calloc(r->pathCount+1,sizeof(*levels));
        if(!levels)return XUI_OK;
        levels[0]=(PathLayout){rect.fX,rect.fW,rect.fX,-1};
        for(size_t i=0;i<r->pathCount;++i) {
            XpPath* p=r->paths+i;
            if(!p->weight || (v->focus && p->id!=v->focus && (!p->parent || !levels[p->parent].width)))continue;
            unsigned parent=p->id==v->focus?0:p->parent;
            PathLayout* up=levels+parent;
            XpU64 denom=parent?r->paths[parent-1].weight:v->focus?p->weight:r->total;
            float width=denom?up->width*p->weight/denom:0;
            PathLayout* l=levels+p->id;
            *l=(PathLayout){up->next,width,up->next,up->depth+1};
            up->next+=width;
            float y=rect.fY+l->depth*23;
            if(y+22<=rect.fY+rect.fH)block(v,draw,(xui_rect_t){l->left,y,width-1,22},p->symbol,p->id,0,0);
        }
        free(levels);
    }
    return XUI_OK;
}
static int chartClick(xui_widget widget,const xui_event_t* e,void* user)
{
    Profile* v=user;
    if(e->iPhase!=XUI_EVENT_PHASE_TARGET)return XUI_OK;
    xui_rect_t origin=xuiWidgetGetWorldRect(widget);
    float x=e->fX-origin.fX,y=e->fY-origin.fY;
    if(e->iButton!=XUI_POINTER_BUTTON_LEFT) {v->focus=0;redraw(v);return XUI_OK;}
    for(size_t i=v->nblocks;i;--i) {
        ProfileBlock b=v->blocks[i-1];
        if(x<b.rect.fX || x>=b.rect.fX+b.rect.fW || y<b.rect.fY || y>=b.rect.fY+b.rect.fH)continue;
        for(size_t j=0;j<v->count;++j)if(v->rows[j].now && v->rows[j].now->id==b.symbol) {
            v->selected=j;
            xuiTreeViewSetSelected(v->grid,(int)j+1);
            details(v);break;
        }
        if(b.path && b.path<=v->data.pathCount) {
            v->focus=v->focus==b.path?v->data.paths[b.path-1].parent:b.path;
            status(v,"已聚焦调用路径    ·    再次点击返回上级    ·    右键重置");
        }else if(b.event<v->data.eventCount){
            XpEvent* t=v->data.events+b.event;
            status(v,"%s   线程 %u   起点 %.3f ms   耗时 %.3f ms   自身 %.3f ms   任务 %u   父任务 %u",
                v->data.symbols[b.symbol]->name,t->thread,t->start/1e6,t->elapsed/1e6,t->self/1e6,t->task,t->caller);
        }
        redraw(v);break;
    }
    return XUI_OK;
}

static DWORD WINAPI readProfile(void* param)
{
    Profile* v=param;
    v->loadOk=xpRead(&v->loading,v->readPath);
    xrtErrorFree(xrtTakeError());
    return 0;
}
static int load(Profile* v,const char* path,int base)
{
    if(!path || v->reader)return 0;
    change(&v->readPath,path);
    v->readBase=base;v->loadOk=0;
    if(v->readPath)v->reader=CreateThread(NULL,0,readProfile,v,0,NULL);
    if(!v->reader){status(v,"无法读取报告");return 0;}
    status(v,"正在读取  %s",path);
    xgeRenderRequestAfter(.03f);
    return 1;
}
static void finishLoad(Profile* v)
{
    CloseHandle(v->reader);v->reader=NULL;
    if(!v->loadOk || (v->readBase && strcmp(v->data.unit,v->loading.unit))) {
        status(v,"无法读取报告或计量单位不同  %s",v->loading.error);
        v->failed=1;xpClear(&v->loading);return;
    }
    if(v->readBase){
        xpClear(&v->base);v->base=v->loading;change(&v->baseline,v->readPath);
    }else{
        xpClear(&v->data);v->data=v->loading;change(&v->report,v->readPath);
        if(v->base.header && strcmp(v->base.unit,v->data.unit)){
            xpClear(&v->base);change(&v->baseline,NULL);
        }
    }
    memset(&v->loading,0,sizeof(v->loading));
    v->thread=v->per=v->focus=0;
    xpAggregate(&v->data,0);
    if(v->base.header)xpAggregate(&v->base,0);
    v->sort=v->base.header?XP_DELTA:XP_SELF;
    v->graph=v->data.frames?2:0;
    xuiButtonSetText(v->btn[GRAPH],v->graph?"帧回调":"火焰图");
    xuiButtonSetText(v->btn[THREAD],"全部线程");
    xuiButtonSetText(v->btn[BASE],v->base.header?"清除基线":"选择基线");
    xuiButtonSetText(v->btn[NORMALIZE],"全程对比");
    publish(v);
}
static char* uniqueFile(Profile* v,const char* suffix)
{
    char* path=NULL;
    if(!v->folder || !xrtDirCreateAll(v->folder))return NULL;
    SYSTEMTIME now;GetLocalTime(&now);
    char prefix[64];
    snprintf(prefix,sizeof(prefix),"%04u%02u%02u-%02u%02u%02u-",now.wYear,now.wMonth,now.wDay,now.wHour,now.wMinute,now.wSecond);
    xfile f=xrtFileTemp(v->folder,prefix,suffix,&path);
    if(!f || !xrtClose(f) || !xrtFileDelete(path)){xrtFree(path);return NULL;}
    return path;
}
static void updateControls(Profile* v)
{
    xuiButtonSetText(v->btn[MODE],modeText[v->mode]);
    xuiButtonSetText(v->btn[JIT],v->jit?"JIT":"AOT");
    xuiButtonSetText(v->btn[SCOPE],v->subtree?"含子调用":"仅选中");
    xuiButtonSetText(v->btn[TRIGGER],v->manual?"手动开始":"自动开始");
}
static void addRule(Profile* v,const char* rule,int only)
{
    char text[8192]={0};
    const char* before=xuiEditGetText(v->rules);
    if(!only && before && *before)append(text,sizeof(text),"%s;",before);
    if(strlen(rule)+strlen(text)>=sizeof(text)){status(v,"分析组已满");return;}
    append(text,sizeof(text),"%s",rule);
    xuiEditSetText(v->rules,text);
    status(v,"已更新下次采集范围，可预览匹配函数");
}
static void fromCursor(Profile* v)
{
    xide_document* doc=v->app->activeDocument;
    if(!doc || !doc->editor)return;
    int pos=0,end=0;
    if(xuiCodeSelectionGetRange(xuiCodeEditGetSelection(doc->editor),&pos,&end)!=XUI_OK)return;
    const char* text=xuiCodeDocumentGetText(xuiCodeEditGetDocument(doc->editor));
    if(!text || pos<0 || end<0 || (size_t)end>strlen(text))return;
    if(pos==end) {
        while(pos>0 && (isalnum((unsigned char)text[pos-1]) || text[pos-1]=='_' || (unsigned char)text[pos-1]>=128))--pos;
        while(text[end] && (isalnum((unsigned char)text[end]) || text[end]=='_' || (unsigned char)text[end]>=128))++end;
    }
    char rule[1024];
    if(end<=pos || end-pos>990 || strcspn(text+pos," \n\r\t;,")<(size_t)(end-pos)){
        status(v,"请将光标放在函数名上，或选中限定名称");return;
    }
    snprintf(rule,sizeof(rule),"symbol:%.*s",end-pos,text+pos);
    addRule(v,rule,0);
}
/* The field is also a compact, editable representation of a saved group.
 * A leading minus excludes. @ marks the frame callback. */
static int saveGroup(Profile* v,const char* path)
{
    xvalue* o=xrtValueObject();
    xvalue *inc=xrtValueArray(),*exc=xrtValueArray(),*ranges=xrtValueArray();
    char* fields=xrtStrDup(xuiEditGetText(v->rules));
    int ok=fields && o && inc && exc && ranges;
    if(ok) {
        xrtValueObjectSetNew(o,xpStringView("version"),xrtValueInt(1));
        xrtValueObjectSetNew(o,xpStringView("method"),xrtValueString(xpStringView(methods[v->mode])));
        xrtValueObjectSetNew(o,xpStringView("scope"),xrtValueString(xpStringView(v->subtree?"subtree":"selected")));
        xrtValueObjectSetNew(o,xpStringView("start"),xrtValueString(xpStringView(v->manual?"manual":"auto")));
        char* next=fields;
        while(next && ok){
            char* key=next;next=strchr(key,';');if(next)*next++=0;
            while(*key==' ')++key;
            size_t n=strlen(key);while(n && key[n-1]==' ')key[--n]=0;
            if(!n)continue;
            if(*key=='@')ok=xrtValueObjectSetNew(o,xpStringView("frame"),xrtValueString(xpStringView(key+1)));
            else if(*key=='+')ok=xrtValueArrayAppendNew(ranges,xrtValueString(xpStringView(key+1)));
            else if(*key=='#'){
                char* eq=strchr(++key,'=');
                if(!eq){ok=0;break;}
                *eq++=0;char* tail=NULL;long value=strtol(eq,&tail,10);
                ok=tail!=eq && !*tail && value>=0 && xrtValueObjectSetNew(o,xpStringView(key),xrtValueInt(value));
            }else ok=xrtValueArrayAppendNew(*key=='-'?exc:inc,xrtValueString(xpStringView(*key=='-'?key+1:key)));
        }
        if(xrtValueCount(ranges))xrtValueObjectSet(o,xpStringView("ranges"),ranges);
        if(xrtValueCount(inc))xrtValueObjectSet(o,xpStringView("include"),inc);
        if(xrtValueCount(exc))xrtValueObjectSet(o,xpStringView("exclude"),exc);
        size_t size=0;
        char* json=ok?xrtJsonStringify(o,true,&size):NULL;
        ok=json && xrtFileWriteAll(path,(xbytesview){(const unsigned char*)json,size});
        xrtFree(json);
    }
    xrtFree(fields);xrtValueRelease(ranges);xrtValueRelease(inc);xrtValueRelease(exc);xrtValueRelease(o);
    return ok;
}

static int loadGroup(Profile* v,const char* path)
{
    size_t n=0;
    bytes data=xrtFileReadAllLimit(path,1024*1024,&n);
    if(!data)return 0;
    size_t bom=n>=3 && !memcmp(data,"\xef\xbb\xbf",3)?3:0;
    xvalue* o=xrtJsonParse((xstrview){(char*)data+bom,n-bom});
    xrtFree(data);
    char text[8192]={0};
    if(!o || xrtValueType(o)!=XVALUE_OBJECT){xrtValueRelease(o);return 0;}
    const char* method=xpString(xpField(o,"method"));
    int mode=!strcmp(method,"trace")?1:!strcmp(method,"sample")?2:0;
    int ok=o && xrtValueType(o)==XVALUE_OBJECT && (!*method || !strcmp(method,methods[mode]));
    for(int i=0;i<3 && ok;++i){
        xvalue* list=xpField(o,i==2?"ranges":i?"exclude":"include");
        if(!list)continue;
        if(xrtValueType(list)!=XVALUE_ARRAY || (!i && !xrtValueCount(list)))ok=0;
        for(size_t k=0;ok && k<xrtValueCount(list);++k){
            const char* key=xpString(xpAt(list,k));
            if(!*key || strchr(key,';'))ok=0;
            append(text,sizeof(text),"%s%s%s",*text?";":"",i==2?"+":i?"-":"",key);
        }
    }
    const char* frame=xpString(xpField(o,"frame"));
    if(*frame)append(text,sizeof(text),"%s@%s",*text?";":"",frame);
    const char* settings[]={"durationMs","delayMs","intervalMs","maxEvents","followTasks"};
    for(size_t i=0;i<sizeof(settings)/sizeof(*settings);++i)if(xpField(o,settings[i]))
        append(text,sizeof(text),"%s#%s=%llu",*text?";":"",settings[i],xpNumber(xpField(o,settings[i])));
    if(strlen(text)>=sizeof(text)-1)ok=0;
    if(ok){
        v->mode=mode;v->manual=!strcmp(xpString(xpField(o,"start")),"manual");
        v->subtree=!strcmp(xpString(xpField(o,"scope")),"subtree");
        xuiEditSetText(v->rules,text);updateControls(v);
    }
    xrtValueRelease(o);
    return ok;
}
static void chosen(xide_app* a,const char* path,void* user)
{
    Profile* v=a->profile;
    if(!path || !v)return;
    int mode=(int)(intptr_t)user;
    if(mode==LOAD || mode==SAVE){
        xerror* previous=xrtTakeError();
        int ok=mode==SAVE?saveGroup(v,path):loadGroup(v,path);
        xrtErrorFree(xrtTakeError());xrtSetErrorTake(previous);
        status(v,"%s  %s",ok?(mode==SAVE?"已保存":"已载入"):"无法读写分析组",path);
    }else{
        if(mode==HISTORY){
            xide_execution_context target={0};xideExecutionResolve(a,0,&target);
            const char* file=target.project?target.project->manifest:a->activeDocument?a->activeDocument->path:NULL;
            char* root=file?xidePathDirectory(file):NULL;
            change(&v->root,root);free(root);
        }
        load(v,path,mode==BASE);
    }
}
static void choose(Profile* v,int mode)
{
    if(v->reader || v->run)return;
    int preset=mode==SAVE || mode==LOAD;
    if(mode==BASE && !v->data.header){status(v,"请先打开当前报告");return;}
    if(mode==BASE && v->base.header) {
        xpClear(&v->base);change(&v->baseline,NULL);
        v->sort=XP_SELF;v->per=0;
        xuiButtonSetText(v->btn[BASE],"选择基线");xuiButtonSetText(v->btn[NORMALIZE],"全程对比");
        publish(v);return;
    }
    if(v->folder)xrtDirCreateAll(v->folder);
    xideFileDialogChoose(v->app,NULL,mode==SAVE?XUI_FILE_DIALOG_MODE_SAVE_FILE:XUI_FILE_DIALOG_MODE_OPEN_FILE,
        labels[mode],preset?"分析组|*.json":"xlang 性能报告|*.xlprof",
        preset && v->root?v->root:v->folder,mode==SAVE?".xlprofile.json":NULL,chosen,(void*)(intptr_t)mode);
}
static void discardPreset(Profile* v)
{
    if(v->preset){xrtFileDelete(v->preset);change(&v->preset,NULL);}
}
static void start(Profile* v,int preview)
{
    xide_app* a=v->app;
    if(v->run || v->reader || v->exporter || xideDebugActive(a) || xideTasksAdmissionHeld(a->tasks)){
        status(v,"当前会话结束后才可开始分析");return;
    }
    const char* compiler=xideTaskViewCompiler(a);
    if(!compiler || !*compiler){status(v,"请先设置 xlang 编译器");return;}
    xide_execution_context target={0};
    xideExecutionResolve(a,0,&target);
    char *working=NULL,*outputDir=NULL,*folder=NULL,*report=NULL;
    const char *program=NULL,*cfg=NULL;
    if(target.file || !target.project) {
        xide_document* doc=a->activeDocument;
        if(!doc || !doc->open || !xideEditorSaveForTask(a,doc) || !doc->path || !xidePathHasExtension(doc->path,".xl")){
            status(v,"请先打开并保存 xlang 文件或选择项目");return;
        }
        program=doc->path;
    }else{
        xide_project* p=target.project;
        if(!p->available || !p->id || !target.configurationId){status(v,"启动项目不可用");return;}
        char *id=xrtStrDup(p->id),*config=xrtStrDup(target.configurationId);
        int ok=id && config && xideEditorSaveForProject(a,p);
        p=ok?xideWorkspaceFindProject(&a->workspaceModel,id):NULL;
        xide_configuration* c=p?xideProjectFindConfiguration(p,config):NULL;
        xrtFree(id);xrtFree(config);
        char* output=NULL;
        xide_model_error error={0};
        if(!p || !p->available || !p->manifest || !c ||
            (p->dirty && !xideProjectSave(p,NULL,&error)) ||
            !xideTaskResolveTarget(&a->workspaceModel,p,c,0,&output,&working)){
            status(v,"请检查启动项目和编译配置  %s",error.message);free(output);goto done;
        }
        outputDir=xidePathDirectory(output);free(output);
        if(!outputDir){status(v,"无法确定输出目录");goto done;}
        program=p->manifest;cfg=c->id;
    }
    folder=xidePathDirectory(program);
    v->preset=uniqueFile(v,".json");
    report=uniqueFile(v,".xlprof");
    if(!folder || !report || !v->preset || !saveGroup(v,v->preset)){status(v,"无法创建报告或分析组无效");goto done;}
    const char* args[20]={"profile",program,"--out",report,"--preset",v->preset};
    int n=6;
    if(cfg){args[n++]="--configuration";args[n++]=cfg;}
    if(working){args[n++]="--cwd";args[n++]=working;}
    if(outputDir){args[n++]="--output-dir";args[n++]=outputDir;}
    if(preview)args[n++]="--preview";
    else if(v->jit)args[n++]="--jit";
    xide_process_spec spec={.program=compiler,.directory=folder,.arguments=args,.argumentCount=(size_t)n};
    char err[512]={0};
    v->run=xideProcessStart(&spec,err,sizeof(err));
    if(!v->run){status(v,"%s",err);goto done;}
    change(&v->root,folder);change(&v->report,report);
    v->done=v->failed=0;v->preview=preview;v->output[0]=0;v->nextPoll=0;
    v->began=GetTickCount64();v->nblocks=0;
    xpClear(&v->data);free(v->rows);v->rows=NULL;v->count=0;
    xuiTreeViewSetNodes(v->grid,NULL,0);
    xuiLabelSetText(v->columns,"");
    redraw(v);show(v);
    status(v,"正在构建分析目标  ·  %s",program);
    xuiCodeEditSetText(v->detail,"正在编译…");
    xideActionsRefresh(a);xgeRenderRequestAfter(.04f);
done:
    if(!v->run)discardPreset(v);
    free(folder);free(outputDir);free(working);xrtFree(report);
}
static int reportClosed(const char* path)
{
    char tail[192]={0};uint64 n=0;size_t count=0;
    /* Before the compiler process starts the file need not exist. XGE
     * propagates uncaught xrt errors out of the frame callback. */
    xerror* previous=xrtTakeError();
    xfile f=xrtOpen(path,XFILE_READ);
    if(!f){xrtErrorFree(xrtTakeError());xrtSetErrorTake(previous);return 0;}
    if(xrtFileSize(f,&n) && n>0) {
        size_t size=n<sizeof(tail)?(size_t)n:sizeof(tail)-1;
        if(xrtSeek(f,(int64)(n-size),XSEEK_START,NULL))xrtReadFull(f,tail,size,&count);
    }
    xrtClose(f);
    xrtErrorFree(xrtTakeError());xrtSetErrorTake(previous);
    return count && tail[count-1]=='\n' && strstr(tail,"\n[\"end\",")!=NULL;
}
static void control(Profile* v,int stop)
{
    if(!v->run || !v->report || v->done)return;
    char* path=malloc(strlen(v->report)+9);
    if(!path)return;
    sprintf(path,"%s.control",v->report);
    xerror* previous=xrtTakeError();
    xfile f=xrtOpen(path,XFILE_READ|XFILE_WRITE);
    free(path);
    char token[8];size_t count=0;
    int ok=f && xrtReadFull(f,token,8,&count) && count==8 && !memcmp(token+1,"XLPROF1",7) &&
        xrtSeek(f,0,XSEEK_START,NULL) && xrtWriteFull(f,stop?"X":"R",1,NULL);
    if(f)xrtClose(f);
    xrtErrorFree(xrtTakeError());xrtSetErrorTake(previous);
    status(v,"%s",ok?(stop?"正在结束采集，程序将继续运行":"已请求开始采集"):"目标尚未就绪");
}
static void offline(Profile* v)
{
    if(!v->data.header || !v->report || v->exporter || v->reader)return;
    const char* compiler=xideTaskViewCompiler(v->app);
    if(!compiler)return;
    xrtFree(v->html);v->html=uniqueFile(v,".html");if(!v->html)return;
    const char* args[12]={"profile",v->baseline?"diff":"report"};
    int n=2;
    if(v->baseline)args[n++]=v->baseline;
    args[n++]=v->report;args[n++]="--format";args[n++]="html";args[n++]="--out";args[n++]=v->html;
    if(v->baseline && v->per){args[n++]="--per";args[n++]=v->per==XP_CALL?"call":"frame";}
    xide_process_spec spec={.program=compiler,.directory=v->folder,.arguments=args,.argumentCount=(size_t)n};
    char err[512]={0};
    v->exporter=xideProcessStart(&spec,err,sizeof(err));
    status(v,"%s",v->exporter?"正在生成交互报告":err);
    xgeRenderRequestAfter(.03f);
}
void xideProfilePoll(xide_app* a)
{
    Profile* v=a->profile;
    if(!v)return;
    if(v->reader && WaitForSingleObject(v->reader,0)==WAIT_OBJECT_0)finishLoad(v);
    if(v->exporter){
        xide_process_info info={0};xideProcessGetInfo(v->exporter,&info);
        if(info.state==XIDE_PROCESS_FINISHED){
            xideProcessDestroy(v->exporter);v->exporter=NULL;
            if(info.exit.Kind==XPROCESS_EXIT_CODE && !info.exit.Code && xrtFileExists(v->html)) {
                status(v,"交互报告  %s",v->html);
                wchar_t* path=xidePathNativeWide(v->html);
                if(path && !a->hidden)ShellExecuteW(NULL,L"open",path,NULL,NULL,SW_SHOWNORMAL);
                free(path);
            }else status(v,"报告导出失败");
        }
    }
    if(v->run){
        xide_process_info info={0};xideProcessGetInfo(v->run,&info);
        char buf[4096];size_t n;
        for(int i=0;i<16 && (n=xideProcessRead(v->run,buf,sizeof(buf)-1));++i){
            buf[n]=0;
            if(strlen(v->output)+n>=sizeof(v->output))v->output[0]=0;
            append(v->output,sizeof(v->output),"%s",buf);
        }
        unsigned long long now=GetTickCount64();
        int exit=info.state==XIDE_PROCESS_FINISHED;
        if(!v->done && (exit || now>=v->nextPoll)) {
            v->nextPoll=now+160;
            if(exit || reportClosed(v->report)) {
                v->done=1;
                if(!xrtFileExists(v->report) || !load(v,v->report,0)){
                    v->failed=1;status(v,"分析失败  %s",info.error);
                    xuiCodeEditSetText(v->detail,v->output);
                }
            }else{
                status(v,"分析进程  %.1f s   ·   %s   ·   %s",info.durationMs/1000.,modeText[v->mode],v->report);
                xuiCodeEditSetText(v->detail,v->output);
            }
        }
        if(exit){
            xideProcessDestroy(v->run);v->run=NULL;discardPreset(v);
            xideActionsRefresh(a);
        }
    }
    int freeToRun=!v->run && !v->reader && !v->exporter && !xideDebugActive(a);
    for(int i=0;i<BUTTONS;++i) {
        int enabled=1;
        switch(i) {
        case RUN:case PREVIEW:case LOAD:case HISTORY:case BASE:case FOCUS:
            enabled=freeToRun && (i!=BASE || v->data.header) && (i!=FOCUS || v->count);break;
        case SOURCE:enabled=v->selected<v->count && isProfileSource(v->rows[v->selected].now);break;
        case NORMALIZE:enabled=v->base.header && !v->data.sample;break;
        case START:case STOP:enabled=v->run && !v->done && (i==STOP || v->manual);break;
        case HTML:enabled=v->data.header && !v->reader && !v->exporter;break;
        case GRAPH:enabled=!!v->data.eventCount;break;
        case THREAD:enabled=v->data.threads>1;break;
        case ORDER:enabled=v->count>0;break;
        }
        if(xuiWidgetGetEnabled(v->btn[i])!=enabled)xuiWidgetSetEnabled(v->btn[i],enabled);
    }
    if(v->run || v->reader || v->exporter)xgeRenderRequestAfter(.04f);
}

int xideProfileActive(xide_app* a){return a && a->profile && a->profile->run;}
int xideProfileEnabled(xide_app* a,int id)
{
    Profile* v=a?a->profile:NULL;
    if(!v)return 0;
    if(id==XIDE_ACTION_PROFILE_STOP)return v->run && !v->done;
    if(id==XIDE_ACTION_PROFILE_ADD)return a->activeDocument && a->activeDocument->editor;
    if(id==XIDE_ACTION_PROFILE_OPEN)return !v->reader && !v->run;
    return !v->run && !v->reader && !v->exporter && !xideDebugActive(a);
}
int xideProfileAction(xide_app* a,int id)
{
    if(!xideProfileEnabled(a,id))return 0;
    Profile* v=a->profile;
    if(id==XIDE_ACTION_PROFILE_ADD){fromCursor(v);show(v);}
    else if(id==XIDE_ACTION_PROFILE_OPEN){show(v);choose(v,HISTORY);}
    else if(id==XIDE_ACTION_PROFILE_STOP)control(v,1);
    else if(id==XIDE_ACTION_PROFILE_GROUP){
        show(v);xuiSetFocusWidget(a->context,v->rules);
        status(v,"输入函数名或 file:src/**    ·    分号分隔    ·    - 排除    ·    @ 帧回调    ·    #durationMs=5000");
    }else {
        v->mode=id==XIDE_ACTION_PROFILE_SAMPLE?2:id==XIDE_ACTION_PROFILE_TRACE?1:0;
        if(id==XIDE_ACTION_PROFILE_ALL){xuiEditSetText(v->rules,"");v->manual=0;v->subtree=0;}
        updateControls(v);start(v,0);
    }
    return 1;
}
static void press(Profile* v,int i)
{
    XpReport* r=&v->data;
    switch(i){
    case RUN:case PREVIEW:start(v,i==PREVIEW);break;
    case MODE:v->mode=(v->mode+1)%3;updateControls(v);break;
    case SCOPE:v->subtree=!v->subtree;updateControls(v);break;
    case JIT:v->jit=!v->jit;updateControls(v);break;
    case TRIGGER:v->manual=!v->manual;updateControls(v);break;
    case START:case STOP:control(v,i==STOP);break;
    case LOAD:case SAVE:case HISTORY:case BASE:choose(v,i);break;
    case HTML:offline(v);break;
    case SELECT:case FOCUS:
        if(v->selected<v->count) {
            XpSymbol* s=v->rows[v->selected].symbol;
            char rule[4096];
            if(s->flags&8)snprintf(rule,sizeof(rule),"native:%s",s->name);
            else snprintf(rule,sizeof(rule),"site:%s:%u:%s",s->file,s->line,s->name);
            addRule(v,rule,i==FOCUS);
            if(i==FOCUS)start(v,0);
        }else fromCursor(v);
        break;
    case SOURCE:source(v);break;
    case ORDER:
        do{v->sort=(v->sort+1)%7;}while((v->sort==XP_DELTA && !v->base.header) ||
             (r->sample && v->sort>XP_CALLS && v->sort!=XP_DELTA));
        publish(v);break;
    case GRAPH:
        v->focus=0;
        if(!r->eventCount){status(v,"汇总仅提供聚合火焰图，时间线需要短时追踪");break;}
        v->graph=(v->graph+1)%(r->frames?3:2);
        xuiButtonSetText(v->btn[GRAPH],v->graph==2?"帧回调":v->graph?"时间线":"火焰图");
        redraw(v);break;
    case THREAD:{
        if(!r->threads)break;
        v->thread=(v->thread+1)%(r->threads+1);
        char label[64];snprintf(label,sizeof(label),"线程 %u",v->thread);
        xuiButtonSetText(v->btn[THREAD],v->thread?label:"全部线程");
        xpAggregate(r,v->thread);
        if(v->base.header)xpAggregate(&v->base,v->thread);
        v->per=0;xuiButtonSetText(v->btn[NORMALIZE],"全程对比");
        publish(v);break;
    }
    case NORMALIZE:
        if(!v->base.header || r->sample){status(v,"选择两份计时或追踪报告后可切换全程、每帧和单次对比");break;}
        v->per=(v->per+1)%3;
        if(v->per==XP_FRAME && (!r->frames || !v->base.frames || r->dropped || v->base.dropped))v->per=XP_CALL;
        xuiButtonSetText(v->btn[NORMALIZE],v->per==XP_FRAME?"每帧对比":v->per==XP_CALL?"单次对比":"全程对比");
        publish(v);break;
    }
}
static void clicked(xui_widget w,void* user)
{
    Profile* v=user;
    for(int i=0;i<BUTTONS;++i)if(w==v->btn[i]){press(v,i);break;}
}
static int layout(xui_widget parent,xui_rect_t area,void* user)
{
    Profile* v=user;
    float x=area.fX+6,y=area.fY+5,w=fmaxf(1,area.fW-12),h=fmaxf(1,area.fH-10);
    float bar=fminf(29,h/8);
    const int groups[]={0,HTML+1,SELECT, BUTTONS};
    for(int k=0;k<3;++k){
        float span=k==1?fminf(164,w*.33f):w,unit=span/(groups[k+1]-groups[k]);
        for(int i=groups[k];i<groups[k+1];++i){
            float pos=k==1?w-span:0;
            CHECK(xuiLayoutArrangeChild(parent,v->btn[i],(xui_rect_t){x+pos+unit*(i-groups[k]),y,fmaxf(1,unit-3),bar}));
        }
        if(k==1)CHECK(xuiLayoutArrangeChild(parent,v->rules,(xui_rect_t){x,y,fmaxf(1,w-span-5),bar}));
        y+=bar+4;h-=bar+4;
    }
    float gh=fmaxf(1,fminf(190,h*.31f));
    CHECK(xuiLayoutArrangeChild(parent,v->status,(xui_rect_t){x,y,w,bar}));
    y+=bar+3;h-=bar+3;
    CHECK(xuiLayoutArrangeChild(parent,v->canvas,(xui_rect_t){x,y,w,gh}));
    y+=gh+5;h=fmaxf(1,h-gh-5);
    CHECK(xuiLayoutArrangeChild(parent,v->columns,(xui_rect_t){x+4,y,w-4,bar}));
    y+=bar;h=fmaxf(1,h-bar);
    float left=w*.62f;
    CHECK(xuiLayoutArrangeChild(parent,v->grid,(xui_rect_t){x,y,fmaxf(1,left-5),h}));
    CHECK(xuiLayoutArrangeChild(parent,v->detail,(xui_rect_t){x+left,y,w-left,h}));
    return XUI_OK;
}
int xideProfileCreate(xide_app* a)
{
    Profile* v=calloc(1,sizeof(*v));
    if(!v)return XUI_ERROR_OUT_OF_MEMORY;
    v->app=a;a->profile=v;
    if(a->profileSmoke)change(&v->folder,a->profileSmoke);
    else{
        char* home=xrtPathHome();
        if(home)v->folder=xrtPathJoin(home,".xlang/profiles");
        xrtFree(home);
    }
    CHECK(xuiWidgetCreate(a->context,&v->panel));
    a->panels[XIDE_PROFILE]=v->panel;
    CHECK(xuiWidgetSetLayoutType(v->panel,XUI_LAYOUT_MANUAL));
    CHECK(xuiWidgetSetLayoutChildrenCallback(v->panel,layout,v));
    for(int i=0;i<BUTTONS;++i){
        xui_button_desc_t button={.iSize=sizeof(button),.pFont=a->uiFont,.sText=labels[i]};
        CHECK(xuiButtonCreate(a->context,&v->btn[i],&button));
        CHECK(xuiButtonSetClick(v->btn[i],clicked,v));
        CHECK(xuiWidgetAddChild(v->panel,v->btn[i]));
    }
    xui_input_desc_t input={.iSize=sizeof(input),.pFont=a->uiFont};
    CHECK(xuiInputCreate(a->context,&v->rules,&input));
    CHECK(xuiWidgetSetAccessibleName(v->rules,"采集范围，分号分隔，留空分析全部函数"));
    CHECK(xuiWidgetAddChild(v->panel,v->rules));
    xui_label_desc_t label={.iSize=sizeof(label),.pFont=a->uiFont,.sText="采集范围留空可分析全部函数，多个条件用分号分隔"};
    CHECK(xuiLabelCreate(a->context,&v->status,&label));
    CHECK(xuiWidgetAddChild(v->panel,v->status));
    label.pFont=a->codeFont;label.sText="";
    CHECK(xuiLabelCreate(a->context,&v->columns,&label));
    CHECK(xuiWidgetAddChild(v->panel,v->columns));
    CHECK(xuiWidgetCreate(a->context,&v->canvas));
    CHECK(xuiWidgetSetCacheRenderCallback(v->canvas,chart,v));
    CHECK(xuiWidgetSetEventHandler(v->canvas,XUI_EVENT_POINTER_DOWN,chartClick,v));
    CHECK(xuiWidgetAddChild(v->panel,v->canvas));
    xui_tree_view_desc_t tree={.iSize=sizeof(tree),.pFont=a->codeFont,.fItemHeight=25,.fPadding=4,.fIndent=8};
    CHECK(xuiTreeViewCreate(a->context,&v->grid,&tree));
    CHECK(xuiTreeViewSetSelect(v->grid,selected,v));
    CHECK(xuiWidgetSetEventHandler(v->grid,XUI_EVENT_POINTER_DOUBLE_CLICK,openRow,v));
    CHECK(xuiWidgetAddChild(v->panel,v->grid));
    xui_code_edit_desc_t detail={.iSize=sizeof(detail),.pFont=a->codeFont,.bReadonly=1,.bWordWrap=1,
        .sText="选择采集方式，点击开始分析。\n\n分析组示例\nsymbol:Layout.*;file:src/**;-*.log\n\n追踪帧回调\n@tick;#durationMs=5000\n\n点击热点查看上下游，点击调用路径聚焦。离线报告提供选区、慢帧和异步任务分析。"};
    CHECK(xuiCodeEditCreate(a->context,&v->detail,&detail));
    CHECK(xuiCodeEditSetDefaultMargins(v->detail,0,0,0,0));
    CHECK(xuiWidgetAddChild(v->panel,v->detail));
    return XUI_OK;
}
void xideProfileDestroy(xide_app* a)
{
    Profile* v=a->profile;if(!v)return;
    if(v->reader){WaitForSingleObject(v->reader,INFINITE);CloseHandle(v->reader);}
    if(v->run)xideProcessDestroy(v->run);
    if(v->exporter)xideProcessDestroy(v->exporter);
    discardPreset(v);clearTitles(v);
    xrtFree(v->readPath);xrtFree(v->report);xrtFree(v->folder);xrtFree(v->root);
    xrtFree(v->baseline);xrtFree(v->html);
    xpClear(&v->loading);xpClear(&v->base);xpClear(&v->data);free(v->rows);
    free(v);a->profile=NULL;
}
int xideProfileSmokeFrame(xide_app* a)
{
    Profile* v=a->profile;
    if(!v->smoke){
        if(!a->activeDocument || a->frames<3){if(a->frames>180)goto fail;xgeRenderRequest();return 0;}
        xui_widget editor=a->activeDocument->editor;
        if(!editor || xuiCodeEditOpenMenu(editor,200,180)!=XUI_OK)goto fail;
        xideActionsRefresh(a);
        xui_widget menu=xuiCodeEditGetMenuWidget(editor);
        const xui_menu_item_t* item=xuiMenuGetItem(menu,xuiMenuGetItemCount(menu)-1);
        if(!item || item->iValue!=XIDE_ACTION_PROFILE_ADD)goto fail;
        xuiMenuClose(menu);
        if(!xideProfileAction(a,XIDE_ACTION_PROFILE_GROUP))goto fail;
        xuiEditSetText(v->rules,"tick;@tick");
        press(v,SCOPE);press(v,MODE);press(v,RUN);
        if(!v->run || xideDebugEnabled(a,XIDE_ACTION_DEBUG_START))goto fail;
        v->smoke=1;
    }else if(v->failed || GetTickCount64()-v->began>30000)goto fail;
    else if(!v->run && !v->reader && !v->exporter) {
        if(!v->data.complete || !v->count || v->data.frames!=6)goto fail;
        if(v->smoke==1){
            press(v,GRAPH);press(v,ORDER);
            if(!load(v,v->report,1))goto fail;
            v->smoke=2;
        }else if(v->smoke==2){
            if(!v->base.header)goto fail;
            press(v,NORMALIZE);press(v,HTML);
            if(!v->exporter)goto fail;
            v->smoke=3;
        }else if(v->smoke==3){
            if(!xrtFileExists(v->html))goto fail;
            press(v,BASE);press(v,GRAPH);
            for(size_t i=0;i<v->count;++i)if(!strcmp(v->rows[i].symbol->name,"tick")){v->selected=i;break;}
            if(!source(v))goto fail;
            show(v);xuiTreeViewSetSelected(v->grid,(int)v->selected+1);details(v);redraw(v);
            v->smoke=4;
        }else{
            if(!v->nblocks || !xideWorkbenchWindowVisible(a,XIDE_PROFILE))goto fail;
            printf("PROFILE_SMOKE_OK %zu functions %llu frames %zu blocks\n",v->count,v->data.frames,v->nblocks);
            a->profileSmoke=NULL;return 1;
        }
    }
    xgeRenderRequestAfter(.035f);return 0;
fail:
    fprintf(stderr,"PROFILE_SMOKE_FAIL %d %s %s\n",v->smoke,v->message,v->output);
    a->profileSmoke=NULL;a->taskExit=1;return 1;
}
