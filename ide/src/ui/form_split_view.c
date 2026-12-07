#include "ui/form_split_view.h"
#include "ui/dialog.h"
#include "ui/form_layout_view.h"
#include "designer/uid/uidesign_xui.h"
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { PANE_WEIGHT, PANE_FIXED, PANE_MINIMUM, PANE_MAXIMUM, PANE_NUMBERS };
enum { ADD_PANE, REMOVE_PANE, MOVE_UP, MOVE_DOWN, CANCEL, APPLY, ACTIONS };
static const char* directions[]={"左右分栏","上下分栏"};
static const char* modes[]={"按比例","固定尺寸"};
static const char* const measurements[]={"比例权重","固定尺寸 (px)","最小尺寸 (px)","最大尺寸 (px)"};

struct xide_form_split_view {
    xide_app* app;
    uid_document* model;
    uid_id node;
    uint64_t documentId, revision;
    uid_split_panes panes;
    xide_form_child_destination destination;
    char* original;
    int selected, sideBySide, syncing;
    float previewScale, width, height, shown[PANE_NUMBERS];
    xui_widget window, preview, list, title, direction, mode, status;
    xui_widget numbers[PANE_NUMBERS], actions[ACTIONS];
};

static void status(xide_form_split_view* view, const char* text)
{
    (void)xuiLabelSetText(view->status,text);
    xgeRenderRequest();
}

static const char* paneTitle(const char* title)
{
    return *title ? title : "窗格";
}

static uid_split_pane currentFields(const xide_form_split_view* view)
{
    uid_split_pane pane=view->panes.items[view->selected];
    pane.title=(char*)xuiInputGetText(view->title);
    pane.mode=xuiComboBoxGetSelected(view->mode);
    double* fields[]={&pane.weight,&pane.fixed,&pane.minimum,&pane.maximum};
    for (int i=0;i<PANE_NUMBERS;++i) {
        float value=xuiNumericInputGetValue(view->numbers[i]);
        if (value!=(float)*fields[i] && value!=view->shown[i]) *fields[i]=value;
    }
    return pane;
}

static int validMeasures(const uid_split_pane* pane)
{
    return pane->weight>0 && (pane->maximum==0 || pane->maximum>=pane->minimum);
}

static int saveFields(xide_form_split_view* view)
{
    view->syncing=1;
    int valid=1;
    for (int i=0;i<PANE_NUMBERS;++i)
        if (xuiWidgetGetEnabled(view->numbers[i]) &&
            (xuiNumericInputCommit(view->numbers[i])!=XUI_OK || xuiNumericInputGetError(view->numbers[i])))
            valid=0;
    view->syncing=0;
    if (!valid) {
        status(view,"请输入有效的窗格尺寸或比例权重。");
        return 0;
    }
    uid_split_pane pane=currentFields(view);
    if (!validMeasures(&pane)) {
        status(view,"权重须大于 0，最大尺寸填 0 表示不限，否则须大于或等于最小尺寸。");
        return 0;
    }
    if (strlen(pane.title)>UID_MAX_TEXT) {
        status(view,"窗格标题过长。");
        return 0;
    }
    uid_split_pane* target=&view->panes.items[view->selected];
    if (!strcmp(pane.title,target->title)) pane.title=target->title;
    else {
        pane.title=_strdup(pane.title);
        if (!pane.title) { status(view,"无法保留窗格标题。"); return 0; }
        free(target->title);
    }
    *target=pane;
    return 1;
}

static void selectPane(xide_form_split_view* view, int index);

static void clickPane(xui_widget widget, void* user)
{
    xide_form_split_view* view=user;
    int index=(int)(intptr_t)xuiWidgetGetUserData(widget)-1;
    selectPane(view,index);
    (void)xuiButtonSetSelected(widget,index==view->selected);
}

static int setPreviewPane(xide_form_split_view* view, int index, const uid_split_pane* pane)
{
    xui_widget split=view->preview;
    const float scale=view->previewScale;
    const float minimum=(float)(pane->minimum*scale), maximum=(float)(pane->maximum*scale);
    const float oldMaximum=xuiSplitLayoutGetPaneMaxSize(split,index);
    const int raiseMaximumFirst=oldMaximum>0 && minimum>oldMaximum;
    int result=xuiSplitLayoutSetPaneMode(split,index,pane->mode==UID_SPLIT_FIXED ? XUI_SPLIT_PANE_FIXED : XUI_SPLIT_PANE_GROW);
    if (!result && !raiseMaximumFirst) result=xuiSplitLayoutSetPaneMinSize(split,index,minimum);
    if (!result) result=xuiSplitLayoutSetPaneMaxSize(split,index,maximum);
    if (!result && raiseMaximumFirst) result=xuiSplitLayoutSetPaneMinSize(split,index,minimum);
    if (!result) result=xuiSplitLayoutSetPaneFixedSize(split,index,(float)(pane->fixed*scale));
    if (!result) result=xuiSplitLayoutSetPaneWeight(split,index,(float)pane->weight);
    if (result) return result;
    xui_widget client=xuiSplitLayoutGetPaneWidget(split,index);
    xui_widget title=xuiWidgetGetFirstChild(client);
    if (!title) {
        xui_button_desc_t desc={.iSize=sizeof(desc),.pFont=view->app->uiFont};
        result=xuiWidgetSetLayoutType(client,XUI_LAYOUT_DOCK);
        if (!result) result=xuiWidgetSetPadding(client,(xui_thickness_t){2,1,2,1});
        if (!result) result=xuiButtonCreate(view->app->context,&title,&desc);
        if (!result) result=xuiWidgetAddChild(client,title);
        if (result) {
            if (title && !xuiWidgetGetParent(title)) (void)xuiWidgetDestroy(title);
            return result;
        }
        result=xuiWidgetSetDock(title,XUI_DOCK_FILL);
        if (!result) result=xuiWidgetSetPadding(title,(xui_thickness_t){4,0,4,0});
        if (!result) result=xuiButtonSetSelectable(title,1);
        if (!result) result=xuiButtonSetClick(title,clickPane,view);
        xuiWidgetSetUserData(title,(void*)(intptr_t)(index+1));
    }
    if (!result) result=xuiButtonSetText(title,paneTitle(pane->title));
    if (!result) result=xuiButtonSetSelected(title,index==view->selected);
    return result;
}

static void render(xide_form_split_view* view, int reveal)
{
    view->syncing=1;
    uid_split_pane fields=currentFields(view);
    int sideBySide=xuiComboBoxGetSelected(view->direction)==0;
    view->previewScale=fminf(1,sideBySide ? 520/view->width : 136/view->height);
    (void)xuiWidgetSetEnabled(view->numbers[PANE_WEIGHT],fields.mode==UID_SPLIT_GROW);
    (void)xuiWidgetSetEnabled(view->numbers[PANE_FIXED],fields.mode==UID_SPLIT_FIXED);
    (void)xuiWidgetSetEnabled(view->actions[ADD_PANE],view->panes.count<UID_MAX_SPLIT_PANES);
    (void)xuiWidgetSetEnabled(view->actions[REMOVE_PANE],view->panes.count>1);
    (void)xuiWidgetSetEnabled(view->actions[MOVE_UP],view->selected>0);
    (void)xuiWidgetSetEnabled(view->actions[MOVE_DOWN],view->selected+1<view->panes.count);
    int result=xuiSplitLayoutSetOrientation(view->preview,sideBySide ? XUI_ORIENTATION_VERTICAL : XUI_ORIENTATION_HORIZONTAL);
    if (!result) result=xuiSplitLayoutSetPaneCount(view->preview,view->panes.count);
    const char* titles[UID_MAX_SPLIT_PANES];
    int ids[UID_MAX_SPLIT_PANES];
    for (int i=0;i<view->panes.count;++i) {
        const uid_split_pane* pane=i==view->selected ? &fields : &view->panes.items[i];
        titles[i]=paneTitle(pane->title);
        ids[i]=pane->id;
        uid_split_pane preview=*pane;
        if (!validMeasures(pane)) {
            const uid_split_pane* prior=&view->panes.items[i];
            preview.weight=prior->weight;
            preview.minimum=prior->minimum;
            preview.maximum=prior->maximum;
        }
        if (!result) result=setPreviewPane(view,i,&preview);
    }
    if (!result) result=xuiListViewSetItems(view->list,titles,view->panes.count);
    if (!result) result=xuiListViewSetSelected(view->list,view->selected);
    if (!result && reveal) (void)xuiListViewEnsureVisible(view->list,view->selected);
    xideFormChildDestinationUpdate(&view->destination,fields.id,ids,titles,view->panes.count);
    view->syncing=0;
    status(view,result ? "无法更新窗格预览。" :
        validMeasures(&fields) ? "" : "权重须大于 0，最大尺寸填 0 表示不限，否则须大于或等于最小尺寸。");
}

static void loadFields(xide_form_split_view* view, int index)
{
    view->syncing=1;
    view->selected=index;
    const uid_split_pane* pane=&view->panes.items[index];
    (void)xuiInputSetText(view->title,pane->title);
    (void)xuiComboBoxSetSelected(view->mode,pane->mode);
    const double values[]={pane->weight,pane->fixed,pane->minimum,pane->maximum};
    for (int i=0;i<PANE_NUMBERS;++i) {
        (void)xuiNumericInputSetValue(view->numbers[i],(float)values[i]);
        const char* text=xuiInputGetText(xuiNumericInputGetInputWidget(view->numbers[i]));
        view->shown[i]=strtof(text,NULL);
    }
    view->syncing=0;
}

static void selectPane(xide_form_split_view* view, int index)
{
    if (view->syncing || index<0 || index>=view->panes.count || index==view->selected) return;
    if (!saveFields(view)) {
        view->syncing=1;
        (void)xuiListViewSetSelected(view->list,view->selected);
        view->syncing=0;
        return;
    }
    loadFields(view,index);
    render(view,1);
}

static void selectRow(xui_widget widget, int index, void* user)
{ (void)widget; selectPane(user,index); }
static void changeOption(xui_widget widget, int index, int value, void* user)
{ (void)widget; (void)index; (void)value; xide_form_split_view* view=user; if (!view->syncing) render(view,0); }
static void changeTitle(xui_widget widget, const char* text, void* user)
{ (void)widget; (void)text; xide_form_split_view* view=user; if (!view->syncing) render(view,0); }
static void changeNumber(xui_widget widget, float value, void* user)
{ (void)widget; (void)value; xide_form_split_view* view=user; if (!view->syncing) render(view,0); }

static void resizePreview(xui_widget split, int divider, void* user)
{
    xide_form_split_view* view=user;
    if (view->syncing) return;
    if (!saveFields(view)) {
        render(view,0);
        return;
    }
    uidXuiReadSplitSizes(split,&view->panes,divider,view->previewScale);
    loadFields(view,view->selected);
    render(view,0);
}

static void apply(xide_form_split_view* view)
{
    char* json=NULL;
    int result=uidSplitPanesWrite(&view->panes,&json);
    if (!result) {
        uid_change changes[2];
        int count=0;
        int sideBySide=xuiComboBoxGetSelected(view->direction)==0;
        if (sideBySide!=view->sideBySide) changes[count++]=(uid_change){view->node,"sideBySide",uidBool(sideBySide)};
        if (strcmp(json,view->original)) changes[count++]=(uid_change){view->node,"panes",uidArray(json)};
        if (count) result=uidApplyContainerSlots(view->model,view->node,changes,count,
            view->destination.moves,view->destination.count);
    }
    uidFree(json);
    if (!result) (void)xideDialogSetOpen(view->window,0);
    else status(view,result==UID_CONFLICT ? "请确认子控件的目标窗格仍在列表中。" : "无法保存窗格设置。");
}

static void act(xui_widget button, void* user)
{
    xide_form_split_view* view=user;
    if (button==view->actions[CANCEL]) { (void)xideDialogSetOpen(view->window,0); return; }
    if (!uidAcceptResult(view->model,view->documentId,view->revision)) {
        status(view,"窗体已更新，请重新打开窗格设置。");
        return;
    }
    if (!saveFields(view)) return;
    if (button==view->actions[APPLY]) { apply(view); return; }
    uid_split_panes* panes=&view->panes;
    int index=view->selected;
    if (button==view->actions[ADD_PANE]) {
        if (panes->count==UID_MAX_SPLIT_PANES) return;
        int id=0;
        double weights=0;
        for (int i=0;i<panes->count;++i) {
            if (panes->items[i].id>id) id=panes->items[i].id;
            weights+=panes->items[i].weight;
        }
        id=id==INT_MAX ? 1 : id+1;
        while (uidSplitPaneIndex(panes,id)>=0 || xideFormChildDestinationReserved(&view->destination,id))
            id=id==INT_MAX ? 1 : id+1;
        char name[32];
        snprintf(name,sizeof(name),"窗格 %d",panes->count+1);
        char* title=_strdup(name);
        if (!title) { status(view,"无法添加窗格。"); return; }
        index=panes->count;
        panes->items[panes->count++]=(uid_split_pane){.id=id,.weight=weights/index,
            .fixed=96,.minimum=32,.title=title};
    } else if (button==view->actions[REMOVE_PANE]) {
        if (panes->count<=1) return;
        if (!xideFormChildDestinationStage(&view->destination,panes->items[index].id)) {
            status(view,"请先选择子控件的目标窗格，再点击删除。");
            (void)xuiSetFocusWidget(view->app->context,view->destination.choice);
            return;
        }
        free(panes->items[index].title);
        --panes->count;
        memmove(&panes->items[index],&panes->items[index+1],(size_t)(panes->count-index)*sizeof(panes->items[0]));
        if (index==panes->count) --index;
    } else {
        int destination=index+(button==view->actions[MOVE_UP] ? -1 : 1);
        if (destination<0 || destination>=panes->count) return;
        uid_split_pane pane=panes->items[index];
        panes->items[index]=panes->items[destination];
        panes->items[destination]=pane;
        index=destination;
    }
    loadFields(view,index);
    render(view,1);
    if (button==view->actions[ADD_PANE]) {
        (void)xuiSetFocusWidget(view->app->context,view->title);
        (void)xuiInputSelectAll(view->title);
    }
}

static int addChoice(xide_form_split_view* view, xui_widget* out, const char* name, const char** items)
{
    xui_combobox_desc_t combo={.iSize=sizeof(combo),.pFont=view->app->uiFont};
    int result=xuiComboBoxCreate(view->app->context,out,&combo);
    if (!result) result=xideDialogFormField(view->window,name,*out,NULL,NULL);
    if (!result) result=xuiWidgetSetAccessibleName(*out,name);
    if (!result) result=xuiComboBoxSetItems(*out,items,2);
    return result ? result : xuiComboBoxSetSelect(*out,changeOption,view);
}

static int create(xide_form_split_view* view)
{
    xide_app* app=view->app;
    int result=xideDialogCreate(app,&view->window,"编辑 SplitLayout 窗格",666,688,18);
    if (!result) result=xideDialogFormBegin(view->window,560,612);
    if (!result) result=addChoice(view,&view->direction,"分栏方向",directions);
    xui_split_layout_desc_t preview={.iSize=sizeof(preview),.iPaneCount=2,.iOrientation=XUI_ORIENTATION_VERTICAL};
    if (!result) result=xuiSplitLayoutCreate(app->context,&view->preview,&preview);
    if (!result) result=xideDialogFormBlock(view->window,view->preview,136,1);
    if (!result) result=xuiWidgetSetAccessibleName(view->preview,"窗格预览");
    if (!result) result=xuiSplitLayoutSetChange(view->preview,resizePreview,view);
    xui_list_view_desc_t list={.iSize=sizeof(list),.pFont=app->uiFont};
    if (!result) result=xuiListViewCreate(app->context,&view->list,&list);
    if (!result) result=xideDialogFormBlock(view->window,view->list,88,1);
    if (!result) result=xuiWidgetSetAccessibleName(view->list,"窗格列表");
    if (!result) result=xuiListViewSetSelect(view->list,selectRow,view);
    static const char* const labels[]={"添加窗格","删除窗格","上移","下移","取消","应用"};
    for (int i=0;!result && i<ACTIONS;++i) {
        xui_button_desc_t desc={.iSize=sizeof(desc),.pFont=app->uiFont,.sText=labels[i]};
        result=xuiButtonCreate(app->context,&view->actions[i],&desc);
        if (!result) result=xuiButtonSetClick(view->actions[i],act,view);
    }
    if (!result) result=xuiButtonSetSemantic(view->actions[APPLY],XUI_BUTTON_SEMANTIC_PRIMARY);
    if (!result) result=xideDialogFormRow(view->window,view->actions,4,30,0);
    if (!result) result=xideFormChildDestinationCreate(&view->destination,app,view->window);
    xui_input_desc_t title={.iSize=sizeof(title),.pFont=app->uiFont};
    if (!result) result=xuiInputCreate(app->context,&view->title,&title);
    if (!result) result=xideDialogFormField(view->window,"窗格标题",view->title,NULL,NULL);
    if (!result) result=xuiWidgetSetAccessibleName(view->title,"窗格标题");
    if (!result) result=xuiInputSetChange(view->title,changeTitle,view);
    if (!result) result=addChoice(view,&view->mode,"尺寸模式",modes);
    for (int i=0;!result && i<PANE_NUMBERS;++i) {
        xui_numeric_input_desc_t numeric={.iSize=sizeof(numeric),.pFont=app->uiFont};
        xui_widget* field=&view->numbers[i];
        result=xuiNumericInputCreate(app->context,field,&numeric);
        if (!result) result=xideDialogFormField(view->window,measurements[i],*field,NULL,NULL);
        if (!result) result=xuiWidgetSetAccessibleName(*field,measurements[i]);
        if (!result) result=xuiNumericInputSetRange(*field,0,i==PANE_WEIGHT ? 1000000 : 8192);
        if (!result) result=xuiNumericInputSetPrecision(*field,i==PANE_WEIGHT ? 6 : 3);
        if (!result) result=xuiNumericInputSetStep(*field,1);
        if (!result) result=xuiNumericInputSetChange(*field,changeNumber,view);
    }
    if (!result) result=xuiWidgetSetTooltipText(view->numbers[PANE_MAXIMUM],"填写 0 表示不限制最大尺寸。");
    xui_label_desc_t statusLabel={.iSize=sizeof(statusLabel),.pFont=app->uiFont};
    if (!result) result=xuiLabelCreate(app->context,&view->status,&statusLabel);
    if (!result) result=xideDialogFormBlock(view->window,view->status,25,0);
    if (!result) result=xideDialogFormActions(view->window,&view->actions[CANCEL],2);
    return result ? result : xideDialogFormEnd(view->window);
}

int xideFormSplitViewOpen(xide_form_split_view** owner, xide_app* app, uid_document* model, uid_id node,
                          xui_widget focus, int paneId)
{
    xide_form_split_view* view=*owner;
    if (!view) {
        view=calloc(1,sizeof(*view));
        if (!view) return UID_ERROR;
        view->app=app;
        if (create(view)!=XUI_OK) { xideFormSplitViewDestroy(view); return UID_ERROR; }
        *owner=view;
    }
    if (xideFormSplitViewIsOpen(view)) return UID_BUSY;
    uidSplitPanesClear(&view->panes);
    uidFree(view->original);
    view->original=NULL;
    int result=uidSplitPanesGet(model,node,&view->panes,NULL);
    if (!result) result=uidSplitPanesWrite(&view->panes,&view->original);
    if (result) return result;
    uid_value value;
    view->sideBySide=uidGetProperty(model,node,"sideBySide",&value)==UID_OK && value.number!=0;
    view->width=uidGetProperty(model,node,"width",&value)==UID_OK ? fmaxf(1,(float)value.number) : 520;
    view->height=uidGetProperty(model,node,"height",&value)==UID_OK ? fmaxf(1,(float)value.number) : 136;
    view->model=model;
    view->node=node;
    view->documentId=uidDocumentId(model);
    view->revision=uidDocumentRevision(model);
    xideFormChildDestinationLoad(&view->destination,model,node,uidSplitPaneId);
    view->syncing=1;
    (void)xuiComboBoxSetSelected(view->direction,view->sideBySide ? 0 : 1);
    int index=uidSplitPaneIndex(&view->panes,paneId);
    loadFields(view,index<0 ? 0 : index);
    render(view,1);
    (void)xideDialogSetFocusRestore(view->window,focus);
    return xideDialogSetOpen(view->window,1)==XUI_OK ? UID_OK : UID_ERROR;
}

int xideFormSplitViewIsOpen(const xide_form_split_view* view)
{
    return view && xideDialogIsOpen(view->window);
}

void xideFormSplitViewDestroy(xide_form_split_view* view)
{
    if (!view) return;
    xui_widget fields[]={view->preview,view->list,view->title,view->direction,view->mode,view->status,view->destination.choice,
        view->numbers[0],view->numbers[1],view->numbers[2],view->numbers[3],view->actions[0],
        view->actions[1],view->actions[2],view->actions[3],view->actions[4],view->actions[5]};
    for (size_t i=0;i<sizeof(fields)/sizeof(fields[0]);++i)
        if (fields[i] && !xuiWidgetGetParent(fields[i])) (void)xuiWidgetDestroy(fields[i]);
    xideDialogDestroy(view->window);
    uidSplitPanesClear(&view->panes);
    uidFree(view->original);
    free(view);
}
