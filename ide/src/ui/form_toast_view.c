#include "ui/form_toast_view.h"
#include "ui/dialog.h"
#include "designer/uid/uid_common.h"
#include "designer/uid/uid_toast.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { ADD, REMOVE, UP, DOWN, CANCEL, APPLY, ACTIONS };
struct xide_form_toast_view {
    xide_app *app;
    uid_document *model;
    uid_id node;
    uint64_t model_id, revision;
    uid_toast_queue queue;
    char *initialQueue;
    int selected, hover, syncing, reveal;
    xui_widget window, preview, list, title, message, type, duration, progress, clickable, status, actions[ACTIONS];
};

static void status(xide_form_toast_view *view,const char *message)
{
    (void)xuiLabelSetText(view->status,message);
    xgeRenderRequest();
}

static int parse(const char *text,double fallback,double maximum,double *out)
{
    if (!*text && fallback>=-1) { *out=fallback; return 1; }
    char *end;
    double value=strtod(text,&end);
    if (end==text || *end || !isfinite(value) || value<0 || value>maximum) return 0;
    *out=value;
    return 1;
}

static void formatNumber(char shown[32],double current,double scale)
{
    if (current<0) shown[0]=0;
    else snprintf(shown,32,"%.10g",current*scale);
}

static int readNumber(xui_widget input,double current,double scale,double fallback,double maximum,double *out)
{
    char shown[32];
    formatNumber(shown,current,scale);
    const char *text=xuiInputGetText(input);
    if (!strcmp(text,shown)) { *out=current; return 1; }
    double value;
    if (!parse(text,fallback,maximum,&value)) return 0;
    *out=value<0 ? value : value/scale;
    return 1;
}

static int collect(xide_form_toast_view *view)
{
    if (view->selected<0 || view->selected>=view->queue.count) return 1;
    uid_toast_row *row=&view->queue.rows[view->selected], next=*row;
    const char *title=xuiInputGetText(view->title), *message=xuiTextEditGetText(view->message);
    if (!readNumber(view->duration,row->duration,1,-1,86400,&next.duration) ||
        !readNumber(view->progress,row->progress,100,0,100,&next.progress) ||
        strlen(title)>UID_MAX_TEXT || strlen(message)>UID_MAX_TEXT) {
        status(view,"请检查时长、预览进度和文字长度。");
        return 0;
    }
    next.type=xuiComboBoxGetSelected(view->type)-1;
    next.clickable=xuiCheckBoxGetChecked(view->clickable);
    if (next.type==row->type && next.clickable==row->clickable && next.duration==row->duration &&
        next.progress==row->progress && !strcmp(title,row->title ? row->title : "") &&
        !strcmp(message,row->message ? row->message : "")) return 1;
    next.title=*title ? _strdup(title) : NULL;
    next.message=*message ? _strdup(message) : NULL;
    if ((*title && !next.title) || (*message && !next.message)) {
        free(next.title);
        free(next.message);
        status(view,"无法暂存通知。");
        return 0;
    }
    uidToastRowClear(row);
    *row=next;
    return 1;
}

static void updateList(xide_form_toast_view *view,const uid_toast_style *style)
{
    const char *names[UID_TOAST_QUEUE_LIMIT];
    for (int i=0;i<view->queue.count;++i) names[i]=uidToastResolvedRow(style,&view->queue,i).title;
    view->syncing=1;
    (void)xuiListViewSetItems(view->list,names,view->queue.count);
    (void)xuiListViewSetSelected(view->list,view->selected);
    view->reveal=view->selected+1;
    view->syncing=0;
}

static void previewChanged(xide_form_toast_view *view)
{
    (void)xuiWidgetInvalidate(view->preview,XUI_WIDGET_DIRTY_CACHE|XUI_WIDGET_DIRTY_RENDER);
    status(view,"");
}

static void edit(xide_form_toast_view *view,int titleChanged)
{
    if (view->syncing || !collect(view)) return;
    if (titleChanged) {
        uid_toast_style style=uidToastStyle(view->model,view->node,1);
        updateList(view,&style);
    }
    previewChanged(view);
}

static void inputChanged(xui_widget widget,const char *text,void *user) {
    (void)text;
    xide_form_toast_view *view=user;
    edit(view,widget==view->title);
}
static void checked(xui_widget widget,int state,void *user) { (void)widget; (void)state; edit(user,0); }
static void choose(xui_widget widget,int item,int value,void *user) {
    (void)widget;
    (void)item;
    (void)value;
    edit(user,0);
}

static void show(xide_form_toast_view *view)
{
    uid_toast_style style=uidToastStyle(view->model,view->node,1);
    updateList(view,&style);
    view->hover=-1;
    view->syncing=1;
    uid_toast_row *row=view->selected>=0 ? &view->queue.rows[view->selected] : NULL;
    const xui_widget fields[]={view->type,view->title,view->message,view->duration,view->progress,view->clickable};
    for (int i=0;i<6;++i) (void)xuiWidgetSetEnabled(fields[i],row!=NULL);
    (void)xuiWidgetSetEnabled(view->actions[REMOVE],row!=NULL);
    (void)xuiWidgetSetEnabled(view->actions[UP],view->selected>0);
    (void)xuiWidgetSetEnabled(view->actions[DOWN],row && view->selected+1<view->queue.count);
    (void)xuiWidgetSetEnabled(view->actions[ADD],view->queue.count<UID_TOAST_QUEUE_LIMIT);
    if (row) {
        char value[32];
        (void)xuiComboBoxSetSelected(view->type,row->type+1);
        (void)xuiInputSetText(view->title,row->title ? row->title : "");
        (void)xuiTextEditSetText(view->message,row->message ? row->message : "");
        formatNumber(value,row->duration,1);
        (void)xuiInputSetText(view->duration,value);
        formatNumber(value,row->progress,100);
        (void)xuiInputSetText(view->progress,value);
        (void)xuiCheckBoxSetChecked(view->clickable,row->clickable);
    }
    view->syncing=0;
    previewChanged(view);
}

static void selectItem(xui_widget widget,int index,void *user)
{
    (void)widget;
    xide_form_toast_view *view=user;
    if (view->syncing || index==view->selected || index<0 || index>=view->queue.count) return;
    if (collect(view)) {
        view->selected=index;
        show(view);
    } else {
        view->syncing=1;
        (void)xuiListViewSetSelected(view->list,view->selected);
        view->syncing=0;
    }
}

static int paint(xui_widget widget,xui_draw_context draw,uint32_t state,void *user)
{
    (void)state;
    xide_form_toast_view *view=user;
    uid_toast_style style=uidToastStyle(view->model,view->node,0.8f);
    return uidToastPaint(widget,draw,view->app->uiFont,&style,&view->queue,view->selected,view->hover);
}

static int previewEvent(xui_widget widget,const xui_event_t *event,void *user)
{
    if (event->iPhase!=XUI_EVENT_PHASE_TARGET) return XUI_OK;
    xide_form_toast_view *view=user;
    uid_toast_style style=uidToastStyle(view->model,view->node,0.8f);
    xui_rect_t bounds=xuiWidgetGetWorldRect(widget);
    int overClose=0;
    int index=uidToastHit(xuiWidgetGetContentRect(widget),&style,&view->queue,view->selected,
        event->fX-bounds.fX,event->fY-bounds.fY,&overClose);
    if (index>=0 && event->iType==XUI_EVENT_POINTER_DOWN && event->iButton==XUI_POINTER_BUTTON_LEFT) {
        selectItem(view->list,index,view);
        return XUI_EVENT_DISPATCH_STOP;
    }
    int hover=event->iType==XUI_EVENT_POINTER_LEAVE || !overClose ? -1 : index;
    if (hover!=view->hover) {
        view->hover=hover;
        (void)xuiWidgetInvalidate(view->preview,XUI_WIDGET_DIRTY_CACHE|XUI_WIDGET_DIRTY_RENDER);
        xgeRenderRequest();
    }
    return XUI_OK;
}

static void action(xui_widget widget,void *user)
{
    xide_form_toast_view *view=user;
    if (widget==view->actions[CANCEL]) { (void)xideDialogSetOpen(view->window,0); return; }
    int i=view->selected;
    if (widget==view->actions[REMOVE] && i>=0) {
        uidToastRowClear(&view->queue.rows[i]);
        memmove(view->queue.rows+i,view->queue.rows+i+1,(size_t)(--view->queue.count-i)*sizeof(view->queue.rows[0]));
        if (i>=view->queue.count) view->selected=view->queue.count-1;
        show(view);
        return;
    }
    if (!collect(view)) return;
    if (widget==view->actions[APPLY]) {
        if (!uidAcceptResult(view->model,view->model_id,view->revision)) {
            status(view,"窗体已更新，请重新打开通知队列。");
            return;
        }
        char *json=NULL;
        int result=uidToastQueueWrite(&view->queue,&json);
        if (!result && strcmp(json,view->initialQueue))
            result=uidSetProperty(view->model,view->node,"data.toasts",uidArray(json));
        uidFree(json);
        if (!result) (void)xideDialogSetOpen(view->window,0);
        else status(view,"无法保存通知队列。");
        return;
    }
    if (widget==view->actions[ADD] && view->queue.count<UID_TOAST_QUEUE_LIMIT) {
        char *title=_strdup("新通知");
        if (!title) { status(view,"无法添加通知。"); return; }
        view->selected=view->queue.count++;
        view->queue.rows[view->selected]=(uid_toast_row){.title=title,.type=-1,.duration=-1,.progress=0.5,.clickable=1};
    } else if (i>=0) {
        int next=i+(widget==view->actions[UP] ? -1 : 1);
        if (next<0 || next>=view->queue.count) return;
        uid_toast_row row=view->queue.rows[i];
        view->queue.rows[i]=view->queue.rows[next];
        view->queue.rows[next]=row;
        view->selected=next;
    }
    show(view);
}

#define TRY(call) do { int result_=(call); if (result_!=XUI_OK) return result_; } while (0)
static int previewStyle(xui_widget widget,const uid_document *model,uid_id node)
{
    TRY(xuiWidgetSetStyleName(widget,""));
    xuiWidgetClearStyleClasses(widget);
    TRY(xuiWidgetSetInlineStyle(widget,NULL,0));
    TRY(uidCommonApplyStyles(widget,model,node,NULL,0));
    uid_value state;
    TRY(uidGetProperty(model,node,"style.stateId",&state));
    return xuiWidgetSetStateId(widget,(uint32_t)state.number);
}

static int build(xide_form_toast_view *view)
{
    xui_context context=view->app->context;
    xui_font font=view->app->uiFont;
    TRY(xideDialogCreate(view->app,&view->window,"Toast 通知队列",730,780,14));
    TRY(xideDialogFormBegin(view->window,505,492));
    TRY(uidToastCreatePreviewWidget(context,&view->preview));
    TRY(xuiWidgetSetAccessibleName(view->preview,"通知堆叠预览"));
    const xui_cache_policy_t cache={.iSize=sizeof(cache),.iPolicy=XUI_CACHE_POLICY_SELF,.iFlags=XUI_CACHE_CLEAR_ON_UPDATE};
    TRY(xuiWidgetSetCachePolicy(view->preview,&cache));
    TRY(xuiWidgetSetCacheRenderCallback(view->preview,paint,view));
    const int events[]={XUI_EVENT_POINTER_DOWN,XUI_EVENT_POINTER_MOVE,XUI_EVENT_POINTER_LEAVE};
    for (int i=0;i<3;++i) TRY(xuiWidgetSetEventHandler(view->preview,events[i],previewEvent,view));
    TRY(xideDialogFormBlock(view->window,view->preview,186,1));
    xui_list_view_desc_t list={.iSize=sizeof(list),.pFont=font,.fItemHeight=26};
    TRY(xuiListViewCreate(context,&view->list,&list));
    TRY(xuiWidgetSetAccessibleName(view->list,"通知顺序"));
    TRY(xuiListViewSetSelect(view->list,selectItem,view));
    TRY(xideDialogFormBlock(view->window,view->list,84,1));
    const char *actions[]={"添加通知","删除通知","上移","下移","取消","应用"};
    for (int i=0;i<ACTIONS;++i) {
        xui_button_desc_t button={.iSize=sizeof(button),.pFont=font,.sText=actions[i]};
        TRY(xuiButtonCreate(context,&view->actions[i],&button));
        TRY(xuiButtonSetClick(view->actions[i],action,view));
    }
    TRY(xideDialogFormRow(view->window,view->actions,4,30,0));
    const char *types[]={"使用控件默认值","信息","成功","警告","错误"};
    xui_combobox_desc_t combo={.iSize=sizeof(combo),.pFont=font};
    TRY(xuiComboBoxCreate(context,&view->type,&combo));
    TRY(xuiComboBoxSetItems(view->type,types,5));
    TRY(xuiWidgetSetAccessibleName(view->type,"通知类型"));
    TRY(xuiComboBoxSetSelect(view->type,choose,view));
    TRY(xideDialogFormField(view->window,"通知类型",view->type,NULL,NULL));
    xui_widget *fields[]={&view->title,&view->duration,&view->progress};
    const char *names[]={"通知标题","显示时间（秒）","预览进度（%）"};
    for (int i=0;i<3;++i) {
        xui_input_desc_t input={.iSize=sizeof(input),.pFont=font,.sPlaceholder=i<2 ? "留空时使用控件默认值" : "0 至 100"};
        TRY(xuiInputCreate(context,fields[i],&input));
        TRY(xuiWidgetSetAccessibleName(*fields[i],names[i]));
        TRY(xuiInputSetChange(*fields[i],inputChanged,view));
        TRY(xideDialogFormField(view->window,names[i],*fields[i],NULL,NULL));
    }
    xui_text_edit_desc_t message={.iSize=sizeof(message),.pFont=font,.sPlaceholder="留空时使用默认正文"};
    TRY(xuiTextEditCreate(context,&view->message,&message));
    TRY(xuiWidgetSetAccessibleName(view->message,"通知正文"));
    TRY(xuiTextEditSetChange(view->message,inputChanged,view));
    TRY(xideDialogFormBlock(view->window,view->message,66,1));
    xui_checkbox_desc_t click={.iSize=sizeof(click),.pFont=font,.sText="启用正文点击操作",.bUseBuiltinAtlas=1};
    TRY(xuiCheckBoxCreate(context,&view->clickable,&click));
    TRY(xuiCheckBoxSetChange(view->clickable,checked,view));
    TRY(xideDialogFormBlock(view->window,view->clickable,28,0));
    xui_label_desc_t label={.iSize=sizeof(label),.pFont=font,.sText=""};
    TRY(xuiLabelCreate(context,&view->status,&label));
    TRY(xideDialogFormBlock(view->window,view->status,22,0));
    TRY(xideDialogFormActions(view->window,view->actions+CANCEL,2));
    return xideDialogFormEnd(view->window);
}
#undef TRY

int xideFormToastViewOpen(xide_form_toast_view **owner,xide_app *app,uid_document *model,uid_id node,xui_widget focus,int row)
{
    xide_form_toast_view *view=*owner;
    if (!view) {
        view=calloc(1,sizeof(*view));
        if (!view) return UID_ERROR;
        view->app=app;
        if (build(view)!=XUI_OK) { xideFormToastViewDestroy(view); return UID_ERROR; }
        *owner=view;
    }
    if (xideFormToastViewIsOpen(view)) return UID_BUSY;
    uid_value value;
    if (uidGetProperty(model,node,"data.toasts",&value)!=UID_OK) return UID_INVALID;
    int result=previewStyle(view->preview,model,node);
    if (result) return result;
    uidToastQueueClear(&view->queue);
    result=uidToastQueueRead(value.text,&view->queue);
    uidFree(view->initialQueue);
    view->initialQueue=NULL;
    if (!result) result=uidToastQueueWrite(&view->queue,&view->initialQueue);
    if (result) return result;
    view->model=model;
    view->node=node;
    view->model_id=uidDocumentId(model);
    view->revision=uidDocumentRevision(model);
    view->selected=row>=0 && row<view->queue.count ? row : view->queue.count ? 0 : -1;
    show(view);
    (void)xideDialogSetFocusRestore(view->window,focus);
    return xideDialogSetOpen(view->window,1)==XUI_OK ? UID_OK : UID_ERROR;
}

int xideFormToastViewIsOpen(const xide_form_toast_view *view)
{
    return view && xideDialogIsOpen(view->window);
}

void xideFormToastViewAfterLayout(xide_form_toast_view *view)
{
    if (!xideFormToastViewIsOpen(view) || !view->reveal) return;
    (void)xuiListViewEnsureVisible(view->list,view->reveal-1);
    view->reveal=0;
}

void xideFormToastViewDestroy(xide_form_toast_view *view)
{
    if (!view) return;
    const xui_widget widgets[]={view->preview,view->list,view->type,view->duration,view->progress,view->clickable,
        view->title,view->message,view->status};
    for (size_t i=0;i<sizeof(widgets)/sizeof(*widgets);++i)
        if (widgets[i] && !xuiWidgetGetParent(widgets[i])) (void)xuiWidgetDestroy(widgets[i]);
    for (int i=0;i<ACTIONS;++i)
        if (view->actions[i] && !xuiWidgetGetParent(view->actions[i])) (void)xuiWidgetDestroy(view->actions[i]);
    if (view->window) xideDialogDestroy(view->window);
    uidToastQueueClear(&view->queue);
    uidFree(view->initialQueue);
    free(view);
}
