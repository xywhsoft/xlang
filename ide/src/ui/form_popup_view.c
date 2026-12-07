#include "ui/form_popup_view.h"
#include "ui/dialog.h"
#include "designer/uid/uid_popup.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { TEXT, X, Y, WIDTH, HEIGHT, FIELDS };
enum { ADD, REMOVE, UP, DOWN, CLOSE, APPLY, ACTIONS };

struct xide_form_popup_view {
    xide_app *app;
    uid_document *model;
    uid_id node;
    uint64_t model_id, revision;
    uid_popup_labels labels;
    char *initialLabels;
    xui_widget window, stage, popup, list, align, color, status, note, inputs[FIELDS], actions[ACTIONS];
    int selected, syncing, dragging, revealList, revealLabel;
    float scale, pointer_x, pointer_y;
    double label_x, label_y;
};

static const char *const fields[]={"标签文字","水平位置","垂直位置","标签宽度","标签高度"};

static void message(xide_form_popup_view *view, const char *text)
{
    (void)xuiLabelSetText(view->status,text);
    xgeRenderRequest();
}

static uid_popup_label *selection(xide_form_popup_view *view)
{
    return view->selected>=0 && view->selected<view->labels.count ? &view->labels.items[view->selected] : NULL;
}

static int readNumber(xui_widget input, double minimum, double *out)
{
    const char *text=xuiInputGetText(input);
    char shown[48];
    snprintf(shown,sizeof(shown),"%.12g",*out);
    if (!strcmp(text,shown)) return 1;
    char *end;
    double number=strtod(text,&end);
    if (end==text || *end || !isfinite(number) || number<minimum || number>8192) return 0;
    *out=number;
    return 1;
}

static int collect(xide_form_popup_view *view)
{
    uid_popup_label *label=selection(view);
    if (!label) return 1;
    uid_popup_label edit=*label;
    if (!readNumber(view->inputs[X],-8192,&edit.x) || !readNumber(view->inputs[Y],-8192,&edit.y) ||
        !readNumber(view->inputs[WIDTH],1,&edit.width) || !readNumber(view->inputs[HEIGHT],1,&edit.height)) {
        message(view,"请输入有效的标签坐标，宽度和高度至少为 1。");
        return 0;
    }
    const char *text=xuiInputGetText(view->inputs[TEXT]);
    if (strlen(text)>UID_MAX_TEXT || !(edit.text=_strdup(text))) {
        message(view,"无法暂存标签文字。");
        return 0;
    }
    edit.align=xuiComboBoxGetSelected(view->align);
    edit.color=xuiColorPickerGetColor(view->color);
    free(label->text);
    *label=edit;
    return 1;
}

static double numberValue(xide_form_popup_view *view, const char *key, double fallback)
{
    uid_value value;
    return uidGetProperty(view->model,view->node,key,&value)==UID_OK ? value.number : fallback;
}

static int render(xide_form_popup_view *view)
{
    const char *names[UID_POPUP_LABEL_LIMIT];
    for (int i=0;i<view->labels.count;++i) {
        const char *text=view->labels.items[i].text;
        names[i]=text && *text ? text : "（空标签）";
    }
    view->syncing=1;
    int result=xuiListViewSetItems(view->list,names,view->labels.count);
    if (!result) result=xuiListViewSetSelected(view->list,view->selected);
    view->syncing=0;
    if (result) return result;
    view->revealList=view->selected+1;
    xui_widget content=xuiPopupGetContentWidget(view->popup);
    for (xui_widget child=xuiWidgetGetFirstChild(content);!result && child;) {
        xui_widget next=xuiWidgetGetNextSibling(child);
        result=xuiWidgetDestroyChecked(child);
        child=next;
    }
    if (!result) result=uidPopupPopulate(view->popup,view->app->uiFont,&view->labels,view->scale);
    xgeRenderRequest();
    return result;
}

static void syncFields(xide_form_popup_view *view)
{
    const uid_popup_label *label=selection(view);
    view->syncing=1;
    for (int i=0;i<FIELDS;++i) (void)xuiWidgetSetEnabled(view->inputs[i],label!=NULL);
    (void)xuiWidgetSetEnabled(view->align,label!=NULL);
    (void)xuiWidgetSetEnabled(view->color,label!=NULL);
    (void)xuiWidgetSetEnabled(view->actions[REMOVE],label!=NULL);
    (void)xuiWidgetSetEnabled(view->actions[UP],label && view->selected>0);
    (void)xuiWidgetSetEnabled(view->actions[DOWN],label && view->selected+1<view->labels.count);
    (void)xuiWidgetSetEnabled(view->actions[ADD],view->labels.count<UID_POPUP_LABEL_LIMIT);
    if (label) {
        const double geometry[]={label->x,label->y,label->width,label->height};
        (void)xuiInputSetText(view->inputs[TEXT],label->text ? label->text : "");
        for (int i=X;i<FIELDS;++i) {
            char text[48];
            snprintf(text,sizeof(text),"%.12g",geometry[i-X]);
            (void)xuiInputSetText(view->inputs[i],text);
        }
        (void)xuiComboBoxSetSelected(view->align,label->align);
        (void)xuiColorPickerSetColor(view->color,label->color);
    }
    view->syncing=0;
}

static void update(xide_form_popup_view *view)
{
    syncFields(view);
    message(view,render(view)==XUI_OK ? "" : "无法刷新内容标签。");
}

static void selectItem(xui_widget widget, int index, void *user)
{
    xide_form_popup_view *view=user;
    if (view->syncing || index==view->selected || index<0 || index>=view->labels.count) return;
    if (collect(view)) {
        view->selected=index;
        view->revealLabel=1;
        update(view);
    } else {
        view->syncing=1;
        (void)xuiListViewSetSelected(widget,view->selected);
        view->syncing=0;
    }
}

static void edit(xide_form_popup_view *view)
{
    if (!view->syncing && collect(view))
        message(view,render(view)==XUI_OK ? "" : "无法刷新内容标签。");
}

static void inputChanged(xui_widget widget, const char *text, void *user) { (void)widget; (void)text; edit(user); }
static void colorChanged(xui_widget widget, uint32_t color, void *user) { (void)widget; (void)color; edit(user); }
static void alignChanged(xui_widget widget, int item, int value, void *user) {
    (void)widget;
    (void)item;
    (void)value;
    edit(user);
}

static int contains(xui_rect_t rect, float x, float y)
{
    return x>=rect.fX && y>=rect.fY && x<rect.fX+rect.fW && y<rect.fY+rect.fH;
}

static int movePreviewLabel(xui_widget widget, const xui_event_t *event, void *user)
{
    xide_form_popup_view *view=user;
    if (event->iType==XUI_EVENT_POINTER_CAPTURE_LOST) {
        view->dragging=0;
        return XUI_OK;
    }
    if (event->iPhase==XUI_EVENT_PHASE_BUBBLE) return XUI_OK;
    if (event->iType==XUI_EVENT_POINTER_DOWN && event->iButton==XUI_POINTER_BUTTON_LEFT) {
        xui_rect_t clip=xuiWidgetGetWorldRect(view->stage);
        if (!contains(clip,event->fX,event->fY)) return XUI_OK;
        int hit=uidPopupLabelAt(view->popup,event->fX,event->fY,NULL);
        if (hit<0 || hit>=view->labels.count || !collect(view)) return XUI_OK;
        view->selected=hit;
        view->pointer_x=event->fX;
        view->pointer_y=event->fY;
        view->label_x=selection(view)->x;
        view->label_y=selection(view)->y;
        view->dragging=xuiSetPointerCapture(view->app->context,widget)==XUI_OK;
        update(view);
        return XUI_EVENT_DISPATCH_STOP;
    }
    if (!view->dragging) return XUI_OK;
    if (event->iType==XUI_EVENT_POINTER_MOVE) {
        uid_popup_label *label=selection(view);
        label->x=fmax(-8192,fmin(8192,view->label_x+(event->fX-view->pointer_x)/view->scale));
        label->y=fmax(-8192,fmin(8192,view->label_y+(event->fY-view->pointer_y)/view->scale));
        update(view);
    }
    if (event->iType==XUI_EVENT_POINTER_UP) {
        view->dragging=0;
        (void)xuiReleasePointerCapture(view->app->context,widget);
    }
    return XUI_EVENT_DISPATCH_STOP;
}

static void action(xui_widget widget, void *user)
{
    xide_form_popup_view *view=user;
    if (widget==view->actions[CLOSE]) { (void)xideDialogSetOpen(view->window,0); return; }
    int index=view->selected;
    if (widget==view->actions[REMOVE] && selection(view)) {
        free(view->labels.items[index].text);
        memmove(view->labels.items+index,view->labels.items+index+1,
                (size_t)(--view->labels.count-index)*sizeof(view->labels.items[0]));
        if (index>=view->labels.count) view->selected=view->labels.count-1;
        update(view);
        return;
    }
    if (!collect(view)) return;
    if (widget==view->actions[APPLY]) {
        if (!uidAcceptResult(view->model,view->model_id,view->revision)) {
            message(view,"窗体已更新，请重新打开内容标签。");
            return;
        }
        char *json=NULL;
        int result=uidPopupLabelsWrite(&view->labels,&json);
        if (!result && strcmp(json,view->initialLabels))
            result=uidSetProperty(view->model,view->node,"data.content",uidArray(json));
        uidFree(json);
        if (!result) (void)xideDialogSetOpen(view->window,0);
        else message(view,"无法应用内容标签。");
        return;
    }
    if (widget==view->actions[ADD] && view->labels.count<UID_POPUP_LABEL_LIMIT) {
        char *text=_strdup("新标签");
        if (!text) { message(view,"无法添加标签。"); return; }
        double y=index>=0 ? fmin(8192,view->labels.items[index].y+view->labels.items[index].height+8) : 10;
        view->selected=view->labels.count++;
        view->labels.items[view->selected]=(uid_popup_label){.text=text,.x=12,.y=y,.width=156,.height=24,
            .color=UID_POPUP_DEFAULT_COLOR};
    } else if (selection(view)) {
        int next=index+(widget==view->actions[UP] ? -1 : 1);
        if (next<0 || next>=view->labels.count) return;
        uid_popup_label before=view->labels.items[index];
        view->labels.items[index]=view->labels.items[next];
        view->labels.items[next]=before;
        view->selected=next;
    }
    update(view);
}

#define TRY(call) do { int result_=(call); if (result_!=XUI_OK) return result_; } while (0)
static int build(xide_form_popup_view *view)
{
    xui_context context=view->app->context;
    xui_font font=view->app->uiFont;
    TRY(xideDialogCreate(view->app,&view->window,"Popup 内容标签",720,730,14));
    TRY(xideDialogFormBegin(view->window,500,490));
    xui_label_desc_t label={.iSize=sizeof(label),.pFont=font,.sText=""};
    TRY(xuiLabelCreate(context,&view->note,&label));
    TRY(xideDialogFormBlock(view->window,view->note,22,0));
    TRY(xuiWidgetCreate(context,&view->stage));
    TRY(xuiWidgetSetLayoutType(view->stage,XUI_LAYOUT_MANUAL));
    TRY(xuiWidgetSetOverflow(view->stage,XUI_OVERFLOW_CLIP));
    TRY(xuiWidgetSetAccessibleName(view->stage,"内容标签预览"));
    TRY(xuiPopupCreate(context,&view->popup,NULL));
    TRY(xuiWidgetSetLayer(view->popup,XUI_LAYER_NORMAL,0));
    TRY(xuiWidgetAddChild(view->stage,view->popup));
    const int events[]={XUI_EVENT_POINTER_DOWN,XUI_EVENT_POINTER_MOVE,XUI_EVENT_POINTER_UP,XUI_EVENT_POINTER_CAPTURE_LOST};
    for (int i=0;i<4;++i) TRY(xuiWidgetSetEventHandler(view->stage,events[i],movePreviewLabel,view));
    TRY(xideDialogFormBlock(view->window,view->stage,168,1));
    xui_list_view_desc_t list={.iSize=sizeof(list),.pFont=font,.fItemHeight=26};
    TRY(xuiListViewCreate(context,&view->list,&list));
    TRY(xuiWidgetSetAccessibleName(view->list,"内容标签列表"));
    TRY(xuiListViewSetSelect(view->list,selectItem,view));
    TRY(xideDialogFormBlock(view->window,view->list,86,1));
    const char *actions[]={"添加标签","删除标签","上移","下移","取消","应用"};
    for (int i=0;i<ACTIONS;++i) {
        xui_button_desc_t button={.iSize=sizeof(button),.pFont=font,.sText=actions[i]};
        TRY(xuiButtonCreate(context,&view->actions[i],&button));
        TRY(xuiButtonSetClick(view->actions[i],action,view));
    }
    TRY(xideDialogFormRow(view->window,view->actions,4,30,0));
    for (int i=0;i<FIELDS;++i) {
        xui_input_desc_t input={.iSize=sizeof(input),.pFont=font};
        TRY(xuiInputCreate(context,&view->inputs[i],&input));
        TRY(xuiWidgetSetAccessibleName(view->inputs[i],fields[i]));
        TRY(xuiInputSetChange(view->inputs[i],inputChanged,view));
        TRY(xideDialogFormField(view->window,fields[i],view->inputs[i],NULL,NULL));
    }
    xui_combobox_desc_t combo={.iSize=sizeof(combo),.pFont=font};
    const char *options[]={"左对齐","居中","右对齐"};
    TRY(xuiComboBoxCreate(context,&view->align,&combo));
    TRY(xuiComboBoxSetItems(view->align,options,3));
    TRY(xuiWidgetSetAccessibleName(view->align,"标签对齐"));
    TRY(xuiComboBoxSetSelect(view->align,alignChanged,view));
    TRY(xideDialogFormField(view->window,"标签对齐",view->align,NULL,NULL));
    xui_color_picker_desc_t picker={.iSize=sizeof(picker),.pFont=font,.bAlphaEnabled=1};
    TRY(xuiColorPickerCreate(context,&view->color,&picker));
    TRY(xuiWidgetSetAccessibleName(view->color,"标签颜色"));
    TRY(xuiColorPickerSetChange(view->color,colorChanged,view));
    TRY(xideDialogFormField(view->window,"标签颜色",view->color,NULL,NULL));
    TRY(xuiLabelCreate(context,&view->status,&label));
    TRY(xideDialogFormBlock(view->window,view->status,22,0));
    TRY(xideDialogFormActions(view->window,view->actions+CLOSE,2));
    return xideDialogFormEnd(view->window);
}
#undef TRY

int xideFormPopupViewOpen(xide_form_popup_view **owner, xide_app *app, uid_document *model, uid_id node, xui_widget focus,int index)
{
    xide_form_popup_view *view=*owner;
    if (!view) {
        view=calloc(1,sizeof(*view));
        if (!view) return UID_ERROR;
        view->app=app;
        if (build(view)!=XUI_OK) { xideFormPopupViewDestroy(view); return UID_ERROR; }
        *owner=view;
    }
    if (xideFormPopupViewIsOpen(view)) return UID_BUSY;
    uid_value value;
    if (uidGetProperty(model,node,"data.content",&value)!=UID_OK) return UID_INVALID;
    uidPopupLabelsClear(&view->labels);
    int result=uidPopupLabelsRead(value.text,&view->labels);
    uidFree(view->initialLabels);
    view->initialLabels=NULL;
    if (!result) result=uidPopupLabelsWrite(&view->labels,&view->initialLabels);
    if (result) return result;
    view->model=model;
    view->node=node;
    view->model_id=uidDocumentId(model);
    view->revision=uidDocumentRevision(model);
    view->selected=index>=0 && index<view->labels.count ? index : view->labels.count ? 0 : -1;
    view->revealLabel=view->selected>=0;
    view->dragging=0;
    double maxWidth=numberValue(view,"metrics.maxWidth",0), maxHeight=numberValue(view,"metrics.maxHeight",0);
    double inset=2*(numberValue(view,"metrics.padding",5)+numberValue(view,"metrics.borderWidth",1));
    double width=numberValue(view,"metrics.contentWidth",260)+inset;
    double height=numberValue(view,"metrics.contentHeight",180)+inset;
    if (maxWidth>0) width=fmin(width,maxWidth);
    if (maxHeight>0) height=fmin(height,maxHeight);
    view->scale=(float)fmin(1,fmin(445/width,152/height));
    result=uidPopupConfigure(view->popup,model,node,view->scale,1);
    if (!result) result=uidPopupPreviewLayout(view->popup,(xui_rect_t){6,6,
        numberValue(view,"width",260)*view->scale,numberValue(view,"height",180)*view->scale});
    if (!result) result=xuiWidgetSetVisible(view->popup,1);
    if (result) return result;
    (void)xuiLabelSetText(view->note,uidPopupHasChildren(model,node) ?
        "移除子控件后，弹出容器会显示这里的标签。" : "可在预览中拖动标签。");
    update(view);
    (void)xideDialogSetFocusRestore(view->window,focus);
    return xideDialogSetOpen(view->window,1)==XUI_OK ? UID_OK : UID_ERROR;
}

int xideFormPopupViewIsOpen(const xide_form_popup_view *view)
{
    return view && xideDialogIsOpen(view->window);
}

static float revealOffset(float position,float size,float origin,float extent)
{
    if (position<origin || size>extent) return position-origin;
    return fmaxf(0,position+size-origin-extent);
}

void xideFormPopupViewAfterLayout(xide_form_popup_view *view)
{
    if (!xideFormPopupViewIsOpen(view)) return;
    if (view->revealList) (void)xuiListViewEnsureVisible(view->list,view->revealList-1);
    view->revealList=0;
    if (!view->revealLabel || view->dragging) return;
    view->revealLabel=0;
    xui_widget label=xuiWidgetGetFirstChild(xuiPopupGetContentWidget(view->popup));
    for (int i=0;label && i<view->selected;++i) label=xuiWidgetGetNextSibling(label);
    if (!label) return;
    xui_rect_t bounds=xuiWidgetGetWorldRect(label);
    xui_rect_t port=xuiWidgetGetWorldRect(xuiPopupGetViewportWidget(view->popup));
    float x,y;
    if (xuiPopupGetScroll(view->popup,&x,&y)!=XUI_OK) return;
    float dx=revealOffset(bounds.fX,bounds.fW,port.fX,port.fW);
    float dy=revealOffset(bounds.fY,bounds.fH,port.fY,port.fH);
    if (dx || dy) (void)xuiPopupSetScroll(view->popup,x+dx,y+dy);
}

static void destroyUnattached(const xui_widget *widgets, size_t count)
{
    for (size_t i=0;i<count;++i)
        if (widgets[i] && !xuiWidgetGetParent(widgets[i])) (void)xuiWidgetDestroy(widgets[i]);
}

void xideFormPopupViewDestroy(xide_form_popup_view *view)
{
    if (!view) return;
    const xui_widget widgets[]={view->popup,view->stage,view->list,view->align,view->color,view->status,view->note};
    destroyUnattached(widgets,sizeof(widgets)/sizeof(*widgets));
    destroyUnattached(view->inputs,FIELDS);
    destroyUnattached(view->actions,ACTIONS);
    if (view->window) xideDialogDestroy(view->window);
    uidPopupLabelsClear(&view->labels);
    uidFree(view->initialLabels);
    free(view);
}
