#include "ui/form_canvas_view.h"
#include "ui/dialog.h"
#include "ui/file_dialog.h"
#include "designer/uid/uid_canvas.h"
#include "platform/path.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { ADD, DELETE, UP, DOWN, POSITION, BROWSE, CANCEL, APPLY, BUTTON_COUNT };
enum { CUSTOM_COLOR, FLIP_X, FLIP_Y, SCREEN_SPACE, CLIP, UNDERLINE, RTL, CHECK_COUNT };

struct xide_form_canvas_view {
    xide_app *app;
    uid_document *model;
    uid_id node;
    uint64_t modelId, revision;
    uid_canvas_commands commands;
    char *initialCommands;
    int selected, syncing, positioning;
    char *directory;
    xui_file_dialog picker;
    xui_widget window, preview, list, kind, color, source, text, horizontal, vertical, status;
    xui_widget fields[UID_CANVAS_COORD_COUNT], buttons[BUTTON_COUNT], checks[CHECK_COUNT];
};

static const struct { const char *label; double min, max; } coordinates[]={
#define FIELD(ID,KEY,LABEL,MIN,MAX) {LABEL,MIN,MAX},
    UID_CANVAS_COORDINATES(FIELD)
#undef FIELD
};
static const uint32_t flagBits[]={0,XUI_SURFACE_DRAW_FLIP_X,XUI_SURFACE_DRAW_FLIP_Y,XUI_SURFACE_DRAW_SCREEN_SPACE,
    XUI_TEXT_CLIP,XUI_TEXT_UNDERLINE,XUI_TEXT_RTL};

static void message(xide_form_canvas_view *view, const char *text)
{
    (void)xuiLabelSetText(view->status,text);
    xgeRenderRequest();
}

static uid_canvas_command *selection(xide_form_canvas_view *view)
{
    return view->selected>=0 && view->selected<view->commands.count ? &view->commands.items[view->selected] : NULL;
}

static char *resolveAsset(const char *source, void *user)
{
    xide_form_canvas_view *view=user;
    return xidePathResolve(view->directory,source);
}

static void replay(xide_form_canvas_view *view)
{
    int result=uidCanvasReplay(view->preview,view->model,view->node,&view->commands,1,view->app->uiFont,resolveAsset,view);
    message(view,result==XUI_OK ? (view->positioning ? "在预览中单击以放置所选对象。" :
        view->commands.count ? "单击预览中的对象以选中对应命令。" : "") : "当前画布无法预览。");
}

static int setText(char **owner, const char *value)
{
    if (!value || strlen(value)>UID_MAX_TEXT) return 0;
    if (!strcmp(*owner ? *owner : "",value)) return 1;
    char *copy=*value ? _strdup(value) : NULL;
    if (*value && !copy) return 0;
    free(*owner);
    *owner=copy;
    return 1;
}

static int collect(xide_form_canvas_view *view)
{
    uid_canvas_command *command=selection(view);
    if (!command) return 1;
    uid_canvas_command edited=*command;
    unsigned fields=uidCanvasKindInfo(command->kind)->coordinates;
    for (int i=0;i<UID_CANVAS_COORD_COUNT;++i) {
        if (!(fields&(1u<<i))) continue;
        const char *text=xuiInputGetText(view->fields[i]);
        if (i==UID_CANVAS_WIDTH) edited.has_width=text && *text;
        if (!text || !*text) {
            edited.coordinate[i]=i==UID_CANVAS_SIZE ? 1 : 0;
            continue;
        }
        char *end;
        double value=strtod(text,&end);
        if (end==text || *end || !isfinite(value) || value<coordinates[i].min || value>coordinates[i].max) {
            message(view,"请检查所选命令的坐标和尺寸。");
            return 0;
        }
        edited.coordinate[i]=value;
    }
    edited.has_color=xuiCheckBoxGetChecked(view->checks[CUSTOM_COLOR]);
    edited.color=xuiColorPickerGetColor(view->color);
    uint32_t flags=uidCanvasCommandFlags(command);
    int first=command->kind==UID_CANVAS_IMAGE ? FLIP_X : CLIP;
    int last=command->kind==UID_CANVAS_IMAGE ? SCREEN_SPACE : RTL;
    if (command->kind==UID_CANVAS_IMAGE || command->kind==UID_CANVAS_TEXT) {
        for (int i=first;i<=last;++i) {
            flags&=~flagBits[i];
            if (xuiCheckBoxGetChecked(view->checks[i])) flags|=flagBits[i];
        }
        if (command->kind==UID_CANVAS_TEXT) {
            flags&=~0x33u;
            flags|=(uint32_t)xuiComboBoxGetSelected(view->horizontal);
            flags|=(uint32_t)xuiComboBoxGetSelected(view->vertical)<<4;
        }
        edited.has_flags=command->has_flags || flags!=uidCanvasCommandFlags(command);
        edited.flags=flags;
    }
    if ((command->kind==UID_CANVAS_IMAGE && !setText(&edited.source,xuiInputGetText(view->source))) ||
        (command->kind==UID_CANVAS_TEXT && !setText(&edited.text,xuiTextEditGetText(view->text)))) {
        message(view,"输入内容过长或无法暂存。");
        return 0;
    }
    *command=edited;
    return 1;
}

static void syncFields(xide_form_canvas_view *view)
{
    uid_canvas_command *command=selection(view);
    unsigned fields=command ? uidCanvasKindInfo(command->kind)->coordinates : 0;
    int image=command && command->kind==UID_CANVAS_IMAGE;
    int text=command && command->kind==UID_CANVAS_TEXT;
    view->syncing=1;
    for (int i=0;i<UID_CANVAS_COORD_COUNT;++i) {
        int visible=(fields&(1u<<i))!=0;
        (void)xuiWidgetSetVisible(view->fields[i],visible);
        if (!visible) continue;
        char value[32]="";
        if (i!=UID_CANVAS_WIDTH || command->has_width)
            snprintf(value,sizeof(value),"%.17g",command->coordinate[i]);
        (void)xuiInputSetText(view->fields[i],value);
    }
    (void)xuiWidgetSetVisible(view->source,image);
    (void)xuiWidgetSetVisible(view->buttons[BROWSE],image);
    (void)xuiWidgetSetVisible(view->text,text);
    (void)xuiWidgetSetVisible(view->horizontal,text);
    (void)xuiWidgetSetVisible(view->vertical,text);
    (void)xuiWidgetSetVisible(view->color,command!=NULL);
    (void)xuiWidgetSetVisible(view->checks[CUSTOM_COLOR],command!=NULL);
    (void)xuiWidgetSetEnabled(view->color,command && command->has_color);
    (void)xuiCheckBoxSetChecked(view->checks[CUSTOM_COLOR],command && command->has_color);
    if (command) (void)xuiColorPickerSetColor(view->color,uidCanvasCommandColor(view->model,view->node,command));
    if (image) (void)xuiInputSetText(view->source,command->source ? command->source : "");
    if (text) (void)xuiTextEditSetText(view->text,command->text ? command->text : "");
    uint32_t flags=command ? uidCanvasCommandFlags(command) : 0;
    for (int i=FLIP_X;i<CHECK_COUNT;++i) {
        (void)xuiWidgetSetVisible(view->checks[i],i<=SCREEN_SPACE ? image : text);
        (void)xuiCheckBoxSetChecked(view->checks[i],(flags&flagBits[i])!=0);
    }
    (void)xuiComboBoxSetSelected(view->horizontal,(flags&3)<=2 ? (int)(flags&3) : 0);
    (void)xuiComboBoxSetSelected(view->vertical,((flags>>4)&3)<=2 ? (int)((flags>>4)&3) : 0);
    (void)xuiWidgetSetEnabled(view->buttons[ADD],view->commands.count<UID_CANVAS_MAX_COMMANDS);
    (void)xuiWidgetSetEnabled(view->buttons[DELETE],command!=NULL);
    (void)xuiWidgetSetEnabled(view->buttons[UP],view->selected>0);
    (void)xuiWidgetSetEnabled(view->buttons[DOWN],command && view->selected+1<view->commands.count);
    (void)xuiWidgetSetEnabled(view->buttons[POSITION],(fields&(1u<<UID_CANVAS_X))!=0);
    view->syncing=0;
    xideDialogLayoutAll(view->app);
}

static void replaceList(xide_form_canvas_view *view, int selected)
{
    char rows[UID_CANVAS_MAX_COMMANDS][64];
    const char *labels[UID_CANVAS_MAX_COMMANDS];
    for (int i=0;i<view->commands.count;++i) {
        snprintf(rows[i],sizeof(rows[i]),"%d. %s",i+1,uidCanvasKindInfo(view->commands.items[i].kind)->label);
        labels[i]=rows[i];
    }
    view->selected=selected;
    view->positioning=0;
    view->syncing=1;
    (void)xuiListViewSetItems(view->list,labels,view->commands.count);
    (void)xuiListViewSetSelected(view->list,selected);
    view->syncing=0;
    syncFields(view);
    replay(view);
}

static void selectCommand(xui_widget widget, int index, void *user)
{
    (void)widget;
    xide_form_canvas_view *view=user;
    if (view->syncing || index<0 || index>=view->commands.count || index==view->selected) return;
    if (!collect(view)) {
        view->syncing=1;
        (void)xuiListViewSetSelected(view->list,view->selected);
        view->syncing=0;
        return;
    }
    view->selected=index;
    view->syncing=1;
    (void)xuiListViewSetSelected(view->list,index);
    view->syncing=0;
    view->positioning=0;
    syncFields(view);
    replay(view);
}

static void editValue(xui_widget widget, const char *text, void *user)
{
    (void)widget;
    (void)text;
    xide_form_canvas_view *view=user;
    if (!view->syncing && collect(view)) replay(view);
}

static void editColor(xui_widget widget, uint32_t color, void *user)
{
    (void)color;
    editValue(widget,NULL,user);
}

static void editChoice(xui_widget widget, int index, int value, void *user)
{
    (void)index;
    (void)value;
    editValue(widget,NULL,user);
}

static void editCheck(xui_widget widget, int checked, void *user)
{
    xide_form_canvas_view *view=user;
    if (widget==view->checks[CUSTOM_COLOR]) (void)xuiWidgetSetEnabled(view->color,checked);
    editValue(widget,NULL,user);
}

static int previewClicked(xui_widget widget, const xui_event_t *event, void *user)
{
    (void)widget;
    xide_form_canvas_view *view=user;
    if (event->iPhase!=XUI_EVENT_PHASE_TARGET || event->iButton!=XUI_POINTER_BUTTON_LEFT)
        return XUI_OK;
    xui_vec2_t point;
    if (!uidCanvasViewportPoint(view->preview,event->fX,event->fY,1,&point)) return XUI_OK;
    if (!view->positioning) {
        int index=uidCanvasHitCommand(view->preview,view->model,view->node,&view->commands,point,1,resolveAsset,view);
        if (index<0) return XUI_OK;
        selectCommand(view->list,index,view);
        if (view->selected==index) (void)xuiListViewEnsureVisible(view->list,index);
        return XUI_EVENT_DISPATCH_STOP;
    }
    uid_canvas_command *command=selection(view);
    if (!command || !collect(view)) return XUI_EVENT_DISPATCH_STOP;
    uidCanvasCommandTranslate(command,point.fX-command->coordinate[UID_CANVAS_X],
        point.fY-command->coordinate[UID_CANVAS_Y]);
    view->positioning=0;
    syncFields(view);
    replay(view);
    return XUI_EVENT_DISPATCH_STOP;
}

static void picked(xide_app *app, const char *path, void *user)
{
    (void)app;
    xide_form_canvas_view *view=user;
    view->picker=NULL;
    if (!path || !xideFormCanvasViewIsOpen(view)) return;
    char *relative=xidePathRelative(view->directory,path);
    (void)xuiInputSetText(view->source,relative ? relative : path);
    free(relative);
    editValue(view->source,NULL,view);
}

static void action(xui_widget widget, void *user)
{
    xide_form_canvas_view *view=user;
    if (widget==view->buttons[CANCEL]) { (void)xideDialogSetOpen(view->window,0); return; }
    int index=view->selected;
    if (widget==view->buttons[DELETE] && selection(view)) {
        uidCanvasCommandClear(&view->commands.items[index]);
        memmove(view->commands.items+index,view->commands.items+index+1,
            (size_t)(--view->commands.count-index)*sizeof(view->commands.items[0]));
        replaceList(view,index<view->commands.count ? index : view->commands.count-1);
        return;
    }
    if (!collect(view)) return;
    if (widget==view->buttons[ADD] && view->commands.count<UID_CANVAS_MAX_COMMANDS) {
        int kind=xuiComboBoxGetSelected(view->kind);
        if (!uidCanvasKindInfo(kind)) return;
        index=view->commands.count++;
        uid_canvas_command *command=&view->commands.items[index];
        uidCanvasCommandInit(command,kind);
        command->coordinate[UID_CANVAS_X]=20; command->coordinate[UID_CANVAS_Y]=20;
        command->coordinate[UID_CANVAS_W]=100; command->coordinate[UID_CANVAS_H]=48;
        command->coordinate[UID_CANVAS_X2]=100; command->coordinate[UID_CANVAS_Y2]=60;
        command->coordinate[UID_CANVAS_X3]=30; command->coordinate[UID_CANVAS_Y3]=90;
        command->coordinate[UID_CANVAS_RADIUS]=24; command->coordinate[UID_CANVAS_SIZE]=5;
        replaceList(view,index);
    } else if ((widget==view->buttons[UP] || widget==view->buttons[DOWN]) && selection(view)) {
        int next=index+(widget==view->buttons[UP] ? -1 : 1);
        if (next<0 || next>=view->commands.count) return;
        uid_canvas_command moved=view->commands.items[index];
        view->commands.items[index]=view->commands.items[next];
        view->commands.items[next]=moved;
        replaceList(view,next);
    } else if (widget==view->buttons[POSITION]) {
        view->positioning=!view->positioning;
        replay(view);
    } else if (widget==view->buttons[BROWSE]) {
        if (xideFileDialogChoose(view->app,view->window,XUI_FILE_DIALOG_MODE_OPEN_FILE,"选择图片",
                "图片|*.png;*.jpg;*.jpeg;*.bmp;*.webp;*.ico|所有文件|*.*",view->directory,NULL,picked,view))
            view->picker=xideFileDialogCurrent(view->app);
    } else if (widget==view->buttons[APPLY]) {
        if (!uidAcceptResult(view->model,view->modelId,view->revision)) {
            message(view,"窗体已更新，请重新打开绘制命令。");
            return;
        }
        char *json=NULL;
        int result=uidCanvasCommandsWrite(&view->commands,&json);
        if (result==UID_OK && strcmp(json,view->initialCommands))
            result=uidSetProperty(view->model,view->node,"data.commands",uidArray(json));
        uidFree(json);
        if (result==UID_OK) (void)xideDialogSetOpen(view->window,0);
        else message(view,"无法应用绘制命令。");
    }
}

#define TRY(call) do { int result_=(call); if (result_!=XUI_OK) return result_; } while (0)
static int choice(xide_form_canvas_view *view, xui_widget *out, const char *label, const char **items, int count)
{
    xui_combobox_desc_t desc={.iSize=sizeof(desc),.pFont=view->app->uiFont};
    TRY(xuiComboBoxCreate(view->app->context,out,&desc));
    TRY(xuiWidgetSetAccessibleName(*out,label));
    return xuiComboBoxSetItems(*out,items,count);
}

static int create(xide_form_canvas_view *view)
{
    xui_context context=view->app->context;
    xui_font font=view->app->uiFont;
    TRY(xideDialogCreate(view->app,&view->window,"Canvas 绘制命令",730,740,14));
    TRY(xideDialogFormBegin(view->window,510,480));
    xui_canvas_desc_t canvas={.iSize=sizeof(canvas),.fCanvasWidth=520,.fCanvasHeight=360,
        .iScrollbarMode=XUI_SCROLLBAR_MODE_COMPACT,.iWheelAxis=XUI_WHEEL_AXIS_BOTH};
    TRY(xuiCanvasCreate(context,&view->preview,&canvas));
    TRY(xuiWidgetSetAccessibleName(view->preview,"绘制预览"));
    TRY(xuiWidgetSetEventHandler(xuiCanvasGetViewportWidget(view->preview),XUI_EVENT_POINTER_DOWN,previewClicked,view));
    TRY(xideDialogFormBlock(view->window,view->preview,145,1));
    xui_label_desc_t status={.iSize=sizeof(status),.pFont=font,.sText=""};
    TRY(xuiLabelCreate(context,&view->status,&status));
    TRY(xideDialogFormBlock(view->window,view->status,22,0));
    xui_list_view_desc_t list={.iSize=sizeof(list),.pFont=font,.fItemHeight=26};
    TRY(xuiListViewCreate(context,&view->list,&list));
    TRY(xuiWidgetSetAccessibleName(view->list,"绘制顺序"));
    TRY(xuiListViewSetSelect(view->list,selectCommand,view));
    TRY(xideDialogFormBlock(view->window,view->list,100,1));
    const char *labels[]={"添加","删除","上移","下移","在预览中放置","选择图片…","取消","应用"};
    for (int i=0;i<BUTTON_COUNT;++i) {
        xui_button_desc_t button={.iSize=sizeof(button),.pFont=font,.sText=labels[i]};
        TRY(xuiButtonCreate(context,&view->buttons[i],&button));
        TRY(xuiButtonSetClick(view->buttons[i],action,view));
    }
    const char *kinds[UID_CANVAS_KIND_COUNT];
    for (int i=0;i<UID_CANVAS_KIND_COUNT;++i) kinds[i]=uidCanvasKindInfo(i)->label;
    TRY(choice(view,&view->kind,"新命令类型",kinds,UID_CANVAS_KIND_COUNT));
    xui_widget order[]={view->kind,view->buttons[ADD],view->buttons[DELETE],view->buttons[UP],view->buttons[DOWN],view->buttons[POSITION]};
    TRY(xideDialogFormRow(view->window,order,6,32,0));
    TRY(xuiComboBoxSetSelected(view->kind,UID_CANVAS_RECT_FILL));
    xui_input_desc_t input={.iSize=sizeof(input),.pFont=font};
    TRY(xuiInputCreate(context,&view->source,&input));
    TRY(xuiWidgetSetAccessibleName(view->source,"图片文件"));
    TRY(xuiInputSetChange(view->source,editValue,view));
    TRY(xideDialogFormField(view->window,"图片文件",view->source,view->buttons[BROWSE],NULL));
    xui_text_edit_desc_t text={.iSize=sizeof(text),.pFont=font,.bWordWrap=1,.iMaxLength=UID_MAX_TEXT};
    TRY(xuiTextEditCreate(context,&view->text,&text));
    TRY(xuiWidgetSetAccessibleName(view->text,"绘制文字"));
    TRY(xuiTextEditSetChange(view->text,editValue,view));
    TRY(xideDialogFormBlock(view->window,view->text,58,0));
    const char *horizontal[]={"左对齐","居中","右对齐"}, *vertical[]={"顶部","居中","底部"};
    TRY(choice(view,&view->horizontal,"文字水平对齐",horizontal,3));
    TRY(choice(view,&view->vertical,"文字垂直对齐",vertical,3));
    TRY(xuiComboBoxSetSelect(view->horizontal,editChoice,view));
    TRY(xuiComboBoxSetSelect(view->vertical,editChoice,view));
    TRY(xideDialogFormField(view->window,"水平对齐",view->horizontal,NULL,NULL));
    TRY(xideDialogFormField(view->window,"垂直对齐",view->vertical,NULL,NULL));
    const char *checks[]={"自定义颜色","水平镜像","垂直镜像","使用屏幕坐标","裁切文字","下划线","从右到左"};
    for (int i=0;i<CHECK_COUNT;++i) {
        xui_checkbox_desc_t check={.iSize=sizeof(check),.pFont=font,.sText=checks[i],.bUseBuiltinAtlas=1};
        TRY(xuiCheckBoxCreate(context,&view->checks[i],&check));
        TRY(xuiCheckBoxSetChange(view->checks[i],editCheck,view));
    }
    TRY(xideDialogFormRow(view->window,view->checks+FLIP_X,3,26,0));
    TRY(xideDialogFormRow(view->window,view->checks+CLIP,3,26,0));
    xui_color_picker_desc_t color={.iSize=sizeof(color),.pFont=font,.bAlphaEnabled=1};
    TRY(xuiColorPickerCreate(context,&view->color,&color));
    TRY(xuiWidgetSetAccessibleName(view->color,"命令颜色"));
    TRY(xuiColorPickerSetChange(view->color,editColor,view));
    TRY(xideDialogFormField(view->window,"颜色",view->color,view->checks[CUSTOM_COLOR],NULL));
    for (int i=0;i<UID_CANVAS_COORD_COUNT;++i) {
        input.sPlaceholder=i==UID_CANVAS_WIDTH ? "使用画笔宽度" : NULL;
        TRY(xuiInputCreate(context,&view->fields[i],&input));
        TRY(xuiWidgetSetAccessibleName(view->fields[i],coordinates[i].label));
        TRY(xuiInputSetChange(view->fields[i],editValue,view));
        TRY(xideDialogFormField(view->window,coordinates[i].label,view->fields[i],NULL,NULL));
    }
    TRY(xideDialogFormActions(view->window,view->buttons+CANCEL,2));
    return xideDialogFormEnd(view->window);
}
#undef TRY

int xideFormCanvasViewOpen(xide_form_canvas_view **owner, xide_app *app, uid_document *model, uid_id node,
                           const char *formPath, xui_widget focus, const uid_canvas_target *target)
{
    xide_form_canvas_view *view=*owner;
    if (!view) {
        view=calloc(1,sizeof(*view));
        if (!view) return UID_ERROR;
        view->app=app;
        if (create(view)!=XUI_OK) { xideFormCanvasViewDestroy(view); return UID_ERROR; }
        *owner=view;
    }
    if (xideFormCanvasViewIsOpen(view)) return UID_BUSY;
    uid_value value, width, height;
    if (uidGetProperty(model,node,"data.commands",&value)!=UID_OK ||
        uidGetProperty(model,node,"metrics.canvasWidth",&width)!=UID_OK ||
        uidGetProperty(model,node,"metrics.canvasHeight",&height)!=UID_OK) return UID_INVALID;
    uidCanvasCommandsClear(&view->commands);
    int result=uidCanvasCommandsRead(value.text,&view->commands);
    uidFree(view->initialCommands);
    view->initialCommands=NULL;
    if (result==UID_OK) result=uidCanvasCommandsWrite(&view->commands,&view->initialCommands);
    if (result!=UID_OK) return result;
    view->model=model;
    view->node=node;
    view->modelId=uidDocumentId(model);
    view->revision=uidDocumentRevision(model);
    free(view->directory);
    view->directory=xidePathDirectory(formPath);
    if (!view->directory) return UID_ERROR;
    xui_proxy_t proxy={0};
    if (xuiGetProxy(app->context,&proxy)==XUI_OK && proxy.surfaceCreate)
        (void)xuiCanvasSetCanvasSize(view->preview,(float)width.number,(float)height.number);
    (void)xuiCanvasSetOffset(view->preview,0,0);
    int targeted=target && target->index>=0 && target->index<view->commands.count;
    int selected=targeted ? target->index : view->commands.count ? 0 : -1;
    replaceList(view,selected);
    (void)xideDialogSetFocusRestore(view->window,focus);
    if (xideDialogSetOpen(view->window,1)!=XUI_OK) return UID_ERROR;
    if (targeted) {
        xideDialogLayoutAll(app);
        xui_rect_t visible=xuiWidgetGetContentRect(xuiCanvasGetViewportWidget(view->preview));
        (void)xuiCanvasSetOffset(view->preview,
            fmaxf(0,target->point.fX-visible.fW/2.0f),fmaxf(0,target->point.fY-visible.fH/2.0f));
        (void)xuiListViewEnsureVisible(view->list,selected);
    }
    return UID_OK;
}

int xideFormCanvasViewIsOpen(const xide_form_canvas_view *view)
{
    return view && xideDialogIsOpen(view->window);
}

void xideFormCanvasViewDestroy(xide_form_canvas_view *view)
{
    if (!view) return;
    if (view->picker && view->picker==xideFileDialogCurrent(view->app)) xideFileDialogDestroy(view->app);
    xui_widget standalone[]={view->preview,view->list,view->kind,view->color,view->source,view->text,
                            view->horizontal,view->vertical,view->status};
    for (size_t i=0;i<sizeof(standalone)/sizeof(*standalone);++i)
        if (standalone[i] && !xuiWidgetGetParent(standalone[i])) (void)xuiWidgetDestroy(standalone[i]);
    for (int i=0;i<UID_CANVAS_COORD_COUNT;++i)
        if (view->fields[i] && !xuiWidgetGetParent(view->fields[i])) (void)xuiWidgetDestroy(view->fields[i]);
    for (int i=0;i<BUTTON_COUNT;++i)
        if (view->buttons[i] && !xuiWidgetGetParent(view->buttons[i])) (void)xuiWidgetDestroy(view->buttons[i]);
    for (int i=0;i<CHECK_COUNT;++i)
        if (view->checks[i] && !xuiWidgetGetParent(view->checks[i])) (void)xuiWidgetDestroy(view->checks[i]);
    if (view->window) xideDialogDestroy(view->window);
    uidCanvasCommandsClear(&view->commands);
    uidFree(view->initialCommands);
    free(view->directory);
    free(view);
}
