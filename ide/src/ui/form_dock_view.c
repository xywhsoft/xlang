#include "ui/form_dock_view.h"
#include "ui/dialog.h"
#include "designer/uid/uid_dock_fields.h"
#include "designer/uid/uid_dock_layout.h"
#include "designer/uid/uidesign_xui.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

static const char* const regionNames[]={"文档区","左侧","右侧","顶部","底部"};
static const char* const menuNames[]={"浮动窗口","自动隐藏","关闭窗口","关闭其他窗口","关闭全部窗口"};
static const char* const tooltipNames[]={"关闭按钮","自动隐藏按钮","选项按钮","更多标签按钮","恢复停靠按钮"};
static const char* const keys[]={"data.regions","data.menuTitles","data.tooltips"};
static const char regionSizeError[]="请输入有效的区域尺寸。";

enum { DOCK_SPLIT_RATIO, DOCK_FLOAT_X, DOCK_FLOAT_Y, DOCK_FLOAT_W, DOCK_FLOAT_H, DOCK_NUMBER_COUNT };
static const char* dockSides[]={"标签页","向左分割","向右分割","向上分割","向下分割"};
static const char* dockStates[]={"停靠","自动隐藏","浮动","隐藏"};
static const char* const dockNumbers[]={"分割占比 (%)","浮动左边距 (px)","浮动上边距 (px)","浮动宽度 (px)","浮动高度 (px)"};

struct xide_form_dock_window_view {
    xide_app* app;
    uid_dock_windows* windows;
    const uid_document* document;
    uid_id node;
    uint64_t documentId, revision;
    int index, syncing;
    float shownRatio;
    xui_widget window, preview, heading, status, side, state, pane, content, dockable;
    xui_widget numbers[DOCK_NUMBER_COUNT], cancel, apply;
};

static float displayedSize(xui_widget size);

static uid_dock_window stagedWindow(const xide_form_dock_window_view* view)
{
    uid_dock_window item=view->windows->items[view->index];
    item.side=xuiComboBoxGetSelected(view->side);
    item.state=xuiComboBoxGetSelected(view->state);
    item.locked=!xuiCheckBoxGetChecked(view->dockable);
    float ratio=xuiNumericInputGetValue(view->numbers[DOCK_SPLIT_RATIO]);
    if (ratio!=(float)(item.ratio*100) && ratio!=view->shownRatio) item.ratio=ratio/100.0;
    item.pane=(char*)xuiInputGetText(view->pane);
    item.content=(char*)xuiInputGetText(view->content);
    if (item.pane && !*item.pane) item.pane=NULL;
    if (item.content && !*item.content) item.content=NULL;
    if (item.state==UID_DOCK_FLOATING) {
        uid_dock_bounds initial=uidDockFloatBounds(&item);
        item.float_x=xuiNumericInputGetValue(view->numbers[DOCK_FLOAT_X]);
        item.float_y=xuiNumericInputGetValue(view->numbers[DOCK_FLOAT_Y]);
        item.float_width=xuiNumericInputGetValue(view->numbers[DOCK_FLOAT_W]);
        item.float_height=xuiNumericInputGetValue(view->numbers[DOCK_FLOAT_H]);
        item.has_bounds=item.has_bounds || item.float_x!=initial.x || item.float_y!=initial.y ||
            item.float_width!=initial.width || item.float_height!=initial.height;
    }
    return item;
}

static void windowPreview(xide_form_dock_window_view* view)
{
    if (view->syncing || !view->windows) return;
    if (!uidAcceptResult(view->document,view->documentId,view->revision)) return;
    uid_dock_windows preview=*view->windows;
    preview.items[view->index]=stagedWindow(view);
    const uid_dock_window* item=&preview.items[view->index];
    (void)xuiWidgetSetEnabled(view->numbers[DOCK_SPLIT_RATIO],item->side!=0);
    for (int i=DOCK_FLOAT_X; i<DOCK_NUMBER_COUNT; ++i)
        (void)xuiWidgetSetEnabled(view->numbers[i],item->state==UID_DOCK_FLOATING);
    int count=xuiDockPanelGetWindowCount(view->preview);
    for (int i=0; i<count; ++i) {
        xui_widget client=xuiDockPanelGetWindowClient(view->preview,i);
        if (client && xuiDockPanelSetWindowClient(view->preview,i,NULL)==XUI_OK) (void)xuiWidgetDestroy(client);
    }
    int result=xuiDockPanelClear(view->preview);
    xui_rect_t bounds=xuiWidgetGetRect(view->preview);
    if (!bounds.fW || !bounds.fH) (void)xuiWidgetSetRect(view->preview,(xui_rect_t){0,0,490,205});
    if (!result) result=uidXuiDockAddWindows(view->preview,view->app->uiFont,view->document,view->node,&preview,0.7f,1);
    (void)xuiLabelSetText(view->status,result==XUI_OK ? "" : "无法预览这组窗口设置。");
    xgeRenderRequest();
}

static void windowSelect(xui_widget widget, int index, int value, void* user)
{ (void)widget; (void)index; (void)value; windowPreview(user); }
static void windowNumber(xui_widget widget, float value, void* user)
{ (void)widget; (void)value; windowPreview(user); }
static void windowText(xui_widget widget, const char* text, void* user)
{ (void)widget; (void)text; windowPreview(user); }
static void windowCheck(xui_widget widget, int checked, void* user)
{ (void)widget; (void)checked; windowPreview(user); }

static void windowAction(xui_widget widget, void* user)
{
    xide_form_dock_window_view* view=user;
    if (widget==view->cancel) { (void)xideDialogSetOpen(view->window,0); return; }
    if (!uidAcceptResult(view->document,view->documentId,view->revision)) {
        (void)xuiLabelSetText(view->status,"窗体已更新，请重新打开窗口设置。");
        return;
    }
    for (int i=0; i<DOCK_NUMBER_COUNT; ++i) {
        if (xuiWidgetGetEnabled(view->numbers[i]) && xuiNumericInputCommit(view->numbers[i])!=XUI_OK) {
            (void)xuiLabelSetText(view->status,"请检查分割占比和浮动坐标。");
            return;
        }
    }
    uid_dock_window item=stagedWindow(view);
    if ((item.pane && strlen(item.pane)>UID_MAX_TEXT) || (item.content && strlen(item.content)>UID_MAX_TEXT)) {
        (void)xuiLabelSetText(view->status,"文字过长，请缩短后重试。");
        return;
    }
    char* pane=item.pane ? _strdup(item.pane) : NULL;
    char* content=item.content ? _strdup(item.content) : NULL;
    if ((item.pane && !pane) || (item.content && !content)) {
        free(pane);
        free(content);
        (void)xuiLabelSetText(view->status,"无法保留窗口设置。");
        return;
    }
    uid_dock_window* target=&view->windows->items[view->index];
    free(target->pane);
    free(target->content);
    item.pane=pane;
    item.content=content;
    *target=item;
    if (item.active && !uidDockHasLayout(view->document,view->node)) uidDockActivate(view->windows,view->index);
    (void)xideDialogSetOpen(view->window,0);
}

static int createWindowForm(xide_form_dock_window_view* view)
{
    xide_app* app=view->app;
    int result=xideDialogCreate(app,&view->window,"DockPanel 窗口设置",652,688,18);
    if (!result) result=xideDialogFormBegin(view->window,550,620);
    xui_label_desc_t label={.iSize=sizeof(label),.pFont=app->uiFont};
    if (!result) result=xuiLabelCreate(app->context,&view->heading,&label);
    if (!result) result=xideDialogFormBlock(view->window,view->heading,24,0);
    xui_dock_panel_desc_t dock={.iSize=sizeof(dock),.pFont=app->uiFont};
    if (!result) result=xuiDockPanelCreate(app->context,&view->preview,&dock);
    if (!result) result=xuiWidgetSetHitTestVisible(view->preview,0);
    if (!result) result=xideDialogFormBlock(view->window,view->preview,205,1);
    xui_combobox_desc_t combo={.iSize=sizeof(combo),.pFont=app->uiFont};
    if (!result) result=xuiComboBoxCreate(app->context,&view->side,&combo);
    if (!result) result=xuiComboBoxSetItems(view->side,dockSides,UID_DOCK_REGIONS);
    if (!result) result=xuiComboBoxSetSelect(view->side,windowSelect,view);
    if (!result) result=xuiWidgetSetAccessibleName(view->side,"放置方式");
    if (!result) result=xideDialogFormField(view->window,"放置方式",view->side,NULL,NULL);
    if (!result) result=xuiComboBoxCreate(app->context,&view->state,&combo);
    if (!result) result=xuiComboBoxSetItems(view->state,dockStates,UID_DOCK_HIDDEN+1);
    if (!result) result=xuiComboBoxSetSelect(view->state,windowSelect,view);
    if (!result) result=xuiWidgetSetAccessibleName(view->state,"启动状态");
    if (!result) result=xideDialogFormField(view->window,"启动状态",view->state,NULL,NULL);
    const char* labels[]={"标签分组","示例内容"};
    const char* placeholders[]={"同名窗口共享一个窗格，留空由布局决定","窗口中没有控件时显示"};
    xui_widget* inputs[]={&view->pane,&view->content};
    for (int i=0; !result && i<2; ++i) {
        xui_input_desc_t input={.iSize=sizeof(input),.pFont=app->uiFont,.sPlaceholder=placeholders[i]};
        result=xuiInputCreate(app->context,inputs[i],&input);
        if (!result) result=xuiInputSetChange(*inputs[i],windowText,view);
        if (!result) result=xuiWidgetSetAccessibleName(*inputs[i],labels[i]);
        if (!result) result=xideDialogFormField(view->window,labels[i],*inputs[i],NULL,NULL);
    }
    xui_checkbox_desc_t check={.iSize=sizeof(check),.pFont=app->uiFont,.sText="允许拖动和重新停靠"};
    if (!result) result=xuiCheckBoxCreate(app->context,&view->dockable,&check);
    if (!result) result=xuiCheckBoxSetChange(view->dockable,windowCheck,view);
    if (!result) result=xideDialogFormBlock(view->window,view->dockable,30,0);
    const float minimum[]={0,-8192,-8192,80,60};
    for (int i=0; !result && i<DOCK_NUMBER_COUNT; ++i) {
        xui_numeric_input_desc_t numeric={.iSize=sizeof(numeric),.pFont=app->uiFont};
        result=xuiNumericInputCreate(app->context,&view->numbers[i],&numeric);
        if (!result) result=xuiNumericInputSetRange(view->numbers[i],minimum[i],i==DOCK_SPLIT_RATIO ? 100 : 8192);
        if (!result) result=xuiNumericInputSetPrecision(view->numbers[i],2);
        if (!result) result=xuiNumericInputSetStep(view->numbers[i],1);
        if (!result) result=xuiNumericInputSetChange(view->numbers[i],windowNumber,view);
        if (!result) result=xuiWidgetSetAccessibleName(view->numbers[i],dockNumbers[i]);
        if (!result && i==DOCK_SPLIT_RATIO) result=xuiWidgetSetTooltipText(view->numbers[i],"填写 0 使用默认分割占比。");
        if (!result) result=xideDialogFormField(view->window,dockNumbers[i],view->numbers[i],NULL,NULL);
    }
    if (!result) result=xuiLabelCreate(app->context,&view->status,&label);
    if (!result) result=xideDialogFormBlock(view->window,view->status,22,0);
    xui_button_desc_t button={.iSize=sizeof(button),.pFont=app->uiFont,.sText="取消"};
    if (!result) result=xuiButtonCreate(app->context,&view->cancel,&button);
    if (!result) result=xuiButtonSetClick(view->cancel,windowAction,view);
    button.sText="保存窗口设置";
    if (!result) result=xuiButtonCreate(app->context,&view->apply,&button);
    if (!result) result=xuiButtonSetClick(view->apply,windowAction,view);
    xui_widget actions[]={view->cancel,view->apply};
    if (!result) result=xideDialogFormActions(view->window,actions,2);
    return result ? result : xideDialogFormEnd(view->window);
}

int xideFormDockWindowOpen(xide_form_dock_window_view** owner, xide_app* app, uid_dock_windows* windows, int index,
                          const uid_document* document, uid_id node, xui_widget focus)
{
    if (index<0 || index>=windows->count) return UID_INVALID;
    xide_form_dock_window_view* view=*owner;
    if (!view) {
        view=calloc(1,sizeof(*view));
        if (!view) return UID_ERROR;
        view->app=app;
        if (createWindowForm(view)!=XUI_OK) { xideFormDockWindowDestroy(view); return UID_ERROR; }
        *owner=view;
    }
    if (xideDialogIsOpen(view->window)) return UID_BUSY;
    view->windows=windows;
    view->index=index;
    view->document=document;
    view->node=node;
    view->documentId=uidDocumentId(document);
    view->revision=uidDocumentRevision(document);
    view->syncing=1;
    const uid_dock_window* item=&windows->items[index];
    uid_dock_bounds rect=uidDockFloatBounds(item);
    const float numbers[]={item->ratio*100,rect.x,rect.y,rect.width,rect.height};
    (void)xuiLabelSetText(view->heading,item->title);
    (void)xuiComboBoxSetSelected(view->side,item->side);
    (void)xuiComboBoxSetSelected(view->state,item->state);
    (void)xuiCheckBoxSetChecked(view->dockable,!item->locked);
    (void)xuiInputSetText(view->pane,item->pane ? item->pane : "");
    (void)xuiInputSetText(view->content,item->content ? item->content : "");
    for (int i=0; i<DOCK_NUMBER_COUNT; ++i) (void)xuiNumericInputSetValue(view->numbers[i],numbers[i]);
    view->shownRatio=displayedSize(view->numbers[DOCK_SPLIT_RATIO]);
    view->syncing=0;
    windowPreview(view);
    (void)xideDialogSetFocusRestore(view->window,focus);
    return xideDialogSetOpen(view->window,1)==XUI_OK ? UID_OK : UID_ERROR;
}

void xideFormDockWindowDestroy(xide_form_dock_window_view* view)
{
    if (!view) return;
    const xui_widget widgets[]={view->preview,view->heading,view->status,view->side,view->state,view->pane,view->content,
        view->dockable,view->numbers[0],view->numbers[1],view->numbers[2],view->numbers[3],view->numbers[4],view->cancel,view->apply};
    for (size_t i=0; i<sizeof(widgets)/sizeof(*widgets); ++i)
        if (widgets[i] && !xuiWidgetGetParent(widgets[i])) (void)xuiWidgetDestroy(widgets[i]);
    if (view->window) xideDialogDestroy(view->window);
    free(view);
}

struct xide_form_dock_view {
    xide_app* app;
    uid_document* model;
    uid_id node;
    uint64_t modelId, revision;
    int kind, syncing;
    double width, height;
    uid_dock_region regions[UID_DOCK_REGIONS];
    double defaultPercent[UID_DOCK_REGIONS];
    float displayedSize[UID_DOCK_REGIONS];
    xui_widget window, preview, status, cancel, apply;
    xui_widget labels[UID_DOCK_REGIONS], modes[UID_DOCK_REGIONS], size[UID_DOCK_REGIONS];
    xui_widget text[UID_DOCK_TEXT_COUNT];
    xui_widget_event_proc previewDown, previewUp;
    void *previewDownUser, *previewUpUser;
};

static void status(xide_form_dock_view* view, const char* text)
{
    (void)xuiLabelSetText(view->status,text);
    xgeRenderRequest();
}

static double axisLength(const xide_form_dock_view* view, int region)
{
    return region==UID_DOCK_TOP || region==UID_DOCK_BOTTOM ? view->height : view->width;
}

static uid_dock_region stagedRegion(const xide_form_dock_view* view, int region)
{
    return view->regions[region].mode==UID_DOCK_REGION_DEFAULT ?
        (uid_dock_region){UID_DOCK_REGION_PORTION,view->defaultPercent[region]/100} : view->regions[region];
}

static float previewPortion(const xide_form_dock_view* view, int region)
{
    uid_dock_region rule=stagedRegion(view,region);
    double portion=rule.mode==UID_DOCK_REGION_PIXEL ? rule.size/axisLength(view,region) : rule.size;
    return (float)fmin(1,portion);
}

static void refreshRegionStatus(xide_form_dock_view* view)
{
    for (int i=UID_DOCK_LEFT; i<UID_DOCK_REGIONS; ++i)
        if (xuiNumericInputGetError(view->size[i])) {
            status(view,regionSizeError);
            return;
        }
    status(view,"拖动预览中的分隔条，或在下方输入尺寸。");
}

static void updatePreview(xide_form_dock_view* view)
{
    if (view->syncing) return;
    for (int i=UID_DOCK_LEFT; i<UID_DOCK_REGIONS; ++i)
        (void)xuiDockPanelSetRegionSize(view->preview,i,XUI_DOCK_PANEL_SIZE_PORTION,previewPortion(view,i));
    refreshRegionStatus(view);
}

static float displayedSize(xui_widget size)
{
    const char* text=xuiInputGetText(xuiNumericInputGetInputWidget(size));
    return text ? strtof(text,NULL) : xuiNumericInputGetValue(size);
}

static void renderSize(xide_form_dock_view* view, int region)
{
    uid_dock_region rule=stagedRegion(view,region);
    int pixels=rule.mode==UID_DOCK_REGION_PIXEL;
    (void)xuiNumericInputSetRange(view->size[region],0,pixels ? 8192 : 100);
    (void)xuiNumericInputSetValue(view->size[region],(float)(pixels ? rule.size : rule.size*100));
    view->displayedSize[region]=displayedSize(view->size[region]);
}

static int beginPreviewDrag(xui_widget widget, const xui_event_t* event, void* user)
{
    xide_form_dock_view* view=user;
    xui_rect_t rect=xuiWidgetGetWorldRect(widget);
    xui_dock_hit_t hit={.iSize=sizeof(hit)};
    if ((event->iButton!=0 && event->iButton!=XUI_POINTER_BUTTON_LEFT) ||
        xuiDockPanelHitTest(widget,event->fX-rect.fX,event->fY-rect.fY,&hit)!=XUI_OK ||
        hit.iType!=XUI_DOCK_PANEL_HIT_SPLITTER || hit.iRegion<UID_DOCK_LEFT || hit.iRegion>=UID_DOCK_REGIONS)
        return XUI_EVENT_DISPATCH_STOP;
    return view->previewDown(widget,event,view->previewDownUser);
}

static int endPreviewDrag(xui_widget widget, const xui_event_t* event, void* user)
{
    xide_form_dock_view* view=user;
    int revision=xuiDockPanelGetLayoutChangeCount(widget);
    int result=view->previewUp(widget,event,view->previewUpUser);
    if (result<0 || view->syncing || xuiDockPanelGetLayoutChangeCount(widget)==revision) return result;

    view->syncing=1;
    for (int i=UID_DOCK_LEFT; i<UID_DOCK_REGIONS; ++i) {
        float portion;
        if (xuiDockPanelGetRegionSize(widget,i,NULL,&portion)!=XUI_OK || portion==previewPortion(view,i)) continue;
        uid_dock_region* rule=&view->regions[i];
        if (rule->mode==UID_DOCK_REGION_DEFAULT) view->defaultPercent[i]=(double)portion*100;
        else if (rule->mode==UID_DOCK_REGION_PIXEL) rule->size=fmin(8192,portion*axisLength(view,i));
        else rule->size=portion;
        renderSize(view,i);
    }
    view->syncing=0;
    updatePreview(view);
    return result;
}

static int ignorePreviewMenu(xui_widget widget, const xui_event_t* event, void* user)
{
    (void)widget;
    (void)event;
    (void)user;
    return XUI_EVENT_DISPATCH_STOP;
}

static void stageSize(xide_form_dock_view* view, int region, float value)
{
    /* Committing the formatted text can round an untouched imported value. */
    if (value==view->displayedSize[region]) return;
    uid_dock_region* rule=&view->regions[region];
    if (rule->mode==UID_DOCK_REGION_DEFAULT) {
        if (value!=(float)view->defaultPercent[region]) view->defaultPercent[region]=value;
    } else {
        double scale=rule->mode==UID_DOCK_REGION_PIXEL ? 1 : 100;
        if (value!=(float)(rule->size*scale)) rule->size=value/scale;
    }
    view->displayedSize[region]=displayedSize(view->size[region]);
}

static int commitSize(xide_form_dock_view* view, int region)
{
    xui_widget size=view->size[region];
    if (xuiNumericInputCommit(size)!=XUI_OK || xuiNumericInputGetError(size)) {
        status(view,regionSizeError);
        return 0;
    }
    stageSize(view,region,xuiNumericInputGetValue(size));
    return 1;
}

static void regionInputError(xui_widget widget, int error, void* user)
{
    (void)widget;
    (void)error;
    xide_form_dock_view* view=user;
    if (!view->syncing) refreshRegionStatus(view);
}

static void sizeChanged(xui_widget widget, float value, void* user)
{
    xide_form_dock_view* view=user;
    if (view->syncing) return;
    for (int i=UID_DOCK_LEFT; i<UID_DOCK_REGIONS; ++i)
        if (widget==view->size[i]) stageSize(view,i,value);
    updatePreview(view);
}

static void modeChanged(xui_widget widget, int index, int value, void* user)
{
    (void)value;
    xide_form_dock_view* view=user;
    if (view->syncing || index<0 || index>2) return;
    for (int i=UID_DOCK_LEFT; i<UID_DOCK_REGIONS; ++i) {
        if (widget!=view->modes[i]) continue;
        if (!commitSize(view,i)) {
            view->syncing=1;
            (void)xuiComboBoxSetSelected(widget,view->regions[i].mode+1);
            view->syncing=0;
            return;
        }
        int mode=index-1;
        uid_dock_region prior=stagedRegion(view,i);
        double portion=prior.mode==UID_DOCK_REGION_PIXEL ? prior.size/axisLength(view,i) : prior.size;
        double amount=mode==UID_DOCK_REGION_PIXEL ? fmin(8192,portion*axisLength(view,i)) : fmin(1,portion);
        view->regions[i]=(uid_dock_region){mode,mode==UID_DOCK_REGION_DEFAULT ? 0 : amount};
        view->syncing=1;
        renderSize(view,i);
        view->syncing=0;
        updatePreview(view);
        break;
    }
}

static void clicked(xui_widget widget, void* user)
{
    xide_form_dock_view* view=user;
    if (widget==view->cancel) { (void)xideDialogSetOpen(view->window,0); return; }
    if (!uidAcceptResult(view->model,view->modelId,view->revision)) {
        status(view,"窗体已更新，请重新打开属性表单。");
        return;
    }
    char* json=NULL;
    int result;
    if (view->kind==XIDE_DOCK_REGIONS) {
        uid_change changes[UID_DOCK_REGIONS];
        int count=0;
        for (int i=UID_DOCK_LEFT; i<UID_DOCK_REGIONS; ++i) {
            if (!commitSize(view,i)) return;
            const char* key=uidDockRegionSizeProperty(i);
            uid_value previous;
            if (uidGetProperty(view->model,view->node,key,&previous)!=UID_OK) {
                status(view,"无法读取区域的默认比例。");
                return;
            }
            if (previous.number!=view->defaultPercent[i])
                changes[count++]=(uid_change){view->node,key,uidNumber(view->defaultPercent[i])};
        }
        result=uidDockRegionsWrite(view->regions,&json);
        if (result==UID_OK) {
            changes[count++]=(uid_change){view->node,keys[view->kind],uidArray(json)};
            result=uidSetProperties(view->model,changes,count);
        }
    } else {
        uid_dock_text text={0};
        for (int i=0; i<UID_DOCK_TEXT_COUNT; ++i) {
            const char* input=xuiInputGetText(view->text[i]);
            if (!input || strlen(input)>UID_MAX_TEXT) {
                status(view,"文字过长，请缩短后重试。");
                return;
            }
            memcpy(text.items[i],input,strlen(input)+1);
        }
        result=uidDockTextWrite(&text,&json);
        if (result==UID_OK) result=uidSetProperty(view->model,view->node,keys[view->kind],uidArray(json));
    }
    uidFree(json);
    if (result==UID_OK) (void)xideDialogSetOpen(view->window,0);
    else status(view,"无法应用停靠面板设置。");
}

static int createRegionPreview(xide_form_dock_view* view)
{
    xui_dock_panel_desc_t desc={.iSize=sizeof(desc),.pFont=view->app->uiFont};
    int result=xuiDockPanelCreate(view->app->context,&view->preview,&desc);
    if (!result) result=xuiWidgetSetAccessibleName(view->preview,"区域尺寸预览");
    if (!result) result=xuiWidgetGetEventHandler(view->preview,XUI_EVENT_POINTER_DOWN,&view->previewDown,&view->previewDownUser);
    if (!result) result=xuiWidgetGetEventHandler(view->preview,XUI_EVENT_POINTER_UP,&view->previewUp,&view->previewUpUser);
    if (!result && (!view->previewDown || !view->previewUp)) result=XUI_ERROR_INVALID_STATE;
    if (!result) result=xuiWidgetSetEventHandler(view->preview,XUI_EVENT_POINTER_DOWN,beginPreviewDrag,view);
    if (!result) result=xuiWidgetSetEventHandler(view->preview,XUI_EVENT_POINTER_UP,endPreviewDrag,view);
    if (!result) result=xuiWidgetSetEventHandler(view->preview,XUI_EVENT_CONTEXT_MENU,ignorePreviewMenu,view);
    xui_dock_panel_metrics_t metrics;
    if (!result) result=xuiDockPanelGetMetrics(view->preview,&metrics);
    if (!result) {
        metrics.fMinPaneWidth=40;
        metrics.fMinPaneHeight=28;
        metrics.fCaptionHeight=20;
        metrics.fTabStripHeight=18;
        result=xuiDockPanelSetMetrics(view->preview,&metrics);
    }
    for (int i=0; !result && i<UID_DOCK_REGIONS; ++i) {
        int window;
        result=xuiDockPanelAddWindow(view->preview,regionNames[i],NULL,&window);
        if (!result) result=xuiDockPanelSetWindowFlags(view->preview,window,0,1);
        if (!result) result=xuiDockPanelDockWindow(view->preview,window,i,XUI_DOCK_PANEL_SIDE_FILL,0,NULL);
    }
    return result ? result : xideDialogFormBlock(view->window,view->preview,208,1);
}

static int buildRegionForm(xide_form_dock_view* view)
{
    int result=createRegionPreview(view);
    static const char* modes[]={"默认比例 (%)","自定义比例 (%)","固定像素"};
    for (int i=UID_DOCK_LEFT; !result && i<UID_DOCK_REGIONS; ++i) {
        xui_label_desc_t label={.iSize=sizeof(label),.pFont=view->app->uiFont,.sText=regionNames[i]};
        xui_combobox_desc_t combo={.iSize=sizeof(combo),.pFont=view->app->uiFont};
        xui_numeric_input_desc_t numeric={.iSize=sizeof(numeric),.pFont=view->app->uiFont};
        result=xuiLabelCreate(view->app->context,&view->labels[i],&label);
        if (!result) result=xuiComboBoxCreate(view->app->context,&view->modes[i],&combo);
        if (!result) result=xuiComboBoxSetItems(view->modes[i],modes,3);
        if (!result) result=xuiComboBoxSetSelect(view->modes[i],modeChanged,view);
        if (!result) result=xuiNumericInputCreate(view->app->context,&view->size[i],&numeric);
        if (!result) result=xuiNumericInputSetPrecision(view->size[i],2);
        if (!result) result=xuiNumericInputSetStep(view->size[i],1);
        if (!result) result=xuiNumericInputSetChange(view->size[i],sizeChanged,view);
        if (!result) result=xuiNumericInputSetErrorChange(view->size[i],regionInputError,view);
        if (!result) result=xuiWidgetSetAccessibleName(view->modes[i],regionNames[i]);
        if (!result) result=xuiWidgetSetAccessibleName(view->size[i],regionNames[i]);
        xui_widget row[]={view->labels[i],view->modes[i],view->size[i]};
        if (!result) result=xideDialogFormRow(view->window,row,3,34,1);
    }
    return result;
}

static int buildTextForm(xide_form_dock_view* view)
{
    const char* const* labels=view->kind==XIDE_DOCK_MENU_TITLES ? menuNames : tooltipNames;
    int result=XUI_OK;
    for (int i=0; !result && i<UID_DOCK_TEXT_COUNT; ++i) {
        xui_input_desc_t desc={.iSize=sizeof(desc),.pFont=view->app->uiFont,.sPlaceholder="使用默认文字"};
        result=xuiInputCreate(view->app->context,&view->text[i],&desc);
        if (!result) result=xuiWidgetSetAccessibleName(view->text[i],labels[i]);
        if (!result) result=xideDialogFormField(view->window,labels[i],view->text[i],NULL,NULL);
    }
    return result;
}

static int createForm(xide_form_dock_view* view)
{
    static const char* const titles[]={"DockPanel 区域尺寸","DockPanel 菜单名称","DockPanel 按钮提示"};
    int regions=view->kind==XIDE_DOCK_REGIONS;
    int result=xideDialogCreate(view->app,&view->window,titles[view->kind],regions ? 640 : 542,regions ? 492 : 348,18);
    if (!result) result=xideDialogFormBegin(view->window,regions ? 530 : 440,regions ? 427 : 283);
    xui_label_desc_t label={.iSize=sizeof(label),.pFont=view->app->uiFont,.sText=""};
    if (!result) result=xuiLabelCreate(view->app->context,&view->status,&label);
    if (!result) result=xideDialogFormBlock(view->window,view->status,26,0);
    if (!result) result=regions ? buildRegionForm(view) : buildTextForm(view);
    xui_button_desc_t button={.iSize=sizeof(button),.pFont=view->app->uiFont,.sText="取消"};
    if (!result) result=xuiButtonCreate(view->app->context,&view->cancel,&button);
    if (!result) result=xuiButtonSetClick(view->cancel,clicked,view);
    button.sText="应用";
    if (!result) result=xuiButtonCreate(view->app->context,&view->apply,&button);
    if (!result) result=xuiButtonSetClick(view->apply,clicked,view);
    xui_widget actions[]={view->cancel,view->apply};
    if (!result) result=xideDialogFormActions(view->window,actions,2);
    return result ? result : xideDialogFormEnd(view->window);
}

int xideFormDockSettingsOpen(xide_form_dock_view** owner, xide_app* app, uid_document* model, uid_id node,
                             int kind, xui_widget focus)
{
    if (kind<0 || kind>=XIDE_DOCK_FORM_COUNT) return UID_INVALID;
    xide_form_dock_view* view=*owner;
    if (!view) {
        view=calloc(1,sizeof(*view));
        if (!view) return UID_ERROR;
        view->app=app;
        view->kind=kind;
        if (createForm(view)!=XUI_OK) { xideFormDockSettingsDestroy(view); return UID_ERROR; }
        *owner=view;
    }
    if (xideFormDockSettingsIsOpen(view)) return UID_BUSY;
    view->model=model;
    view->node=node;
    view->modelId=uidDocumentId(model);
    view->revision=uidDocumentRevision(model);
    if (kind==XIDE_DOCK_REGIONS) {
        int result=uidDockRegionsGet(model,node,view->regions);
        if (result!=UID_OK) return result;
        uid_value value;
        view->width=uidGetProperty(model,node,"width",&value)==UID_OK ? fmax(1,value.number) : 420;
        view->height=uidGetProperty(model,node,"height",&value)==UID_OK ? fmax(1,value.number) : 260;
        for (int i=UID_DOCK_LEFT; i<UID_DOCK_REGIONS; ++i) {
            result=uidGetProperty(model,node,uidDockRegionSizeProperty(i),&value);
            if (result!=UID_OK) return result;
            view->defaultPercent[i]=value.number;
        }
        view->syncing=1;
        for (int i=UID_DOCK_LEFT; i<UID_DOCK_REGIONS; ++i) {
            (void)xuiComboBoxSetSelected(view->modes[i],view->regions[i].mode+1);
            renderSize(view,i);
        }
        view->syncing=0;
        updatePreview(view);
    } else {
        uid_dock_text text;
        int result=uidDockTextGet(model,node,keys[kind],&text);
        if (result!=UID_OK) return result;
        for (int i=0; i<UID_DOCK_TEXT_COUNT; ++i) (void)xuiInputSetText(view->text[i],text.items[i]);
        status(view,"留空时使用默认文字。");
    }
    (void)xideDialogSetFocusRestore(view->window,focus);
    return xideDialogSetOpen(view->window,1)==XUI_OK ? UID_OK : UID_ERROR;
}

int xideFormDockSettingsIsOpen(const xide_form_dock_view* view)
{
    return view && xideDialogIsOpen(view->window);
}

void xideFormDockSettingsDestroy(xide_form_dock_view* view)
{
    if (!view) return;
    xui_widget loose[]={view->preview,view->status,view->cancel,view->apply};
    for (size_t i=0; i<sizeof(loose)/sizeof(*loose); ++i)
        if (loose[i] && !xuiWidgetGetParent(loose[i])) xuiWidgetDestroy(loose[i]);
    for (int i=0; i<UID_DOCK_REGIONS; ++i) {
        xui_widget row[]={view->labels[i],view->modes[i],view->size[i]};
        for (size_t j=0; j<sizeof(row)/sizeof(*row); ++j)
            if (row[j] && !xuiWidgetGetParent(row[j])) xuiWidgetDestroy(row[j]);
    }
    for (int i=0; i<UID_DOCK_TEXT_COUNT; ++i)
        if (view->text[i] && !xuiWidgetGetParent(view->text[i])) xuiWidgetDestroy(view->text[i]);
    if (view->window) xideDialogDestroy(view->window);
    free(view);
}
