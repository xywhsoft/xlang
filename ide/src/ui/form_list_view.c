#include "ui/form_list_view.h"
#include "ui/dialog.h"
#include "designer/uid/uid_display_fields.h"
#include "designer/uid/uid_selection.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { ADD, DELETE, UP, DOWN, CANCEL, APPLY, ACTIONS };

struct xide_form_list_view {
    xide_app* app;
    uid_document* model;
    uid_id node;
    uint64_t modelId, revision;
    uid_list_rows rows;
    char* initialRows;
    int initialFallback;
    xui_widget window, list, text, enabled, initial, explicitChoice, status, preview, buttons[ACTIONS];
    int selected, syncing, fallback, multiple, explicitSelection, step,group;
};

static int rowLimit(const xide_form_list_view *view)
{
    return view->step ? UID_STEP_MAX_STEPS : view->group ? UID_RADIO_OPTIONS_LIMIT : UID_MAX_LIST_ROWS;
}

static const char *rowsKey(const xide_form_list_view *view)
{
    return view->step ? "data.steps" : view->group ? "data.options" : "items";
}

static int initialIndices(const xide_form_list_view *view,int indices[UID_MAX_LIST_ROWS])
{
    if (!view->group && !view->step)
        return uidListInitialSelection(&view->rows,view->fallback,view->multiple,indices);
    if (view->fallback<0 || view->fallback>=view->rows.count) return 0;
    indices[0]=view->fallback;
    return 1;
}

static int initialRequested(const xide_form_list_view *view,int row)
{
    return row>=0 && (view->explicitSelection ? view->rows.items[row].selection==UID_LIST_SELECTED : view->fallback==row);
}

static void status(xide_form_list_view* view, const char* text)
{
    (void)xuiLabelSetText(view->status, text);
    xgeRenderRequest();
}

static void readyStatus(xide_form_list_view *view)
{
    status(view,view->group && uidSelectionHasChildren(view->model,view->node) ?
        "当前使用画布子控件。没有子控件时会使用此列表。" : "");
}

static char* copyText(const char* text)
{
    size_t size = strlen(text) + 1;
    char* copy = malloc(size);
    if (copy) memcpy(copy, text, size);
    return copy;
}

static int collect(xide_form_list_view* view)
{
    if (view->selected < 0) return 1;
    const char* text = xuiTextEditGetText(view->text);
    if (!text || strlen(text) > UID_MAX_TEXT) {
        status(view, "项目文字过长，请缩短后重试。");
        return 0;
    }
    uid_list_row* row = &view->rows.items[view->selected];
    if (strcmp(row->text,text)) {
        char* copy = copyText(text);
        if (!copy) {
            status(view, "系统内存不足，修改尚未保存。");
            return 0;
        }
        free(row->text);
        row->text = copy;
    }
    if (!view->step) row->enabled=xuiCheckBoxGetChecked(view->enabled);
    return 1;
}

static void updateStepPreview(xide_form_list_view *view)
{
    const char *titles[UID_STEP_MAX_STEPS];
    for (int i=0;i<view->rows.count;++i) titles[i]=view->rows.items[i].text;
    int result=xuiStepBarSetSteps(view->preview,titles,view->rows.count);
    if (!result) result=xuiStepBarSetCurrent(view->preview,view->fallback);
    (void)xuiWidgetSetEnabled(view->preview,result==XUI_OK);
    if (result) status(view,"无法更新步骤预览。");
}

static int refreshRowLabels(xide_form_list_view* view, int selected)
{
    const char* labels[UID_MAX_LIST_ROWS];
    char previews[UID_MAX_LIST_ROWS][160];
    int indices[UID_MAX_LIST_ROWS];
    int count=initialIndices(view,indices);
    int chosen[UID_MAX_LIST_ROWS]={0};
    for (int i=0; i<count; ++i) chosen[indices[i]]=1;
    for (int i=0; i<view->rows.count; ++i) {
        const uid_list_row* row=&view->rows.items[i];
        const char* text=*row->text ? row->text : "（空白）";
        size_t bytes=strcspn(text,"\r\n");
        size_t clipped=bytes<116 ? bytes : 116;
        while (clipped>0 && ((unsigned char)text[clipped]&0xc0)==0x80) --clipped;
        const char *prefix="";
        if (view->step) prefix=chosen[i] ? "当前步骤  " : "";
        else if (chosen[i]) prefix=row->enabled ? "初始  " : "初始 · 禁用  ";
        else if (!row->enabled) prefix=initialRequested(view,i) ? "禁用 · 初始选中  " : "禁用  ";
        else if (initialRequested(view,i)) prefix="初始候选  ";
        snprintf(previews[i],sizeof(previews[i]),"%s%.*s%s",prefix,(int)clipped,text,text[clipped] ? "…" : "");
        labels[i]=previews[i];
    }
    int result=xuiListViewSetItems(view->list,labels,view->rows.count);
    return result ? result : xuiListViewSetSelected(view->list,selected);
}

static void renderRows(xide_form_list_view* view, int selected)
{
    view->syncing = 1;
    (void)refreshRowLabels(view,selected);
    view->selected = selected;
    (void)xuiTextEditSetText(view->text, selected >= 0 ? view->rows.items[selected].text : "");
    (void)xuiWidgetSetEnabled(view->text, selected >= 0);
    if (view->step) {
        (void)xuiWidgetSetEnabled(view->initial,selected>=0 && selected!=view->fallback);
        updateStepPreview(view);
    } else {
        (void)xuiCheckBoxSetChecked(view->enabled, selected >= 0 && view->rows.items[selected].enabled);
        (void)xuiCheckBoxSetChecked(view->initial,initialRequested(view,selected));
        if (!view->group) (void)xuiCheckBoxSetChecked(view->explicitChoice,view->explicitSelection);
        (void)xuiWidgetSetEnabled(view->enabled, selected >= 0);
        (void)xuiWidgetSetEnabled(view->initial,selected>=0);
    }
    (void)xuiWidgetSetEnabled(view->buttons[ADD],view->rows.count<rowLimit(view));
    (void)xuiWidgetSetEnabled(view->buttons[DELETE], selected >= 0);
    (void)xuiWidgetSetEnabled(view->buttons[UP], selected > 0);
    (void)xuiWidgetSetEnabled(view->buttons[DOWN], selected >= 0 && selected + 1 < view->rows.count);
    view->syncing = 0;
    xgeRenderRequest();
}

static void refreshOptions(xide_form_list_view *view)
{
    float scroll=xuiListViewGetScroll(view->list);
    renderRows(view,view->selected);
    (void)xuiListViewSetScroll(view->list,scroll);
    readyStatus(view);
}

static void makeCurrent(xui_widget widget, void* user)
{
    (void)widget;
    xide_form_list_view* view=user;
    if (view->selected<0 || !collect(view)) return;
    view->fallback=view->selected;
    renderRows(view,view->selected);
}

static void changeSelectionMode(xui_widget widget, int checked, void* user)
{
    (void)widget;
    xide_form_list_view* view=user;
    if (view->syncing || checked==view->explicitSelection) return;
    if (!collect(view)) {
        view->syncing=1;
        (void)xuiCheckBoxSetChecked(view->explicitChoice,view->explicitSelection);
        view->syncing=0;
        return;
    }
    if (checked) {
        for (int i=0; i<view->rows.count; ++i)
            view->rows.items[i].selection=i==view->fallback ? UID_LIST_SELECTED : UID_LIST_UNSELECTED;
    } else {
        int indices[UID_MAX_LIST_ROWS];
        int count=initialIndices(view,indices);
        int pending=-1;
        for (int i=0; i<view->rows.count; ++i) {
            uid_list_row *row=&view->rows.items[i];
            if (row->selection==UID_LIST_SELECTED && (!view->multiple || pending<0)) pending=i;
            row->selection=UID_LIST_INHERIT;
        }
        view->fallback=count ? indices[0] : pending;
    }
    view->explicitSelection=checked;
    refreshOptions(view);
}

static void enableInitialChoice(xui_widget widget, int checked, void* user)
{
    xide_form_list_view* view=user;
    if (view->syncing || view->group || view->selected<0) return;
    (void)checked;
    if (collect(view)) refreshOptions(view);
    else {
        view->syncing=1;
        (void)xuiCheckBoxSetChecked(widget,view->rows.items[view->selected].enabled);
        view->syncing=0;
    }
}

static void initialChoiceChanged(xui_widget widget, int checked, void* user)
{
    xide_form_list_view* view=user;
    if (view->syncing || view->selected<0) return;
    if (!collect(view)) {
        view->syncing=1;
        (void)xuiCheckBoxSetChecked(widget,initialRequested(view,view->selected));
        view->syncing=0;
        return;
    }
    if (view->explicitSelection) {
        if (!view->multiple && checked) {
            for (int i=0; i<view->rows.count; ++i) view->rows.items[i].selection=UID_LIST_UNSELECTED;
        }
        view->rows.items[view->selected].selection=checked ? UID_LIST_SELECTED : UID_LIST_UNSELECTED;
    } else if (checked) view->fallback=view->selected;
    else if (view->fallback==view->selected) view->fallback=-1;
    refreshOptions(view);
}

static void listSelect(xui_widget widget, int index, void* user)
{
    (void)widget;
    xide_form_list_view* view = user;
    if (view->syncing || index < 0 || index >= view->rows.count || index == view->selected)
        return;
    if (collect(view)) {
        status(view, "");
        renderRows(view, index);
    } else {
        view->syncing = 1;
        (void)xuiListViewSetSelected(view->list, view->selected);
        view->syncing = 0;
    }
}

static int previewSelect(xui_widget widget, const xui_event_t *event, void *user)
{
    xide_form_list_view *view=user;
    if (event->iButton!=XUI_POINTER_BUTTON_LEFT || !xuiWidgetGetEffectiveEnabled(widget))
        return 0;
    xui_rect_t bounds=xuiWidgetGetWorldRect(widget);
    int index=uidStepAt(widget,event->fX-bounds.fX,event->fY-bounds.fY);
    if (index<0) return 0;
    listSelect(view->list,index,view);
    if (view->selected==index) (void)xuiListViewEnsureVisible(view->list,index);
    return XUI_EVENT_DISPATCH_STOP;
}

static void previewTitle(xui_widget widget, const char *text, void *user)
{
    (void)widget;
    (void)text;
    xide_form_list_view *view=user;
    if (view->syncing || view->selected<0 || !collect(view)) return;
    float scroll=xuiListViewGetScroll(view->list);
    view->syncing=1;
    int result=refreshRowLabels(view,view->selected);
    if (!result) result=xuiListViewSetScroll(view->list,scroll);
    if (!result && view->step)
        result=xuiStepBarSetTitle(view->preview,view->selected,view->rows.items[view->selected].text);
    view->syncing=0;
    if (result) status(view,"无法刷新项目预览。");
    else readyStatus(view);
}

static void action(xui_widget widget, void* user)
{
    xide_form_list_view* view = user;
    int kind = 0;
    while (kind < ACTIONS && view->buttons[kind] != widget) ++kind;
    if (kind == ACTIONS) return;
    if (kind == CANCEL) {
        (void)xideDialogSetOpen(view->window, 0);
        return;
    }
    if (!collect(view)) return;
    int selected = view->selected;
    if (kind == APPLY) {
        if (!uidAcceptResult(view->model, view->modelId, view->revision)) {
            status(view, "窗体已更新。请取消并重新打开列表项编辑器。");
            return;
        }
        char* encoded = NULL;
        int result = uidListRowsWrite(&view->rows, &encoded);
        if (result==UID_OK && (view->fallback!=view->initialFallback || strcmp(encoded,view->initialRows))) {
            uid_change changes[]={{view->node,rowsKey(view),uidArray(encoded)},
                {view->node,view->step ? "data.current" : "data.selected",uidNumber(view->fallback)}};
            result=uidSetProperties(view->model,changes,2);
        }
        uidFree(encoded);
        if (result == UID_OK) (void)xideDialogSetOpen(view->window, 0);
        else status(view, "无法应用列表项。请检查项目数量和文字长度。");
        return;
    }
    if (kind == ADD) {
        if (view->rows.count>=rowLimit(view)) return;
        int id = 0;
        for (int i = 0; i < view->rows.count; ++i)
            if (view->rows.items[i].id > id) id = view->rows.items[i].id;
        char* text=id<INT_MAX ? copyText(view->step ? "新步骤" : view->group ? "新选项" : "新项目") : NULL;
        if (!text) {
            status(view, "无法新增列表项。");
            return;
        }
        selected = view->rows.count++;
        view->rows.items[selected] = (uid_list_row){id+1,1,text,view->explicitSelection ? UID_LIST_UNSELECTED : UID_LIST_INHERIT};
    } else if (selected < 0) return;
    else if (kind == DELETE) {
        if (view->fallback==selected) view->fallback=-1;
        else if (view->fallback>selected) --view->fallback;
        free(view->rows.items[selected].text);
        --view->rows.count;
        memmove(&view->rows.items[selected], &view->rows.items[selected + 1],
                (size_t)(view->rows.count - selected) * sizeof(view->rows.items[0]));
        if (selected >= view->rows.count) --selected;
        if (view->explicitSelection && view->rows.count) {
            int i=0;
            while (i<view->rows.count && view->rows.items[i].selection==UID_LIST_INHERIT) ++i;
            if (i==view->rows.count) view->rows.items[0].selection=UID_LIST_UNSELECTED;
        }
    } else {
        int target = selected + (kind == UP ? -1 : 1);
        if (target < 0 || target >= view->rows.count) return;
        view->fallback=uidListMoveRow(&view->rows,selected,target,view->fallback);
        selected = target;
    }
    if (view->step) view->fallback=uidStepCurrent(view->fallback<0 ? selected : view->fallback,view->rows.count);
    status(view, "");
    renderRows(view, selected);
    if (kind == ADD) (void)xuiSetFocusWidget(view->app->context, view->text);
}

static int makeButtons(xide_form_list_view* view)
{
    static const char* const labels[] = {"添加", "删除", "上移", "下移", "取消", "应用"};
    for (int i = 0; i < ACTIONS; ++i) {
        xui_button_desc_t button = {.iSize = sizeof(button), .pFont = view->app->uiFont, .sText = labels[i]};
        int result = xuiButtonCreate(view->app->context, &view->buttons[i], &button);
        if (result != XUI_OK) return result;
        result = xuiButtonSetClick(view->buttons[i], action, view);
        if (result != XUI_OK) return result;
    }
    return XUI_OK;
}

static int create(xide_form_list_view* view)
{
    xide_app* app = view->app;
    xui_list_view_desc_t list = {.iSize = sizeof(list), .pFont = app->uiFont};
    xui_text_edit_desc_t text = {.iSize = sizeof(text), .pFont = app->uiFont, .bWordWrap = 1};
    xui_checkbox_desc_t check={.iSize=sizeof(check),.pFont=app->uiFont,.bUseBuiltinAtlas=1,.sText="逐项设置初始选中"};
    xui_label_desc_t label = {.iSize = sizeof(label), .pFont = app->uiFont, .sText = ""};
    const char *title=view->step ? "编辑 StepBar 步骤" : view->group ? "编辑单选选项" : "编辑 ListView 列表项";
    int r=xideDialogCreate(app,&view->window,title,500,view->step ? 620 : 435,18);
    if (!r) r = xideDialogFormBegin(view->window, 400, view->step ? 480 : 388);
    if (!r) r = makeButtons(view);
    if (view->step) {
        xui_step_bar_desc_t steps={.iSize=sizeof(steps),.pFont=app->uiFont};
        if (!r) r=xuiStepBarCreate(app->context,&view->preview,&steps);
        if (!r) r=xuiWidgetSetAccessibleName(view->preview,"步骤预览");
        if (!r) r=xuiWidgetSetHitTestVisible(view->preview,1);
        if (!r) r=xuiWidgetSetEventHandler(view->preview,XUI_EVENT_POINTER_DOWN,previewSelect,view);
        if (!r) r=xideDialogFormBlock(view->window,view->preview,164,0);
    }
    if (!r) r = xuiListViewCreate(app->context, &view->list, &list);
    if (!r) r = xuiWidgetSetAccessibleName(view->list, "列表项顺序");
    if (!r) r = xuiListViewSetSelect(view->list, listSelect, view);
    if (!r) r = xideDialogFormBlock(view->window, view->list, 155, 1);
    if (!r) r = xideDialogFormRow(view->window, view->buttons, 4, 34, 0);
    if (!r) r = xuiTextEditCreate(app->context, &view->text, &text);
    if (!r) r = xuiWidgetSetAccessibleName(view->text, "选中项目的文字");
    if (!r) r = xuiTextEditSetChange(view->text,previewTitle,view);
    if (!r) r = xideDialogFormBlock(view->window, view->text, 64, 1);
    if (view->step) {
        xui_button_desc_t button={.iSize=sizeof(button),.pFont=app->uiFont,.sText="设为当前步骤"};
        if (!r) r=xuiButtonCreate(app->context,&view->initial,&button);
        if (!r) r=xuiButtonSetClick(view->initial,makeCurrent,view);
        if (!r) r=xideDialogFormRow(view->window,&view->initial,1,30,0);
    } else {
        if (!view->group) {
            if (!r) r=xuiCheckBoxCreate(app->context,&view->explicitChoice,&check);
            if (!r) r=xuiCheckBoxSetChange(view->explicitChoice,changeSelectionMode,view);
            if (!r) r=xideDialogFormRow(view->window,&view->explicitChoice,1,28,0);
        }
        check.sText="启用此项";
        if (!r) r=xuiCheckBoxCreate(app->context,&view->enabled,&check);
        if (!r) r=xuiCheckBoxSetChange(view->enabled,enableInitialChoice,view);
        check.sText="初始选中此项";
        if (!r) r=xuiCheckBoxCreate(app->context,&view->initial,&check);
        if (!r) r=xuiCheckBoxSetChange(view->initial,initialChoiceChanged,view);
        if (!r && view->group) r=xuiWidgetSetAccessibleName(view->initial,check.sText);
        xui_widget options[]={view->enabled,view->initial};
        if (!r) r=xideDialogFormRow(view->window,options,2,30,0);
    }
    if (!r) r = xuiLabelCreate(app->context, &view->status, &label);
    if (!r) r = xideDialogFormBlock(view->window, view->status, 22, 1);
    if (!r) r = xideDialogFormActions(view->window, &view->buttons[CANCEL], 2);
    if (!r) r = xideDialogFormEnd(view->window);
    return r;
}

static int openList(xide_form_list_view** owner, xide_app* app, uid_document* model,
                    uid_id node,xui_widget focus,int step,int group,int row)
{
    xide_form_list_view* view = *owner;
    if (!view) {
        view = calloc(1, sizeof(*view));
        if (!view) return UID_ERROR;
        view->app = app;
        view->step=step;
        view->group=group;
        if (create(view) != XUI_OK) {
            xideFormListViewDestroy(view);
            return UID_ERROR;
        }
        *owner = view;
    }
    if (xideDialogIsOpen(view->window)) return UID_BUSY;
    uid_value value;
    uidListRowsClear(&view->rows);
    int result=uidGetProperty(model,node,rowsKey(view),&value);
    if (result == UID_OK) result = uidListRowsRead(value.text, &view->rows);
    if (result != UID_OK) return result;
    if (step && uidStepPreviewStyle(view->preview,model,node)!=XUI_OK) return UID_ERROR;
    view->model = model;
    view->node = node;
    view->modelId = uidDocumentId(model);
    view->revision = uidDocumentRevision(model);
    view->fallback=uidGetProperty(model,node,step ? "data.current" : "data.selected",&value)==UID_OK ? (int)value.number : -1;
    if (step) view->fallback=uidStepCurrent(view->fallback,view->rows.count);
    view->multiple=uidGetProperty(model,node,"behavior.selectionMode",&value)==UID_OK && value.number!=0;
    view->explicitSelection=0;
    for (int i=0;i<view->rows.count;++i) {
        if (group) view->rows.items[i].selection=UID_LIST_INHERIT;
        else if (!step) view->explicitSelection|=view->rows.items[i].selection!=UID_LIST_INHERIT;
    }
    uidFree(view->initialRows);
    view->initialRows=NULL;
    result=uidListRowsWrite(&view->rows,&view->initialRows);
    if (result!=UID_OK) return result;
    view->initialFallback=view->fallback;
    readyStatus(view);
    int indices[UID_MAX_LIST_ROWS];
    int count=initialIndices(view,indices);
    int selected=row>=0 && row<view->rows.count ? row : count ? indices[0] : view->rows.count ? 0 : -1;
    renderRows(view,selected);
    (void)xideDialogSetFocusRestore(view->window, focus);
    if (xideDialogSetOpen(view->window,1)!=XUI_OK) return UID_ERROR;
    if (selected>=0) (void)xuiListViewEnsureVisible(view->list,selected);
    return UID_OK;
}

int xideFormListViewOpen(xide_form_list_view** owner, xide_app* app, uid_document* model,uid_id node,xui_widget focus,int row)
{
    return openList(owner,app,model,node,focus,0,0,row);
}

int xideFormStepsViewOpen(xide_form_list_view** owner, xide_app* app, uid_document* model,uid_id node,xui_widget focus,int row)
{
    return openList(owner,app,model,node,focus,1,0,row);
}

void xideFormListViewDestroy(xide_form_list_view* view)
{
    if (!view) return;
    xui_widget loose[] = {view->list, view->text, view->enabled, view->initial, view->explicitChoice, view->status, view->preview,
        view->buttons[ADD], view->buttons[DELETE], view->buttons[UP], view->buttons[DOWN],
        view->buttons[CANCEL], view->buttons[APPLY]};
    for (size_t i = 0; i < sizeof(loose) / sizeof(loose[0]); ++i)
        if (loose[i] && !xuiWidgetGetParent(loose[i])) (void)xuiWidgetDestroy(loose[i]);
    if (view->window) xideDialogDestroy(view->window);
    uidListRowsClear(&view->rows);
    uidFree(view->initialRows);
    free(view);
}

int xideFormRadioOptionsOpen(xide_form_list_view** owner,xide_app* app,uid_document* model,uid_id node,xui_widget focus)
{
    return openList(owner,app,model,node,focus,0,1,-1);
}

int xideFormListViewIsOpen(const xide_form_list_view* view)
{
    return view && xideDialogIsOpen(view->window);
}
