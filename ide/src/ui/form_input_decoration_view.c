#include "ui/form_input_decoration_view.h"
#include "designer/uid/uid_input_fields.h"
#include "platform/path.h"
#include "ui/dialog.h"
#include "ui/file_dialog.h"
#include "ui/form_window_view.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { SIDE, KIND, VISIBILITY, ICON, CHOICES };
enum { CONTENT, FILE_PATH, WIDTH, PADDING, CROP_X, CROP_Y, CROP_W, CROP_H, FIELDS };
enum { ADD, REMOVE, UP, DOWN, BROWSE, CLEAR, CANCEL, APPLY, ACTIONS };

static const char *sideLabels[]={"前置","后置"};
static const char *kindLabels[]={"无","内置图标","文字","图片","清空按钮","自定义绘制"};
static const char *visibilityLabels[]={"始终","有文字时","获得焦点时","有文字且获得焦点时"};
static const char *iconLabels[]={"无","搜索","用户","锁","查看"};

struct xide_form_input_decoration_view {
    xide_app *app;
    uid_document *model;
    uid_id node;
    uint64_t modelId,revision;
    int selected,syncing,cropping,cropX,cropY;
    char *directory,*initialDecorations;
    xui_widget window,preview,list,atlas,status;
    xui_widget choices[CHOICES],fields[FIELDS],colors[UID_INPUT_DECORATION_COLORS],actions[ACTIONS];
    xui_file_dialog picker;
    uid_input_decorations draft;
    xui_surface surfaces[UID_INPUT_DECORATION_LIMIT];
};

static void status(xide_form_input_decoration_view *view,const char *message)
{
    (void)xuiLabelSetText(view->status,message);
    xgeRenderRequest();
}

static void putNumber(xui_widget input,double value)
{
    char text[32];
    snprintf(text,sizeof(text),"%.9g",value);
    (void)xuiInputSetText(input,text);
}

static int readNumber(xui_widget input,double max,double *out)
{
    const char *text=xuiInputGetText(input);
    char *end;
    double number=strtod(text,&end);
    if (text==end || *end || !isfinite(number) || number<0 || number>max) return 0;
    *out=number;
    return 1;
}

static xui_surface loadSurface(xide_form_input_decoration_view *view,const char *source)
{
    xui_proxy proxy=&view->app->proxy;
    if (!source || !*source || !proxy->surfaceLoadFile || !proxy->surfaceDestroy) return NULL;
    char *path=xidePathResolve(view->directory,source);
    if (!path) return NULL;
    xui_surface surface=NULL;
    xerror *prior=xrtTakeError();
    if (proxy->surfaceLoadFile(proxy,&surface,path,XUI_SURFACE_ALPHA_PREMULTIPLIED)!=XUI_OK && surface) {
        proxy->surfaceDestroy(proxy,surface);
        surface=NULL;
    }
    xrtErrorFree(xrtTakeError());
    xrtSetErrorTake(prior);
    free(path);
    return surface;
}

static void clearPreview(xide_form_input_decoration_view *view)
{
    (void)xuiImageSetSurface(view->atlas,NULL);
    (void)xuiInputDecorationClear(view->preview,XUI_INPUT_DECORATION_SIDE_LEADING);
    (void)xuiInputDecorationClear(view->preview,XUI_INPUT_DECORATION_SIDE_TRAILING);
}

static void refreshPreview(xide_form_input_decoration_view *view)
{
    int result=uidInputDecorationsApply(view->preview,&view->draft,view->surfaces,1);
    const int index=view->selected;
    const uid_input_decoration_row *row=index>=0 ? &view->draft.rows[index] : NULL;
    int texture=row && row->kind==XUI_INPUT_DECORATION_TEXTURE;
    (void)xuiImageSetSurface(view->atlas,texture ? view->surfaces[index] : NULL);
    status(view,result ? "无法刷新原生预览。" :
        texture && row->source && !view->surfaces[index] ? "无法载入所选图片。" :
        row && row->kind==XUI_INPUT_DECORATION_CUSTOM_PAINT ? "可在业务代码中为此装饰提供绘制回调。" : "");
}

static int adjacent(const xide_form_input_decoration_view *view,int direction)
{
    if (view->selected<0) return -1;
    int side=view->draft.rows[view->selected].side;
    for (int i=view->selected+direction;i>=0 && i<view->draft.count;i+=direction)
        if (view->draft.rows[i].side==side) return i;
    return -1;
}

static void updateList(xide_form_input_decoration_view *view)
{
    const char *labels[UID_INPUT_DECORATION_LIMIT];
    char captions[UID_INPUT_DECORATION_LIMIT][128];
    for (int i=0;i<view->draft.count;++i) {
        const uid_input_decoration_row *row=&view->draft.rows[i];
        const char *caption=row->kind==XUI_INPUT_DECORATION_ICON ? iconLabels[row->icon] :
            row->kind==XUI_INPUT_DECORATION_TEXT ? row->text : NULL;
        if (!caption || strlen(caption)>50) caption=kindLabels[row->kind];
        snprintf(captions[i],sizeof(captions[i]),"%s · %s",sideLabels[row->side],caption);
        labels[i]=captions[i];
    }
    (void)xuiListViewSetItems(view->list,labels,view->draft.count);
    (void)xuiListViewSetSelected(view->list,view->selected);
}

static void updateAvailability(xide_form_input_decoration_view *view,int kind)
{
    int row=view->selected>=0;
    int picture=row && kind==XUI_INPUT_DECORATION_TEXTURE;
    (void)xuiWidgetSetVisible(view->atlas,picture);
    for (int i=0;i<CHOICES;++i)
        (void)xuiWidgetSetEnabled(view->choices[i],row && (i!=ICON || kind==XUI_INPUT_DECORATION_ICON));
    for (int i=0;i<FIELDS;++i)
        (void)xuiWidgetSetEnabled(view->fields[i],row &&
            (i==CONTENT ? kind==XUI_INPUT_DECORATION_TEXT : (i==FILE_PATH || i>=CROP_X) ? picture : 1));
    for (int i=0;i<UID_INPUT_DECORATION_COLORS;++i) (void)xuiWidgetSetEnabled(view->colors[i],row);
    (void)xuiWidgetSetEnabled(view->actions[ADD],view->draft.count<UID_INPUT_DECORATION_LIMIT);
    (void)xuiWidgetSetEnabled(view->actions[REMOVE],row);
    (void)xuiWidgetSetEnabled(view->actions[UP],adjacent(view,-1)>=0);
    (void)xuiWidgetSetEnabled(view->actions[DOWN],adjacent(view,1)>=0);
    (void)xuiWidgetSetEnabled(view->actions[BROWSE],picture);
    (void)xuiWidgetSetEnabled(view->actions[CLEAR],picture && view->draft.rows[view->selected].source);
}

static void showRow(xide_form_input_decoration_view *view)
{
    uid_input_decoration_row empty={0};
    const uid_input_decoration_row *row=view->selected>=0 ? &view->draft.rows[view->selected] : &empty;
    view->syncing=1;
    updateList(view);
    (void)xuiComboBoxSetSelected(view->choices[SIDE],row->side);
    (void)xuiComboBoxSetSelected(view->choices[KIND],row->kind);
    (void)xuiComboBoxSetSelected(view->choices[VISIBILITY],row->visibility);
    (void)xuiComboBoxSetSelected(view->choices[ICON],row->icon);
    (void)xuiInputSetText(view->fields[CONTENT],row->text ? row->text : "");
    (void)xuiInputSetText(view->fields[FILE_PATH],row->source ? row->source : "");
    putNumber(view->fields[WIDTH],row->width);
    putNumber(view->fields[PADDING],row->padding);
    for (int i=0;i<4;++i) putNumber(view->fields[CROP_X+i],row->crop[i]);
    for (int i=0;i<UID_INPUT_DECORATION_COLORS;++i) (void)xuiColorPickerSetColor(view->colors[i],row->colors[i]);
    updateAvailability(view,row->kind);
    view->syncing=0;
    refreshPreview(view);
}

static int storeRow(xide_form_input_decoration_view *view)
{
    if (view->selected<0) return 1;
    uid_input_decoration_row *row=&view->draft.rows[view->selected],next=*row;
    next.side=xuiComboBoxGetSelected(view->choices[SIDE]);
    next.kind=xuiComboBoxGetSelected(view->choices[KIND]);
    next.visibility=xuiComboBoxGetSelected(view->choices[VISIBILITY]);
    next.icon=xuiComboBoxGetSelected(view->choices[ICON]);
    if (!readNumber(view->fields[WIDTH],4096,&next.width) || !readNumber(view->fields[PADDING],4096,&next.padding)) {
        status(view,"请检查宽度和内边距。");
        return 0;
    }
    for (int i=0;i<4;++i) {
        if (!readNumber(view->fields[CROP_X+i],32768,&next.crop[i])) {
            status(view,"请检查图片裁剪坐标。");
            return 0;
        }
    }
    for (int i=0;i<UID_INPUT_DECORATION_COLORS;++i) next.colors[i]=xuiColorPickerGetColor(view->colors[i]);
    const char *draft=xuiInputGetText(view->fields[CONTENT]);
    if (strcmp(draft,row->text ? row->text : "")) {
        next.text=*draft ? _strdup(draft) : NULL;
        if (*draft && !next.text) { status(view,"无法保存当前文字。"); return 0; }
        free(row->text);
    }
    *row=next;
    return 1;
}

static void updateDraft(xide_form_input_decoration_view *view)
{
    if (view->syncing || view->selected<0 || !storeRow(view)) return;
    view->syncing=1;
    updateList(view);
    updateAvailability(view,view->draft.rows[view->selected].kind);
    view->syncing=0;
    refreshPreview(view);
}

static void textChanged(xui_widget widget,const char *value,void *user)
{
    (void)widget; (void)value;
    updateDraft(user);
}

static void optionChanged(xui_widget widget,int index,int value,void *user)
{
    (void)widget; (void)index; (void)value;
    updateDraft(user);
}

static void colorChanged(xui_widget widget,uint32_t value,void *user)
{
    (void)widget; (void)value;
    updateDraft(user);
}

static void selectRow(xui_widget widget,int index,void *user)
{
    xide_form_input_decoration_view *view=user;
    if (view->syncing || index<0 || index>=view->draft.count || index==view->selected) return;
    if (!storeRow(view)) {
        view->syncing=1;
        (void)xuiListViewSetSelected(widget,view->selected);
        view->syncing=0;
        return;
    }
    view->selected=index;
    showRow(view);
}

static int atlasPointer(xui_widget widget,const xui_event_t *event,void *user)
{
    xide_form_input_decoration_view *view=user;
    if (event->iType==XUI_EVENT_POINTER_CAPTURE_LOST) { view->cropping=0; return XUI_OK; }
    int start=event->iType==XUI_EVENT_POINTER_DOWN && event->iButton==XUI_POINTER_BUTTON_LEFT;
    int end=event->iType==XUI_EVENT_POINTER_UP && event->iButton==XUI_POINTER_BUTTON_LEFT;
    if (view->selected<0 || (!start && (!view->cropping || (!end && event->iType!=XUI_EVENT_POINTER_MOVE)))) return XUI_OK;
    int x,y;
    if (!xideFormArtworkPixel(&view->app->proxy,widget,view->surfaces[view->selected],event->fX,event->fY,start,&x,&y)) return XUI_OK;
    if (start) {
        if (xuiSetPointerCapture(view->app->context,widget)!=XUI_OK) return XUI_OK;
        view->cropX=x;
        view->cropY=y;
        view->cropping=1;
    } else if (x!=view->cropX && y!=view->cropY) {
        view->syncing=1;
        putNumber(view->fields[CROP_X],x<view->cropX ? x : view->cropX);
        putNumber(view->fields[CROP_Y],y<view->cropY ? y : view->cropY);
        putNumber(view->fields[CROP_W],abs(x-view->cropX));
        putNumber(view->fields[CROP_H],abs(y-view->cropY));
        view->syncing=0;
        updateDraft(view);
    }
    if (end) {
        view->cropping=0;
        xuiReleasePointerCapture(view->app->context,widget);
    }
    return XUI_EVENT_DISPATCH_STOP;
}

static void setImage(xide_form_input_decoration_view *view,char *path)
{
    int index=view->selected;
    uid_input_decoration_row *row=&view->draft.rows[index];
    xui_surface image=loadSurface(view,path);
    clearPreview(view);
    if (view->surfaces[index]) view->app->proxy.surfaceDestroy(&view->app->proxy,view->surfaces[index]);
    view->surfaces[index]=image;
    free(row->source);
    row->source=path;
    memset(row->crop,0,sizeof(row->crop));
    showRow(view);
}

static void picked(xide_app *app,const char *path,void *user)
{
    (void)app;
    xide_form_input_decoration_view *view=user;
    view->picker=NULL;
    if (!path || view->selected<0 || !xideFormInputDecorationViewIsOpen(view)) return;
    char *relative=xidePathRelative(view->directory,path);
    if (!relative) relative=_strdup(path);
    if (!relative) { status(view,"无法保存图片路径。"); return; }
    setImage(view,relative);
}

static void cancelView(xui_widget widget,void *user)
{
    (void)widget;
    xide_form_input_decoration_view *view=user;
    (void)xideDialogSetOpen(view->window,0);
}

static void apply(xide_form_input_decoration_view *view)
{
    if (!uidAcceptResult(view->model,view->modelId,view->revision)) {
        status(view,"窗体已更新，请重新打开属性表单。");
        return;
    }
    if (!storeRow(view)) return;
    char *json=NULL;
    int result=uidInputDecorationsWrite(&view->draft,&json);
    if (!result && strcmp(json,view->initialDecorations))
        result=uidSetProperty(view->model,view->node,"data.decorations",uidArray(json));
    uidFree(json);
    if (result) status(view,"无法保存输入装饰。");
    else cancelView(NULL,view);
}

static void action(xui_widget button,void *user)
{
    xide_form_input_decoration_view *view=user;
    int index=view->selected;
    if (button==view->actions[CANCEL]) { cancelView(button,view); return; }
    if (button==view->actions[APPLY]) { apply(view); return; }
    if (button==view->actions[REMOVE] && index>=0) {
        clearPreview(view);
        if (view->surfaces[index]) view->app->proxy.surfaceDestroy(&view->app->proxy,view->surfaces[index]);
        uidInputDecorationRowClear(&view->draft.rows[index]);
        int remaining=--view->draft.count-index;
        memmove(view->draft.rows+index,view->draft.rows+index+1,(size_t)remaining*sizeof(view->draft.rows[0]));
        memmove(view->surfaces+index,view->surfaces+index+1,(size_t)remaining*sizeof(view->surfaces[0]));
        view->surfaces[view->draft.count]=NULL;
        if (index>=view->draft.count) view->selected=view->draft.count-1;
        showRow(view);
        return;
    }
    if (!storeRow(view)) return;
    if (button==view->actions[BROWSE] && index>=0) {
        const char *source=view->draft.rows[index].source;
        char *initial=source ? xidePathResolve(view->directory,source) : NULL;
        if (xideFileDialogChoose(view->app,view->window,XUI_FILE_DIALOG_MODE_OPEN_FILE,"选择装饰图片",
                               "图片|*.png;*.jpg;*.jpeg;*.bmp;*.webp;*.ico|所有文件|*.*",
                               initial ? initial : view->directory,NULL,picked,view))
            view->picker=xideFileDialogCurrent(view->app);
        free(initial);
        return;
    }
    if (button==view->actions[CLEAR] && index>=0) { setImage(view,NULL); return; }
    if (button==view->actions[ADD] && view->draft.count<UID_INPUT_DECORATION_LIMIT) {
        view->selected=view->draft.count++;
        view->draft.rows[view->selected]=(uid_input_decoration_row){.kind=XUI_INPUT_DECORATION_ICON,.icon=XUI_INPUT_ICON_SEARCH};
    } else if (index>=0) {
        int next=adjacent(view,button==view->actions[UP] ? -1 : 1);
        if (next<0) return;
        uid_input_decoration_row row=view->draft.rows[index];
        view->draft.rows[index]=view->draft.rows[next];
        view->draft.rows[next]=row;
        xui_surface image=view->surfaces[index];
        view->surfaces[index]=view->surfaces[next];
        view->surfaces[next]=image;
        view->selected=next;
    }
    showRow(view);
}

#define TRY(CALL) do { int result_=(CALL); if (result_) return result_; } while (0)
static int addOption(xide_form_input_decoration_view *view,int index,const char *name,const char **labels,int count)
{
    const xui_combobox_desc_t desc={.iSize=sizeof(desc),.pFont=view->app->uiFont};
    xui_widget *choice=&view->choices[index];
    TRY(xuiComboBoxCreate(view->app->context,choice,&desc));
    TRY(xuiComboBoxSetItems(*choice,labels,count));
    TRY(xuiWidgetSetAccessibleName(*choice,name));
    TRY(xuiWidgetSetTooltipText(*choice,name));
    return xuiComboBoxSetSelect(*choice,optionChanged,view);
}

static int build(xide_form_input_decoration_view *view)
{
    xui_context context=view->app->context;
    xui_font font=view->app->uiFont;
    TRY(xideDialogCreate(view->app,&view->window,"Input 前后装饰",710,745,14));
    TRY(xideDialogSetCancel(view->window,cancelView,view));
    TRY(xideDialogFormBegin(view->window,640,680));
    TRY(uidInputCreate(context,font,UID_INPUT_SINGLE,&view->preview));
    TRY(xuiWidgetSetAccessibleName(view->preview,"原生输入框预览"));
    TRY(xideDialogFormBlock(view->window,view->preview,42,1));
    const xui_list_view_desc_t list={.iSize=sizeof(list),.pFont=font,.fItemHeight=26};
    TRY(xuiListViewCreate(context,&view->list,&list));
    TRY(xuiListViewSetSelect(view->list,selectRow,view));
    TRY(xuiWidgetSetAccessibleName(view->list,"输入装饰顺序"));
    TRY(xideDialogFormBlock(view->window,view->list,90,1));
    const char *captions[]={"添加装饰","删除装饰","上移","下移","选择图片…","清除图片","取消","应用"};
    for (int i=0;i<ACTIONS;++i) {
        const xui_button_desc_t button={.iSize=sizeof(button),.pFont=font,.sText=captions[i]};
        TRY(xuiButtonCreate(context,&view->actions[i],&button));
        TRY(xuiButtonSetClick(view->actions[i],action,view));
    }
    TRY(xideDialogFormRow(view->window,view->actions,4,30,0));
    TRY(addOption(view,SIDE,"装饰位置",sideLabels,2));
    TRY(addOption(view,KIND,"装饰类型",kindLabels,6));
    TRY(addOption(view,VISIBILITY,"显示条件",visibilityLabels,4));
    TRY(addOption(view,ICON,"内置图标",iconLabels,5));
    TRY(xideDialogFormRow(view->window,view->choices,4,30,1));
    const char *names[]={"装饰文字","图片路径","宽度","内边距","裁剪 X","裁剪 Y","裁剪宽度","裁剪高度"};
    for (int i=0;i<FIELDS;++i) {
        const xui_input_desc_t input={.iSize=sizeof(input),.pFont=font,.sPlaceholder=names[i],.iMaxLength=UID_MAX_TEXT};
        TRY(xuiInputCreate(context,&view->fields[i],&input));
        TRY(xuiWidgetSetAccessibleName(view->fields[i],names[i]));
        TRY(xuiWidgetSetTooltipText(view->fields[i],names[i]));
        if (i==FILE_PATH) TRY(xuiInputSetReadonly(view->fields[i],1));
        else TRY(xuiInputSetChange(view->fields[i],textChanged,view));
    }
    TRY(xideDialogFormField(view->window,"文字",view->fields[CONTENT],NULL,NULL));
    TRY(xideDialogFormText(view->window,"宽度（0 为自动） / 内边距"));
    TRY(xideDialogFormRow(view->window,view->fields+WIDTH,2,30,1));
    TRY(xideDialogFormField(view->window,"图片",view->fields[FILE_PATH],view->actions[BROWSE],view->actions[CLEAR]));
    const xui_image_desc_t atlas={.iSize=sizeof(atlas),.iMode=XUI_IMAGE_CONTAIN};
    TRY(xuiImageCreate(context,&view->atlas,&atlas));
    TRY(xuiWidgetSetAccessibleName(view->atlas,"拖动选择装饰图片区域"));
    TRY(xuiWidgetSetHitTestVisible(view->atlas,1));
    TRY(xuiWidgetSetEventCallback(view->atlas,atlasPointer,view));
    TRY(xideDialogFormBlock(view->window,view->atlas,100,1));
    TRY(xideDialogFormText(view->window,"可拖动原图裁剪。X / Y / 宽 / 高（宽或高为 0 时使用整图）"));
    TRY(xideDialogFormRow(view->window,view->fields+CROP_X,4,30,1));
    TRY(xideDialogFormText(view->window,"常态 / 悬停 / 按下 / 禁用颜色"));
    const char *colorNames[]={"常态颜色","悬停颜色","按下颜色","禁用颜色"};
    for (int i=0;i<UID_INPUT_DECORATION_COLORS;++i) {
        const xui_color_picker_desc_t color={.iSize=sizeof(color),.pFont=font,.bAlphaEnabled=1};
        TRY(xuiColorPickerCreate(context,&view->colors[i],&color));
        TRY(xuiWidgetSetAccessibleName(view->colors[i],colorNames[i]));
        TRY(xuiColorPickerSetChange(view->colors[i],colorChanged,view));
    }
    TRY(xideDialogFormRow(view->window,view->colors,UID_INPUT_DECORATION_COLORS,30,1));
    const xui_label_desc_t label={.iSize=sizeof(label),.pFont=font,.sText=""};
    TRY(xuiLabelCreate(context,&view->status,&label));
    TRY(xideDialogFormBlock(view->window,view->status,24,0));
    TRY(xideDialogFormActions(view->window,view->actions+CANCEL,2));
    return xideDialogFormEnd(view->window);
}

int xideFormInputDecorationViewOpen(xide_form_input_decoration_view **owner,xide_app *app,uid_document *model,
                                     uid_id node,const char *formPath,xui_widget focus)
{
    if (xideFormInputDecorationViewIsOpen(*owner)) return UID_BUSY;
    xideFormInputDecorationViewDestroy(*owner);
    *owner=NULL;
    xide_form_input_decoration_view *view=calloc(1,sizeof(*view));
    if (!view) return UID_ERROR;
    view->app=app;
    view->model=model;
    view->node=node;
    view->selected=-1;
    view->syncing=1;
    view->modelId=uidDocumentId(model);
    view->revision=uidDocumentRevision(model);
    view->directory=xidePathDirectory(formPath);
    int result=view->directory ? uidInputDecorationsGet(model,node,&view->draft) : UID_ERROR;
    if (!result) result=uidInputDecorationsWrite(&view->draft,&view->initialDecorations);
    if (!result) result=build(view);
    uid_value text;
    if (!result && uidGetProperty(model,node,"text",&text)==UID_OK) result=xuiInputSetText(view->preview,text.text);
    if (!result) result=uidInputStyle(view->preview,model,node,UID_INPUT_SINGLE,1,1);
    if (!result) {
        for (int i=0;i<view->draft.count;++i) view->surfaces[i]=loadSurface(view,view->draft.rows[i].source);
        view->selected=view->draft.count ? 0 : -1;
        showRow(view);
        (void)xideDialogSetFocusRestore(view->window,focus);
        result=xideDialogSetOpen(view->window,1);
    }
    if (result) xideFormInputDecorationViewDestroy(view);
    else *owner=view;
    return result;
}
#undef TRY

int xideFormInputDecorationViewIsOpen(const xide_form_input_decoration_view *view)
{
    return view && xideDialogIsOpen(view->window);
}

void xideFormInputDecorationViewDestroy(xide_form_input_decoration_view *view)
{
    if (!view) return;
    if (view->picker && view->picker==xideFileDialogCurrent(view->app)) xideFileDialogDestroy(view->app);
    xui_widget single[]={view->preview,view->list,view->atlas,view->status};
    for (size_t i=0;i<sizeof(single)/sizeof(*single);++i)
        if (single[i] && !xuiWidgetGetParent(single[i])) (void)xuiWidgetDestroy(single[i]);
    for (int i=0;i<CHOICES;++i)
        if (view->choices[i] && !xuiWidgetGetParent(view->choices[i])) (void)xuiWidgetDestroy(view->choices[i]);
    for (int i=0;i<FIELDS;++i)
        if (view->fields[i] && !xuiWidgetGetParent(view->fields[i])) (void)xuiWidgetDestroy(view->fields[i]);
    for (int i=0;i<UID_INPUT_DECORATION_COLORS;++i)
        if (view->colors[i] && !xuiWidgetGetParent(view->colors[i])) (void)xuiWidgetDestroy(view->colors[i]);
    for (int i=0;i<ACTIONS;++i)
        if (view->actions[i] && !xuiWidgetGetParent(view->actions[i])) (void)xuiWidgetDestroy(view->actions[i]);
    if (view->window) xideDialogDestroy(view->window);
    for (int i=0;i<view->draft.count;++i)
        if (view->surfaces[i]) view->app->proxy.surfaceDestroy(&view->app->proxy,view->surfaces[i]);
    uidInputDecorationsClear(&view->draft);
    uidFree(view->initialDecorations);
    free(view->directory);
    free(view);
}
