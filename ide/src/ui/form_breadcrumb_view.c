#include "ui/form_breadcrumb_view.h"
#include "designer/uid/uid_navigation.h"
#include "ui/dialog.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { ADD, REMOVE, UP, DOWN, CANCEL, APPLY, BUTTON_COUNT };

struct xide_form_breadcrumb_view {
    uid_document *model;
    uid_id node;
    uint64_t modelId,revision;
    xui_widget window,list,preview,text,value,clickable,status,button[BUTTON_COUNT];
    uid_breadcrumb_items items;
    int selected,syncing,reveal;
};

static int collect(xide_form_breadcrumb_view *view)
{
    if (view->selected<0) return 1;
    const char *text=xuiInputGetText(view->text), *number=xuiInputGetText(view->value);
    char *end;
    long long value=strtoll(number,&end,10);
    if (!*text || number==end || *end || value<INT_MIN || value>INT_MAX) {
        (void)xuiLabelSetText(view->status,"请输入路径名称与整数命令值。");
        return 0;
    }
    char *copy=_strdup(text);
    if (!copy) {
        (void)xuiLabelSetText(view->status,"无法暂存路径项目。");
        return 0;
    }
    xui_breadcrumb_item_t *item=&view->items.items[view->selected];
    free((char*)item->sText);
    *item=(xui_breadcrumb_item_t){copy,xuiCheckBoxGetChecked(view->clickable),(int)value};
    return 1;
}

static void refresh(xide_form_breadcrumb_view *view)
{
    view->syncing=1;
    const char *labels[XUI_BREADCRUMB_MAX_ITEMS];
    for (int i=0;i<view->items.count;++i) labels[i]=view->items.items[i].sText;
    (void)xuiListViewSetItems(view->list,labels,view->items.count);
    (void)xuiListViewSetSelected(view->list,view->selected);
    (void)xuiBreadcrumbSetItems(view->preview,view->items.items,view->items.count);
    int index=view->selected;
    const xui_breadcrumb_item_t empty={.sText=""};
    const xui_breadcrumb_item_t *item=index<0 ? &empty : &view->items.items[index];
    (void)xuiInputSetText(view->text,item->sText);
    char value[32];
    snprintf(value,sizeof(value),"%d",item->iValue);
    (void)xuiInputSetText(view->value,value);
    (void)xuiCheckBoxSetChecked(view->clickable,item->bClickable);
    (void)xuiWidgetSetEnabled(view->text,index>=0);
    (void)xuiWidgetSetEnabled(view->value,index>=0);
    (void)xuiWidgetSetEnabled(view->clickable,index>=0);
    (void)xuiWidgetSetEnabled(view->button[ADD],view->items.count<XUI_BREADCRUMB_MAX_ITEMS);
    (void)xuiWidgetSetEnabled(view->button[REMOVE],index>=0);
    (void)xuiWidgetSetEnabled(view->button[UP],index>0);
    (void)xuiWidgetSetEnabled(view->button[DOWN],index>=0 && index+1<view->items.count);
    view->reveal=index+1;
    view->syncing=0;
    (void)xuiLabelSetText(view->status,"");
    xgeRenderRequest();
}

static void selectRow(xui_widget widget,int index,void *user)
{
    (void)widget;
    xide_form_breadcrumb_view *view=user;
    if (view->syncing || index<0 || index>=view->items.count || index==view->selected) return;
    if (!collect(view)) {
        view->syncing=1;
        (void)xuiListViewSetSelected(view->list,view->selected);
        view->syncing=0;
        return;
    }
    view->selected=index;
    refresh(view);
}

static int previewPointer(xui_widget widget,const xui_event_t *event,void *user)
{
    if (event->iPhase!=XUI_EVENT_PHASE_TARGET || event->iButton!=XUI_POINTER_BUTTON_LEFT) return XUI_OK;
    xui_rect_t bounds=xuiWidgetGetWorldRect(widget);
    int index=uidBreadcrumbHit(widget,event->fX-bounds.fX,event->fY-bounds.fY,NULL);
    if (index<0) return XUI_OK;
    selectRow(widget,index,user);
    return XUI_EVENT_DISPATCH_STOP;
}

static void action(xui_widget widget,void *user)
{
    xide_form_breadcrumb_view *view=user;
    if (widget==view->button[CANCEL]) { (void)xideDialogSetOpen(view->window,0); return; }
    int index=view->selected;
    if (widget!=view->button[REMOVE] && !collect(view)) return;
    if (widget==view->button[APPLY]) {
        if (!uidAcceptResult(view->model,view->modelId,view->revision)) {
            (void)xuiLabelSetText(view->status,"窗体已更新，请重新打开编辑器。");
            return;
        }
        char *json=NULL;
        int result=uidBreadcrumbItemsWrite(&view->items,&json);
        if (!result) result=uidSetProperty(view->model,view->node,"data.items",uidArray(json));
        uidFree(json);
        if (result) (void)xuiLabelSetText(view->status,"无法应用路径设置。");
        else (void)xideDialogSetOpen(view->window,0);
        return;
    }
    if (widget==view->button[ADD] && view->items.count<XUI_BREADCRUMB_MAX_ITEMS) {
        char *label=_strdup("新层级");
        if (!label) return;
        index=view->items.count++;
        view->items.items[index]=(xui_breadcrumb_item_t){label,1,index+1};
    } else if (index<0) return;
    else if (widget==view->button[REMOVE]) {
        free((char*)view->items.items[index].sText);
        memmove(view->items.items+index,view->items.items+index+1,
            (size_t)(--view->items.count-index)*sizeof(*view->items.items));
        if (index==view->items.count) --index;
    } else {
        int next=index+(widget==view->button[UP] ? -1 : 1);
        if (next<0 || next>=view->items.count) return;
        xui_breadcrumb_item_t moving=view->items.items[index];
        view->items.items[index]=view->items.items[next];
        view->items.items[next]=moving;
        index=next;
    }
    view->selected=index;
    refresh(view);
}

#define TRY(call) do { int result_=(call); if (result_) return result_; } while (0)
static int makeField(xide_form_breadcrumb_view *view,xide_app *app,xui_widget *widget,const char *label)
{
    xui_input_desc_t desc={.iSize=sizeof(desc),.pFont=app->uiFont,.iMaxLength=UID_MAX_TEXT};
    TRY(xuiInputCreate(app->context,widget,&desc));
    TRY(xuiWidgetSetAccessibleName(*widget,label));
    return xideDialogFormField(view->window,label,*widget,NULL,NULL);
}

static int build(xide_form_breadcrumb_view *view,xide_app *app)
{
    TRY(xideDialogCreate(app,&view->window,"编辑 Breadcrumb 路径",610,485,14));
    TRY(xideDialogFormBegin(view->window,540,415));
    TRY(uidNavigationCreate(app->context,app->uiFont,UID_NAV_BREADCRUMB,&view->preview));
    TRY(xuiWidgetSetAccessibleName(view->preview,"Breadcrumb 预览"));
    TRY(xuiWidgetSetEventHandler(view->preview,XUI_EVENT_POINTER_DOWN,previewPointer,view));
    TRY(xideDialogFormBlock(view->window,view->preview,52,0));
    xui_list_view_desc_t list={.iSize=sizeof(list),.pFont=app->uiFont,.fItemHeight=26};
    TRY(xuiListViewCreate(app->context,&view->list,&list));
    TRY(xuiWidgetSetAccessibleName(view->list,"路径顺序"));
    TRY(xuiListViewSetSelect(view->list,selectRow,view));
    TRY(xideDialogFormBlock(view->window,view->list,112,1));
    const char *const buttons[]={"添加层级","删除","上移","下移","取消","应用"};
    for (int i=0;i<BUTTON_COUNT;++i) {
        xui_button_desc_t button={.iSize=sizeof(button),.pFont=app->uiFont,.sText=buttons[i]};
        TRY(xuiButtonCreate(app->context,&view->button[i],&button));
        TRY(xuiButtonSetClick(view->button[i],action,view));
    }
    TRY(xideDialogFormRow(view->window,view->button,CANCEL,30,0));
    TRY(makeField(view,app,&view->text,"层级名称"));
    TRY(makeField(view,app,&view->value,"命令值"));
    xui_checkbox_desc_t check={.iSize=sizeof(check),.pFont=app->uiFont,.sText="允许点击",.bUseBuiltinAtlas=1};
    TRY(xuiCheckBoxCreate(app->context,&view->clickable,&check));
    TRY(xideDialogFormRow(view->window,&view->clickable,1,28,0));
    xui_label_desc_t label={.iSize=sizeof(label),.pFont=app->uiFont};
    TRY(xuiLabelCreate(app->context,&view->status,&label));
    TRY(xideDialogFormBlock(view->window,view->status,24,0));
    TRY(xideDialogFormActions(view->window,view->button+CANCEL,2));
    return xideDialogFormEnd(view->window);
}
#undef TRY

int xideFormBreadcrumbViewOpen(xide_form_breadcrumb_view **owner,xide_app *app,uid_document *document,uid_id id,
                              xui_widget focus,xui_widget canvas,int index)
{
    xide_form_breadcrumb_view *view=*owner;
    if (!view) {
        view=calloc(1,sizeof(*view));
        if (!view) return UID_ERROR;
        if (build(view,app)!=XUI_OK) { xideFormBreadcrumbViewDestroy(view); return UID_ERROR; }
        *owner=view;
    }
    if (xideFormBreadcrumbViewIsOpen(view)) return UID_BUSY;
    uidBreadcrumbItemsClear(&view->items);
    int result=uidBreadcrumbItemsGet(document,id,&view->items);
    if (!result) result=uidNavigationStyle(view->preview,document,id,UID_NAV_BREADCRUMB,1,1);
    uid_value iconSize;
    if (!result) result=uidGetProperty(document,id,"metrics.separatorIconSize",&iconSize);
    if (!result) result=xuiBreadcrumbSetSeparatorIcon(view->preview,xuiBreadcrumbGetSeparatorIcon(canvas),
        xuiBreadcrumbGetSeparatorIconSource(canvas),(float)iconSize.number);
    if (result) return result;
    view->model=document;
    view->node=id;
    view->modelId=uidDocumentId(document);
    view->revision=uidDocumentRevision(document);
    view->selected=index>=0 && index<view->items.count ? index : view->items.count ? 0 : -1;
    refresh(view);
    (void)xideDialogSetFocusRestore(view->window,focus);
    return xideDialogSetOpen(view->window,1);
}

int xideFormBreadcrumbViewIsOpen(const xide_form_breadcrumb_view *view)
{
    return view && xideDialogIsOpen(view->window);
}

void xideFormBreadcrumbViewAfterLayout(xide_form_breadcrumb_view *view)
{
    if (!xideFormBreadcrumbViewIsOpen(view) || !view->reveal) return;
    (void)xuiListViewEnsureVisible(view->list,view->reveal-1);
    view->reveal=0;
}

void xideFormBreadcrumbViewDestroy(xide_form_breadcrumb_view *view)
{
    if (!view) return;
    for (int i=0;i<BUTTON_COUNT;++i)
        if (view->button[i] && !xuiWidgetGetParent(view->button[i])) (void)xuiWidgetDestroy(view->button[i]);
    const xui_widget widgets[]={view->text,view->value,view->clickable,view->status,view->list,view->preview};
    for (size_t i=0;i<sizeof(widgets)/sizeof(*widgets);++i)
        if (widgets[i] && !xuiWidgetGetParent(widgets[i])) (void)xuiWidgetDestroy(widgets[i]);
    xideDialogDestroy(view->window);
    uidBreadcrumbItemsClear(&view->items);
    free(view);
}
